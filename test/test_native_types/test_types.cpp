#include <Arduino.h>
#include <BulbId.h>
#include <GroupAlias.h>
#include <ParsedColor.h>
#include <StreamString.h>
#include <unity.h>

void setUp() {}
void tearDown() {}

void test_bulb_id() {
  BulbId id(0x1234, 3, REMOTE_TYPE_FUT089);

  TEST_ASSERT_EQUAL_HEX32(0x12340403, id.getCompactId());
  TEST_ASSERT_EQUAL_STRING("0x1234", id.getHexDeviceId().c_str());

  StreamString stream;
  id.dump(stream);
  BulbId loaded;
  loaded.load(stream);
  TEST_ASSERT_TRUE(id == loaded);
}

void test_alias_round_trip() {
  std::map<String, GroupAlias> aliases;
  aliases["kitchen"] = GroupAlias(1, "kitchen", BulbId(0x1234, 1, REMOTE_TYPE_RGB_CCT));
  aliases["hall 2"] = GroupAlias(7, "hall 2", BulbId(5, 0, REMOTE_TYPE_RGB));

  StreamString stream;
  GroupAlias::saveAliases(stream, aliases);
  std::map<String, GroupAlias> loaded;
  GroupAlias::loadAliases(stream, loaded);

  TEST_ASSERT_EQUAL(2, loaded.size());
  TEST_ASSERT_EQUAL(1, loaded["kitchen"].id);
  TEST_ASSERT_TRUE(loaded["kitchen"].bulbId == aliases["kitchen"].bulbId);
  TEST_ASSERT_EQUAL(7, loaded["hall 2"].id);
  TEST_ASSERT_TRUE(loaded["hall 2"].bulbId == aliases["hall 2"].bulbId);
}

void test_parsed_color() {
  JsonDocument doc;

  doc["color"] = "0,255,0";
  ParsedColor color = ParsedColor::fromJson(doc["color"]);
  TEST_ASSERT_TRUE(color.success);
  TEST_ASSERT_EQUAL(120, color.hue);
  TEST_ASSERT_EQUAL(100, color.saturation);

  doc["color"] = "#0000FF";
  color = ParsedColor::fromJson(doc["color"]);
  TEST_ASSERT_TRUE(color.success);
  TEST_ASSERT_EQUAL(255, color.b);
  TEST_ASSERT_EQUAL(240, color.hue);

  doc["color"] = 5;
  TEST_ASSERT_FALSE(ParsedColor::fromJson(doc["color"]).success);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_bulb_id);
  RUN_TEST(test_alias_round_trip);
  RUN_TEST(test_parsed_color);
  return UNITY_END();
}
