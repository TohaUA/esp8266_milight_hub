// Checks the test-only filesystem, clock and String themselves: other suites rely on them

#include <Arduino.h>
#include <NativeClock.h>
#include <NativeFS.h>
#include <ProjectFS.h>
#include <StreamString.h>
#include <unity.h>

void setUp() {
  NativeFS::reset();
  NativeClock::reset();
}

void tearDown() {}

static bool writeFile(const char* path, const char* text) {
  File f = ProjectFS.open(path, "w");
  size_t n = f.print(text);
  f.close();
  return n == strlen(text);
}

void test_fs_round_trip() {
  TEST_ASSERT_TRUE(writeFile("/dir/a", "hello"));
  TEST_ASSERT_TRUE(ProjectFS.exists("dir/a"));
  TEST_ASSERT_TRUE(ProjectFS.exists("/dir"));

  File f = ProjectFS.open("/dir/a", "r");
  TEST_ASSERT_EQUAL(5, f.size());
  TEST_ASSERT_EQUAL('h', f.read());
  TEST_ASSERT_EQUAL_STRING("ello", f.readString().c_str());
  TEST_ASSERT_EQUAL(0, f.write('x'));
  f.close();
  TEST_ASSERT_FALSE(f);

  TEST_ASSERT_TRUE(writeFile("/b", "old"));
  TEST_ASSERT_TRUE(ProjectFS.rename("/dir/a", "/b"));
  TEST_ASSERT_EQUAL_STRING("hello", NativeFS::read("/b").c_str());
  TEST_ASSERT_FALSE(ProjectFS.exists("/dir/a"));

  TEST_ASSERT_TRUE(ProjectFS.remove("/b"));
  TEST_ASSERT_FALSE(ProjectFS.remove("/b"));
  TEST_ASSERT_FALSE(ProjectFS.open("/b", "r"));
}

void test_fs_stores_on_close() {
  NativeFS::write("/a", "old");
  File f = ProjectFS.open("/a", "w");
  TEST_ASSERT_EQUAL_STRING("", NativeFS::read("/a").c_str());
  f.print("new");
  TEST_ASSERT_EQUAL_STRING("", NativeFS::read("/a").c_str());
  f.close();
  TEST_ASSERT_EQUAL_STRING("new", NativeFS::read("/a").c_str());
}

void test_fs_short_write() {
  NativeFS::faults.writeBudget = 3;
  File f = ProjectFS.open("/a", "w");
  TEST_ASSERT_EQUAL(3, f.print("hello"));
  TEST_ASSERT_EQUAL(0, f.print("x"));
  f.close();
  TEST_ASSERT_EQUAL_STRING("hel", NativeFS::read("/a").c_str());
}

void test_fs_failed_operations() {
  NativeFS::write("/a", "1");
  NativeFS::faults.failOpenForWrite = "/a";
  NativeFS::faults.failRemove = "/a";
  NativeFS::faults.failRename = "*";
  TEST_ASSERT_FALSE(ProjectFS.open("/a", "w"));
  TEST_ASSERT_TRUE(ProjectFS.open("/a", "r"));
  TEST_ASSERT_TRUE(ProjectFS.open("/b", "w"));
  TEST_ASSERT_FALSE(ProjectFS.remove("/a"));
  TEST_ASSERT_FALSE(ProjectFS.rename("/a", "/c"));
  TEST_ASSERT_EQUAL_STRING("1", NativeFS::read("/a").c_str());
}

void test_fs_power_cut() {
  // open and close reach the flash, the remove does not
  NativeFS::write("/a", "old");
  NativeFS::faults.powerCutAfter = 2;
  TEST_ASSERT_TRUE(writeFile("/a.tmp", "new"));
  TEST_ASSERT_FALSE(ProjectFS.remove("/a"));
  TEST_ASSERT_FALSE(ProjectFS.rename("/a.tmp", "/a"));
  TEST_ASSERT_EQUAL_STRING("old", NativeFS::read("/a").c_str());
  TEST_ASSERT_EQUAL_STRING("new", NativeFS::read("/a.tmp").c_str());

  // only the open reaches the flash: the file exists but is empty
  NativeFS::faults.powerCutAfter = 1;
  writeFile("/b", "text");
  TEST_ASSERT_TRUE(NativeFS::exists("/b"));
  TEST_ASSERT_EQUAL_STRING("", NativeFS::read("/b").c_str());
}

void test_clock() {
  TEST_ASSERT_EQUAL(0, millis());
  delay(5);
  NativeClock::advance(10);
  TEST_ASSERT_EQUAL(15, millis());

  // Parsing past the end costs the stream timeout instead of real time
  StreamString s;
  s.print("12");
  TEST_ASSERT_EQUAL(12, s.parseInt());
  TEST_ASSERT_EQUAL(1015, millis());

  NativeClock::set(UINT32_MAX);
  delay(1);
  TEST_ASSERT_EQUAL_MESSAGE(0, millis(), "millis() wraps at 32 bits");
}

void test_string_and_print() {
  String s = String("a") + 1 + 'b' + F("c");
  TEST_ASSERT_EQUAL_STRING("a1bc", s.c_str());
  TEST_ASSERT_EQUAL_STRING("1b", s.substring(1, 3).c_str());
  TEST_ASSERT_EQUAL_STRING("bc", s.substring(2, 99).c_str());
  TEST_ASSERT_EQUAL_STRING("", s.substring(9).c_str());
  TEST_ASSERT_EQUAL(-1, s.indexOf('z'));
  TEST_ASSERT_EQUAL(0, s[99]);

  StreamString out;
  out.printf("%s-%d ", "x", 5);
  out.print(255, HEX);
  out.print(-1, HEX);
  out.print(-1.5);
  out.println(static_cast<uint8_t>(7));
  TEST_ASSERT_EQUAL_STRING("x-5 FFFFFFFFFF-1.507\r\n", out.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_fs_round_trip);
  RUN_TEST(test_fs_stores_on_close);
  RUN_TEST(test_fs_short_write);
  RUN_TEST(test_fs_failed_operations);
  RUN_TEST(test_fs_power_cut);
  RUN_TEST(test_clock);
  RUN_TEST(test_string_and_print);
  return UNITY_END();
}
