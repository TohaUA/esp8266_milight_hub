#pragma once

#include <Stream.h>

// Keeps what was printed instead of sending it, so that debug output does not mix with the
// Unity report and tests can check it (DebugSerial prints here too).
class HardwareSerial : public Stream {
public:
  void begin(unsigned long) {}

  size_t write(uint8_t c) override { output += static_cast<char>(c); return 1; }
  size_t write(const uint8_t* buffer, size_t size) override {
    output.concat(reinterpret_cast<const char*>(buffer), size);
    return size;
  }
  using Print::write;

  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  using Stream::read;

  // Test access
  const String& nativeOutput() const { return output; }
  void nativeClear() { output.clear(); }

private:
  String output;
};

extern HardwareSerial Serial;
