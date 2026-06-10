#pragma once

#include <cstddef>
#include <cstdint>

using oflag_t = int;
#ifndef O_RDONLY
static constexpr oflag_t O_RDONLY = 0;
#endif

class HalFile {
 public:
  HalFile() = default;
  ~HalFile() = default;
  HalFile(HalFile&&) = default;
  HalFile& operator=(HalFile&&) = default;
  HalFile(const HalFile&) = delete;
  HalFile& operator=(const HalFile&) = delete;

  void flush() {}
  size_t getName(char* name, size_t len) { return 0; }
  size_t size() { return 0; }
  size_t fileSize() { return 0; }
  uint64_t fileSize64() { return 0; }
  bool seek(size_t pos) { return false; }
  bool seek64(uint64_t pos) { return false; }
  bool seekCur(int64_t offset) { return false; }
  bool seekSet(size_t offset) { return false; }
  int available() const { return 0; }
  size_t position() const { return 0; }
  int read(void* buf, size_t count) { return 0; }
  int read() { return -1; }
  size_t write(const void* buf, size_t count) { return 0; }
  size_t write(uint8_t b) { return 0; }
  bool rename(const char* newPath) { return false; }
  bool isDirectory() const { return false; }
  void rewindDirectory() {}
  bool close() { return true; }
  HalFile openNextFile() { return HalFile(); }
  bool isOpen() const { return false; }
  explicit operator bool() const { return false; }
};

class HalStorage {
 public:
  bool begin() { return false; }
  bool ready() const { return false; }
  HalFile open(const char* path, const oflag_t oflag = O_RDONLY) { return HalFile(); }
  static HalStorage& getInstance() {
    static HalStorage storage;
    return storage;
  }
};

#define Storage HalStorage::getInstance()
