#pragma once

#include <WString.h>

// Fixed values, enough for AboutHelper to compile
class EspClass {
public:
  uint32_t getChipId() { return 0x123456; }
  uint32_t getFreeHeap() { return 40000; }
  String getResetReason() { return "Native"; }
  String getCoreVersion() { return "native"; }
};

extern EspClass ESP;
