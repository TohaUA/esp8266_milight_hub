#include <Stream.h>
#include <NativeClock.h>

static bool isDigit(int c) {
  return c >= '0' && c <= '9';
}

int Stream::timedRead() {
  int c = read();
  if (c < 0) {
    NativeClock::advance(timeout);
  }
  return c;
}

int Stream::timedPeek() {
  int c = peek();
  if (c < 0) {
    NativeClock::advance(timeout);
  }
  return c;
}

int Stream::peekNextDigit(bool allowDecimal) {
  int c;
  while ((c = timedPeek()) >= 0 && c != '-' && !isDigit(c) && !(allowDecimal && c == '.')) {
    read();
  }
  return c;
}

int Stream::read(uint8_t* buffer, size_t size) {
  size_t n = 0;
  while (n < size && available()) {
    int c = read();
    if (c < 0) {
      break;
    }
    buffer[n++] = c;
  }
  return n;
}

long Stream::parseInt() {
  int c = peekNextDigit(false);
  if (c < 0) {
    return 0;
  }
  const bool negative = c == '-';
  long value = 0;
  do {
    if (isDigit(c)) {
      value = value * 10 + c - '0';
    }
    read();
    c = timedPeek();
  } while (isDigit(c));
  return negative ? -value : value;
}

float Stream::parseFloat() {
  int c = peekNextDigit(true);
  if (c < 0) {
    return 0;
  }
  String number;
  do {
    number += static_cast<char>(c);
    read();
    c = timedPeek();
  } while (isDigit(c) || c == '.');
  return number.toFloat();
}

size_t Stream::readBytes(char* buffer, size_t size) {
  size_t n = 0;
  for (int c; n < size && (c = timedRead()) >= 0; ++n) {
    buffer[n] = c;
  }
  return n;
}

size_t Stream::readBytesUntil(char terminator, char* buffer, size_t size) {
  size_t n = 0;
  for (int c; n < size && (c = timedRead()) >= 0 && c != static_cast<uint8_t>(terminator); ++n) {
    buffer[n] = c;
  }
  return n;
}

String Stream::readString() {
  String r;
  for (int c; (c = timedRead()) >= 0;) {
    r += static_cast<char>(c);
  }
  return r;
}

String Stream::readStringUntil(char terminator) {
  String r;
  for (int c; (c = timedRead()) >= 0 && c != static_cast<uint8_t>(terminator);) {
    r += static_cast<char>(c);
  }
  return r;
}
