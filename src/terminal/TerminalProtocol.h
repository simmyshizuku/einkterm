#pragma once

#include <cstddef>
#include <cstdint>

namespace term {

constexpr uint8_t PROTO_MAGIC0 = 'X';
constexpr uint8_t PROTO_MAGIC1 = '4';
constexpr uint8_t PROTO_VERSION = 1;
constexpr size_t HEADER_LEN = 9;
constexpr size_t TRAILER_LEN = 4;
constexpr size_t CELL_BYTES = 3;

enum class FrameType : uint8_t {
  HELLO = 1,
  ACK = 2,
  NAK = 3,
  FULL_GRID = 4,
  DIFF_RUNS = 5,
  CLEAR = 6,
  REFRESH_POLICY = 7,
  PING = 8,
  BUTTON_EVENT = 9,
};

enum class NakReason : uint8_t {
  BAD_CRC = 1,
  BAD_HEADER = 2,
  GEOMETRY = 3,
  UNKNOWN_TYPE = 4,
};

struct Cell {
  uint16_t cp = ' ';
  uint8_t attr = 0;
};

namespace attrbits {
constexpr uint8_t BOLD = 1;
constexpr uint8_t INVERSE = 2;
constexpr uint8_t UNDERLINE = 4;
constexpr uint8_t CURSOR = 8;
}  // namespace attrbits

enum class ButtonEvent : uint8_t {
  SCROLL_UP = 1,
  SCROLL_DOWN = 2,
};

struct ParsedFrame {
  bool valid = false;
  NakReason error = NakReason::BAD_HEADER;
  FrameType type = FrameType::HELLO;
  uint16_t seq = 0;
  const uint8_t* payload = nullptr;
  uint16_t payloadLen = 0;
};

inline uint16_t rdU16(const uint8_t* p) { return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8); }

inline uint32_t rdU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

inline void wrU16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

ParsedFrame parseFrame(const uint8_t* buf, size_t len);

// Caller provides at least 32 bytes.
size_t buildAck(uint8_t* out, uint16_t seq, uint8_t devCols, uint8_t devRows);
size_t buildNak(uint8_t* out, uint16_t seq, NakReason reason);
size_t buildButtonEvent(uint8_t* out, uint16_t seq, ButtonEvent event);

}  // namespace term
