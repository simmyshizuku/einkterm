#include "TerminalGrid.h"

#ifdef TERMINAL_DISPLAY_MODE

#include <algorithm>

#include "GfxRenderer.h"
#include "HalDisplay.h"
#include "Logging.h"

extern HalDisplay display;

namespace term {

namespace {

uint16_t normaliseCp(uint16_t cp) {
  if (cp == 0 || (cp < 0x20 && cp != '\t')) return ' ';
  if (cp >= 0xD800 && cp <= 0xDFFF) return '?';
  return cp;
}

void writeUtf8(uint16_t cp, char* out, size_t len) {
  if (len < 5) return;
  cp = normaliseCp(cp);
  if (cp < 0x80) {
    out[0] = static_cast<char>(cp);
    out[1] = '\0';
  } else if (cp < 0x800) {
    out[0] = static_cast<char>(0xC0 | (cp >> 6));
    out[1] = static_cast<char>(0x80 | (cp & 0x3F));
    out[2] = '\0';
  } else {
    out[0] = static_cast<char>(0xE0 | (cp >> 12));
    out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[2] = static_cast<char>(0x80 | (cp & 0x3F));
    out[3] = '\0';
  }
}

}  // namespace

void TerminalGrid::begin(GfxRenderer& renderer, int fontId) {
  int marginTop = 0;
  int marginRight = 0;
  int marginBottom = 0;
  int marginLeft = 0;
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);

  fontId_ = fontId;
  originLeft_ = marginLeft;
  originTop_ = marginTop;
  cellW_ = renderer.getTextWidth(fontId_, "M");
  cellH_ = renderer.getLineHeight(fontId_);

  const int usableW = renderer.getScreenWidth() - marginLeft - marginRight;
  const int usableH = renderer.getScreenHeight() - marginTop - marginBottom;
  cols_ = cellW_ > 0 ? static_cast<uint8_t>(std::min<int>(usableW / cellW_, MAX_COLS)) : 0;
  rows_ = cellH_ > 0 ? static_cast<uint8_t>(std::min<int>(usableH / cellH_, MAX_ROWS)) : 0;

  clear();
  LOG_INF("TERM", "grid begin: cell=%dx%d origin=%d,%d dims=%ux%u", cellW_, cellH_, originLeft_, originTop_, cols_,
          rows_);
}

uint16_t TerminalGrid::expectedPayloadBytes() const {
  return static_cast<uint16_t>(static_cast<uint16_t>(cols_) * rows_ * CELL_BYTES);
}

bool TerminalGrid::applyFullGrid(const uint8_t* cells, uint16_t byteLen) {
  if (cells == nullptr || cols_ == 0 || rows_ == 0 || byteLen != expectedPayloadBytes()) {
    LOG_ERR("TERM", "FULL_GRID geometry mismatch: got=%u want=%u", byteLen, expectedPayloadBytes());
    return false;
  }

  const uint16_t count = static_cast<uint16_t>(cols_) * rows_;
  for (uint16_t i = 0; i < count; i++) {
    const uint8_t* src = cells + static_cast<size_t>(i) * CELL_BYTES;
    Cell next;
    next.cp = normaliseCp(rdU16(src));
    next.attr = src[2];
    if (cells_[i].cp != next.cp || cells_[i].attr != next.attr) {
      cells_[i] = next;
      dirtyRows_[i / cols_] = true;
    }
  }
  return true;
}

void TerminalGrid::renderAll(GfxRenderer& renderer) {
  renderer.fillRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight(), false);
  for (uint8_t row = 0; row < rows_; row++) {
    renderRow(renderer, row);
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  clearDirty();
}

void TerminalGrid::renderDirtyRows(GfxRenderer& renderer) {
  uint8_t row = 0;
  while (row < rows_) {
    while (row < rows_ && !dirtyRows_[row]) {
      row++;
    }
    if (row >= rows_) break;

    const uint8_t first = row;
    while (row < rows_ && dirtyRows_[row]) {
      renderRow(renderer, row);
      dirtyRows_[row] = false;
      row++;
    }

    const int y = originTop_ + first * cellH_;
    const int h = (row - first) * cellH_;
    display.displayWindow(0, static_cast<uint16_t>(y), static_cast<uint16_t>(renderer.getScreenWidth()),
                          static_cast<uint16_t>(h));
  }
}

void TerminalGrid::clear() {
  const uint16_t count = static_cast<uint16_t>(cols_) * rows_;
  for (uint16_t i = 0; i < count && i < MAX_CELLS; i++) {
    cells_[i] = Cell{};
  }
  clearDirty();
}

void TerminalGrid::markAllDirty() {
  for (uint8_t row = 0; row < rows_; row++) {
    dirtyRows_[row] = true;
  }
}

void TerminalGrid::clearDirty() {
  for (bool& dirty : dirtyRows_) {
    dirty = false;
  }
}

uint8_t TerminalGrid::dirtyRowCount() const {
  uint8_t n = 0;
  for (uint8_t row = 0; row < rows_; row++) {
    if (dirtyRows_[row]) n++;
  }
  return n;
}

void TerminalGrid::renderRow(GfxRenderer& renderer, uint8_t row) const {
  if (row >= rows_) return;
  const int y = originTop_ + row * cellH_;
  renderer.fillRect(originLeft_, y, cols_ * cellW_, cellH_, false);
  for (uint8_t col = 0; col < cols_; col++) {
    renderCell(renderer, col, row, cells_[static_cast<uint16_t>(row) * cols_ + col]);
  }
}

void TerminalGrid::renderCell(GfxRenderer& renderer, uint8_t col, uint8_t row, const Cell& cell) const {
  const int x = originLeft_ + col * cellW_;
  const int y = originTop_ + row * cellH_;
  const bool inverse = (cell.attr & (attrbits::INVERSE | attrbits::CURSOR)) != 0;
  const bool underline = (cell.attr & attrbits::UNDERLINE) != 0;
  const bool bold = (cell.attr & attrbits::BOLD) != 0;

  if (inverse) {
    renderer.fillRect(x, y, cellW_, cellH_, true);
  }

  char text[5] = {};
  writeUtf8(cell.cp, text, sizeof(text));
  if (text[0] != ' ' || inverse) {
    renderer.drawText(fontId_, x, y, text, !inverse);
    if (bold && x + 1 < originLeft_ + cols_ * cellW_) {
      renderer.drawText(fontId_, x + 1, y, text, !inverse);
    }
  }

  if (underline) {
    renderer.fillRect(x, y + cellH_ - 2, cellW_, 1, !inverse);
  }
}

}  // namespace term

#endif  // TERMINAL_DISPLAY_MODE
