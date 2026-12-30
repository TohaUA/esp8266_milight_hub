#pragma once

#include <IPAddress.h>
#include <Stream.h>

// StreamUtils needs the type to compile. Nothing implements it: there is no network here.
class Client : public Stream {
public:
  virtual int connect(IPAddress ip, uint16_t port) = 0;
  virtual int connect(const char* host, uint16_t port) = 0;
  virtual uint8_t connected() = 0;
  virtual void stop() = 0;
  virtual operator bool() = 0;
  using Stream::read;
  int read(uint8_t* buffer, size_t size) override = 0;
};
