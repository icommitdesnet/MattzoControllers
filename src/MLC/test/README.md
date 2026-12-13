# Native unit tests (MLC)

These tests run the real `src/main.cpp` on the PC. Arduino, servo and MQTT are replaced by small fakes in
`test/fakes`, so no board, no WiFi and no ESP toolchain are needed.

    pio test -e native_mini -e native_mega -e native_motor

Each `native_<name>` environment builds the firmware against one example configuration
(`custom_mlc_config` in `platformio.ini`) and runs only `test/test_<name>/` (`test_filter`).

## How it works

- `test/pio_prepare.py` copies `src/main.cpp` unchanged to `test/_native/<name>/src/main.inc` next to a
  throw-away `conf/my` holding the config under test. Your own `conf/my` is never touched or used.
- The test file includes that copy, calls `setup()` / `loop()` / `mqttCallback()` like the real runtime and
  looks at what the fakes recorded (`fake::pins`, `fake::published`, the `Servo` objects, `fake::logs`).
- `fake::advance(ms)` moves the clock, so timing logic (sensor release delay, ...) runs instantly.
- `test/fakes/fake_library.h` stands in for the MattzoController library (WiFi/MQTT connection). The
  controller id in tests is 4711.

## Adding a test

Add a `void test_...()` function and a `RUN_TEST(...)` line. To cover another configuration, add a
`[env:native_<name>]` section (copy `native_mini`, change `custom_mlc_config`) and a `test/test_<name>/` folder
whose `#include "../_native/<name>/src/main.inc"` matches the name.

`native_motor` covers switches driven by motor drivers (D9110), alone, together with a servo, and two motors on
one switch (`conf/examples/motor_switches`).
`native_mega` covers the PCA9685 servo driver and the MCP23017 port expanders (fakes in
`test/fakes/Adafruit_PWMServoDriver.h` and `Adafruit_MCP23017.h`). The display library (U8g2) is not faked yet;
add a stub to `test/fakes` when a test needs a config that enables it.
