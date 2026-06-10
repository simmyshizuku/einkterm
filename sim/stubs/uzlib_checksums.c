#include <stdint.h>

uint32_t uzlib_adler32(const void* data, unsigned int length, uint32_t prev_sum) {
  const uint8_t* bytes = (const uint8_t*)data;
  uint32_t s1 = prev_sum & 0xFFFFu;
  uint32_t s2 = (prev_sum >> 16) & 0xFFFFu;

  for (unsigned int i = 0; i < length; ++i) {
    s1 = (s1 + bytes[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }

  return (s2 << 16) | s1;
}

uint32_t uzlib_crc32(const void* data, unsigned int length, uint32_t crc) {
  const uint8_t* bytes = (const uint8_t*)data;
  for (unsigned int i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return crc;
}
