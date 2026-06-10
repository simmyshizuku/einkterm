#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "EpdFontData.h"

class EpdFont;

class SdCardFont {
 public:
  struct Stats {
    uint32_t prewarmTotalMs = 0;
    uint32_t sdReadTimeMs = 0;
    uint32_t seekCount = 0;
    uint32_t uniqueGlyphs = 0;
    uint32_t bitmapBytes = 0;
  };

  bool load(const char* path) { return false; }
  int prewarm(const char* utf8Text, uint8_t styleMask = 0x0F, bool metadataOnly = false) { return 0; }
  int buildAdvanceTable(const char* utf8Text, uint8_t styleMask = 0x0F) { return 0; }
  int buildAdvanceTable(const std::vector<std::string>& words, bool includeHyphen, uint8_t styleMask = 0x0F) {
    return 0;
  }
  uint16_t getAdvance(uint32_t codepoint, uint8_t style) const { return 0; }
  bool hasAdvanceTable() const { return false; }
  void clearCache() {}
  void clearPersistentCache() {}
  EpdFont* getEpdFont(uint8_t style = 0) { return nullptr; }
  bool hasStyle(uint8_t style) const { return style == 0; }
  uint8_t resolveStyle(uint8_t style) const { return style & 0x03; }
  uint8_t resolveStyleMask(uint8_t styleMask) const { return styleMask & 0x0F; }
  uint8_t styleCount() const { return 0; }
  bool isOverflowGlyph(const EpdGlyph* glyph) const { return false; }
  const uint8_t* getOverflowBitmap(const EpdGlyph* glyph) const { return nullptr; }
  static SdCardFont* fromMissCtx(void* ctx) { return static_cast<SdCardFont*>(ctx); }
  void logStats(const char* label = "SDCF") {}
  void resetStats() {}
  const Stats& getStats() const { return stats_; }
  uint32_t contentHash() const { return 0; }

 private:
  Stats stats_;
};
