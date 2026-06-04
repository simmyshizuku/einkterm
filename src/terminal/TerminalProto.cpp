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
constexpr int TERM_FONT_BIG_ID = 0x7E401001;
constexpr int TERM_FONT_SMALL_ID = 0x7E401002;

// Mono fonts: one style, reused for all four family slots (regular/bold/italic/bolditalic).
EpdFont termBigFont(&term_mono_big);
EpdFontFamily termBigFamily(&termBigFont, &termBigFont, &termBigFont, &termBigFont);
EpdFont termSmallFont(&term_mono_small);
EpdFontFamily termSmallFamily(&termSmallFont, &termSmallFont, &termSmallFont, &termSmallFont);

// A representative tmux-like screen: box-drawing borders, a status line, digits
// and punctuation for alignment checks, and prose for legibility.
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
    "[ 12:34:56 ]  load 0.42 0.31 0.27   mem 184K/380K   bat 88%",
};
constexpr int SAMPLE_ROW_COUNT = sizeof(SAMPLE_ROWS) / sizeof(SAMPLE_ROWS[0]);

// Draw the full sample screen at the given font. Logs the actual grid geometry.
void drawSampleScreen(GfxRenderer& renderer, int fontId) {
  const int cellH = renderer.getLineHeight(fontId);
  const int ascender = renderer.getFontAscenderSize(fontId);
  const int cellW = renderer.getTextWidth(fontId, "M");
  const int cols = cellW > 0 ? renderer.getScreenWidth() / cellW : 0;
  const int rows = cellH > 0 ? renderer.getScreenHeight() / cellH : 0;

  LOG_INF("TERM", "font=%d cellW=%d cellH=%d -> grid %dx%d", fontId, cellW, cellH, cols, rows);

  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), false);  // white bg
  for (int r = 0; r < SAMPLE_ROW_COUNT && r < rows; r++) {
    // y is the text baseline (matches existing drawText usage): offset by ascender.
    renderer.drawText(fontId, 0, r * cellH + ascender, SAMPLE_ROWS[r], true);
  }
}

// Measure a full-buffer FAST refresh.
void timeFullRefresh(GfxRenderer& renderer) {
  const uint32_t t0 = millis();
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  LOG_INF("TERM", "FULL FAST_REFRESH: %lu ms", (unsigned long)(millis() - t0));
}

// Repaint one full-width row band and time the windowed refresh. Band geometry
// is x=0, w=screenWidth (byte-aligned); native orientation keeps logical ==
// physical coordinates so the window lands where we drew.
void timeWindowedRowBand(GfxRenderer& renderer, int fontId, int topRow, int tick) {
  const int cellH = renderer.getLineHeight(fontId);
  const int y = topRow * cellH;
  const int w = renderer.getScreenWidth();
  if (y + cellH > renderer.getScreenHeight()) return;  // band off-screen for this font

  char line[96];
  snprintf(line, sizeof(line), "[ tick %3d ]  windowed band refresh @ row %d            ", tick, topRow);
  renderer.fillRect(0, y, w, cellH, false);
  renderer.drawText(fontId, 0, y + renderer.getFontAscenderSize(fontId), line, true);

  const uint32_t t0 = millis();
  display.displayWindow(0, (uint16_t)y, (uint16_t)w, (uint16_t)cellH);
  LOG_INF("TERM", "WINDOW band(y=%d,h=%d): %lu ms", y, cellH, (unsigned long)(millis() - t0));
}

}  // namespace

void terminalProtoRun(GfxRenderer& renderer, MappedInputManager& input) {
  renderer.insertFont(TERM_FONT_BIG_ID, termBigFamily);
  renderer.insertFont(TERM_FONT_SMALL_ID, termSmallFamily);
  // Native panel orientation: logical (x,y) == physical, so displayWindow lines
  // up with what the renderer draws.
  renderer.setOrientation(GfxRenderer::LandscapeCounterClockwise);

  bool useBig = true;
  int activeFont = TERM_FONT_BIG_ID;

  LOG_INF("TERM", "Phase 0 terminal prototype starting (Confirm toggles BIG/SMALL)");
  drawSampleScreen(renderer, activeFont);
  timeFullRefresh(renderer);

  int tick = 0;
  bool confirmWasDown = false;
  uint32_t lastBand = millis();

  for (;;) {
    input.update();

    // Confirm toggles font size (rising-edge detection).
    const bool confirmDown = input.isPressed(MappedInputManager::Button::Confirm);
    if (confirmDown && !confirmWasDown) {
      useBig = !useBig;
      activeFont = useBig ? TERM_FONT_BIG_ID : TERM_FONT_SMALL_ID;
      LOG_INF("TERM", "toggle -> %s", useBig ? "BIG (~80x21)" : "SMALL (~100x30)");
      drawSampleScreen(renderer, activeFont);
      timeFullRefresh(renderer);
    }
    confirmWasDown = confirmDown;

    // Every 1.5s, exercise a windowed band refresh (simulates a changing status
    // line) to measure partial-refresh timing and observe ghosting buildup.
    if (millis() - lastBand > 1500) {
      lastBand = millis();
      timeWindowedRowBand(renderer, activeFont, SAMPLE_ROW_COUNT, ++tick);
      // Every 30 windowed updates, full FAST refresh to clear ghosting.
      if (tick % 30 == 0) {
        drawSampleScreen(renderer, activeFont);
        timeFullRefresh(renderer);
      }
    }

    delay(5);  // yield to keep the watchdog happy without busy-spinning
  }
}

#endif  // TERMINAL_DISPLAY_MODE
