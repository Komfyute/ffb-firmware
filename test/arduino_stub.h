// Just enough of the Arduino API to build ffb-firmware.ino on a PC and drive
// it from firmware_test.cpp. Time, pins and the serial port are plain globals.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

enum { LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2, CHANGE = 1 };
enum { A0 = 14, A1 = 15, A2 = 16 };

unsigned long stub_millis = 0;
unsigned long stub_micros = 0;
int stub_analog[20] = {0};
int stub_digital[20] = {0};
int stub_pwm[20] = {0};

#define constrain(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t pin, uint8_t value) { stub_digital[pin] = value; }
inline int digitalRead(uint8_t pin) { return stub_digital[pin]; }
inline int analogRead(uint8_t pin) { return stub_analog[pin]; }
inline void analogWrite(uint8_t pin, int value) { stub_pwm[pin] = value; }
inline unsigned long millis() { return stub_millis; }
inline unsigned long micros() { return stub_micros; }
inline void noInterrupts() {}
inline void interrupts() {}
inline int digitalPinToInterrupt(uint8_t pin) { return pin; }
inline void attachInterrupt(int, void (*)(), int) {}

struct StubSerial {
  std::vector<uint8_t> rx;  // bytes waiting for the sketch to read
  std::vector<uint8_t> tx;  // bytes the sketch wrote
  int free_space = 64;
  void begin(unsigned long) {}
  int available() { return (int)rx.size(); }
  int read() {
    int byte = rx.front();
    rx.erase(rx.begin());
    return byte;
  }
  int availableForWrite() { return free_space; }
  size_t write(const uint8_t *data, size_t length) {
    tx.insert(tx.end(), data, data + length);
    return length;
  }
};
StubSerial Serial;
