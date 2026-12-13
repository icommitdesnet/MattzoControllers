// Native unit tests for switches driven by motor drivers (e.g. D9110), built with MLC_conf_motor_switches:
//   Rocrail port 1: servo 0 (D0) + motor 0 (D1/D2), straight run 300 ms, turnout run 500 ms  (mixed)
//   Rocrail port 2: motor 1 (D3/D4), 200 ms
//   Rocrail port 3: motor 2 (D5/D6, 250 ms) + motor 3 (D7/D8, 400 ms)                        (two motors)
//   Every switch has two virtual feedback sensors: port 1 -> ports 1/2, port 2 -> 3/4, port 3 -> 5/6.
// The firmware (src/main.cpp) runs unchanged; hardware is replaced by fakes (test/fakes).
#include <unity.h>

#include "fake_library.h"
#include "../_native/motor/src/main.inc" // verbatim copy of src/main.cpp, see test/pio_prepare.py

static void receive(const char *xml) {
	mqttCallback((char *)"rocrail/service/server", (byte *)xml, (unsigned int)strlen(xml));
}

static void sw(int port, const char *cmd, const char *extra = "") {
	std::string msg = "<sw id=\"w" + std::to_string(port) + "\" addr1=\"4711\" port1=\"" + std::to_string(port) +
					  "\" cmd=\"" + cmd + "\" " + extra + "/>";
	receive(msg.c_str());
}

// "<fb ... addr=N state=S/>" as the firmware builds it for sensor port N
static std::string fb(int port, bool state) {
	return "<fb id=\"MLC-MOTOR-4711-" + std::to_string(port) + "\" bus=\"4711\" addr=\"" + std::to_string(port) +
		   "\" state=\"" + (state ? "true" : "false") + "\"/>";
}

static std::vector<std::string> published() {
	std::vector<std::string> v;
	for (const auto &m : fake::published) v.push_back(m.second);
	return v;
}

static void assertPublished(std::initializer_list<std::string> expected) {
	std::vector<std::string> want(expected), got = published();
	TEST_ASSERT_EQUAL_INT((int)want.size(), (int)got.size());
	for (size_t i = 0; i < want.size() && i < got.size(); i++) TEST_ASSERT_EQUAL_STRING(want[i].c_str(), got[i].c_str());
}

enum MotorState { STOPPED = 0, STRAIGHT = 1, TURNOUT = -1, UNDEFINED = 99 };

// What the two inputs of the motor driver say: pin1 HIGH/pin2 LOW = straight, pin1 LOW/pin2 HIGH = turnout.
static int motorState(int m) {
	int p1 = fake::pins[motorConfiguration[m].pin1].out, p2 = fake::pins[motorConfiguration[m].pin2].out;
	if (p1 == LOW && p2 == LOW) return STOPPED;
	if (p1 == HIGH && p2 == LOW) return STRAIGHT;
	if (p1 == LOW && p2 == HIGH) return TURNOUT;
	return UNDEFINED;
}

void setUp() {
	fake::reset();
	for (int i = 0; i < NUM_SERVOS; i++) mattzoServo[i] = MattzoServo();
	for (int i = 0; i < NUM_SWITCHES; i++) switchMotor[i] = SwitchMotor();
	setup();
	fake::published.clear();
}

void tearDown() {}

// ------------------------------------------------------------------ startup

void test_startup_sets_all_motor_pins_to_low_outputs() {
	for (int m = 0; m < NUM_MOTORS; m++) {
		TEST_ASSERT_EQUAL_INT(OUTPUT, fake::pins[motorConfiguration[m].pin1].mode);
		TEST_ASSERT_EQUAL_INT(OUTPUT, fake::pins[motorConfiguration[m].pin2].mode);
		TEST_ASSERT_EQUAL_INT(STOPPED, motorState(m));
	}
}

// ------------------------------------------------------------------ single motor (port 2, motor 1, 200 ms)

void test_straight_starts_motor_forward_without_feedback_yet() {
	sw(2, "straight");
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(1));
	assertPublished({fb(4, false)}); // only the old position is released; the new one is reported after the run
}

void test_turnout_starts_motor_backward() {
	sw(2, "turnout");
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(1));
	assertPublished({fb(3, false)});
}

void test_motor_stops_exactly_after_run_time_and_reports_feedback() {
	sw(2, "straight");
	fake::advance(199);
	loop();
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(1)); // still running
	assertPublished({fb(4, false)});
	fake::advance(1);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(1));
	assertPublished({fb(4, false), fb(3, true)});
}

void test_turnout_feedback_uses_second_sensor() {
	sw(2, "turnout");
	fake::advance(200);
	loop();
	assertPublished({fb(3, false), fb(4, true)});
}

void test_stopped_motor_stays_stopped_and_silent() {
	sw(2, "straight");
	fake::advance(200);
	loop();
	fake::published.clear();
	for (int i = 0; i < 5; i++) {
		fake::advance(500);
		loop();
	}
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(1));
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
}

void test_new_command_reverses_motor_and_restarts_the_run_time() {
	sw(2, "straight");
	fake::advance(100);
	loop();
	sw(2, "turnout"); // while the motor is still running
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(1));
	fake::advance(199);
	loop();
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(1)); // 200 ms are counted from the new command
	fake::advance(1);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(1));
	// the interrupted straight command never reports "straight reached"
	assertPublished({fb(4, false), fb(3, false), fb(4, true)});
}

// ------------------------------------------------------------------ servo + motor on one switch (port 1)

void test_mixed_switch_moves_servo_at_once_and_waits_for_motor() {
	sw(1, "straight", "param1=\"70\" value1=\"100\"");
	TEST_ASSERT_TRUE(mattzoServo[0].servo.attached());
	TEST_ASSERT_EQUAL_INT(70, mattzoServo[0].servo.read());
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(0));
	assertPublished({fb(2, false)}); // no feedback while the motor runs
	fake::advance(300);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(0));
	assertPublished({fb(2, false), fb(1, true)});
}

void test_mixed_switch_turnout_uses_value1_and_longer_run_time() {
	sw(1, "turnout", "param1=\"70\" value1=\"100\"");
	TEST_ASSERT_EQUAL_INT(100, mattzoServo[0].servo.read());
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(0));
	fake::advance(499);
	loop();
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(0)); // turnout run is 500 ms, straight run only 300 ms
	fake::advance(1);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(0));
	assertPublished({fb(1, false), fb(2, true)});
}

// ------------------------------------------------------------------ two motors on one switch (port 3)

void test_two_motors_start_together() {
	sw(3, "straight");
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(2));
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(3));
	assertPublished({fb(6, false)});
}

void test_two_motors_stop_separately_and_feedback_waits_for_the_last() {
	sw(3, "turnout");
	fake::advance(250);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(2)); // 250 ms motor is done
	TEST_ASSERT_EQUAL_INT(TURNOUT, motorState(3)); // 400 ms motor still runs
	assertPublished({fb(5, false)});
	fake::advance(150);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(3));
	assertPublished({fb(5, false), fb(6, true)});
}

// ------------------------------------------------------------------ several switches, odd messages

void test_switches_run_independently_and_report_their_own_feedback() {
	sw(2, "straight"); // 200 ms
	fake::advance(100);
	sw(3, "straight"); // 250 / 400 ms
	fake::published.clear();
	fake::advance(100); // t = 200 ms: switch 2 done
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(1));
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(2));
	assertPublished({fb(3, true)});
	fake::advance(150); // 250 ms after switch 3 started
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(2));
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(3));
	fake::advance(150);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(3));
	assertPublished({fb(3, true), fb(5, true)});
}

void test_unknown_port_unknown_command_and_foreign_address_do_not_move_motors() {
	sw(9, "straight");
	sw(2, "sideways");
	receive("<sw id=\"w2\" addr1=\"9999\" port1=\"2\" cmd=\"straight\"/>");
	receive("<sw addr1=\"4711\" port1=");
	for (int m = 0; m < NUM_MOTORS; m++) TEST_ASSERT_EQUAL_INT(STOPPED, motorState(m));
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
}

void test_run_time_is_measured_correctly_when_the_clock_wraps() {
	fake::now_ms = (unsigned long)-100; // 100 ms before the millis() counter overflows
	sw(2, "straight");
	fake::advance(199);
	loop();
	TEST_ASSERT_EQUAL_INT(STRAIGHT, motorState(1));
	fake::advance(1);
	loop();
	TEST_ASSERT_EQUAL_INT(STOPPED, motorState(1));
}

int main(int, char **) {
	UNITY_BEGIN();
	RUN_TEST(test_startup_sets_all_motor_pins_to_low_outputs);
	RUN_TEST(test_straight_starts_motor_forward_without_feedback_yet);
	RUN_TEST(test_turnout_starts_motor_backward);
	RUN_TEST(test_motor_stops_exactly_after_run_time_and_reports_feedback);
	RUN_TEST(test_turnout_feedback_uses_second_sensor);
	RUN_TEST(test_stopped_motor_stays_stopped_and_silent);
	RUN_TEST(test_new_command_reverses_motor_and_restarts_the_run_time);
	RUN_TEST(test_mixed_switch_moves_servo_at_once_and_waits_for_motor);
	RUN_TEST(test_mixed_switch_turnout_uses_value1_and_longer_run_time);
	RUN_TEST(test_two_motors_start_together);
	RUN_TEST(test_two_motors_stop_separately_and_feedback_waits_for_the_last);
	RUN_TEST(test_switches_run_independently_and_report_their_own_feedback);
	RUN_TEST(test_unknown_port_unknown_command_and_foreign_address_do_not_move_motors);
	RUN_TEST(test_run_time_is_measured_correctly_when_the_clock_wraps);
	return UNITY_END();
}
