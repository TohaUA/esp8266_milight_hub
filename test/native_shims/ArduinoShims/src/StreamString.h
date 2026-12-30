#pragma once

#include <Stream.h>

// A String that can be written to and read from as a Stream. Reading consumes the text.
class StreamString : public Stream, public String {
public:
  size_t write(uint8_t c) override { concat(static_cast<char>(c)); return 1; }
  size_t write(const uint8_t* buffer, size_t size) override {
    concat(reinterpret_cast<const char*>(buffer), size);
    return size;
  }
  using Print::write;

  int available() override { return length(); }
  int peek() override { return length() ? static_cast<uint8_t>(charAt(0)) : -1; }
  int read() override {
    int c = peek();
    remove(0, 1);
    return c;
  }
  using Stream::read;
};
