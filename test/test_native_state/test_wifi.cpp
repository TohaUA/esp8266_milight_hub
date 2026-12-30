#include <Arduino.h>
#include <LEDStatus.h>
#include <NativeClock.h>
#include <NativePins.h>
#include <WifiFailover.h>
#include <unity.h>

static const String PRIMARY = "primary";
static const String SECONDARY = "secondary";

static void test_led_keeps_flashing_while_waiting() {
  LEDStatus led(2);
  led.continuous(LEDStatus::LEDMode::FastToggle); // 100 ms on, 100 ms off
  NativePins::reset();

  led.wait(1000);

  TEST_ASSERT_UINT32_WITHIN(10, 1000, millis());
  TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(8, NativePins::writes.size(), "The LED should toggle during the wait");
}

static void test_failover_from_secondary_goes_to_primary() {
  WifiFailover failover;
  failover.onConnected(SECONDARY, PRIMARY, SECONDARY);

  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_FALSE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
  }
  TEST_ASSERT_TRUE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
  TEST_ASSERT_FALSE(failover.isOnSecondary());

  // Then it alternates
  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_FALSE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
  }
  TEST_ASSERT_TRUE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
  TEST_ASSERT_TRUE(failover.isOnSecondary());
}

static void test_failover_needs_a_second_network() {
  WifiFailover failover;
  failover.onConnected(PRIMARY, PRIMARY, "");

  for (int i = 0; i < 10; ++i) {
    TEST_ASSERT_FALSE(failover.nextAttemptSwitches(PRIMARY, ""));
  }
  TEST_ASSERT_FALSE(failover.isOnSecondary());
}

static void test_failover_retries_start_over_after_a_connection() {
  WifiFailover failover;
  failover.onConnected(PRIMARY, PRIMARY, SECONDARY);
  failover.nextAttemptSwitches(PRIMARY, SECONDARY);
  failover.nextAttemptSwitches(PRIMARY, SECONDARY);
  failover.onConnected(PRIMARY, PRIMARY, SECONDARY);

  for (int i = 0; i < 3; ++i) {
    TEST_ASSERT_FALSE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
  }
  TEST_ASSERT_TRUE(failover.nextAttemptSwitches(PRIMARY, SECONDARY));
}

void run_wifi_tests() {
  Unity.TestFile = __FILE__;
  RUN_TEST(test_led_keeps_flashing_while_waiting);
  RUN_TEST(test_failover_from_secondary_goes_to_primary);
  RUN_TEST(test_failover_needs_a_second_network);
  RUN_TEST(test_failover_retries_start_over_after_a_connection);
}
