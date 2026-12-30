#include <Print.h>

#include <cstdarg>
#include <vector>

size_t Print::write(const uint8_t* buffer, size_t size) {
  size_t n = 0;
  while (n < size && write(buffer[n]) != 0) {
    ++n;
  }
  return n;
}

static size_t vprint(Print& out, const char* format, va_list args) {
  va_list copy;
  va_copy(copy, args);
  int len = vsnprintf(nullptr, 0, format, copy);
  va_end(copy);
  if (len <= 0) {
    return 0;
  }
  std::vector<char> buffer(len + 1);
  vsnprintf(buffer.data(), buffer.size(), format, args);
  return out.write(buffer.data(), len);
}

size_t Print::printf(const char* format, ...) {
  va_list args;
  va_start(args, format);
  size_t n = vprint(*this, format, args);
  va_end(args);
  return n;
}

size_t Print::printf_P(const char* format, ...) {
  va_list args;
  va_start(args, format);
  size_t n = vprint(*this, format, args);
  va_end(args);
  return n;
}

size_t Print::print(long long v, int base) {
  return base == DEC ? print(String(v)) : print(static_cast<unsigned long long>(v), base);
}

size_t Print::print(unsigned long long v, int base) {
  if (base == 0) {
    return write(static_cast<uint8_t>(v));
  }
  String s(v, base);
  s.toUpperCase();
  return print(s);
}
