// FFB steering wheel motor for FFB Game (scripts/arduino_link.gd) with a
// Cytron MD20A motor driver.
//
// Receives binary frames (protocol.h):
//   FORCE  motor command, positive = clockwise
//   CENTER ignored for now (no encoder)
// No STATE frames are sent for now. Without them the game keeps keyboard
// steering and still sends a FORCE frame every physics tick.
// The motor stops when no FORCE frame arrives for COMMAND_TIMEOUT_MS.
//
// Wiring (MD20A in sign-magnitude mode):
//   MD20A PWM -> D9 (Timer1 OC1A: 20 kHz on Uno/Nano)
//   MD20A DIR -> D8
//   MD20A GND -> Arduino GND
// MD20A truth table: PWM low = brake (MA, MB low), PWM high with DIR low =
// MA high, MB low; with DIR high = MA low, MB high.
// If the wheel turns the wrong way, set MOTOR_INVERT (or swap MA and MB).

#include "protocol.h"

const uint8_t MOTOR_PWM = 9;
const uint8_t MOTOR_DIR = 8;
const bool MOTOR_INVERT = false;

// 1 Mbit/s is exact on a 16 MHz AVR (0 % baud error). The game must use the
// same rate (ArduinoLink.baud_rate). Native USB boards ignore it.
const unsigned long BAUD_RATE = 1000000;
const unsigned long COMMAND_TIMEOUT_MS = 200;

#if defined(__AVR_ATmega328P__)
// Timer1 fast PWM, mode 14 (TOP = ICR1): 16 MHz / 800 = 20 kHz, the MD20A
// maximum and above hearing. analogWrite would give 490 Hz on D9, which
// whines and steps the torque.
const uint16_t PWM_TOP = F_CPU / 20000UL - 1;
#else
const uint16_t PWM_TOP = 255;  // other boards: analogWrite
#endif

unsigned long lastCommandMs = 0;
FfbParser parser = {{0}, 0};

void writeDuty(uint16_t duty) {
#if defined(__AVR_ATmega328P__)
  if (duty == 0) {
    // OCR1A = 0 would still leave a one-clock pulse every period.
    TCCR1A &= (uint8_t)~_BV(COM1A1);
    digitalWrite(MOTOR_PWM, LOW);
  } else {
    OCR1A = duty;
    TCCR1A |= _BV(COM1A1);
  }
#else
  analogWrite(MOTOR_PWM, duty);
#endif
}

// command: -32767..32767, positive = clockwise.
void setMotor(long command) {
  command = constrain(command, -32767L, 32767L);
  if (MOTOR_INVERT) {
    command = -command;
  }
  digitalWrite(MOTOR_DIR, command < 0 ? HIGH : LOW);
  long magnitude = command < 0 ? -command : command;
  writeDuty((uint16_t)((magnitude * PWM_TOP + 16383L) / 32767L));
}

void setup() {
  pinMode(MOTOR_PWM, OUTPUT);
  pinMode(MOTOR_DIR, OUTPUT);
  digitalWrite(MOTOR_PWM, LOW);
#if defined(__AVR_ATmega328P__)
  TCCR1A = _BV(WGM11);
  TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS10);  // no prescaler
  ICR1 = PWM_TOP;
#endif
  setMotor(0);
  Serial.begin(BAUD_RATE);
}

void loop() {
  while (Serial.available() > 0) {
    if (ffb_parse_byte(&parser, (uint8_t)Serial.read()) == FFB_FORCE) {
      setMotor(ffb_force_value(parser.buffer));
      lastCommandMs = millis();
    }
  }

  // Safety: no commands from the game, no motor torque.
  if (millis() - lastCommandMs > COMMAND_TIMEOUT_MS) {
    setMotor(0);
  }
}
