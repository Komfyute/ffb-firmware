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

// Runs one report interval and returns the steering counts of the STATE sent.
static long report() {
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US;
  loop();
  if (Serial.tx.size() != FFB_STATE_SIZE) {
    return -999999;
  }
  return (long)((uint32_t)Serial.tx[2] | ((uint32_t)Serial.tx[3] << 8) | ((uint32_t)Serial.tx[4] << 16) |
                ((uint32_t)Serial.tx[5] << 24));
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

  // Sketch.
  stub_analog[STEERING_PIN] = 1000;
  stub_analog[THROTTLE_PIN] = 500;
  stub_analog[BRAKE_PIN] = 100;
  setup();
  CHECK(stub_pwm[MOTOR_PWM] == 0);

  // Half power clockwise (DIR high, PWM 127); the next report echoes sequence 7.
  stub_millis = 1000;
  send(hex("A502070040FD"));
  loop();
  CHECK(stub_digital[MOTOR_DIR] == HIGH);
  CHECK(stub_pwm[MOTOR_PWM] == 127);
  CHECK(report() == 0);
  CHECK(Serial.tx.size() == FFB_STATE_SIZE);
  if (Serial.tx.size() == FFB_STATE_SIZE) {
    CHECK(Serial.tx[0] == 0xA5 && Serial.tx[1] == FFB_STATE);
    CHECK(Serial.tx[6] == (500 & 0xFF) && Serial.tx[7] == (500 >> 8));
    CHECK(Serial.tx[8] == 100 && Serial.tx[9] == 0);
    CHECK(Serial.tx[11] == 7);
    CHECK(ffb_crc8(&Serial.tx[1], FFB_STATE_SIZE - 2) == Serial.tx[FFB_STATE_SIZE - 1]);
  }

  // No new report before the interval has passed.
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US / 2;
  loop();
  CHECK(Serial.tx.empty());
  stub_micros += REPORT_INTERVAL_US / 2;

  // Steering across the sensor's zero, both ways: 1000 -> 1010 -> 20 is +34.
  stub_analog[STEERING_PIN] = 1010;
  CHECK(report() == 10);
  stub_analog[STEERING_PIN] = 20;
  CHECK(report() == 44);
  stub_analog[STEERING_PIN] = 1000;
  CHECK(report() == 0);

  // Several turns at 50 counts per report: 1500 counts is about 1.5 turns.
  const long expected = 1500;
  for (int i = 0; i < 30; i++) {
    stub_analog[STEERING_PIN] = (stub_analog[STEERING_PIN] + 50) % 1024;
    report();
  }
  CHECK(report() == expected);

  // One bad sample (a jump of 300) is skipped; the next good one is used.
  int good = stub_analog[STEERING_PIN];
  stub_analog[STEERING_PIN] = (good + 300) % 1024;
  CHECK(report() == expected);
  stub_analog[STEERING_PIN] = (good + 5) % 1024;
  CHECK(report() == expected + 5);

  // A jump that stays is taken after MAX_SKIPS skipped samples.
  good = stub_analog[STEERING_PIN];
  stub_analog[STEERING_PIN] = (good + 300) % 1024;
  for (int i = 0; i < MAX_SKIPS; i++) {
    CHECK(report() == expected + 5);
  }
  CHECK(report() == expected + 305);

  // CENTER: the current position becomes zero.
  send(hex("A50309"));
  loop();
  CHECK(report() == 0);

  // Pedal offset moves the reading round the turn.
  stub_analog[THROTTLE_PIN] = 900;
  CHECK(readPedal(THROTTLE_PIN, 300) == 176);

  // A full transmit buffer skips the report instead of blocking.
  Serial.free_space = 5;
  Serial.tx.clear();
  stub_micros += REPORT_INTERVAL_US;
  loop();
  CHECK(Serial.tx.empty());
  Serial.free_space = 64;

  // A frame with a broken CRC changes nothing.
  send(hex("A502080000FF"));
  loop();
  CHECK(stub_pwm[MOTOR_PWM] == 127 && stub_digital[MOTOR_DIR] == HIGH);

  // Full counter-clockwise: DIR low, PWM 255.
  send(hex("A502C801806C"));
  loop();
  CHECK(stub_digital[MOTOR_DIR] == LOW);
  CHECK(stub_pwm[MOTOR_PWM] == 255);
  CHECK(lastSequence == 200);

  // Zero force: PWM 0 (MD20A brake).
  setMotor(0);
  CHECK(stub_pwm[MOTOR_PWM] == 0);

  // Watchdog: 200 ms without FORCE frames stops the motor.
  send(hex("A502070040FD"));
  loop();
  CHECK(stub_pwm[MOTOR_PWM] == 127);
  stub_millis += COMMAND_TIMEOUT_MS + 1;
  loop();
  CHECK(stub_pwm[MOTOR_PWM] == 0);

  if (failures == 0) {
    printf("all firmware tests passed\n");
  }
  return failures == 0 ? 0 : 1;
}
