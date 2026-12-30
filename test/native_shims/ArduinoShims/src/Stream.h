#pragma once

#include <Print.h>

class Stream : public Print {
public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  virtual int read(uint8_t* buffer, size_t size);
  int read(char* buffer, size_t size) { return read(reinterpret_cast<uint8_t*>(buffer), size); }

  void setTimeout(unsigned long ms) { timeout = ms; }
  unsigned long getTimeout() const { return timeout; }

  // Same parsing rules as the core. Nothing arrives later on the host, so a read past the end
  // does not wait: it moves the test clock forward by the timeout, as the real call would.
  long parseInt();
  float parseFloat();
  virtual size_t readBytes(char* buffer, size_t size);
  virtual size_t readBytes(uint8_t* buffer, size_t size) { return readBytes(reinterpret_cast<char*>(buffer), size); }
  size_t readBytesUntil(char terminator, char* buffer, size_t size);
  virtual String readString();
  String readStringUntil(char terminator);

private:
  unsigned long timeout = 1000;

  int timedRead();
  int timedPeek();
  int peekNextDigit(bool allowDecimal);
};
