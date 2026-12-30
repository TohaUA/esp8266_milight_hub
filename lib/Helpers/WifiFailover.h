#pragma once

#include <Arduino.h>

/**
 * Decides which network to try next after the WiFi connection drops: a few retries of the current
 * network, then the other one, alternating.
 */
class WifiFailover {
public:
  static const uint8_t RETRIES_PER_NETWORK = 3;

  // Call on every successful connection with the SSID that was actually joined
  void onConnected(const String& joinedSsid, const String& primarySsid, const String& secondarySsid) {
    onSecondary = joinedSsid != primarySsid && joinedSsid == secondarySsid;
    retryCount = 0;
  }

  // Call once per reconnect attempt.  Returns true if the attempt should switch to the network
  // now given by isOnSecondary(), false if it should retry the current one.
  bool nextAttemptSwitches(const String& primarySsid, const String& secondarySsid) {
    if (retryCount < RETRIES_PER_NETWORK) {
      retryCount++;
      return false;
    }

    retryCount = 0;

    const String& otherSsid = onSecondary ? primarySsid : secondarySsid;
    if (otherSsid.length() == 0) {
      return false;
    }

    onSecondary = !onSecondary;
    return true;
  }

  bool isOnSecondary() const { return onSecondary; }

private:
  bool onSecondary = false;
  uint8_t retryCount = 0;
};
