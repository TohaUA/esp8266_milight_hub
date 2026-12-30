#include <GroupState.h>
#include <GroupStateCache.h>
#include <GroupStatePersistence.h>

#ifndef _GROUP_STATE_STORE_H
#define _GROUP_STATE_STORE_H

class GroupStateStore {
public:
  GroupStateStore(const size_t maxSize, const size_t flushRate);

  /*
   * Returns the state for the given BulbId.  If accessing state for a valid device
   * (i.e., NOT group 0) and no state exists, its state will be initialized with a
   * default.
   *
   * Otherwise, we return NULL.
   */
  GroupState* get(const BulbId& id);
  GroupState* get(const uint16_t deviceId, const uint8_t groupId, const MiLightRemoteType deviceType);

  /*
   * Sets the state for the given BulbId.  State will be marked as dirty and
   * flushed to persistent storage.
   */
  GroupState* set(const BulbId& id, const GroupState& state);
  GroupState* set(const uint16_t deviceId, const uint8_t groupId, const MiLightRemoteType deviceType, const GroupState& state);

  void clear(const BulbId& id);

  ListNode<GroupCacheNode*>* getCacheHead() { return cache.getHead(); }

  /*
   * Flushes the first dirty state to persistent storage, if there is one.  Writes
   * at most one state per call.  Returns true iff anything was flushed.
   */
  bool flush();

  /*
   * Flushes every dirty state to persistent storage, ignoring the rate limit.
   * Returns the number of states written.  Blocks for one file write per dirty
   * state, so only use this before the store is deleted or the device restarts.
   */
  size_t flushAll();

  /*
   * Flushes at most one dirty state to persistent storage.  Rate limit
   * specified by Settings.
   */
  void limitedFlush();

private:
  GroupStateCache cache;
  GroupStatePersistence persistence;
  const size_t flushRate;
  unsigned long lastFlush;

  void trackEviction();
  void persistNode(GroupCacheNode& node);
};

#endif
