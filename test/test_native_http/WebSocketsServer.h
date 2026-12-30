#pragma once

#include <Arduino.h>
#include <functional>

enum WStype_t { WStype_ERROR, WStype_DISCONNECTED, WStype_CONNECTED, WStype_TEXT };

// Nobody ever connects
class WebSocketsServer {
public:
  explicit WebSocketsServer(uint16_t) {}
  void begin() {}
  void loop() {}
  void onEvent(std::function<void(uint8_t, WStype_t, uint8_t*, size_t)>) {}
  bool broadcastTXT(uint8_t*) { return true; }
};
