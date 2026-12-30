#include <GroupStateStore.h>
#include <MiLightRemoteConfig.h>
#include <DebugSerial.h>

GroupStateStore::GroupStateStore(const size_t maxSize, const size_t flushRate)
  : cache(GroupStateCache(maxSize)),
    flushRate(flushRate),
    lastFlush(0)
{ }

GroupState* GroupStateStore::get(const BulbId& id) {
  GroupState* state = cache.get(id);

  if (state == NULL) {
#if STATE_DEBUG
    printf(
      "Couldn't fetch state for 0x%04X / %d / %s in the cache, getting it from persistence\n",
      id.deviceId,
      id.groupId,
      MiLightRemoteConfig::fromType(id.deviceType)->name
    );
#endif
    GroupState loadedState = GroupState::defaultState(id.deviceType);

    const MiLightRemoteConfig* remoteConfig = MiLightRemoteConfig::fromType(id.deviceType);

    if (remoteConfig == NULL) {
      return NULL;
    }

    trackEviction();
    persistence.get(id, loadedState);
    state = cache.set(id, loadedState);
  }

  return state;
}

GroupState* GroupStateStore::get(const uint16_t deviceId, const uint8_t groupId, const MiLightRemoteType deviceType) {
  BulbId bulbId(deviceId, groupId, deviceType);
  return get(bulbId);
}

// Save state for a bulb.
//
// Notes:
//
// * For device types with groups, group 0 is a "virtual" group.  All devices paired with the same ID will
//   respond to group 0.  When state for an individual (i.e., != 0) group is changed, the state for
//   group 0 becomes out of sync and should be cleared.
//
// * If id.groupId == 0, will iterate across all groups and individually save each group (recursively)
//
GroupState* GroupStateStore::set(const BulbId &id, const GroupState& state) {
  BulbId otherId(id);
  GroupState* storedState = get(id);
  storedState->patch(state);

  if (id.groupId == 0) {
    const MiLightRemoteConfig* remote = MiLightRemoteConfig::fromType(id.deviceType);

    if (remote == NULL) {
      return storedState;
    }

#ifdef STATE_DEBUG
    DebugSerial.printf("Fanning out group 0 state for device ID 0x%04X (%d groups in total)\n", id.deviceId, remote->numGroups);
    state.debugState("group 0 state = ");
#endif

    for (size_t i = 1; i <= remote->numGroups; i++) {
      otherId.groupId = i;

      GroupState* individualState = get(otherId);
      individualState->patch(state);
    }
  } else {
    otherId.groupId = 0;
    GroupState* group0State = get(otherId);

    group0State->clearNonMatchingFields(state);
  }

  return storedState;
}

GroupState* GroupStateStore::set(const uint16_t deviceId, const uint8_t groupId, const MiLightRemoteType deviceType, const GroupState& state) {
  BulbId bulbId(deviceId, groupId, deviceType);
  return set(bulbId, state);
}

void GroupStateStore::clear(const BulbId& bulbId) {
  GroupState* state = get(bulbId);

  if (state != NULL) {
    state->initFields();
    state->patch(GroupState::defaultState(bulbId.deviceType));
  }
}

void GroupStateStore::trackEviction() {
  if (cache.isFull()) {
    // Walk to the last node (LRU) to check if it's dirty
    ListNode<GroupCacheNode*>* cur = cache.getHead();
    while (cur != NULL && cur->next != NULL) {
      cur = cur->next;
    }

    if (cur != NULL && cur->data->state.isDirty()) {
      // Persist dirty state before eviction so it's not lost
      persistence.set(cur->data->id, cur->data->state);
    }

#ifdef STATE_DEBUG
    BulbId bulbId = cache.getLru();
    const MiLightRemoteConfig* config = MiLightRemoteConfig::fromType(bulbId.deviceType);
    printf(
      "Evicting from cache: 0x%04X / %d / %s\n",
      bulbId.deviceId,
      bulbId.groupId,
      config ? config->name : "unknown"
    );
#endif
  }
}

void GroupStateStore::persistNode(GroupCacheNode& node) {
  persistence.set(node.id, node.state);
  node.state.clearDirty();

#ifdef STATE_DEBUG
  printf(
    "Flushing dirty state for 0x%04X / %d / %s\n",
    node.id.deviceId,
    node.id.groupId,
    MiLightRemoteConfig::fromType(node.id.deviceType)->name
  );
#endif
}

bool GroupStateStore::flush() {
  for (ListNode<GroupCacheNode*>* curr = cache.getHead(); curr != NULL; curr = curr->next) {
    if (curr->data->state.isDirty()) {
      persistNode(*curr->data);
      return true;
    }
  }

  return false;
}

size_t GroupStateStore::flushAll() {
  size_t numFlushed = 0;

  for (ListNode<GroupCacheNode*>* curr = cache.getHead(); curr != NULL; curr = curr->next) {
    if (curr->data->state.isDirty()) {
      persistNode(*curr->data);
      ++numFlushed;

      // Each write takes several milliseconds or more.  Keep the watchdog fed.
      yield();
    }
  }

  return numFlushed;
}

void GroupStateStore::limitedFlush() {
  unsigned long now = millis();

  if ((now - lastFlush) >= flushRate) {
    if (flush()) {
      lastFlush = now;
    }
  }
}
