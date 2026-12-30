#pragma once

// DebugSerial mirrors to a telnet client. There is never one here.
class ESPTelnet {
public:
  bool isConnected() { return false; }
  void print(const char*) {}
};
