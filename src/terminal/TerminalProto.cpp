#include "TerminalProto.h"

#ifdef TERMINAL_DISPLAY_MODE

#include <Arduino.h>
#include <WebSocketsServer.h>

#include "EpdFont.h"
#include "EpdFontFamily.h"
#include "GfxRenderer.h"
#include "HalDisplay.h"
#include "I18n.h"
#include "Logging.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "TerminalGrid.h"
#include "TerminalProtocol.h"
#include "TerminalWifi.h"
#include "builtinFonts/term_mono_small.h"
#include "fontIds.h"

namespace {

constexpr uint16_t TERM_WS_PORT = 8765;
constexpr int TERM_FONT_ID = 0x7E401002;  // size 8 @ 173dpi (+15%, Phase 0 winner)
constexpr uint8_t NO_WS_CLIENT = 255;
constexpr unsigned long ROTATE_HOLD_MS = 900;

EpdFont termSmallFont(&term_mono_small);
EpdFontFamily termSmallFamily(&termSmallFont, &termSmallFont, &termSmallFont, &termSmallFont);

WebSocketsServer wsServer(TERM_WS_PORT);
term::TerminalGrid terminalGrid;

bool pendingRender = false;
uint8_t pendingAckClient = NO_WS_CLIENT;
uint16_t pendingAckSeq = 0;
bool hasRenderedGrid = false;
uint8_t updatesSinceFullRefresh = 0;
bool pendingStandbyScreen = false;
uint16_t buttonSeq = 1;
GfxRenderer::Orientation terminalOrientation = GfxRenderer::LandscapeCounterClockwise;
char standbyUrl[64] = {};
char standbyGridLine[32] = {};

bool upPressActive = false;
bool upHoldHandled = false;
unsigned long upPressedAt = 0;

void drawStatusScreen(GfxRenderer& renderer, const char* title, const char* line1, const char* line2 = nullptr,
                      const char* line3 = nullptr) {
  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), false);
  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  const int totalH = titleH + lineH * (line2 == nullptr ? 1 : (line3 == nullptr ? 2 : 3)) + 32;
  int y = (renderer.getScreenHeight() - totalH) / 2;

  renderer.drawCenteredText(UI_12_FONT_ID, y, title, true, EpdFontFamily::BOLD);
  y += titleH + 18;
  renderer.drawCenteredText(UI_10_FONT_ID, y, line1);
  y += lineH + 8;
  if (line2 != nullptr) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, line2);
    y += lineH + 8;
  }
  if (line3 != nullptr) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, line3);
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void sendAck(uint8_t client, uint16_t seq) {
  uint8_t frame[32];
  const size_t len = term::buildAck(frame, seq, terminalGrid.cols(), terminalGrid.rows());
  wsServer.sendBIN(client, frame, len);
}

void sendNak(uint8_t client, uint16_t seq, term::NakReason reason) {
  uint8_t frame[32];
  const size_t len = term::buildNak(frame, seq, reason);
  wsServer.sendBIN(client, frame, len);
}

void broadcastButtonEvent(term::ButtonEvent event) {
  if (wsServer.connectedClients() <= 0) return;
  uint8_t frame[32];
  const size_t len = term::buildButtonEvent(frame, buttonSeq++, event);
  if (buttonSeq == 0) buttonSeq = 1;
  wsServer.broadcastBIN(frame, len);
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

void updateStandbyGridLine() {
  snprintf(standbyGridLine, sizeof(standbyGridLine), tr(STR_TERMINAL_GRID_FORMAT), terminalGrid.cols(),
           terminalGrid.rows());
}

void showStandbyScreen(GfxRenderer& renderer) {
  drawStatusScreen(renderer, tr(STR_TERMINAL_DISPLAY_TITLE), standbyUrl, tr(STR_TERMINAL_WAITING_CONNECTION),
                   standbyGridLine);
}

void rotateTerminal(GfxRenderer& renderer) {
  terminalOrientation = nextTerminalOrientation(terminalOrientation);
  renderer.setOrientation(terminalOrientation);
  terminalGrid.begin(renderer, TERM_FONT_ID);
  updateStandbyGridLine();
  hasRenderedGrid = false;
  updatesSinceFullRefresh = 0;
  pendingRender = false;
  pendingAckClient = NO_WS_CLIENT;
  LOG_INF("TERM", "rotated terminal orientation=%u grid=%ux%u", static_cast<unsigned>(terminalOrientation),
          terminalGrid.cols(), terminalGrid.rows());
  wsServer.disconnect();
  showStandbyScreen(renderer);
}

void handleInput(GfxRenderer& renderer, MappedInputManager& input) {
  input.update();

  if (input.wasPressed(MappedInputManager::Button::Back)) {
    LOG_INF("TERM", "Back pressed: leaving terminal mode");
    silentRestartToReader();
    return;
  }

  if (input.isPressed(MappedInputManager::Button::Power) && input.isPressed(MappedInputManager::Button::Down)) {
    LOG_INF("TERM", "Power+Down pressed: leaving terminal mode");
    silentRestartToReader();
    return;
  }

  if (input.wasPressed(MappedInputManager::Button::Up)) {
    upPressActive = true;
    upHoldHandled = false;
    upPressedAt = millis();
  }

  if (upPressActive && !upHoldHandled && input.isPressed(MappedInputManager::Button::Up) &&
      millis() - upPressedAt >= ROTATE_HOLD_MS) {
    upHoldHandled = true;
    rotateTerminal(renderer);
  }

  if (input.wasReleased(MappedInputManager::Button::Up)) {
    if (upPressActive && !upHoldHandled) {
      broadcastButtonEvent(term::ButtonEvent::SCROLL_UP);
    }
    upPressActive = false;
  }

  if (input.wasReleased(MappedInputManager::Button::Down)) {
    broadcastButtonEvent(term::ButtonEvent::SCROLL_DOWN);
  }
}

void onWebSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      LOG_INF("TERM", "WS client %u connected", num);
      break;

    case WStype_DISCONNECTED:
      LOG_INF("TERM", "WS client %u disconnected", num);
      if (num == pendingAckClient) {
        pendingRender = false;
        pendingAckClient = NO_WS_CLIENT;
      }
      hasRenderedGrid = false;
      updatesSinceFullRefresh = 0;
      pendingStandbyScreen = true;
      break;

    case WStype_BIN: {
      const term::ParsedFrame frame = term::parseFrame(payload, length);
      if (!frame.valid) {
        sendNak(num, frame.seq, frame.error);
        return;
      }

      switch (frame.type) {
        case term::FrameType::HELLO:
          if (frame.payloadLen != 3 || frame.payload[2] != term::PROTO_VERSION) {
            sendNak(num, frame.seq, term::NakReason::GEOMETRY);
            return;
          }
          sendAck(num, frame.seq);
          break;

        case term::FrameType::FULL_GRID:
          if (!terminalGrid.applyFullGrid(frame.payload, frame.payloadLen)) {
            sendNak(num, frame.seq, term::NakReason::GEOMETRY);
            return;
          }
          pendingRender = true;
          pendingAckClient = num;
          pendingAckSeq = frame.seq;
          break;

        default:
          sendNak(num, frame.seq, term::NakReason::UNKNOWN_TYPE);
          break;
      }
      break;
    }

    default:
      break;
  }
}

}  // namespace

void terminalProtoRun(GfxRenderer& renderer, MappedInputManager& input) {
  renderer.insertFont(TERM_FONT_ID, termSmallFamily);
  terminalOrientation = GfxRenderer::LandscapeCounterClockwise;
  renderer.setOrientation(terminalOrientation);
  terminalGrid.begin(renderer, TERM_FONT_ID);

  LOG_INF("TERM", "Phase 1 WiFi WebSocket terminal receiver");
  drawStatusScreen(renderer, tr(STR_TERMINAL_DISPLAY_TITLE), tr(STR_TERMINAL_CONNECTING_WIFI));

  IPAddress ip;
  if (!term::connectSavedWifi(15000, ip)) {
    drawStatusScreen(renderer, tr(STR_TERMINAL_DISPLAY_TITLE), tr(STR_TERMINAL_WIFI_FAILED_SETUP));
    for (;;) {
      delay(250);
    }
  }

  snprintf(standbyUrl, sizeof(standbyUrl), "ws://%s:%u", ip.toString().c_str(), TERM_WS_PORT);
  updateStandbyGridLine();
  showStandbyScreen(renderer);

  wsServer.begin();
  wsServer.onEvent(onWebSocketEvent);
  LOG_INF("TERM", "WebSocket server listening at %s", standbyUrl);

  for (;;) {
    handleInput(renderer, input);
    wsServer.loop();
    if (pendingStandbyScreen && wsServer.connectedClients() <= 0) {
      pendingStandbyScreen = false;
      showStandbyScreen(renderer);
    }
    if (pendingRender) {
      const uint8_t ackClient = pendingAckClient;
      const uint16_t ackSeq = pendingAckSeq;
      pendingRender = false;
      pendingAckClient = NO_WS_CLIENT;

      const uint32_t t0 = millis();
      // The windowed (displayWindow) FAST partial-refresh path alternates between
      // the new and previous frame on consecutive same-region updates: the
      // EXPERIMENTAL SSD1677 windowed differential does not reliably chain its
      // previous-frame (RED RAM) sync. Until that is root-caused on hardware,
      // render EVERY update with the reliable full-screen FAST refresh.
      // Tradeoff: a full-screen refresh per update (flashier, a few hundred ms)
      // instead of a snappy per-row partial refresh; the host coalesces to <=2 fps.
      // renderDirtyRows()/dirtyRowCount() are kept for when the windowed path is
      // fixed and partial refresh can be re-enabled.
      const uint8_t dirtyRows = terminalGrid.dirtyRowCount();
      terminalGrid.renderAll(renderer);
      hasRenderedGrid = true;
      updatesSinceFullRefresh = 0;
      LOG_INF("TERM", "rendered FULL (dirty=%u/%u) in %lu ms", dirtyRows, terminalGrid.rows(),
              (unsigned long)(millis() - t0));
      if (ackClient != NO_WS_CLIENT) {
        sendAck(ackClient, ackSeq);
      }
    }
    delay(2);
  }
}

#endif  // TERMINAL_DISPLAY_MODE
