// Minimal fake of the Arduino core for running the MLC firmware on a PC (native unit tests).
// Everything the tests need to look at or steer lives in namespace `fake`.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

typedef bool boolean;
typedef uint8_t byte;

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

// NodeMCU pin names, same values as on the ESP8266 Arduino core
static const uint8_t D0 = 16, D1 = 5, D2 = 4, D3 = 0, D4 = 2, D5 = 14, D6 = 12, D7 = 13, D8 = 15;

// ---------------------------------------------------------------- String
class String {
public:
	String() : set_(false) {}
	String(const char *s) : s_(s ? s : ""), set_(s != nullptr) {}
	String(const std::string &s) : s_(s) {}
	String(char c) : s_(1, c) {}
	String(int v) : s_(std::to_string(v)) {}
	String(unsigned v) : s_(std::to_string(v)) {}
	String(long v) : s_(std::to_string(v)) {}
	String(unsigned long v) : s_(std::to_string(v)) {}
	String(double v, int decimals = 2) {
		char buf[64];
		snprintf(buf, sizeof buf, "%.*f", decimals, v);
		s_ = buf;
	}
	explicit operator bool() const { return set_; } // like Arduino: true once the String holds a buffer, even an empty one
	unsigned length() const { return (unsigned)s_.size(); }
	const char *c_str() const { return s_.c_str(); }
	int toInt() const { return atoi(s_.c_str()); }
	void toCharArray(char *buf, unsigned len, unsigned index = 0) const {
		if (!len) return;
		strncpy(buf, s_.c_str() + index, len - 1);
		buf[len - 1] = 0;
	}
	String &operator+=(const String &o) { s_ += o.s_; return *this; }
	bool operator==(const String &o) const { return s_ == o.s_; }
	bool operator==(const char *o) const { return s_ == o; }
	bool operator!=(const char *o) const { return s_ != o; }
	friend String operator+(const String &a, const String &b) { return String(a.s_ + b.s_); }

private:
	std::string s_;
	bool set_ = true;
};

// ---------------------------------------------------------------- test-visible state
namespace fake {
struct Pin {
	int mode = -1;	 // last pinMode() argument, -1 = never configured
	int out = -1;	 // last digitalWrite() level, -1 = never written
	int analog = -1; // last analogWrite() value
	int in = -1;	 // level a test wants digitalRead() to return, -1 = not set
	int writes = 0;	 // number of digitalWrite() calls
};
inline unsigned long now_ms = 10000; // start away from 0 so "last action = 0" is never confused with "now"
inline Pin pins[64];
inline std::vector<std::pair<std::string, std::string>> published; // (topic, payload) of mqttClient.publish()
inline std::vector<std::string> logs;							   // everything passed to mcLog()/mcLog2()

inline void reset() {
	now_ms = 10000;
	for (auto &p : pins) p = Pin();
	published.clear();
	logs.clear();
}
inline void advance(unsigned long ms) { now_ms += ms; }
inline void setInput(int pin, int level) { pins[pin].in = level; } // what digitalRead(pin) returns
} // namespace fake

// ---------------------------------------------------------------- Arduino API
inline unsigned long millis() { return fake::now_ms; }
inline void delay(unsigned long ms) { fake::now_ms += ms; }
inline void yield() {}
inline void pinMode(uint8_t pin, uint8_t mode) { fake::pins[pin].mode = mode; }
inline void digitalWrite(uint8_t pin, uint8_t level) {
	fake::pins[pin].out = level;
	fake::pins[pin].writes++;
}
inline int digitalRead(uint8_t pin) {
	auto &p = fake::pins[pin];
	if (p.in != -1) return p.in;
	if (p.mode == INPUT_PULLUP) return HIGH;
	return p.out == -1 ? LOW : p.out;
}
inline void analogWrite(uint8_t pin, int value) { fake::pins[pin].analog = value; }
inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
	return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
template <class A, class B> inline auto min(A a, B b) -> typename std::common_type<A, B>::type { return b < a ? b : a; }
template <class A, class B> inline auto max(A a, B b) -> typename std::common_type<A, B>::type { return a < b ? b : a; }
template <class T, class L, class H> inline T constrain(T x, L lo, H hi) { return x < lo ? lo : (x > hi ? hi : x); }

struct FakeSerial {
	void begin(long) {}
	void print(const String &) {}
	void println(const String &) {}
	void println() {}
};
inline FakeSerial Serial;
