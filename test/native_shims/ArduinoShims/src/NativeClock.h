#pragma once

#include <cstdint>

// Test clock behind millis()/micros(). It never moves on its own: delay() moves it, a Stream
// read that would time out moves it, and tests move it with set()/advance().
namespace NativeClock {

void set(uint32_t ms);
void advance(uint32_t ms);
inline void reset() { set(0); }

}
