// FFB steering wheel and pedals for FFB Game (scripts/arduino_link.gd).
//
// Binary frames, see protocol.h:
//   sends    STATE  (encoder, pedals, buttons) every REPORT_INTERVAL_US
//   receives FORCE  motor command, positive = clockwise
//            CENTER current wheel position becomes centre
// The motor is switched off when no FORCE frame arrives for COMMAND_TIMEOUT_MS.
//
// Default wiring (change the pins below to match the build):
//   Quadrature encoder A/B  -> D2, D3 (interrupt pins on Uno/Nano)
//   Throttle / brake pots   -> A0, A1
//   Button (forward/reverse)-> D4 to GND (internal pull-up)
//   BTS7960 motor driver    -> RPWM D5, LPWM D6, R_EN and L_EN D7
// Without an encoder, define STEERING_POT and wire a potentiometer to A2.

#include "protocol.h"

// #define STEERING_POT
const uint8_t ENCODER_A = 2;
const uint8_t ENCODER_B = 3;
const uint8_t STEERING_POT_PIN = A2;
const uint8_t THROTTLE_PIN = A0;
const uint8_t BRAKE_PIN = A1;
const uint8_t BUTTON_PIN = 4;
const uint8_t MOTOR_RPWM = 5;
const uint8_t MOTOR_LPWM = 6;
const uint8_t MOTOR_ENABLE = 7;

// 1 Mbit/s is exact on a 16 MHz AVR (0 % baud error). The game must use the
// same rate (ArduinoLink.baud_rate). Native USB boards ignore it.
const unsigned long BAUD_RATE = 1000000;
const unsigned long REPORT_INTERVAL_US = 1000;
const unsigned long COMMAND_TIMEOUT_MS = 200;
const int MAX_PWM = 255;

volatile long encoderCount = 0;
long centreOffset = 0;
unsigned long lastReportUs = 0;
unsigned long lastCommandMs = 0;
uint8_t lastSequence = 0;
FfbParser parser = {{0}, 0};

#ifndef STEERING_POT
// Full quadrature decoding: every edge of A and B counts, so a 600-pulse
// encoder gives 2400 counts per turn.
void onEncoderEdge() {
  static uint8_t previous = 0;
  static const int8_t table[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t state = (uint8_t)((digitalRead(ENCODER_A) << 1) | digitalRead(ENCODER_B));
  encoderCount += table[(previous << 2) | state];
  previous = state;
}
#endif

void setMotor(int command) {
  command = constrain(command, -MAX_PWM, MAX_PWM);
  if (command >= 0) {
    analogWrite(MOTOR_LPWM, 0);
    analogWrite(MOTOR_RPWM, command);
  } else {
    analogWrite(MOTOR_RPWM, 0);
    analogWrite(MOTOR_LPWM, -command);
  }
}

long steeringCounts() {
#ifdef STEERING_POT
  return analogRead(STEERING_POT_PIN) - 512 - centreOffset;
#else
  noInterrupts();
  long count = encoderCount;
  interrupts();
  return count - centreOffset;
#endif
}

void handleFrame(uint8_t type) {
  if (type == FFB_FORCE) {
    lastSequence = ffb_force_sequence(parser.buffer);
    setMotor((int)((long)ffb_force_value(parser.buffer) * MAX_PWM / 32767));
    lastCommandMs = millis();
  } else if (type == FFB_CENTER) {
    centreOffset += steeringCounts();
  }
}

void setup() {
  Serial.begin(BAUD_RATE);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(MOTOR_RPWM, OUTPUT);
  pinMode(MOTOR_LPWM, OUTPUT);
  pinMode(MOTOR_ENABLE, OUTPUT);
  digitalWrite(MOTOR_ENABLE, HIGH);
  setMotor(0);
#ifndef STEERING_POT
  pinMode(ENCODER_A, INPUT_PULLUP);
  pinMode(ENCODER_B, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENCODER_A), onEncoderEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENCODER_B), onEncoderEdge, CHANGE);
#endif
}

void loop() {
  while (Serial.available() > 0) {
    uint8_t type = ffb_parse_byte(&parser, (uint8_t)Serial.read());
    if (type != 0) {
      handleFrame(type);
    }
  }

  // Safety: no commands from the game, no motor torque.
  if (millis() - lastCommandMs > COMMAND_TIMEOUT_MS) {
    setMotor(0);
  }

  unsigned long now = micros();
  if (now - lastReportUs >= REPORT_INTERVAL_US) {
    lastReportUs = now;
    uint8_t buttons = digitalRead(BUTTON_PIN) == LOW ? 1 : 0;
    uint8_t frame[FFB_STATE_SIZE];
    ffb_encode_state(frame, steeringCounts(), (uint16_t)analogRead(THROTTLE_PIN),
                     (uint16_t)analogRead(BRAKE_PIN), buttons, lastSequence);
    // Skip a report rather than wait when nobody is reading the port, so the
    // loop keeps serving the motor watchdog.
    if (Serial.availableForWrite() >= FFB_STATE_SIZE) {
      Serial.write(frame, FFB_STATE_SIZE);
    }
  }
}
