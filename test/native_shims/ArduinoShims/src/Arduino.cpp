#include <Arduino.h>
#include <NativeClock.h>

static uint64_t nowMicros = 0;

void NativeClock::set(uint32_t ms) { nowMicros = ms * 1000ULL; }
void NativeClock::advance(uint32_t ms) { nowMicros += ms * 1000ULL; }

unsigned long millis() { return static_cast<uint32_t>(nowMicros / 1000); }
unsigned long micros() { return static_cast<uint32_t>(nowMicros); }
void delay(unsigned long ms) { NativeClock::advance(ms); }
void delayMicroseconds(unsigned int us) { nowMicros += us; }

HardwareSerial Serial;
EspClass ESP;
