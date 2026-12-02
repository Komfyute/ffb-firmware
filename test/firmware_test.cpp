// Host test of the protocol and the sketch logic. Build and run from test/:
//   MSVC: cl /nologo /EHsc /W4 firmware_test.cpp && firmware_test.exe
//   GCC:  g++ -Wall -Wextra -o firmware_test firmware_test.cpp && ./firmware_test
// The byte vectors are the same ones tests/vehicle_tests.gd checks in the game.
#define _CRT_SECURE_NO_WARNINGS
#define __AVR_ATmega328P__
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

  // Sketch, built as for an Uno/Nano (Timer1 at 20 kHz).
  setup();
  CHECK(ICR1 == 799);
  CHECK(TCCR1A == _BV(WGM11));
  CHECK(TCCR1B == (_BV(WGM13) | _BV(WGM12) | _BV(CS10)));
  CHECK((TCCR1A & _BV(COM1A1)) == 0 && stub_digital[MOTOR_PWM] == LOW);

  // Half power clockwise: DIR low, duty 400 of 800.
  stub_millis = 1000;
  send(hex("A502070040FD"));
  loop();
  CHECK(stub_digital[MOTOR_DIR] == LOW);
  CHECK(OCR1A == 400);
  CHECK((TCCR1A & _BV(COM1A1)) != 0);

  // A frame with a broken CRC changes nothing.
  send(hex("A502080000FF"));
  loop();
  CHECK(OCR1A == 400 && stub_digital[MOTOR_DIR] == LOW);

  // Full counter-clockwise: DIR high, full duty.
  send(hex("A502C801806C"));
  loop();
  CHECK(stub_digital[MOTOR_DIR] == HIGH);
  CHECK(OCR1A == 799);

  // Small commands still move the duty (1 step is 41 counts).
  setMotor(41);
  CHECK(OCR1A == 1);

  // Zero force: PWM pin held low (MD20A brake), timer output off.
  setMotor(0);
  CHECK((TCCR1A & _BV(COM1A1)) == 0 && stub_digital[MOTOR_PWM] == LOW);

  // CENTER is accepted and ignored; nothing is sent back.
  send(hex("A502070040FD"));
  send(hex("A50309"));
  loop();
  CHECK(OCR1A == 400);
  CHECK(Serial.tx.empty());

  // Watchdog: 200 ms without FORCE frames stops the motor.
  stub_millis += COMMAND_TIMEOUT_MS + 1;
  loop();
  CHECK((TCCR1A & _BV(COM1A1)) == 0 && stub_digital[MOTOR_PWM] == LOW);

  if (failures == 0) {
    printf("all firmware tests passed\n");
  }
  return failures == 0 ? 0 : 1;
}
