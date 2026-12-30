#pragma once

#include <Arduino.h>

#define SPI_MODE0 0
#define SPI_MODE1 1

// No device answers: every transfer reads 0
class SPIClass {
public:
  void begin() {}
  void setDataMode(uint8_t) {}
  void setFrequency(uint32_t) {}
  void setBitOrder(uint8_t) {}
  uint8_t transfer(uint8_t) { return 0; }
};

inline SPIClass SPI;
