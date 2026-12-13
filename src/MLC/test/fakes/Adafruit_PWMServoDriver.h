// Fake of the PCA9685 PWM driver: remembers what the firmware wrote to each of the 16 channels.
#pragma once
#include "Arduino.h"

class Adafruit_PWMServoDriver {
public:
	explicit Adafruit_PWMServoDriver(uint8_t addr = 0x40) : addr_(addr) {}
	void begin() { beginCount_++; }
	void reset() { resetCount_++; }
	void setOscillatorFrequency(uint32_t hz) { oscillator_ = hz; }
	void setPWMFreq(float hz) { pwmFreq_ = hz; }
	uint8_t setPWM(uint8_t channel, uint16_t on, uint16_t off) {
		on_[channel] = on;
		off_[channel] = off;
		writes_[channel]++;
		return 0;
	}
	// test helpers (-1 = channel never written)
	uint8_t address() const { return addr_; }
	int beginCount() const { return beginCount_; }
	int resetCount() const { return resetCount_; }
	uint32_t oscillator() const { return oscillator_; }
	float pwmFreq() const { return pwmFreq_; }
	int on(int channel) const { return on_[channel]; }
	int off(int channel) const { return off_[channel]; }
	int writes(int channel) const { return writes_[channel]; }

private:
	uint8_t addr_;
	int beginCount_ = 0, resetCount_ = 0;
	uint32_t oscillator_ = 0;
	float pwmFreq_ = 0;
	int on_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	int off_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
	int writes_[16] = {};
};
