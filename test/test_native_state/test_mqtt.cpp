#include <Arduino.h>
#include <BulbStateUpdater.h>
#include <DiscoveryPacer.h>
#include <HomeAssistantDiscoveryClient.h>
#include <MqttClient.h>
#include <NativeClock.h>
#include <PubSubClient.h>
#include <unity.h>

#include <memory>

namespace {

// A connected client with everything else that main.cpp gives it
struct Hub {
  Settings settings;
  GroupStateStore store{100, 10000};
  MiLightClient* noMilightClient = NULL;
  std::unique_ptr<MqttClient> mqtt;
  std::unique_ptr<BulbStateUpdater> updater;

  Hub() {
    FakeBroker::reset();
    settings._mqttServer = "broker";
    settings.homeAssistantDiscoveryPrefix = "ha";
    mqtt.reset(new MqttClient(settings, noMilightClient));
    mqtt->begin();
    updater.reset(new BulbStateUpdater(settings, *mqtt, store));
    FakeBroker::messages.clear(); // the birth message
  }

  // As onPacketSentHandler() does
  void update(const BulbId& id, uint16_t hue) {
    GroupState state;
    state.setHue(hue);
    updater->enqueueUpdate(id, *store.set(id, state));
  }

  void drain() {
    for (int i = 0; i < 200; ++i) {
      NativeClock::advance(500);
      updater->loop();
    }
  }

  void alias(const char* name, const BulbId& id) { settings.groupIdAliases[name] = GroupAlias(1, name, id); }
  void pendRemoval(const BulbId& id) { settings.deletedGroupIdAliases[id.getCompactId()] = id; }
};

size_t countTopic(const std::string& topic) {
  return std::count_if(FakeBroker::messages.begin(), FakeBroker::messages.end(), [&](const FakeBroker::Message& m) {
    return m.topic == topic;
  });
}

std::string configTopic(const char* bulb) {
  return "ha/light/milight_hub_" + std::to_string(ESP.getChipId()) + "/" + bulb + "/config";
}

const BulbId BULB_1(1, 1, REMOTE_TYPE_FUT089);
const BulbId BULB_2(1, 2, REMOTE_TYPE_FUT089);
const BulbId BULB_3(1, 3, REMOTE_TYPE_FUT089);

}

static void test_group_0_update_publishes_every_group() {
  Hub hub;
  hub.update(BulbId(1, 0, REMOTE_TYPE_FUT089), 100);
  hub.update(BulbId(1, 0, REMOTE_TYPE_FUT089), 200);
  hub.drain();

  TEST_ASSERT_EQUAL_MESSAGE(9, FakeBroker::messages.size(), "One message per group, also after two updates");
  for (int group = 0; group <= 8; ++group) {
    TEST_ASSERT_EQUAL(1, countTopic("milight/state/0x1/fut089/" + std::to_string(group)));
  }
}

static void test_full_queue_loses_no_group() {
  Hub hub;
  for (uint16_t device = 1; device <= 60; ++device) {
    hub.update(BulbId(device, 0, REMOTE_TYPE_RGB), 100);
  }
  hub.drain();

  TEST_ASSERT_EQUAL(60, FakeBroker::messages.size());
  for (uint16_t device = 1; device <= 60; ++device) {
    TEST_ASSERT_FALSE(hub.store.get(BulbId(device, 0, REMOTE_TYPE_RGB))->isMqttDirty());
  }
}

static void test_discovery_survives_alias_changes() {
  Hub hub;
  HomeAssistantDiscoveryClient client(hub.settings, hub.mqtt.get());
  DiscoveryPacer pacer(hub.settings);
  hub.alias("a", BULB_1);
  hub.alias("b", BULB_2);

  pacer.begin();
  TEST_ASSERT_FALSE(pacer.step(client));
  TEST_ASSERT_EQUAL_MESSAGE(1, FakeBroker::messages.size(), "One message per step");

  // An alias request arrives between two loop() calls
  hub.settings.groupIdAliases.erase("a");
  hub.settings.groupIdAliases.erase("b");
  hub.alias("c", BULB_3);
  hub.pendRemoval(BULB_1);

  for (int i = 0; i < 10 && !pacer.step(client); ++i) {}

  TEST_ASSERT_FALSE(pacer.isActive());
  TEST_ASSERT_EQUAL(3, FakeBroker::messages.size());
  TEST_ASSERT_EQUAL_STRING(configTopic("fut089_0x1_3").c_str(), FakeBroker::messages[1].topic.c_str());
  TEST_ASSERT_EQUAL_STRING(configTopic("fut089_0x1_1").c_str(), FakeBroker::messages[2].topic.c_str());
  TEST_ASSERT_EQUAL_STRING("", FakeBroker::messages[2].payload.c_str());
  TEST_ASSERT_TRUE(hub.settings.deletedGroupIdAliases.empty());
}

static void test_unpublished_removals_stay_pending() {
  Hub hub;
  HomeAssistantDiscoveryClient client(hub.settings, hub.mqtt.get());
  DiscoveryPacer pacer(hub.settings);
  hub.pendRemoval(BULB_1);
  hub.pendRemoval(BULB_2);

  FakeBroker::failPublish = true;
  pacer.begin();
  for (int i = 0; i < 10 && !pacer.step(client); ++i) {}
  TEST_ASSERT_FALSE_MESSAGE(pacer.isActive(), "Should not retry forever in one pass");
  TEST_ASSERT_EQUAL(2, hub.settings.deletedGroupIdAliases.size());

  // Interrupted by applySettings() after the first removal
  FakeBroker::failPublish = false;
  pacer.begin();
  pacer.step(client);
  pacer.reset();
  TEST_ASSERT_FALSE(pacer.isActive());
  TEST_ASSERT_EQUAL(1, hub.settings.deletedGroupIdAliases.size());

  pacer.begin();
  for (int i = 0; i < 10 && !pacer.step(client); ++i) {}
  TEST_ASSERT_TRUE(hub.settings.deletedGroupIdAliases.empty());
  TEST_ASSERT_EQUAL(1, countTopic(configTopic("fut089_0x1_1")));
  TEST_ASSERT_EQUAL(1, countTopic(configTopic("fut089_0x1_2")));
}

static void test_renamed_alias_keeps_its_config() {
  Hub hub;
  HomeAssistantDiscoveryClient client(hub.settings, hub.mqtt.get());
  DiscoveryPacer pacer(hub.settings);
  hub.alias("new name", BULB_1);
  hub.pendRemoval(BULB_1);

  pacer.begin();
  for (int i = 0; i < 10 && !pacer.step(client); ++i) {}

  TEST_ASSERT_EQUAL(1, FakeBroker::messages.size());
  TEST_ASSERT_GREATER_THAN(0, FakeBroker::messages[0].payload.size());
  TEST_ASSERT_TRUE(hub.settings.deletedGroupIdAliases.empty());
}

void run_mqtt_tests() {
  Unity.TestFile = __FILE__;
  RUN_TEST(test_group_0_update_publishes_every_group);
  RUN_TEST(test_full_queue_loses_no_group);
  RUN_TEST(test_discovery_survives_alias_changes);
  RUN_TEST(test_unpublished_removals_stay_pending);
  RUN_TEST(test_renamed_alias_keeps_its_config);
}
