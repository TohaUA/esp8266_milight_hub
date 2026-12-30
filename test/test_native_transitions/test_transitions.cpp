#include <Arduino.h>
#include <FakeRadio.h>
#include <MiLightClient.h>
#include <MiLightStatus.h> // TransitionController.h needs it but does not include it
#include <NativeClock.h>
#include <NativeFS.h>
#include <PacketSender.h>
#include <RadioSwitchboard.h>
#include <TransitionController.h>
#include <Units.h>
#include <unity.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

void setUp() {
  NativeFS::reset();
  NativeClock::set(1000);
}

void tearDown() {}

struct Update {
  GroupStateField field;
  uint16_t value;
  unsigned long time;
};

static const BulbId BULB(0x1234, 1, REMOTE_TYPE_RGB_CCT);

// Values sent for one field, in order
static std::vector<uint16_t> valuesOf(const std::vector<Update>& updates, GroupStateField field) {
  std::vector<uint16_t> values;
  for (const Update& update : updates) {
    if (update.field == field) {
      values.push_back(update.value);
    }
  }
  return values;
}

// Runs the only transition for up to 100 periods, and fails if it is still active then
static std::vector<Update> runToEnd(TransitionController& controller, std::shared_ptr<Transition::Builder> builder) {
  std::vector<Update> updates;
  controller.addListener([&](const BulbId&, GroupStateField field, uint16_t value) {
    updates.push_back({field, value, millis()});
  });
  controller.addTransition(builder->build());

  for (int i = 0; i < 100 && controller.getTransitions() != nullptr; ++i) {
    controller.loop();
    NativeClock::advance(500);
  }

  TEST_ASSERT_NULL_MESSAGE(controller.getTransitions(), "Should finish");
  return updates;
}

void test_field_transition() {
  TransitionController controller;
  std::vector<uint16_t> values;
  controller.addListener([&](const BulbId&, GroupStateField field, uint16_t value) {
    TEST_ASSERT_TRUE(field == GroupStateField::LEVEL);
    values.push_back(value);
  });

  BulbId id(1, 1, REMOTE_TYPE_FUT089);
  auto builder = controller.buildFieldTransition(id, GroupStateField::LEVEL, 0, 100);
  builder->setDuration(5);
  controller.addTransition(builder->build());

  for (int i = 0; i < 100 && controller.getTransitions() != nullptr; ++i) {
    controller.loop();
    NativeClock::advance(500);
  }

  TEST_ASSERT_NULL_MESSAGE(controller.getTransitions(), "Should finish");
  TEST_ASSERT_EQUAL(0, values.front());
  TEST_ASSERT_EQUAL(10, values[1]);
  TEST_ASSERT_EQUAL(100, values.back());
}

void test_status_off_transition_finishes() {
  TransitionController controller;
  auto builder = controller.buildStatusTransition(BULB, OFF, 100);
  builder->setDuration(5);
  const std::vector<Update> updates = runToEnd(controller, builder);

  TEST_ASSERT_EQUAL(0, valuesOf(updates, GroupStateField::LEVEL).back());
  TEST_ASSERT_EQUAL(1, valuesOf(updates, GroupStateField::STATUS).size());
  TEST_ASSERT_TRUE(updates.back().field == GroupStateField::STATUS);
  TEST_ASSERT_EQUAL(OFF, updates.back().value);
}

// R3
void test_color_transition_sends_final_color_once_and_finishes() {
  TransitionController controller;
  const ParsedColor end = ParsedColor::fromRgb(0, 0, 255);
  auto builder = controller.buildColorTransition(BULB, ParsedColor::fromRgb(255, 0, 0), end);
  builder->setDuration(5);
  const std::vector<Update> updates = runToEnd(controller, builder);
  const std::vector<uint16_t> hues = valuesOf(updates, GroupStateField::HUE);

  TEST_ASSERT_EQUAL(0, hues.front());
  TEST_ASSERT_EQUAL(end.hue, hues.back());
  TEST_ASSERT_EQUAL(1, std::count(hues.begin(), hues.end(), end.hue));
  TEST_ASSERT_EQUAL(end.saturation, valuesOf(updates, GroupStateField::SATURATION).back());
  // The first update is sent at 1000, the last one when the duration has passed
  TEST_ASSERT_EQUAL(6000, updates.back().time);
}

// R3: the step size used to overflow when the period is much longer than the duration
void test_color_transition_shorter_than_period() {
  TransitionController controller;
  const ParsedColor end = ParsedColor::fromRgb(0, 131, 0);
  auto builder = controller.buildColorTransition(BULB, ParsedColor::fromRgb(0, 0, 0), end);
  builder->setDurationRaw(1);
  const std::vector<Update> updates = runToEnd(controller, builder);

  TEST_ASSERT_EQUAL(end.hue, valuesOf(updates, GroupStateField::HUE).back());
  TEST_ASSERT_EQUAL(end.saturation, valuesOf(updates, GroupStateField::SATURATION).back());
  TEST_ASSERT_EQUAL_MESSAGE(1500, updates.back().time, "Should jump to the end in one step");
}

struct StepValue : public Transition {
  using Transition::stepValue;
};

// R3: a step always gets closer to the end value and never passes it
void test_step_value_reaches_end() {
  int16_t current = 5;
  StepValue::stepValue(current, 0, 3); // sign points the wrong way
  TEST_ASSERT_EQUAL(2, current);
  StepValue::stepValue(current, 0, 3);
  TEST_ASSERT_EQUAL(0, current);
  StepValue::stepValue(current, 2, 0); // no step size
  TEST_ASSERT_EQUAL(1, current);
}

// M10
void test_transition_to_same_color() {
  TransitionController controller;
  const ParsedColor color = ParsedColor::fromRgb(255, 0, 0);
  auto builder = controller.buildColorTransition(BULB, color, color);
  builder->setDuration(5);
  const std::vector<Update> updates = runToEnd(controller, builder);

  TEST_ASSERT_EQUAL(2, updates.size());
  TEST_ASSERT_EQUAL(color.hue, valuesOf(updates, GroupStateField::HUE).at(0));
  TEST_ASSERT_EQUAL(color.saturation, valuesOf(updates, GroupStateField::SATURATION).at(0));
}

// A client wired like in main.cpp: sent packets update the state, and transitions send commands
struct Hub {
  Settings settings;
  GroupStateStore stateStore;
  std::shared_ptr<FakeRadioFactory> factory;
  RadioSwitchboard switchboard;
  PacketSender sender;
  TransitionController transitions;
  std::vector<std::string> sent; // decoded packets, without repeats

  // Not initialised by default, so that members without an initial value have a known one
  alignas(MiLightClient) uint8_t clientMemory[sizeof(MiLightClient)];
  MiLightClient* client;

  Hub()
    : stateStore(10, 0)
    , factory(std::make_shared<FakeRadioFactory>())
    , switchboard(factory, &stateStore, settings)
    , sender(switchboard, settings, [this](uint8_t* packet, const MiLightRemoteConfig& config) {
        onPacketSent(packet, config);
      })
  {
    memset(clientMemory, 0xA5, sizeof(clientMemory));
    client = new (clientMemory) MiLightClient(switchboard, sender, &stateStore, settings, transitions);

    transitions.addListener([this](const BulbId& bulbId, GroupStateField field, uint16_t value) {
      JsonDocument buffer;
      buffer[GroupStateFieldHelpers::getFieldName(field)] = value;
      client->prepare(bulbId.deviceType, bulbId.deviceId, bulbId.groupId);
      client->update(buffer.as<JsonObject>());
    });
  }

  ~Hub() { client->~MiLightClient(); }

  void onPacketSent(uint8_t* packet, const MiLightRemoteConfig& config) {
    JsonDocument buffer;
    JsonObject result = buffer.to<JsonObject>();
    BulbId bulbId = config.packetFormatter->parsePacket(packet, result);
    std::string json;
    serializeJson(result, json);
    sent.push_back(json);

    GroupState* groupState = stateStore.get(bulbId);
    const GroupState updates(groupState, result);
    groupState->patch(updates);
    stateStore.set(bulbId, updates);
  }

  void drain() {
    while (sender.isSending()) {
      sender.loop();
    }
  }

  void send(const char* json) {
    JsonDocument command;
    TEST_ASSERT_FALSE(deserializeJson(command, json));
    TEST_ASSERT_TRUE(client->prepare(BULB.deviceType, BULB.deviceId, BULB.groupId));
    client->update(command.as<JsonObject>());
    drain();
  }

  void runTransitions() {
    for (int i = 0; i < 100 && transitions.getTransitions() != nullptr; ++i) {
      transitions.loop();
      drain();
      NativeClock::advance(500);
    }
    TEST_ASSERT_NULL_MESSAGE(transitions.getTransitions(), "Should finish");
  }

  const GroupState& state() { return *stateStore.get(BULB); }
};

// R4
void test_fields_without_transition_are_applied_directly() {
  const char* commands[] = {
    R"("effect":"night_mode")",
    R"("effect":"white_mode")",
    R"("effect":"3")",
    R"("mode":3)",
    R"("command":"set_white")",
    R"("command":{"command":"mode_speed_up"})",
    R"("commands":["mode_speed_up","night_mode"])"
  };

  for (const char* command : commands) {
    Hub direct;
    direct.send(R"({"status":"ON","level":50})");
    direct.sent.clear();
    direct.send((std::string("{") + command + "}").c_str());

    Hub withTransition;
    withTransition.send(R"({"status":"ON","level":50})");
    withTransition.sent.clear();
    withTransition.send((std::string("{") + command + R"(,"transition":2})").c_str());

    TEST_ASSERT_NULL_MESSAGE(withTransition.transitions.getTransitions(), command);
    TEST_ASSERT_GREATER_THAN_MESSAGE(0, direct.sent.size(), command);
    TEST_ASSERT_EQUAL_MESSAGE(direct.sent.size(), withTransition.sent.size(), command);
    for (size_t i = 0; i < direct.sent.size(); ++i) {
      TEST_ASSERT_EQUAL_STRING_MESSAGE(direct.sent[i].c_str(), withTransition.sent[i].c_str(), command);
    }
  }
}

// R4
void test_temperature_transitions_as_kelvin() {
  Hub hub;
  hub.send(R"({"status":"ON","temperature":0})");
  hub.sent.clear();
  hub.send(R"({"temperature":100,"transition":2})");
  TEST_ASSERT_NOT_NULL(hub.transitions.getTransitions());
  hub.runTransitions();

  TEST_ASSERT_EQUAL(100, hub.state().getKelvin());
  TEST_ASSERT_EQUAL_MESSAGE(5, hub.sent.size(), "One update every 500 ms, plus the first");
}

// Only night mode conflicts with the fade that turns the bulb on
void test_status_fades_in_with_effect_or_command() {
  const char* commands[] = {
    R"("command":"set_white")",
    R"("commands":["set_white"])",
    R"("effect":"3")",
    R"("mode":3)"
  };

  for (const char* command : commands) {
    Hub hub;
    hub.send(R"({"status":"ON","level":40})");
    hub.send(R"({"status":"OFF"})");
    hub.sent.clear();
    hub.send((std::string(R"({"status":"ON","transition":5,)") + command + "}").c_str());
    TEST_ASSERT_EQUAL_MESSAGE(2, hub.sent.size(), command); // status and command
    TEST_ASSERT_NOT_NULL_MESSAGE(hub.transitions.getTransitions(), command);
    hub.runTransitions();

    TEST_ASSERT_EQUAL_STRING_MESSAGE(R"({"brightness":0})", hub.sent[2].c_str(), command);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(R"({"brightness":255})", hub.sent.back().c_str(), command);
  }
}

void test_transition_does_not_end_night_mode() {
  const char* commands[] = {
    R"("command":"night_mode")",
    R"("command":{"command":"night_mode"})",
    R"("commands":["set_white","night_mode"])",
    R"("effect":"night_mode")",
    R"("level":20,"command":"night_mode")",
    R"("hue":100,"commands":[{"command":"night_mode"}])"
  };

  for (const char* status : {"OFF", "ON"}) {
    for (const char* command : commands) {
      Hub hub;
      hub.send((std::string(R"({"status":")") + status + "\"}").c_str());
      hub.sent.clear();
      hub.send((std::string(R"({"status":"ON","transition":5,)") + command + "}").c_str());
      hub.runTransitions();

      TEST_ASSERT_EQUAL_STRING_MESSAGE(R"({"command":"night_mode"})", hub.sent.back().c_str(), command);
      TEST_ASSERT_TRUE_MESSAGE(hub.state().isNightMode(), command);
    }
  }
}

static void sendEverything(Hub& hub) {
  MiLightClient& client = *hub.client;
  client.setHeld(true);
  client.updateColorRaw(1);
  client.updateHue(1);
  client.updateBrightness(1);
  client.updateMode(1);
  client.nextMode();
  client.previousMode();
  client.modeSpeedDown();
  client.modeSpeedUp();
  client.updateStatus(ON);
  client.updateStatus(ON, 1);
  client.updateSaturation(1);
  client.updateColorWhite();
  client.enableNightMode();
  client.pair();
  client.unpair();
  client.increaseBrightness();
  client.decreaseBrightness();
  client.increaseTemperature();
  client.decreaseTemperature();
  client.updateTemperature(1);
  client.command(1, 1);
  client.toggleStatus();

  JsonDocument command;
  command["status"] = "ON";
  command["hue"] = 100;
  command["transition"] = 1;
  client.update(command.as<JsonObject>());
  client.handleTransition(GroupStateField::HUE, command["hue"], 1);

  JsonDocument args;
  JsonDocument response;
  args["field"] = "hue";
  args["end_value"] = 100;
  TEST_ASSERT_FALSE(client.handleTransition(args.as<JsonObject>(), response));
  TEST_ASSERT_EQUAL_STRING("Unknown device type", response["error"]);

  hub.drain();
}

// M4
void test_client_without_bulb_sends_nothing() {
  Hub hub;
  sendEverything(hub);

  TEST_ASSERT_EQUAL(0, hub.sent.size());
  TEST_ASSERT_NULL(hub.transitions.getTransitions());
}

// M4
static void assertFailedPrepareClearsBulb(bool (*prepareUnknown)(MiLightClient&)) {
  Hub hub;
  int begin = 0;
  int end = 0;
  hub.send(R"({"status":"ON"})");
  hub.sent.clear();
  hub.client->onUpdateBegin([&]() { ++begin; });
  hub.client->onUpdateEnd([&]() { ++end; });

  TEST_ASSERT_FALSE(prepareUnknown(*hub.client));
  sendEverything(hub);

  TEST_ASSERT_EQUAL_MESSAGE(0, hub.sent.size(), "The previous bulb should not be commanded");
  TEST_ASSERT_NULL(hub.transitions.getTransitions());
  TEST_ASSERT_EQUAL(begin, end);

  // and it recovers
  hub.send(R"({"status":"ON"})");
  TEST_ASSERT_EQUAL(1, hub.sent.size());
}

void test_prepare_unknown_type_clears_bulb() {
  assertFailedPrepareClearsBulb([](MiLightClient& client) {
    return client.prepare(REMOTE_TYPE_UNKNOWN, 0x1234, 1);
  });
}

void test_prepare_null_config_clears_bulb() {
  assertFailedPrepareClearsBulb([](MiLightClient& client) {
    return client.prepare(static_cast<const MiLightRemoteConfig*>(nullptr), 0x1234, 1);
  });
}

void test_invalid_color_does_not_fade() {
  for (const char* color : {"5", "true", R"("255,255,255,255,255,255,255,255,255,255")"}) {
    Hub hub;
    hub.send(R"({"status":"ON","color":"255,0,0"})");
    hub.sent.clear();
    hub.send((std::string(R"({"transition":2,"color":)") + color + "}").c_str());

    TEST_ASSERT_NULL_MESSAGE(hub.transitions.getTransitions(), color);
    TEST_ASSERT_EQUAL_MESSAGE(0, hub.sent.size(), color);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_field_transition);
  RUN_TEST(test_status_off_transition_finishes);
  RUN_TEST(test_color_transition_sends_final_color_once_and_finishes);
  RUN_TEST(test_color_transition_shorter_than_period);
  RUN_TEST(test_step_value_reaches_end);
  RUN_TEST(test_transition_to_same_color);
  RUN_TEST(test_fields_without_transition_are_applied_directly);
  RUN_TEST(test_temperature_transitions_as_kelvin);
  RUN_TEST(test_invalid_color_does_not_fade);
  RUN_TEST(test_status_fades_in_with_effect_or_command);
  RUN_TEST(test_transition_does_not_end_night_mode);
  RUN_TEST(test_client_without_bulb_sends_nothing);
  RUN_TEST(test_prepare_unknown_type_clears_bulb);
  RUN_TEST(test_prepare_null_config_clears_bulb);
  return UNITY_END();
}
