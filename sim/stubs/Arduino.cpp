#include "Arduino.h"

namespace {
const auto startTime = std::chrono::steady_clock::now();
}

unsigned long millis() {
  const auto elapsed = std::chrono::steady_clock::now() - startTime;
  return static_cast<unsigned long>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}

unsigned long micros() {
  const auto elapsed = std::chrono::steady_clock::now() - startTime;
  return static_cast<unsigned long>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
}

void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
