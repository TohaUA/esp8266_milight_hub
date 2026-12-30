#pragma once

#include <Arduino.h>

typedef enum { RF24_PA_MIN = 0, RF24_PA_LOW, RF24_PA_HIGH, RF24_PA_MAX, RF24_PA_ERROR } rf24_pa_dbm_e;
typedef enum { RF24_1MBPS = 0, RF24_2MBPS, RF24_250KBPS } rf24_datarate_e;

// A radio that is not there, so that lib/Radio links. To check sent packets use FakeRadio.h.
class RF24 {
public:
  RF24(uint16_t, uint16_t) {}
  bool begin() { return false; }
  bool available() { return false; }
  void read(void*, uint8_t) {}
  bool write(const void*, uint8_t) { return false; }
  void startListening() {}
  void stopListening() {}
  void openReadingPipe(uint8_t, const uint8_t*) {}
  void openWritingPipe(const uint8_t*) {}
  void setAddressWidth(uint8_t) {}
  void setAutoAck(bool) {}
  void setChannel(uint8_t) {}
  bool setDataRate(rf24_datarate_e) { return true; }
  void setPALevel(uint8_t, bool = true) {}
  void setPayloadSize(uint8_t) {}
  void disableCRC() {}
};
