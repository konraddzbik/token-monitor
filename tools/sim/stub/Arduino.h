// Minimal Arduino shim so firmware/libraries/ClaudeBuddy can be rendered on a Mac.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#ifndef PI
#define PI 3.14159265358979f
#endif
#ifndef PROGMEM
#define PROGMEM
#endif
#define pgm_read_byte(a) (*(const uint8_t*)(a))
using std::max;
using std::min;
extern uint32_t g_millis;
inline uint32_t millis() { return g_millis; }
inline long random(long a, long b) { return b > a ? a + (rand() % (b - a)) : a; }
inline long random(long b) { return b > 0 ? rand() % b : 0; }
struct Stream {
  virtual int available() = 0;
  virtual int read() = 0;
  virtual ~Stream() {}
};
