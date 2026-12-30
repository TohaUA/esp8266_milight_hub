#pragma once

#include <BulbId.h>
#include <Settings.h>

/**
 * Paces HA discovery messages: publishes at most one per step instead of all at once.
 *
 * Remembers the last key it handled rather than a map iterator, so the alias maps in Settings can
 * change between steps.
 */
class DiscoveryPacer {
public:
  explicit DiscoveryPacer(Settings& settings) : settings(settings) { }

  // Start a new pass.  Does nothing if discovery is not configured.
  void begin() {
    reset();
    if (settings.homeAssistantDiscoveryPrefix.length() > 0) {
      state = SENDING_CONFIGS;
    }
  }

  // Abandon the current pass.  Removals that were not published yet stay in
  // settings.deletedGroupIdAliases, and the next pass picks them up.
  void reset() {
    state = IDLE;
    hasLastKey = false;
    lastAlias = "";
  }

  bool isActive() const { return state != IDLE; }

  // Publish the next message.  Only call while MQTT is connected.  Returns true when this call
  // finished the pass.  DiscoveryClient is HomeAssistantDiscoveryClient outside of tests.
  template <typename DiscoveryClient>
  bool step(DiscoveryClient& client) {
    if (state == SENDING_CONFIGS) {
      auto it = hasLastKey ? settings.groupIdAliases.upper_bound(lastAlias) : settings.groupIdAliases.begin();

      if (it != settings.groupIdAliases.end()) {
        lastAlias = it->first;
        hasLastKey = true;
        client.addConfig(it->first.c_str(), it->second.bulbId);
        return false;
      }

      state = REMOVING_OLD;
      hasLastKey = false;
    }

    if (state == REMOVING_OLD) {
      auto& removals = settings.deletedGroupIdAliases;
      auto it = hasLastKey ? removals.upper_bound(lastRemoved) : removals.begin();

      if (it != removals.end()) {
        lastRemoved = it->first;
        hasLastKey = true;

        // The topic depends on the bulb, not the alias.  If the bulb has an alias again, removing
        // the topic would delete the config that was just sent.
        const BulbId bulbId = it->second;
        const bool hasAlias = settings.findAlias(bulbId.deviceType, bulbId.deviceId, bulbId.groupId) !=
                              settings.groupIdAliases.end();

        // A removal that could not be published stays pending for the next pass
        if (hasAlias || client.removeConfig(bulbId)) {
          removals.erase(it);
        }
        return false;
      }

      reset();
      return true;
    }

    return false;
  }

private:
  enum State { IDLE, SENDING_CONFIGS, REMOVING_OLD };

  Settings& settings;
  State state = IDLE;

  // Last key handled in the current state.  Only valid if hasLastKey is set.
  bool hasLastKey = false;
  String lastAlias;
  uint32_t lastRemoved = 0;
};
