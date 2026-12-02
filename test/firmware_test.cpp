// Host test of the protocol and the sketch logic. Build and run from test/:
//   MSVC: cl /nologo /EHsc /W4 firmware_test.cpp && firmware_test.exe
//   GCC:  g++ -Wall -Wextra -o firmware_test firmware_test.cpp && ./firmware_test
// The byte vectors are the same ones tests/vehicle_tests.gd checks in the game.
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include "arduino_stub.h"
#include "../ffb-firmware.ino"

static int failures = 0;
#define CHECK(condition)                                         \
  do {                                                           \
    if (!(condition)) {                                          \
      printf("FAIL line %d: %s\n", __LINE__, #condition);        \
      failures++;                                                \
    }                                                            \
  } while (0)

static std::vector<uint8_t> hex(const char *text) {
  std::vector<uint8_t> bytes;
  for (size_t i = 0; text[i] && text[i + 1]; i += 2) {
    unsigned value = 0;
    sscanf(text + i, "%2x", &value);
    bytes.push_back((uint8_t)value);
  }
  return bytes;
}

static void send(const std::vector<uint8_t> &bytes) {
  Serial.rx.insert(Serial.rx.end(), bytes.begin(), bytes.end());
}

int main() {
  // CRC-8/SMBUS check value.
  CHECK(ffb_crc8((const uint8_t *)"123456789", 9) == 0xF4);

  // STATE encoding.
  uint8_t frame[FFB_STATE_SIZE];
  ffb_encode_state(frame, 1200, 500, 100, 1, 7);
  CHECK(std::vector<uint8_t>(frame, frame + FFB_STATE_SIZE) == hex("A501B0040000F4016400010735"));
  ffb_encode_state(frame, -3000, 1023, 0, 0, 255);
  CHECK(std::vector<uint8_t>(frame, frame + FFB_STATE_SIZE) == hex("A50148F4FFFFFF03000000FF30"));

  // Parser: noise, a frame with a broken crc, then a good frame.
  FfbParser p = {{0}, 0};
  std::vector<uint8_t> stream = hex("00A5FF13A502070041FDA502070040FD");
  int frames = 0;
  for (uint8_t byte : stream) {
    uint8_t type = ffb_parse_byte(&p, byte);
    if (type != 0) {
      frames++;
      CHECK(type == FFB_FORCE);
      CHECK(ffb_force_sequence(p.buffer) == 7);
      CHECK(ffb_force_value(p.buffer) == 16384);
    }
  }
  CHECK(frames == 1);
  frames = 0;
  for (uint8_t byte : hex("A502C801806CA50309")) {
    uint8_t type = ffb_parse_byte(&p, byte);
    if (type == FFB_FORCE) {
      CHECK(ffb_force_value(p.buffer) == -32767);
      frames++;
    } else if (type == FFB_CENTER) {
      frames++;
    }
  }
  CHECK(frames == 2);

  // Sketch: a FORCE frame drives the motor clockwise at half power.
  setup();
  stub_millis = 1000;
  stub_micros = 1000000;
  send(hex("A502070040FD"));
  loop();
  CHECK(stub_pwm[MOTOR_RPWM] == 127);
  CHECK(stub_pwm[MOTOR_LPWM] == 0);

  // The next report carries the inputs and echoes sequence 7.
  encoderCount = 1200;
  stub_analog[THROTTLE_PIN] = 500;
  stub_analog[BRAKE_PIN] = 100;
  stub_digital[BUTTON_PIN] = LOW;
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US;
  loop();
  CHECK(Serial.tx == hex("A501B0040000F4016400010735"));

  // No new report before the interval has passed.
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US / 2;
  loop();
  CHECK(Serial.tx.empty());

  // A full transmit buffer skips the report instead of blocking.
  Serial.free_space = 5;
  stub_micros += REPORT_INTERVAL_US;
  loop();
  CHECK(Serial.tx.empty());
  Serial.free_space = 64;

  // Full counter-clockwise command.
  send(hex("A502C801806C"));
  loop();
  CHECK(stub_pwm[MOTOR_RPWM] == 0);
  CHECK(stub_pwm[MOTOR_LPWM] == 255);
  CHECK(lastSequence == 200);

  // CENTER: the current position becomes zero.
  send(hex("A50309"));
  loop();
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US;
  loop();
  CHECK(Serial.tx.size() == FFB_STATE_SIZE);
  if (Serial.tx.size() == FFB_STATE_SIZE) {
    CHECK(Serial.tx[2] == 0 && Serial.tx[3] == 0 && Serial.tx[4] == 0 && Serial.tx[5] == 0);
  }

  // Watchdog: 200 ms without FORCE frames stops the motor.
  stub_millis += COMMAND_TIMEOUT_MS + 1;
  loop();
  CHECK(stub_pwm[MOTOR_RPWM] == 0 && stub_pwm[MOTOR_LPWM] == 0);

  if (failures == 0) {
    printf("all firmware tests passed\n");
  }
  return failures == 0 ? 0 : 1;
}
