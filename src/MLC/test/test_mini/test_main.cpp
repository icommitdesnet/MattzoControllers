// Native unit tests for the MLC firmware, built with the MLC_conf_mini example configuration:
//   2 switches (Rocrail port 1 -> servo 0 on D3, port 2 -> servo 1 on D4), 2 sensors (D1, D2), 2 signals.
// The firmware (src/main.cpp) runs unchanged; Arduino, servo and MQTT are replaced by fakes (test/fakes).
#include <unity.h>

#include "fake_library.h"
#include "../_native/mini/src/main.inc" // verbatim copy of src/main.cpp, see test/pio_prepare.py

// Delivers a message to the firmware like the MQTT broker would.
static void receive(const char *xml) {
	mqttCallback((char *)"rocrail/service/server", (byte *)xml, (unsigned int)strlen(xml));
}

static bool logContains(const char *text) {
	for (const auto &l : fake::logs)
		if (l.find(text) != std::string::npos) return true;
	return false;
}

void setUp() {
	fake::reset();
	for (int i = 0; i < NUM_SERVOS; i++) mattzoServo[i] = MattzoServo(); // forget servo state of the previous test
	for (int i = 0; i < NUM_SENSORS; i++) lastSensorContact_ms[i] = 0;
	setup(); // runs the firmware's own startup code
	fake::published.clear();
}

void tearDown() {}

// ------------------------------------------------------------------ <sw> messages

void test_startup_configures_pins() {
	TEST_ASSERT_EQUAL_INT(INPUT_PULLUP, fake::pins[D1].mode); // sensor 1
	TEST_ASSERT_EQUAL_INT(INPUT_PULLUP, fake::pins[D2].mode); // sensor 2
	TEST_ASSERT_EQUAL_INT(OUTPUT, fake::pins[D5].mode);		  // signal LED
}

void test_switch_straight_moves_servo_to_param1() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_TRUE(mattzoServo[0].servo.attached());
	TEST_ASSERT_EQUAL_INT(D3, mattzoServo[0].servo.pin());
	TEST_ASSERT_EQUAL_INT(70, mattzoServo[0].servo.read());
	TEST_ASSERT_FALSE(mattzoServo[1].servo.attached()); // the other switch is untouched
}

void test_switch_turnout_moves_servo_to_value1() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\" param1=\"70\" value1=\"100\"/>");
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"turnout\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_EQUAL_INT(100, mattzoServo[0].servo.read());
	TEST_ASSERT_EQUAL_INT(1, mattzoServo[0].servo.attachCount()); // attached once, then only written
	TEST_ASSERT_EQUAL_INT(1, mattzoServo[0].servo.writeCount());
}

void test_switch_port2_uses_second_servo() {
	receive("<sw id=\"w2\" addr1=\"4711\" port1=\"2\" cmd=\"turnout\" param1=\"70\" value1=\"100\"/>");
	TEST_ASSERT_TRUE(mattzoServo[1].servo.attached());
	TEST_ASSERT_EQUAL_INT(D4, mattzoServo[1].servo.pin());
	TEST_ASSERT_EQUAL_INT(100, mattzoServo[1].servo.read());
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
}

void test_switch_without_angles_uses_defaults() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\"/>");
	TEST_ASSERT_EQUAL_INT(SWITCHSERVO_MIN, mattzoServo[0].servo.read());
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"turnout\"/>");
	TEST_ASSERT_EQUAL_INT(SWITCHSERVO_MAX, mattzoServo[0].servo.read());
}

void test_switch_angle_out_of_range_falls_back_to_default() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"straight\" param1=\"500\"/>");
	TEST_ASSERT_EQUAL_INT(SWITCHSERVO_MIN, mattzoServo[0].servo.read());
}

void test_switch_for_other_controller_is_ignored() {
	receive("<sw id=\"w1\" addr1=\"9999\" port1=\"1\" cmd=\"straight\"/>");
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
	TEST_ASSERT_FALSE(mattzoServo[1].servo.attached());
}

void test_switch_with_unknown_port_is_ignored() {
	receive("<sw id=\"w9\" addr1=\"4711\" port1=\"99\" cmd=\"straight\"/>");
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
	TEST_ASSERT_FALSE(mattzoServo[1].servo.attached());
	TEST_ASSERT_TRUE(logContains("No switch for rocrail port 99"));
}

void test_switch_with_unknown_command_is_ignored() {
	receive("<sw id=\"w1\" addr1=\"4711\" port1=\"1\" cmd=\"sideways\"/>");
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
}

void test_switch_without_address_is_ignored() {
	receive("<sw id=\"w1\" port1=\"1\" cmd=\"straight\"/>");
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
}

void test_malformed_xml_is_ignored() {
	receive("<sw addr1=\"4711\" port1=");
	receive("");
	receive("no xml at all");
	TEST_ASSERT_FALSE(mattzoServo[0].servo.attached());
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
}

// ------------------------------------------------------------------ sensors

void test_sensor_contact_publishes_feedback_once() {
	fake::setInput(D1, LOW); // sensor 1 triggers on LOW
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING("rocrail/service/client", fake::published[0].first.c_str());
	TEST_ASSERT_EQUAL_STRING("<fb id=\"MLC-MINI-4711-1\" bus=\"4711\" addr=\"1\" state=\"true\"/>",
							 fake::published[0].second.c_str());
	loop(); // contact still there: no second message
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
}

void test_second_sensor_reports_port_2() {
	fake::setInput(D2, LOW);
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING("<fb id=\"MLC-MINI-4711-2\" bus=\"4711\" addr=\"2\" state=\"true\"/>",
							 fake::published[0].second.c_str());
}

void test_sensor_release_is_delayed() {
	fake::setInput(D1, LOW);
	loop();
	fake::published.clear();

	fake::setInput(D1, HIGH); // contact lost
	fake::advance(SENSOR_RELEASE_TICKS_MS / 2);
	loop();
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size()); // too early, could be a flicker

	fake::advance(SENSOR_RELEASE_TICKS_MS);
	loop();
	TEST_ASSERT_EQUAL_INT(1, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING("<fb id=\"MLC-MINI-4711-1\" bus=\"4711\" addr=\"1\" state=\"false\"/>",
							 fake::published[0].second.c_str());
}

void test_sensor_flicker_does_not_release() {
	fake::setInput(D1, LOW);
	loop();
	fake::published.clear();
	for (int i = 0; i < 5; i++) { // contact is lost and regained faster than the release delay
		fake::setInput(D1, HIGH);
		fake::advance(SENSOR_RELEASE_TICKS_MS / 4);
		loop();
		fake::setInput(D1, LOW);
		fake::advance(SENSOR_RELEASE_TICKS_MS / 4);
		loop();
	}
	TEST_ASSERT_EQUAL_INT(0, (int)fake::published.size());
}

void test_reconnect_reports_all_sensor_states() {
	fake::setInput(D2, LOW);
	loop(); // sensor 2 has contact
	fake::published.clear();
	mqttConnected(); // what the firmware does after (re)connecting to the broker
	TEST_ASSERT_EQUAL_INT(2, (int)fake::published.size());
	TEST_ASSERT_EQUAL_STRING("<fb id=\"MLC-MINI-4711-1\" bus=\"4711\" addr=\"1\" state=\"false\"/>",
							 fake::published[0].second.c_str());
	TEST_ASSERT_EQUAL_STRING("<fb id=\"MLC-MINI-4711-2\" bus=\"4711\" addr=\"2\" state=\"true\"/>",
							 fake::published[1].second.c_str());
}

int main(int, char **) {
	UNITY_BEGIN();
	RUN_TEST(test_startup_configures_pins);
	RUN_TEST(test_switch_straight_moves_servo_to_param1);
	RUN_TEST(test_switch_turnout_moves_servo_to_value1);
	RUN_TEST(test_switch_port2_uses_second_servo);
	RUN_TEST(test_switch_without_angles_uses_defaults);
	RUN_TEST(test_switch_angle_out_of_range_falls_back_to_default);
	RUN_TEST(test_switch_for_other_controller_is_ignored);
	RUN_TEST(test_switch_with_unknown_port_is_ignored);
	RUN_TEST(test_switch_with_unknown_command_is_ignored);
	RUN_TEST(test_switch_without_address_is_ignored);
	RUN_TEST(test_malformed_xml_is_ignored);
	RUN_TEST(test_sensor_contact_publishes_feedback_once);
	RUN_TEST(test_second_sensor_reports_port_2);
	RUN_TEST(test_sensor_release_is_delayed);
	RUN_TEST(test_sensor_flicker_does_not_release);
	RUN_TEST(test_reconnect_reports_all_sensor_states);
	return UNITY_END();
}
