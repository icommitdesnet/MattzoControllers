// Fake of the MCP23017 I/O expander (16 pins). Tests steer inputs with setInput() and read outputs with out().
#pragma once
#include "Arduino.h"

class Adafruit_MCP23017 {
public:
	void begin(uint8_t addr = 0) { addr_ = addr; begun_ = true; }
	void pinMode(uint8_t pin, uint8_t mode) { mode_[pin] = mode; }
	void pullUp(uint8_t pin, uint8_t value) { pullup_[pin] = value; }
	void digitalWrite(uint8_t pin, uint8_t value) { out_[pin] = value; writes_[pin]++; }
	uint8_t digitalRead(uint8_t pin) {
		if (in_[pin] != -1) return in_[pin];
		return pullup_[pin] ? HIGH : LOW; // an open input reads HIGH when the pull-up is on
	}
	// test helpers
	bool begun() const { return begun_; }
	int address() const { return addr_; }
	int mode(int pin) const { return mode_[pin]; }	 // -1 = never configured
	int pullup(int pin) const { return pullup_[pin]; }
	int out(int pin) const { return out_[pin]; }	 // -1 = never written
	int writes(int pin) const { return writes_[pin]; }
	void setInput(int pin, int level) { in_[pin] = level; }

private:
	int addr_ = -1;
	bool begun_ = false;
	int mode_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	int pullup_[16] = {};
	int out_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	int in_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	int writes_[16] = {};
};
