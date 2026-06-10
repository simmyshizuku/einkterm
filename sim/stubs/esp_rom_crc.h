#pragma once

#include <cstddef>
#include <cstdint>

inline uint32_t esp_rom_crc32_le(uint32_t seed, const uint8_t* buf, uint32_t len) {
  uint32_t crc = seed ^ 0xFFFFFFFFu;
  for (uint32_t i = 0; i < len; ++i) {
    crc ^= buf[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return crc ^ 0xFFFFFFFFu;
}
