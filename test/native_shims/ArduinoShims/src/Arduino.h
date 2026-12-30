#pragma once

// Test-only stand-in for the Arduino core (see test/native_shims/README.md).
// Follows the ESP8266 core where the cores differ.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <sys/types.h>

#include <pgmspace.h>
#include <WString.h>
#include <Print.h>
#include <Stream.h>
#include <HardwareSerial.h>
#include <IPAddress.h>
#include <NativePins.h>
#include <Esp.h>

using std::max;
using std::min;

typedef uint8_t byte;
typedef bool boolean;

#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define LSBFIRST 0
#define MSBFIRST 1

#define constrain(v, low, high) ((v) < (low) ? (low) : ((v) > (high) ? (high) : (v)))
#define _BV(bit) (1UL << (bit))
#define bitRead(v, bit) (((v) >> (bit)) & 1)

// 32-bit like the boards, see NativeClock.h
unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
inline void yield() {}

// Pins are not connected to anything: writes are only recorded and reads return LOW
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t pin, uint8_t value) { NativePins::writes.push_back({pin, value}); }
inline int digitalRead(uint8_t) { return LOW; }
