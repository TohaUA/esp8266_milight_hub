#include <Arduino.h>
#include <GroupState.h>
#include <GroupStatePersistence.h>
#include <GroupStateStore.h>
#include <NativeClock.h>
#include <NativeFS.h>
#include <unity.h>

// In the other files of this suite
void run_mqtt_tests();
void run_wifi_tests();

void setUp() {
  NativeFS::reset();
  NativeClock::reset();
}

void tearDown() {}

static GroupState color() {
  GroupState s;

  s.setState(MiLightStatus::ON);
  s.setBulbMode(BulbMode::BULB_MODE_COLOR);
  s.setHue(1);
  s.setSaturation(10);
  s.setBrightness(100);

  return s;
}

// From test_embedded
void test_state_updates() {
  GroupState s = color();

  // Make sure values are packed and unpacked correctly
  TEST_ASSERT_EQUAL(s.getBulbMode(), BulbMode::BULB_MODE_COLOR);
  TEST_ASSERT_EQUAL(s.getBrightness(), 100);
  TEST_ASSERT_EQUAL(s.getHue(), 1);
  TEST_ASSERT_EQUAL(s.getSaturation(), 10);

  // Make sure brightnesses are tied to mode
  s.setBulbMode(BulbMode::BULB_MODE_WHITE);
  s.setBrightness(0);

  TEST_ASSERT_EQUAL(s.getBulbMode(), BulbMode::BULB_MODE_WHITE);
  TEST_ASSERT_EQUAL(s.getBrightness(), 0);

  s.setBulbMode(BulbMode::BULB_MODE_COLOR);

  TEST_ASSERT_EQUAL(s.getBrightness(), 100);
}

void test_persistence_round_trip() {
  BulbId id(1, 1, REMOTE_TYPE_FUT089);
  GroupStatePersistence persistence;
  GroupState s = color();

  persistence.set(id, s);
  TEST_ASSERT_EQUAL(8, NativeFS::read("/group_states/10401").size());

  GroupState stored;
  persistence.get(id, stored);
  TEST_ASSERT_TRUE(stored.isEqualIgnoreDirty(s));

  persistence.clear(id);
  TEST_ASSERT_FALSE(NativeFS::exists("/group_states/10401"));
}

void test_store_flush_interval() {
  BulbId id(1, 0, REMOTE_TYPE_RGB);
  GroupStateStore store(4, 10000);
  store.set(id, color());

  store.limitedFlush();
  TEST_ASSERT_FALSE_MESSAGE(NativeFS::exists("/group_states/10300"), "Should wait for the interval");

  NativeClock::advance(10000);
  store.limitedFlush();
  TEST_ASSERT_TRUE_MESSAGE(NativeFS::exists("/group_states/10300"), "Should flush after the interval");
  TEST_ASSERT_FALSE(store.get(id)->isDirty());

  GroupStateStore rebooted(4, 10000);
  TEST_ASSERT_TRUE(rebooted.get(id)->isEqualIgnoreDirty(*store.get(id)));
}

static bool isPersisted(const BulbId& id) {
  char path[40];
  snprintf(path, sizeof(path), "/group_states/%x", static_cast<unsigned int>(id.getCompactId()));
  return NativeFS::exists(path);
}

static GroupState hue(uint16_t value) {
  GroupState s;
  s.setBulbMode(BulbMode::BULB_MODE_COLOR);
  s.setHue(value);
  return s;
}

void test_flush_finds_dirty_entry_behind_clean_ones() {
  const BulbId older(1, 0, REMOTE_TYPE_RGB);
  const BulbId newer(2, 0, REMOTE_TYPE_RGB);
  GroupStateStore store(4, 0);
  store.set(older, color());
  store.set(newer, color());

  TEST_ASSERT_TRUE(store.flush());
  TEST_ASSERT_TRUE(isPersisted(newer));
  TEST_ASSERT_FALSE_MESSAGE(isPersisted(older), "Should write one entry per call");

  // The head of the list is clean now
  TEST_ASSERT_TRUE(store.flush());
  TEST_ASSERT_TRUE(isPersisted(older));

  TEST_ASSERT_FALSE_MESSAGE(store.flush(), "Nothing is left to write");
}

void test_flush_all_writes_every_dirty_entry() {
  const BulbId device(1, 0, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 10000);
  store.set(device, color());

  TEST_ASSERT_EQUAL(9, store.flushAll());
  TEST_ASSERT_EQUAL(0, store.flushAll());

  // What applySettings() relies on: a new store reads everything back
  GroupStateStore recreated(20, 10000);
  for (uint8_t group = 0; group <= 8; ++group) {
    const BulbId id(1, group, REMOTE_TYPE_FUT089);
    TEST_ASSERT_TRUE(isPersisted(id));
    TEST_ASSERT_TRUE(recreated.get(id)->isEqualIgnoreDirty(*store.get(id)));
  }
}

void test_eviction_persists_dirty_entry() {
  const BulbId first(1, 0, REMOTE_TYPE_RGB);
  GroupStateStore store(2, 10000);
  store.set(first, color());
  store.get(BulbId(2, 0, REMOTE_TYPE_RGB));

  store.get(BulbId(3, 0, REMOTE_TYPE_UNKNOWN));
  TEST_ASSERT_FALSE_MESSAGE(isPersisted(first), "An unknown type evicts nothing, so nothing should be written");

  store.get(BulbId(3, 0, REMOTE_TYPE_RGB));
  TEST_ASSERT_TRUE(isPersisted(first));
  TEST_ASSERT_EQUAL(1, store.get(first)->getHue());
}

void test_cleared_group_0_fields_are_persisted() {
  const BulbId group0(1, 0, REMOTE_TYPE_FUT089);
  const BulbId group1(1, 1, REMOTE_TYPE_FUT089);
  GroupStateStore store(20, 10000);
  store.set(group0, hue(100));
  store.flushAll();

  store.set(group1, hue(200));
  TEST_ASSERT_FALSE(store.get(group0)->isSetHue());
  store.flushAll();

  GroupStateStore rebooted(20, 10000);
  TEST_ASSERT_FALSE_MESSAGE(rebooted.get(group0)->isSetHue(), "Group 0 should not return to its old color");
}

void test_group_0_in_night_mode_is_not_rewritten() {
  const BulbId group0(1, 0, REMOTE_TYPE_FUT089);
  const BulbId group1(1, 1, REMOTE_TYPE_FUT089);
  GroupState night;
  night.setBulbMode(BulbMode::BULB_MODE_NIGHT);
  GroupState on;
  on.setState(MiLightStatus::ON);
  GroupStateStore store(20, 10000);
  store.set(group0, color());
  store.set(group0, night);
  store.set(group1, on); // ends night mode in this group only
  store.set(group1, hue(50));
  store.flushAll();

  // Nothing is left to clear in group 0, so only group 1 changes
  store.set(group1, hue(200));
  TEST_ASSERT_TRUE(store.get(group1)->isDirty());
  TEST_ASSERT_FALSE(store.get(group0)->isDirty());
  TEST_ASSERT_EQUAL(BulbMode::BULB_MODE_NIGHT, store.get(group0)->getBulbMode());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_state_updates);
  RUN_TEST(test_persistence_round_trip);
  RUN_TEST(test_store_flush_interval);
  RUN_TEST(test_flush_finds_dirty_entry_behind_clean_ones);
  RUN_TEST(test_flush_all_writes_every_dirty_entry);
  RUN_TEST(test_eviction_persists_dirty_entry);
  RUN_TEST(test_cleared_group_0_fields_are_persisted);
  RUN_TEST(test_group_0_in_night_mode_is_not_rewritten);
  run_mqtt_tests();
  run_wifi_tests();
  return UNITY_END();
}
