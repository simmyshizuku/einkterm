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
#include "TerminalGrid.h"
#include "TerminalProtocol.h"
#include "TerminalWifi.h"
#include "builtinFonts/term_mono_small.h"
#include "fontIds.h"

namespace {

constexpr uint16_t TERM_WS_PORT = 8765;
constexpr int TERM_FONT_ID = 0x7E401002;  // size 8 @ 173dpi (+15%, Phase 0 winner)
constexpr uint8_t NO_WS_CLIENT = 255;

EpdFont termSmallFont(&term_mono_small);
EpdFontFamily termSmallFamily(&termSmallFont, &termSmallFont, &termSmallFont, &termSmallFont);

WebSocketsServer wsServer(TERM_WS_PORT);
term::TerminalGrid terminalGrid;

bool pendingRender = false;
uint8_t pendingAckClient = NO_WS_CLIENT;
uint16_t pendingAckSeq = 0;
bool hasRenderedGrid = false;
uint8_t updatesSinceFullRefresh = 0;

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
  (void)input;

  renderer.insertFont(TERM_FONT_ID, termSmallFamily);
  renderer.setOrientation(GfxRenderer::LandscapeCounterClockwise);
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

  char url[64];
  snprintf(url, sizeof(url), "ws://%s:%u", ip.toString().c_str(), TERM_WS_PORT);
  char gridLine[32];
  snprintf(gridLine, sizeof(gridLine), tr(STR_TERMINAL_GRID_FORMAT), terminalGrid.cols(), terminalGrid.rows());
  drawStatusScreen(renderer, tr(STR_TERMINAL_DISPLAY_TITLE), url, tr(STR_TERMINAL_WAITING_CONNECTION), gridLine);

  wsServer.begin();
  wsServer.onEvent(onWebSocketEvent);
  LOG_INF("TERM", "WebSocket server listening at %s", url);

  for (;;) {
    wsServer.loop();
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
