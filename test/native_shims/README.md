# Native tests

Unit tests that run on the host, without a board.

```bash
pio test -e native                          # all native suites
pio test -e native -f test_native_settings  # one suite
pio test -e native -v                       # with compiler and program output
```

The first run installs the PlatformIO `native` platform into `~/.platformio`. The build uses the host compiler and writes only to `.pio`. `native` is not in `default_envs`, does not build the web UI, and does not build `src/`.

## Add a test

Add a `test_*` function and a `RUN_TEST` line to a suite in `test/test_native_<name>/`, or create a new directory with that prefix. Each directory is one program, so it needs exactly one `main()`:

```cpp
#include <Arduino.h>
#include <NativeClock.h>
#include <NativeFS.h>
#include <Settings.h>
#include <unity.h>

void setUp() { NativeFS::reset(); NativeClock::reset(); }
void tearDown() {}

void test_example() { TEST_ASSERT_EQUAL(50, Settings().packetRepeats); }

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_example);
  return UNITY_END();
}
```

Include project headers by file name, as in the firmware (`<GroupStateStore.h>`, `<GroupAlias.h>`, `<BackupManager.h>`). PlatformIO finds the libraries from the includes. Include `<MiLightStatus.h>` before `<TransitionController.h>`, which uses it without including it.

## Test controls

| Header | Use |
|--------|-----|
| `NativeFS.h` | `reset()`, `read(path)`, `write(path, content)`, `exists(path)` on the in-memory filesystem behind `ProjectFS`. `faults` makes it fail: `writeBudget` (full filesystem, short writes), `failOpenForWrite`, `failRemove`, `failRename` (a path or `"*"`), `powerCutAfter` (later changes are lost) |
| `NativeClock.h` | `set(ms)`, `advance(ms)`, `reset()`. `millis()` moves only through these, `delay()`, and stream reads that time out |
| `HardwareSerial.h` | `Serial.nativeOutput()` and `Serial.nativeClear()`: everything printed to `Serial` or `DebugSerial` |
| `PubSubClient.h` | `FakeBroker::messages` (topic, payload, retained), `online`, `failPublish`, `reset()`: the broker behind every `MqttClient` |
| `NativePins.h` | `NativePins::writes`, `reset()`: every `digitalWrite()` |
| `FakeRadio.h` | `FakeRadioFactory` for `RadioSwitchboard`. Records packets in `sent`, plays back `incoming` |

AddressSanitizer is on: an out-of-bounds access or a use after free stops the suite, and PlatformIO marks it `ERRORED`. Run `.pio/build/native/program` for the report (it is the last suite that was built). It does not detect uninitialised reads or stack exhaustion.

## Limits

- Covered: `lib/Types`, `lib/MiLightState`, `lib/Settings`, `lib/Transitions`, `lib/MiLight`, and part of `lib/MQTT`: publishing, `BulbStateUpdater` and discovery. Incoming MQTT messages are not simulated. `lib/Radio` and `lib/LEDStatus` compile, but the chips do nothing and pin writes are only recorded.
- `lib/WebServer` is covered only by `test_native_http`, which compiles `MiLightHttpServer.cpp` itself against the fake web server in its own folder. `lib_ignore` in `platformio.ini` keeps PlatformIO from building it as a library. That suite also reads from the LT8900 driver through a fake chip.
- Not covered: `src/main.cpp`, `lib/Udp`, `lib/SSDP`. They need network classes that have no shim.
- Builds as `ESP8266`. Code inside `#ifdef ESP32` is not compiled, including the `mkdir()` that the ESP32 needs before it creates files in a subdirectory.
- `long`, `size_t` and pointers are 64 bits wide. `millis()` wraps at 32 bits, but `now - last` across the wrap does not give the small value it gives on a board. Do not use native tests for overflow behaviour or memory use.
- The filesystem is a model. In particular, LittleFS usually rejects a write that does not fit instead of shortening it.
- Passing here does not replace `pio test -e nodemcuv2` or `esp32` on a board.
