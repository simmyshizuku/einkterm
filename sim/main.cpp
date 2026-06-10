#include <MiniFB.h>
#include <ixwebsocket/IXConnectionState.h>
#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocket.h>
#include <ixwebsocket/IXWebSocketServer.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "EpdFont.h"
#include "EpdFontFamily.h"
#include "GfxRenderer.h"
#include "HalDisplay.h"
#include "TerminalGrid.h"
#include "TerminalProtocol.h"
#include "builtinFonts/term_mono_small.h"

namespace {

constexpr uint16_t TERM_WS_PORT = 8765;
constexpr const char* TERM_WS_HOST = "127.0.0.1";
constexpr int TERM_FONT_ID = 0x7E401002;  // size 8 @ 173dpi (+15%, Phase 0 winner)

constexpr uint32_t COLOR_WHITE = 0x00F7F7F4;
constexpr uint32_t COLOR_BLACK = 0x00111111;
constexpr uint32_t COLOR_FLASH = 0x003B82F6;

std::vector<uint8_t> buildAckFrame(uint16_t seq, uint8_t cols, uint8_t rows) {
  std::array<uint8_t, 32> frame{};
  const size_t len = term::buildAck(frame.data(), seq, cols, rows);
  return {frame.begin(), frame.begin() + static_cast<std::ptrdiff_t>(len)};
}

std::vector<uint8_t> buildNakFrame(uint16_t seq, term::NakReason reason) {
  std::array<uint8_t, 32> frame{};
  const size_t len = term::buildNak(frame.data(), seq, reason);
  return {frame.begin(), frame.begin() + static_cast<std::ptrdiff_t>(len)};
}

std::vector<uint8_t> buildButtonFrame(uint16_t seq, term::ButtonEvent event) {
  std::array<uint8_t, 32> frame{};
  const size_t len = term::buildButtonEvent(frame.data(), seq, event);
  return {frame.begin(), frame.begin() + static_cast<std::ptrdiff_t>(len)};
}

void sendBinary(ix::WebSocket& webSocket, const std::vector<uint8_t>& frame) {
  webSocket.sendBinary(std::string(reinterpret_cast<const char*>(frame.data()), frame.size()));
}

GfxRenderer::Orientation nextTerminalOrientation(GfxRenderer::Orientation current) {
  switch (current) {
    case GfxRenderer::LandscapeCounterClockwise:
      return GfxRenderer::Portrait;
    case GfxRenderer::Portrait:
      return GfxRenderer::LandscapeClockwise;
    case GfxRenderer::LandscapeClockwise:
      return GfxRenderer::PortraitInverted;
    case GfxRenderer::PortraitInverted:
    default:
      return GfxRenderer::LandscapeCounterClockwise;
  }
}

const char* orientationName(GfxRenderer::Orientation orientation) {
  switch (orientation) {
    case GfxRenderer::Portrait:
      return "portrait";
    case GfxRenderer::LandscapeClockwise:
      return "landscape-cw";
    case GfxRenderer::PortraitInverted:
      return "portrait-inverted";
    case GfxRenderer::LandscapeCounterClockwise:
      return "landscape-ccw";
  }
  return "unknown";
}

struct RenderJob {
  uint16_t seq = 0;
  std::vector<uint8_t> payload;
  bool done = false;
  std::vector<uint8_t> response;
};

class Simulator {
 public:
  Simulator() : renderer_(display) {}

  void begin() {
    display.begin();
    display.setRepaintCallback(
        [this](HalDisplay::RefreshMode mode, uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
          onRepaint(mode, x, y, w, h);
        });

    renderer_.begin();
    renderer_.insertFont(TERM_FONT_ID, termSmallFamily_);
    renderer_.setOrientation(orientation_);
    grid_.begin(renderer_, TERM_FONT_ID);
    drawStandby();
  }

  uint8_t cols() const { return grid_.cols(); }
  uint8_t rows() const { return grid_.rows(); }

  void handleMessage(const std::weak_ptr<ix::WebSocket>& weakWebSocket,
                     const std::shared_ptr<ix::ConnectionState>& connectionState,
                     const ix::WebSocketMessagePtr& msg) {
    const std::string id = connectionState ? connectionState->getId() : "";

    if (msg->type == ix::WebSocketMessageType::Open) {
      registerClient(id, weakWebSocket);
      return;
    }
    if (msg->type == ix::WebSocketMessageType::Close || msg->type == ix::WebSocketMessageType::Error) {
      unregisterClient(id);
      return;
    }
    if (msg->type != ix::WebSocketMessageType::Message) {
      return;
    }

    auto webSocket = weakWebSocket.lock();
    if (!webSocket) return;

    if (!msg->binary) {
      sendBinary(*webSocket, buildNakFrame(0, term::NakReason::BAD_HEADER));
      return;
    }

    const auto* bytes = reinterpret_cast<const uint8_t*>(msg->str.data());
    const term::ParsedFrame frame = term::parseFrame(bytes, msg->str.size());
    if (!frame.valid) {
      sendBinary(*webSocket, buildNakFrame(frame.seq, frame.error));
      return;
    }

    switch (frame.type) {
      case term::FrameType::HELLO:
        if (frame.payloadLen != 3 || frame.payload[2] != term::PROTO_VERSION) {
          sendBinary(*webSocket, buildNakFrame(frame.seq, term::NakReason::GEOMETRY));
          return;
        }
        sendBinary(*webSocket, buildAckFrame(frame.seq, grid_.cols(), grid_.rows()));
        return;

      case term::FrameType::FULL_GRID: {
        auto job = enqueueRender(frame.seq, frame.payload, frame.payloadLen);
        std::vector<uint8_t> response;
        {
          std::unique_lock<std::mutex> lock(mutex_);
          cv_.wait(lock, [&] { return stopping_ || job->done; });
          if (!job->done) return;
          response = job->response;
        }
        sendBinary(*webSocket, response);
        return;
      }

      default:
        sendBinary(*webSocket, buildNakFrame(frame.seq, term::NakReason::UNKNOWN_TYPE));
        return;
    }
  }

  void processRenderJobs() {
    for (;;) {
      std::shared_ptr<RenderJob> job;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (jobs_.empty()) break;
        job = jobs_.front();
        jobs_.pop_front();
      }

      std::vector<uint8_t> response;
      if (grid_.applyFullGrid(job->payload.data(), static_cast<uint16_t>(job->payload.size()))) {
        grid_.renderAll(renderer_);
        response = buildAckFrame(job->seq, grid_.cols(), grid_.rows());
      } else {
        response = buildNakFrame(job->seq, term::NakReason::GEOMETRY);
      }

      {
        std::lock_guard<std::mutex> lock(mutex_);
        job->response = std::move(response);
        job->done = true;
      }
      cv_.notify_all();
    }
  }

  void toRgb(std::vector<uint32_t>& out) {
    out.resize(HalDisplay::DISPLAY_WIDTH * HalDisplay::DISPLAY_HEIGHT);
    const uint8_t* fb = display.getFrameBuffer();
    for (uint16_t y = 0; y < HalDisplay::DISPLAY_HEIGHT; ++y) {
      for (uint16_t x = 0; x < HalDisplay::DISPLAY_WIDTH; ++x) {
        const uint8_t byte = fb[y * HalDisplay::DISPLAY_WIDTH_BYTES + x / 8];
        const bool white = (byte & (1u << (7u - (x & 7u)))) != 0;
        out[static_cast<size_t>(y) * HalDisplay::DISPLAY_WIDTH + x] = white ? COLOR_WHITE : COLOR_BLACK;
      }
    }

    int flashFrames = 0;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      flashFrames = flashFrames_;
      if (flashFrames_ > 0) --flashFrames_;
    }
    if (flashFrames <= 0) return;

    constexpr int border = 4;
    for (int y = 0; y < HalDisplay::DISPLAY_HEIGHT; ++y) {
      for (int x = 0; x < HalDisplay::DISPLAY_WIDTH; ++x) {
        if (x < border || x >= HalDisplay::DISPLAY_WIDTH - border || y < border ||
            y >= HalDisplay::DISPLAY_HEIGHT - border) {
          out[static_cast<size_t>(y) * HalDisplay::DISPLAY_WIDTH + x] = COLOR_FLASH;
        }
      }
    }
  }

  void broadcastButtonEvent(term::ButtonEvent event) {
    const auto frame = buildButtonFrame(nextButtonSeq_++, event);
    if (nextButtonSeq_ == 0) nextButtonSeq_ = 1;

    std::vector<std::string> expired;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, weakWebSocket] : clients_) {
      auto webSocket = weakWebSocket.lock();
      if (!webSocket) {
        expired.push_back(id);
        continue;
      }
      sendBinary(*webSocket, frame);
    }
    for (const std::string& id : expired) {
      clients_.erase(id);
    }
  }

  void rotate() {
    orientation_ = nextTerminalOrientation(orientation_);
    renderer_.setOrientation(orientation_);
    grid_.begin(renderer_, TERM_FONT_ID);
    drawStandby();
    closeClients();
    std::fprintf(stderr, "x4sim: rotated to %s, grid=%ux%u\n", orientationName(orientation_), grid_.cols(),
                 grid_.rows());
  }

  void forceFullRedraw() {
    grid_.renderAll(renderer_);
    std::fprintf(stderr, "x4sim: forced full redraw\n");
  }

  std::string title() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream out;
    out << "x4sim " << static_cast<int>(grid_.cols()) << "x" << static_cast<int>(grid_.rows()) << " "
        << orientationName(orientation_) << " " << clients_.size() << " client";
    if (clients_.size() != 1) out << "s";
    return out.str();
  }

  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
      for (auto& job : jobs_) {
        job->response = buildNakFrame(job->seq, term::NakReason::BAD_HEADER);
        job->done = true;
      }
      jobs_.clear();
    }
    cv_.notify_all();
  }

 private:
  std::shared_ptr<RenderJob> enqueueRender(uint16_t seq, const uint8_t* payload, uint16_t len) {
    auto job = std::make_shared<RenderJob>();
    job->seq = seq;
    job->payload.assign(payload, payload + len);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      jobs_.push_back(job);
    }
    cv_.notify_all();
    return job;
  }

  void registerClient(const std::string& id, const std::weak_ptr<ix::WebSocket>& weakWebSocket) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_[id] = weakWebSocket;
    std::fprintf(stderr, "x4sim: client %s connected\n", id.c_str());
  }

  void unregisterClient(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_.erase(id);
    std::fprintf(stderr, "x4sim: client %s disconnected\n", id.c_str());
  }

  void closeClients() {
    std::vector<std::shared_ptr<ix::WebSocket>> sockets;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      for (auto& [id, weakWebSocket] : clients_) {
        if (auto webSocket = weakWebSocket.lock()) sockets.push_back(webSocket);
      }
      clients_.clear();
    }
    for (auto& webSocket : sockets) {
      webSocket->close();
    }
  }

  void drawStandby() {
    renderer_.fillRect(0, 0, renderer_.getScreenWidth(), renderer_.getScreenHeight(), false);
    renderer_.drawText(TERM_FONT_ID, 18, 18, "x4sim ws://localhost:8765", true);

    char line[96] = {};
    std::snprintf(line, sizeof(line), "grid %ux%u  keys: up/down scroll  r rotate  f redraw", grid_.cols(),
                  grid_.rows());
    renderer_.drawText(TERM_FONT_ID, 18, 18 + renderer_.getLineHeight(TERM_FONT_ID) + 6, line, true);
    renderer_.displayBuffer(HalDisplay::FAST_REFRESH);
  }

  void onRepaint(HalDisplay::RefreshMode mode, uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool fullArea = x == 0 && y == 0 && w == HalDisplay::DISPLAY_WIDTH && h == HalDisplay::DISPLAY_HEIGHT;
    if (fullArea) flashFrames_ = 3;
    lastRefreshMode_ = mode;
  }

  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::shared_ptr<RenderJob>> jobs_;
  std::unordered_map<std::string, std::weak_ptr<ix::WebSocket>> clients_;
  bool stopping_ = false;
  int flashFrames_ = 0;
  HalDisplay::RefreshMode lastRefreshMode_ = HalDisplay::FAST_REFRESH;
  uint16_t nextButtonSeq_ = 1;

  EpdFont termSmallFont_{&term_mono_small};
  EpdFontFamily termSmallFamily_{&termSmallFont_, &termSmallFont_, &termSmallFont_, &termSmallFont_};
  GfxRenderer renderer_;
  term::TerminalGrid grid_;
  GfxRenderer::Orientation orientation_ = GfxRenderer::LandscapeCounterClockwise;
};

void keyboardCallback(struct mfb_window* window, mfb_key key, mfb_key_mod mod, bool isPressed) {
  (void)mod;
  if (!isPressed) return;
  auto* sim = static_cast<Simulator*>(mfb_get_user_data(window));
  if (!sim) return;

  switch (key) {
    case MFB_KB_KEY_UP:
      sim->broadcastButtonEvent(term::ButtonEvent::SCROLL_UP);
      break;
    case MFB_KB_KEY_DOWN:
      sim->broadcastButtonEvent(term::ButtonEvent::SCROLL_DOWN);
      break;
    case MFB_KB_KEY_R:
      sim->rotate();
      break;
    case MFB_KB_KEY_F:
      sim->forceFullRedraw();
      break;
    default:
      break;
  }
}

int parseScale(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--scale" && i + 1 < argc) {
      return std::clamp(std::atoi(argv[i + 1]), 1, 4);
    }
  }
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  const int scale = parseScale(argc, argv);

  ix::initNetSystem();

  Simulator sim;
  sim.begin();

  ix::WebSocketServer server(TERM_WS_PORT, TERM_WS_HOST);
  server.setOnConnectionCallback(
      [&sim](std::weak_ptr<ix::WebSocket> weakWebSocket, std::shared_ptr<ix::ConnectionState> connectionState) {
        if (auto webSocket = weakWebSocket.lock()) {
          webSocket->setOnMessageCallback(
              [weakWebSocket, connectionState, &sim](const ix::WebSocketMessagePtr& msg) {
                sim.handleMessage(weakWebSocket, connectionState, msg);
              });
        }
      });

  auto listenResult = server.listen();
  if (!listenResult.first) {
    std::fprintf(stderr, "x4sim: failed to listen on ws://localhost:%u: %s\n", TERM_WS_PORT,
                 listenResult.second.c_str());
    ix::uninitNetSystem();
    return 1;
  }
  server.disablePerMessageDeflate();
  server.start();

  std::fprintf(stderr, "x4sim: listening on ws://localhost:%u, grid=%ux%u\n", TERM_WS_PORT, sim.cols(), sim.rows());

  const unsigned windowWidth = HalDisplay::DISPLAY_WIDTH * scale;
  const unsigned windowHeight = HalDisplay::DISPLAY_HEIGHT * scale;
  struct mfb_window* window = mfb_open_ex(sim.title().c_str(), windowWidth, windowHeight, MFB_WF_RESIZABLE);
  if (window == nullptr) {
    std::fprintf(stderr, "x4sim: failed to open minifb window\n");
    sim.stop();
    server.stop();
    ix::uninitNetSystem();
    return 1;
  }

  mfb_set_user_data(window, &sim);
  mfb_set_keyboard_callback(window, keyboardCallback);
  mfb_set_target_fps(30);

  std::vector<uint32_t> pixels;
  uint32_t frame = 0;
  for (;;) {
    sim.processRenderJobs();
    sim.toRgb(pixels);
    if ((frame++ % 15) == 0) {
      mfb_set_title(window, sim.title().c_str());
    }

    const mfb_update_state state =
        mfb_update_ex(window, pixels.data(), HalDisplay::DISPLAY_WIDTH, HalDisplay::DISPLAY_HEIGHT);
    if (state != MFB_STATE_OK) break;
    if (!mfb_wait_sync(window)) break;
  }

  sim.stop();
  server.stop();
  ix::uninitNetSystem();
  return 0;
}
