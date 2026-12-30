#include <Arduino.h>
#include <FakeRadio.h>
#include <MiLightClient.h>
#include <NativeClock.h>
#include <NativeFS.h>
#include <PacketQueue.h>
#include <PacketSender.h>
#include <RadioSwitchboard.h>
#include <RgbCctPacketFormatter.h>
#include <Units.h>
#include <unity.h>

void setUp() {
  NativeFS::reset();
  NativeClock::reset();
}

void tearDown() {}

// From test_embedded
void test_fut092_packet_formatter() {
  RgbCctPacketFormatter formatter;
  uint8_t minColorTempPacket[] = {0x00, 0xDB, 0xE1, 0x24, 0x64, 0x3C, 0x47, 0x66, 0x31};
  JsonDocument doc;
  JsonObject result = doc.to<JsonObject>();

  formatter.prepare(0, 0);
  BulbId bulbId = formatter.parsePacket(minColorTempPacket, result);

  TEST_ASSERT_TRUE(bulbId == BulbId(1, 1, REMOTE_TYPE_RGB_CCT));
  TEST_ASSERT_EQUAL(COLOR_TEMP_MIN_MIREDS, result["color_temp"].as<int>());
}

void test_packet_queue_drops_oldest() {
  PacketQueue queue;
  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH] = {0};

  for (size_t i = 0; i <= MILIGHT_MAX_QUEUED_PACKETS; ++i) {
    packet[0] = i;
    queue.push(packet, &FUT092Config, 1);
  }

  QueuedPacket first;
  TEST_ASSERT_TRUE(queue.peek(first));
  TEST_ASSERT_EQUAL(1, first.packet[0]);
  TEST_ASSERT_EQUAL(1, queue.getDroppedPacketCount());
  TEST_ASSERT_EQUAL(MILIGHT_MAX_QUEUED_PACKETS, queue.size());
}

void test_client_sends_packets() {
  Settings settings;
  settings.packetRepeats = 10;
  GroupStateStore stateStore(10, 0);
  auto factory = std::make_shared<FakeRadioFactory>();
  RadioSwitchboard switchboard(factory, &stateStore, settings);
  size_t handled = 0;
  PacketSender sender(switchboard, settings, [&](uint8_t*, const MiLightRemoteConfig& config) {
    TEST_ASSERT_EQUAL_PTR(&FUT092Config, &config);
    ++handled;
  });
  TransitionController transitions;
  MiLightClient client(switchboard, sender, &stateStore, settings, transitions);

  JsonDocument command;
  command["status"] = "on";
  client.prepare(&FUT092Config, 0x1234, 1);
  client.update(command.as<JsonObject>());
  while (sender.isSending()) {
    sender.loop();
  }

  TEST_ASSERT_EQUAL(1, handled);
  TEST_ASSERT_EQUAL(10, factory->sent.size());
  TEST_ASSERT_EQUAL_PTR(&FUT092Config.radioConfig, factory->sent[0].config);

  JsonDocument doc;
  JsonObject parsed = doc.to<JsonObject>();
  BulbId id = FUT092Config.packetFormatter->parsePacket(factory->sent[0].packet.data(), parsed);
  TEST_ASSERT_TRUE(id == BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  TEST_ASSERT_EQUAL_STRING("ON", parsed["state"]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_fut092_packet_formatter);
  RUN_TEST(test_packet_queue_drops_oldest);
  RUN_TEST(test_client_sends_packets);
  return UNITY_END();
}
