#pragma once

#include <pgmspace.h>

#include <string>
#include <type_traits>
#include <utility>

class __FlashStringHelper;
#define FPSTR(p) (reinterpret_cast<const __FlashStringHelper*>(p))
#define F(s) (FPSTR(PSTR(s)))

// ArduinoJson and others refer to this name
class StringSumHelper;

// Same interface and edge cases as the ESP8266 core's String (3.1), on top of std::string.
// Out-of-range arguments are clamped or ignored, never thrown. Allocation never fails.
class String {
public:
  String() {}
  String(const char* s) : s(s ? s : "") {}
  String(const __FlashStringHelper* s) : String(reinterpret_cast<const char*>(s)) {}
  String(const String&) = default;
  String(String&& other) noexcept : s(std::move(other.s)) { other.s.clear(); }

  explicit String(char c) : s(1, c) {}
  explicit String(unsigned char v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(int v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(unsigned int v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(long v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(unsigned long v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(long long v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(unsigned long long v, unsigned char base = 10) : s(format(v, base)) {}
  explicit String(float v, unsigned char decimals = 2) : s(formatDouble(v, decimals)) {}
  explicit String(double v, unsigned char decimals = 2) : s(formatDouble(v, decimals)) {}

  String& operator=(const String&) = default;
  String& operator=(String&& other) noexcept {
    if (this != &other) {
      s = std::move(other.s);
      other.s.clear();
    }
    return *this;
  }
  String& operator=(const char* v) { return *this = String(v); }
  String& operator=(const __FlashStringHelper* v) { return *this = String(v); }
  template <typename T, typename = std::enable_if_t<std::is_arithmetic<T>::value>>
  String& operator=(T v) { return *this = String(v); }

  bool reserve(unsigned int size) { s.reserve(size); return true; }
  unsigned int length() const { return s.length(); }
  bool isEmpty() const { return s.empty(); }
  void clear() { s.clear(); }
  explicit operator bool() const { return true; }

  const char* c_str() const { return s.c_str(); }
  char* begin() { return &s[0]; }
  char* end() { return begin() + length(); }
  const char* begin() const { return c_str(); }
  const char* end() const { return c_str() + length(); }

  bool concat(const String& v) { s += v.s; return true; }
  bool concat(const char* v) { if (v) { s += v; } return v != nullptr; }
  bool concat(const char* v, unsigned int len) { if (v) { s.append(v, len); } return v != nullptr; }
  bool concat(const __FlashStringHelper* v) { return concat(reinterpret_cast<const char*>(v)); }
  bool concat(char c) { s += c; return true; }
  template <typename T, typename = std::enable_if_t<std::is_arithmetic<T>::value>>
  bool concat(T v) { return concat(String(v)); }

  template <typename T>
  String& operator+=(const T& v) { concat(v); return *this; }

  int compareTo(const String& v) const { return strcmp(c_str(), v.c_str()); }
  bool equals(const String& v) const { return length() == v.length() && compareTo(v) == 0; }
  bool equals(const char* v) const { return strcmp(c_str(), v ? v : "") == 0; }
  bool equals(const __FlashStringHelper* v) const { return equals(reinterpret_cast<const char*>(v)); }
  bool equalsIgnoreCase(const String& v) const { return length() == v.length() && strcasecmp(c_str(), v.c_str()) == 0; }
  bool operator==(const String& v) const { return equals(v); }
  bool operator==(const char* v) const { return equals(v); }
  bool operator!=(const String& v) const { return !equals(v); }
  bool operator!=(const char* v) const { return !equals(v); }
  bool operator<(const String& v) const { return compareTo(v) < 0; }
  bool operator>(const String& v) const { return compareTo(v) > 0; }
  bool operator<=(const String& v) const { return compareTo(v) <= 0; }
  bool operator>=(const String& v) const { return compareTo(v) >= 0; }

  bool startsWith(const String& v, unsigned int offset = 0) const;
  bool endsWith(const String& v) const;

  char charAt(unsigned int i) const { return (*this)[i]; }
  void setCharAt(unsigned int i, char c) { if (i < length()) { s[i] = c; } }
  char operator[](unsigned int i) const { return i < length() ? s[i] : '\0'; }
  char& operator[](unsigned int i);
  void getBytes(unsigned char* buf, unsigned int size, unsigned int index = 0) const;
  void toCharArray(char* buf, unsigned int size, unsigned int index = 0) const {
    getBytes(reinterpret_cast<unsigned char*>(buf), size, index);
  }

  int indexOf(char c, unsigned int from = 0) const;
  int indexOf(const char* v, unsigned int from = 0) const;
  int indexOf(const __FlashStringHelper* v, unsigned int from = 0) const {
    return indexOf(reinterpret_cast<const char*>(v), from);
  }
  int indexOf(const String& v, unsigned int from = 0) const { return indexOf(v.c_str(), from); }
  int lastIndexOf(char c) const;
  int lastIndexOf(const String& v) const;
  String substring(unsigned int from) const { return substring(from, length()); }
  String substring(unsigned int from, unsigned int to) const;

  void replace(char find, char with);
  void replace(const String& find, const String& with);
  void remove(unsigned int index, unsigned int count = -1);
  void toLowerCase();
  void toUpperCase();
  void trim();

  long toInt() const { return atol(c_str()); }
  float toFloat() const { return atof(c_str()); }
  double toDouble() const { return atof(c_str()); }

private:
  std::string s;

  template <typename T>
  static std::string format(T v, unsigned char base) {
    // Like itoa(): only base 10 is signed, other bases show the two's complement bits
    if (base == 10) {
      return std::to_string(v);
    }
    return formatUnsigned(static_cast<std::make_unsigned_t<T>>(v), base);
  }
  static std::string formatUnsigned(unsigned long long v, unsigned char base);
  static std::string formatDouble(double v, unsigned char decimals);
};

inline String operator+(const String& a, const String& b) {
  String r(a);
  r += b;
  return r;
}

template <typename T, typename = std::enable_if_t<!std::is_same<String, std::decay_t<T>>::value>>
inline String operator+(const String& a, const T& b) {
  String r(a);
  r += b;
  return r;
}

inline String operator+(const char* a, const String& b) { return String(a) + b; }
inline String operator+(const __FlashStringHelper* a, const String& b) { return String(a) + b; }
inline String operator+(char a, const String& b) { return String(a) + b; }

extern const String emptyString;
