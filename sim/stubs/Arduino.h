#pragma once

#include <cassert>
#include <chrono>
#include <cmath>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>

using byte = uint8_t;

#ifndef PROGMEM
#define PROGMEM
#endif

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
