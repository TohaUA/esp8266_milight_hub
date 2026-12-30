#include "lt8900.h"

#include <Arduino.h>
#include <SPI.h>

#include <deque>

// Answers register reads: a command byte, then two data bytes
class FakeLT8900Bus {
public:
  std::deque<uint8_t> fifo;
  int statusReads = 0;
  int failFrom = -1;

  void setDataMode(uint8_t) {}
  void setFrequency(uint32_t) {}
  void setBitOrder(uint8_t) {}
  void begin() {}

  uint8_t transfer(uint8_t value) {
    if (pending > 0) {
      --pending;
      const uint8_t result = data >> 8;
      data <<= 8;
      return result;
    }

    pending = 2;
    data = 0;
    if (value == (0x80 | 48)) {
      const bool failed = failFrom >= 0 && statusReads >= failFrom;
      ++statusReads;
      data = failed ? 0x8000 : (fifo.empty() ? 0 : 0x0040);
    } else if (value == (0x80 | 50)) {
      data = next() << 8;
      data |= next();
    }
    return 0;
  }

private:
  int pending = 0;
  uint16_t data = 0;

  uint8_t next() {
    if (fifo.empty()) {
      return 0;
    }
    const uint8_t value = fifo.front();
    fifo.pop_front();
    return value;
  }
};

static FakeLT8900Bus bus;

// A second copy of the driver, under another name and wired to the fake chip
#define SPI bus
#define digitalRead(pin) HIGH
#define LT8900MiLightRadio LT8900UnderTest
#include "../../lib/Radio/LT8900MiLightRadio.cpp"

std::shared_ptr<MiLightRadio> createLT8900(const MiLightRadioConfig& config, const std::vector<uint8_t>& frame) {
  bus = FakeLT8900Bus();
  auto radio = std::make_shared<LT8900UnderTest>(1, 2, 3, config);
  bus.fifo.assign(frame.begin(), frame.end());
  bus.statusReads = 0;
  return radio;
}

void failLT8900Status(int fromRead) {
  bus.failFrom = fromRead;
}
