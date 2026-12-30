#pragma once

#include <cstdint>
#include <vector>

// Every digitalWrite(), oldest first. Call reset() from setUp() if the test reads it.
namespace NativePins {

struct Write {
  uint8_t pin;
  uint8_t value;
};

inline std::vector<Write> writes;
inline void reset() { writes.clear(); }

}
