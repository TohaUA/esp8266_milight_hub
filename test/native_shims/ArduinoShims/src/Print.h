#pragma once

#include <Printable.h>
#include <WString.h>

#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

class Print {
public:
  virtual ~Print() {}

  virtual size_t write(uint8_t c) = 0;
  // Stops at the first byte that does not fit, like the core does
  virtual size_t write(const uint8_t* buffer, size_t size);
  size_t write(const char* s) { return s ? write(reinterpret_cast<const uint8_t*>(s), strlen(s)) : 0; }
  size_t write(const char* s, size_t size) { return write(reinterpret_cast<const uint8_t*>(s), size); }
  // write(0) must mean the byte, not a null pointer
  template <typename T, typename = std::enable_if_t<std::is_integral<T>::value>>
  size_t write(T v) { return write(static_cast<uint8_t>(v)); }

  virtual int availableForWrite() { return 0; }
  virtual void flush() {}

  int getWriteError() const { return writeError; }
  void clearWriteError() { writeError = 0; }

  size_t printf(const char* format, ...);
  size_t printf_P(const char* format, ...);

  size_t print(const String& v) { return write(v.c_str(), v.length()); }
  size_t print(const char* v) { return write(v); }
  size_t print(const __FlashStringHelper* v) { return write(reinterpret_cast<const char*>(v)); }
  size_t print(char c) { return write(static_cast<uint8_t>(c)); }
  size_t print(unsigned char v, int base = DEC) { return print(static_cast<unsigned long long>(v), base); }
  size_t print(int v, int base = DEC) { return print(static_cast<long>(v), base); }
  size_t print(unsigned int v, int base = DEC) { return print(static_cast<unsigned long long>(v), base); }
  // Other bases show the bits of a 32-bit long
  size_t print(long v, int base = DEC) {
    return base == DEC ? print(static_cast<long long>(v)) : print(static_cast<uint32_t>(v), base);
  }
  size_t print(unsigned long v, int base = DEC) { return print(static_cast<unsigned long long>(v), base); }
  size_t print(long long v, int base = DEC);
  size_t print(unsigned long long v, int base = DEC);
  size_t print(double v, int decimals = 2) { return print(String(v, decimals)); }
  size_t print(const Printable& v) { return v.printTo(*this); }

  size_t println() { return print("\r\n"); }
  template <typename T>
  size_t println(const T& v) { size_t n = print(v); return n + println(); }
  template <typename T>
  size_t println(const T& v, int arg) { size_t n = print(v, arg); return n + println(); }

protected:
  void setWriteError(int error = 1) { writeError = error; }

private:
  int writeError = 0;
};
