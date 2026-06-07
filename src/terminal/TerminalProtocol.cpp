#include "TerminalProtocol.h"

#ifdef TERMINAL_DISPLAY_MODE

#include <esp_rom_crc.h>

namespace term {

namespace {

uint32_t frameCrc(const uint8_t* buf, size_t headerPlusPayload) {
  // Existing CrossPoint font downloads use esp_rom_crc32_le with seed 0 as
  // the standard CRC32 matching Python zlib.crc32().
  return esp_rom_crc32_le(0, buf, static_cast<uint32_t>(headerPlusPayload));
}

size_t finishFrame(uint8_t* out, FrameType type, uint16_t seq, uint16_t payloadLen) {
  out[0] = PROTO_MAGIC0;
  out[1] = PROTO_MAGIC1;
  out[2] = PROTO_VERSION;
  out[3] = static_cast<uint8_t>(type);
  out[4] = 0;
  wrU16(out + 5, seq);
  wrU16(out + 7, payloadLen);

  const uint32_t crc = frameCrc(out, HEADER_LEN + payloadLen);
  uint8_t* trailer = out + HEADER_LEN + payloadLen;
  trailer[0] = static_cast<uint8_t>(crc & 0xFF);
  trailer[1] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  trailer[2] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  trailer[3] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  return HEADER_LEN + payloadLen + TRAILER_LEN;
}

}  // namespace

ParsedFrame parseFrame(const uint8_t* buf, size_t len) {
  ParsedFrame f;
  if (buf == nullptr || len < HEADER_LEN + TRAILER_LEN) {
    f.error = NakReason::BAD_HEADER;
    return f;
  }

  if (len >= 7) {
    f.seq = rdU16(buf + 5);
  }

  if (buf[0] != PROTO_MAGIC0 || buf[1] != PROTO_MAGIC1 || buf[2] != PROTO_VERSION) {
    f.error = NakReason::BAD_HEADER;
    return f;
  }

  const uint16_t payloadLen = rdU16(buf + 7);
  if (HEADER_LEN + static_cast<size_t>(payloadLen) + TRAILER_LEN != len) {
    f.error = NakReason::BAD_HEADER;
    return f;
  }

  const uint32_t expected = rdU32(buf + HEADER_LEN + payloadLen);
  if (frameCrc(buf, HEADER_LEN + payloadLen) != expected) {
    f.error = NakReason::BAD_CRC;
    return f;
  }

  f.type = static_cast<FrameType>(buf[3]);
  f.payload = buf + HEADER_LEN;
  f.payloadLen = payloadLen;
  f.valid = true;
  return f;
}

size_t buildAck(uint8_t* out, uint16_t seq, uint8_t devCols, uint8_t devRows) {
  wrU16(out + HEADER_LEN, seq);
  out[HEADER_LEN + 2] = devCols;
  out[HEADER_LEN + 3] = devRows;
  return finishFrame(out, FrameType::ACK, seq, 4);
}

size_t buildNak(uint8_t* out, uint16_t seq, NakReason reason) {
  wrU16(out + HEADER_LEN, seq);
  out[HEADER_LEN + 2] = static_cast<uint8_t>(reason);
  return finishFrame(out, FrameType::NAK, seq, 3);
}

size_t buildButtonEvent(uint8_t* out, uint16_t seq, ButtonEvent event) {
  out[HEADER_LEN] = static_cast<uint8_t>(event);
  return finishFrame(out, FrameType::BUTTON_EVENT, seq, 1);
}

}  // namespace term

#endif  // TERMINAL_DISPLAY_MODE
