#include "TerminalProto.h"

#ifdef TERMINAL_DISPLAY_MODE

#include <Arduino.h>

#include "EpdFont.h"
#include "EpdFontFamily.h"
#include "GfxRenderer.h"
#include "HalDisplay.h"
#include "Logging.h"
#include "MappedInputManager.h"
#include "builtinFonts/term_mono_big.h"
#include "builtinFonts/term_mono_small.h"

namespace {

// Arbitrary non-zero font IDs (0 is the renderer's "not found" sentinel).
constexpr int TERM_FONT_BIG_ID = 0x7E401001;    // size 8 @ 180dpi (+20%, ~66x17 grid)
constexpr int TERM_FONT_SMALL_ID = 0x7E401002;  // size 8 @ 173dpi (+15%, ~72x18 grid)

// Mono fonts: one style, reused for all four family slots (regular/bold/italic/bolditalic).
EpdFont termBigFont(&term_mono_big);
EpdFontFamily termBigFamily(&termBigFont, &termBigFont, &termBigFont, &termBigFont);
EpdFont termSmallFont(&term_mono_small);
EpdFontFamily termSmallFamily(&termSmallFont, &termSmallFont, &termSmallFont, &termSmallFont);

// Last measured refresh timings, shown on-screen so the de-risk works without USB serial.
uint32_t lastFullMs = 0;
uint32_t lastWinMs = 0;

constexpr const char* SAMPLE_ROWS[] = {
    "+----------------------------------------------------------+",
    "| crosspoint@x4:~/dev/x4-term-display   tmux  0:bash        |",
    "+----------------------------------------------------------+",
    "$ git log --oneline -5",
    "19fb70d chore: scaffold X4 terminal display project",
    "f055fdd fix: long-press back -> start of chapter (#2243)",
    "bb078ba fix: KOReader sync drift at chapter start (#2245)",
    "",
    "  0123456789  ABCDEFGHIJ  the quick brown fox jumps over",
    "  iiiimmmmWWWW  (monospace alignment: every column lines up)",
    "",
};
constexpr int SAMPLE_ROW_COUNT = sizeof(SAMPLE_ROWS) / sizeof(SAMPLE_ROWS[0]);
constexpr int GEOMETRY_ROW = SAMPLE_ROW_COUNT;       // font + grid dims + help
constexpr int DASHBOARD_ROW = SAMPLE_ROW_COUNT + 1;  // windowed-refresh test line

// The dashboard text is the windowed-refresh DIAGNOSTIC: the counter advances
// every windowed update. If it visibly increments on the panel, displayWindow
// works; if it sticks until the next full refresh, windowed refresh does not.
void formatDashboard(char* buf, size_t n, int tick) {
  snprintf(buf, n, "WINDOWED test: counter=%d   (win %lu ms, full %lu ms) - should tick up ~1/s", tick,
           (unsigned long)lastWinMs, (unsigned long)lastFullMs);
}

// Full-screen redraw at the given font, inset by the panel's viewable margins
// (fixes left/top bezel clipping). Includes the geometry + dashboard lines so
// they are visible after a full refresh.
void drawFullScreen(GfxRenderer& renderer, int fontId, const char* label, int tick) {
  int mt = 0, mr = 0, mb = 0, ml = 0;
  renderer.getOrientedViewableTRBL(&mt, &mr, &mb, &ml);
  const int cellH = renderer.getLineHeight(fontId);
  const int ascender = renderer.getFontAscenderSize(fontId);
  const int cellW = renderer.getTextWidth(fontId, "M");
  const int cols = cellW > 0 ? (renderer.getScreenWidth() - ml - mr) / cellW : 0;
  const int rows = cellH > 0 ? (renderer.getScreenHeight() - mt - mb) / cellH : 0;

  LOG_INF("TERM", "font=%s cellW=%d cellH=%d margins(t%d r%d b%d l%d) -> grid %dx%d", label, cellW, cellH, mt, mr, mb,
          ml, cols, rows);

  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), false);  // white bg
  for (int r = 0; r < SAMPLE_ROW_COUNT && r < rows; r++) {
    renderer.drawText(fontId, ml, mt + r * cellH + ascender, SAMPLE_ROWS[r], true);
  }
  if (GEOMETRY_ROW < rows) {
    char geo[96];
    snprintf(geo, sizeof(geo), "[%s] grid %dx%d cell %dx%d px   Confirm=toggle size", label, cols, rows, cellW, cellH);
    renderer.drawText(fontId, ml, mt + GEOMETRY_ROW * cellH + ascender, geo, true);
  }
  if (DASHBOARD_ROW < rows) {
    char dash[96];
    formatDashboard(dash, sizeof(dash), tick);
    renderer.drawText(fontId, ml, mt + DASHBOARD_ROW * cellH + ascender, dash, true);
  }
}

void timeFullRefresh(GfxRenderer& renderer) {
  const uint32_t t0 = millis();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  lastFullMs = millis() - t0;
  LOG_INF("TERM", "FULL FAST_REFRESH: %lu ms", (unsigned long)lastFullMs);
}

// Redraw ONLY the dashboard row and push it with a windowed (partial) refresh.
// Full-width band (x=0, w=screenWidth) so x/w stay byte-aligned; native
// orientation keeps logical == physical so the window lands where we drew.
void updateDashboardWindowed(GfxRenderer& renderer, int fontId, int tick) {
  int mt = 0, mr = 0, mb = 0, ml = 0;
  renderer.getOrientedViewableTRBL(&mt, &mr, &mb, &ml);
  const int cellH = renderer.getLineHeight(fontId);
  const int y = mt + DASHBOARD_ROW * cellH;
  const int w = renderer.getScreenWidth();
  if (y + cellH > renderer.getScreenHeight()) return;

  char dash[96];
  formatDashboard(dash, sizeof(dash), tick);
  renderer.fillRect(0, y, w, cellH, false);
  renderer.drawText(fontId, ml, y + renderer.getFontAscenderSize(fontId), dash, true);

  const uint32_t t0 = millis();
  display.displayWindow(0, (uint16_t)y, (uint16_t)w, (uint16_t)cellH);
  lastWinMs = millis() - t0;
  LOG_INF("TERM", "WINDOW band(y=%d,h=%d): %lu ms", y, cellH, (unsigned long)lastWinMs);
}

}  // namespace

void terminalProtoRun(GfxRenderer& renderer, MappedInputManager& input) {
  renderer.insertFont(TERM_FONT_BIG_ID, termBigFamily);
  renderer.insertFont(TERM_FONT_SMALL_ID, termSmallFamily);
  renderer.setOrientation(GfxRenderer::LandscapeCounterClockwise);

  bool useBig = true;
  int activeFont = TERM_FONT_BIG_ID;
  const char* label = "+20%";
  int tick = 0;

  LOG_INF("TERM", "Phase 0 terminal prototype (Confirm toggles size; counter tests windowed refresh)");
  drawFullScreen(renderer, activeFont, label, tick);
  timeFullRefresh(renderer);

  bool confirmWasDown = false;
  uint32_t lastTick = millis();

  for (;;) {
    input.update();

    const bool confirmDown = input.isPressed(MappedInputManager::Button::Confirm);
    if (confirmDown && !confirmWasDown) {
      useBig = !useBig;
      activeFont = useBig ? TERM_FONT_BIG_ID : TERM_FONT_SMALL_ID;
      label = useBig ? "+20%" : "+15%";
      LOG_INF("TERM", "toggle -> %s", label);
      drawFullScreen(renderer, activeFont, label, tick);
      timeFullRefresh(renderer);
    }
    confirmWasDown = confirmDown;

    // Every ~1s: advance the counter and push it with a WINDOWED refresh.
    if (millis() - lastTick > 1000) {
      lastTick = millis();
      updateDashboardWindowed(renderer, activeFont, ++tick);
      // Every 20 windowed updates, a full refresh: proves the loop is alive and
      // clears any ghosting. If the counter only ever jumps here (never between),
      // windowed refresh is not painting.
      if (tick % 20 == 0) {
        drawFullScreen(renderer, activeFont, label, tick);
        timeFullRefresh(renderer);
      }
    }

    delay(5);
  }
}

#endif  // TERMINAL_DISPLAY_MODE
