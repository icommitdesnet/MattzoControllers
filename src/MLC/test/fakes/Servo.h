// Fake of the ESP8266 Servo library: remembers what the firmware did with it.
#pragma once
#include "Arduino.h"

#define DEFAULT_MIN_PULSE_WIDTH 544 // same values as the ESP8266 Servo library
#define DEFAULT_MAX_PULSE_WIDTH 2400

class Servo {
public:
	uint8_t attach(int pin, int = 544, int = 2400, int value = 90) {
		pin_ = pin; attached_ = true; angle_ = value; attachCount_++;
		return 1;
	}
	void detach() { attached_ = false; detachCount_++; }
	void write(int angle) { angle_ = angle; writeCount_++; }
	void writeMicroseconds(int) {}
	int read() const { return angle_; }
	bool attached() const { return attached_; }
	// test helpers
	int pin() const { return pin_; }
	int attachCount() const { return attachCount_; }
	int writeCount() const { return writeCount_; }
	int detachCount() const { return detachCount_; }

private:
	int pin_ = -1, angle_ = -1, attachCount_ = 0, writeCount_ = 0, detachCount_ = 0;
	bool attached_ = false;
};
