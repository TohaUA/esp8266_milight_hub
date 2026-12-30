#include <WString.h>

#include <algorithm>
#include <cctype>

const String emptyString;

bool String::startsWith(const String& v, unsigned int offset) const {
  return offset + v.length() <= length() && s.compare(offset, v.length(), v.s) == 0;
}

bool String::endsWith(const String& v) const {
  return v.length() <= length() && s.compare(length() - v.length(), v.length(), v.s) == 0;
}

char& String::operator[](unsigned int i) {
  static char dummy;
  if (i >= length()) {
    dummy = 0;
    return dummy;
  }
  return s[i];
}

void String::getBytes(unsigned char* buf, unsigned int size, unsigned int index) const {
  if (!buf || size == 0) {
    return;
  }
  size_t n = index < length() ? std::min<size_t>(size - 1, length() - index) : 0;
  memcpy(buf, c_str() + (n ? index : 0), n);
  buf[n] = 0;
}

static int position(size_t found) {
  return found == std::string::npos ? -1 : static_cast<int>(found);
}

int String::indexOf(char c, unsigned int from) const {
  return from >= length() ? -1 : position(s.find(c, from));
}

int String::indexOf(const char* v, unsigned int from) const {
  return from >= length() ? -1 : position(s.find(v, from));
}

int String::lastIndexOf(char c) const {
  return position(s.rfind(c));
}

int String::lastIndexOf(const String& v) const {
  return v.isEmpty() ? -1 : position(s.rfind(v.s));
}

String String::substring(unsigned int from, unsigned int to) const {
  if (from > to) {
    std::swap(from, to);
  }
  String r;
  if (from < length()) {
    r.s = s.substr(from, to - from);
  }
  return r;
}

void String::replace(char find, char with) {
  std::replace(s.begin(), s.end(), find, with);
}

void String::replace(const String& find, const String& with) {
  if (find.isEmpty()) {
    return;
  }
  for (size_t at = 0; (at = s.find(find.s, at)) != std::string::npos; at += with.length()) {
    s.replace(at, find.length(), with.s);
  }
}

void String::remove(unsigned int index, unsigned int count) {
  if (index < length()) {
    s.erase(index, count);
  }
}

void String::toLowerCase() {
  for (char& c : s) { c = tolower(static_cast<unsigned char>(c)); }
}

void String::toUpperCase() {
  for (char& c : s) { c = toupper(static_cast<unsigned char>(c)); }
}

void String::trim() {
  auto space = [](char c) { return isspace(static_cast<unsigned char>(c)) != 0; };
  s.erase(s.begin(), std::find_if_not(s.begin(), s.end(), space));
  s.erase(std::find_if_not(s.rbegin(), s.rend(), space).base(), s.end());
}

std::string String::formatUnsigned(unsigned long long v, unsigned char base) {
  if (base < 2 || base > 36) {
    base = 10;
  }
  std::string r;
  do {
    r.insert(r.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % base]);
    v /= base;
  } while (v);
  return r;
}

std::string String::formatDouble(double v, unsigned char decimals) {
  char buf[400];
  snprintf(buf, sizeof(buf), "%.*f", decimals, v);
  return buf;
}
