#pragma once

#include <cstdint>

#include "TerminalProtocol.h"

class GfxRenderer;

namespace term {

class TerminalGrid {
 public:
  static constexpr uint8_t MAX_COLS = 110;
  static constexpr uint8_t MAX_ROWS = 40;
  static constexpr uint16_t MAX_CELLS = MAX_COLS * MAX_ROWS;

  void begin(GfxRenderer& renderer, int fontId);
  uint8_t cols() const { return cols_; }
  uint8_t rows() const { return rows_; }
  uint16_t expectedPayloadBytes() const;

  bool applyFullGrid(const uint8_t* cells, uint16_t byteLen);
  void renderAll(GfxRenderer& renderer);
  void renderDirtyRows(GfxRenderer& renderer);
  // Number of rows pending repaint since the last render. Call BEFORE rendering
  // (renderAll/renderDirtyRows clear the dirty flags) to decide full vs partial
  // refresh — a large count means a scroll/output that must use a full refresh.
  uint8_t dirtyRowCount() const;

 private:
  void clear();
  void markAllDirty();
  void clearDirty();
  void renderRow(GfxRenderer& renderer, uint8_t row) const;
  void renderCell(GfxRenderer& renderer, uint8_t col, uint8_t row, const Cell& cell) const;

  Cell cells_[MAX_CELLS] = {};
  bool dirtyRows_[MAX_ROWS] = {};
  uint8_t cols_ = 0;
  uint8_t rows_ = 0;
  int originLeft_ = 0;
  int originTop_ = 0;
  int cellW_ = 0;
  int cellH_ = 0;
  int fontId_ = 0;
};

}  // namespace term
