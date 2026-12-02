// Just enough of the Arduino API to build ffb-firmware.ino on a PC and drive
// it from firmware_test.cpp. Time, pins and the serial port are plain globals.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

enum { LOW = 0, HIGH = 1, OUTPUT = 1 };

unsigned long stub_millis = 0;
int stub_digital[20] = {0};
int stub_pwm[20] = {0};

#define constrain(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t pin, int value) { stub_digital[pin] = value; }
inline int digitalRead(uint8_t pin) { return stub_digital[pin]; }
inline void analogWrite(uint8_t pin, int value) { stub_pwm[pin] = value; }
inline unsigned long millis() { return stub_millis; }

// ATmega328P Timer1 registers, so the 20 kHz PWM code builds and can be checked.
#define F_CPU 16000000UL
#define _BV(bit) (1 << (bit))
enum { WGM10 = 0, WGM11 = 1, COM1B0 = 4, COM1B1 = 5, COM1A0 = 6, COM1A1 = 7 };
enum { CS10 = 0, CS11 = 1, CS12 = 2, WGM12 = 3, WGM13 = 4 };
uint8_t TCCR1A = 0;
uint8_t TCCR1B = 0;
uint16_t ICR1 = 0;
uint16_t OCR1A = 0;

struct StubSerial {
  std::vector<uint8_t> rx;  // bytes waiting for the sketch to read
  std::vector<uint8_t> tx;  // bytes the sketch wrote
  void begin(unsigned long) {}
  int available() { return (int)rx.size(); }
  int read() {
    int byte = rx.front();
    rx.erase(rx.begin());
    return byte;
  }
  size_t write(const uint8_t *data, size_t length) {
    tx.insert(tx.end(), data, data + length);
    return length;
  }
};
StubSerial Serial;
