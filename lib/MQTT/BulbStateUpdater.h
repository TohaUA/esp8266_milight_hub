/**
 * Enqueues updated bulb states and flushes them at the configured interval.
 */

#include <stddef.h>
#include <MqttClient.h>
#include <CircularBuffer.h>
#include <Settings.h>

#ifndef MILIGHT_MQTT_JSON_BUFFER_SIZE
#define MILIGHT_MQTT_JSON_BUFFER_SIZE 512
#endif

#ifndef BULB_STATE_UPDATER
#define BULB_STATE_UPDATER

class BulbStateUpdater {
public:
  BulbStateUpdater(Settings& settings, MqttClient& mqttClient, GroupStateStore& stateStore);

  // Updates to group 0 also enqueue the groups it fans out to
  void enqueueUpdate(BulbId bulbId, GroupState& groupState);
  void loop();
  void enable();
  void disable();
  void syncAll();

private:
  Settings& settings;
  MqttClient& mqttClient;
  GroupStateStore& stateStore;
  CircularBuffer<BulbId, MILIGHT_MAX_STALE_MQTT_GROUPS> staleGroups;
  unsigned long lastFlush;
  unsigned long lastQueue;
  bool enabled;

  // Set when a group did not fit in the queue.  Its state is still flagged as MQTT-dirty in the
  // store, so it's picked up from there once the queue has drained.
  bool queueOverflowed;

  void queueGroup(const BulbId& bulbId);
  void requeueDirtyGroups();
  inline void flushGroup(BulbId bulbId, GroupState& state);
  inline bool canFlush() const;
};

#endif
