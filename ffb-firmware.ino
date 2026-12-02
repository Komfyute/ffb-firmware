// FFB steering wheel for FFB Game (scripts/arduino_link.gd): a Cytron MD20A
// motor driver and three AS5600 magnetic angle sensors read on their analog
// OUT pins. All AS5600 share one fixed I2C address, so without a multiplexer
// only their analog outputs can be read side by side.
//
// Binary frames (protocol.h):
//   sends    STATE  steering counts, throttle, brake every REPORT_INTERVAL_US
//   receives FORCE  motor command, positive = clockwise
//            CENTER the current wheel position becomes centre
// The motor stops when no FORCE frame arrives for COMMAND_TIMEOUT_MS.
//
// Wiring:
//   MD20A PWM -> D3, DIR -> D4, GND -> GND
//   AS5600 OUT: steering -> A0, throttle -> A1, brake -> A2
//   Each AS5600: VCC 5 V, GND, and its DIR pin tied to GND or VCC (it sets
//   which way the angle grows; it must not float).
// The AS5600 default output mode is analog, 0 V to VCC over one turn, so
// analogRead gives 1024 counts per sensor turn.
//
// MD20A: PWM low = brake (MA, MB low), PWM high with DIR low = MA high, MB
// low; with DIR high = MA low, MB high.

#include "protocol.h"

const uint8_t MOTOR_PWM = 3;
const uint8_t MOTOR_DIR = 4;
// Flip if the wheel turns against the game's force (or swap MA and MB).
const bool MOTOR_INVERT = false;

const uint8_t STEERING_PIN = A0;
const uint8_t THROTTLE_PIN = A1;
const uint8_t BRAKE_PIN = A2;
// Added to a pedal reading (modulo one turn) so that the pedal's travel does
// not cross the sensor's zero, where the reading jumps from 1023 to 0.
const int THROTTLE_OFFSET = 0;
const int BRAKE_OFFSET = 0;

const int COUNTS_PER_TURN = 1024;
// The steering angle is read once per report. A change larger than this
// (other than across zero) is a bad sample, for example one taken while the
// output swings between 0 V and VCC at the zero crossing; it is skipped,
// unless MAX_SKIPS samples in a row disagree, then the new angle is taken.
const int MAX_STEP = 64;
const uint8_t MAX_SKIPS = 3;

// 1 Mbit/s is exact on a 16 MHz AVR (0 % baud error). The game must use the
// same rate (ArduinoLink.baud_rate). Native USB boards ignore it.
const unsigned long BAUD_RATE = 1000000;
const unsigned long REPORT_INTERVAL_US = 1000;
const unsigned long COMMAND_TIMEOUT_MS = 200;

long steeringCounts = 0;  // unwrapped over any number of turns
long centreOffset = 0;
int lastSteeringRaw = 0;
uint8_t skipped = 0;
unsigned long lastReportUs = 0;
unsigned long lastCommandMs = 0;
uint8_t lastSequence = 0;
FfbParser parser = {{0}, 0};

// command: -32767..32767, positive = clockwise.
void setMotor(long command) {
  command = constrain(command, -32767L, 32767L);
  if (MOTOR_INVERT) {
    command = -command;
  }
  if (command == 0) {
    analogWrite(MOTOR_PWM, 0);
    return;
  }
  digitalWrite(MOTOR_DIR, command > 0 ? HIGH : LOW);
  long magnitude = command > 0 ? command : -command;
  analogWrite(MOTOR_PWM, (int)map(magnitude, 0, 32767L, 0, 255));
}

// Follows the steering sensor across turns: a step of more than half a turn
// between two readings is taken as a crossing of the sensor's zero.
void updateSteering() {
  int raw = analogRead(STEERING_PIN);
  int delta = raw - lastSteeringRaw;
  if (delta > COUNTS_PER_TURN / 2) {
    delta -= COUNTS_PER_TURN;
  } else if (delta < -COUNTS_PER_TURN / 2) {
    delta += COUNTS_PER_TURN;
  }
  if ((delta > MAX_STEP || delta < -MAX_STEP) && skipped < MAX_SKIPS) {
    skipped++;
    return;
  }
  skipped = 0;
  steeringCounts += delta;
  lastSteeringRaw = raw;
}

uint16_t readPedal(uint8_t pin, int offset) {
  return (uint16_t)((analogRead(pin) + offset) % COUNTS_PER_TURN);
}

void handleFrame(uint8_t type) {
  if (type == FFB_FORCE) {
    lastSequence = ffb_force_sequence(parser.buffer);
    setMotor(ffb_force_value(parser.buffer));
    lastCommandMs = millis();
  } else if (type == FFB_CENTER) {
    centreOffset = steeringCounts;
  }
}

void setup() {
  pinMode(MOTOR_PWM, OUTPUT);
  pinMode(MOTOR_DIR, OUTPUT);
  setMotor(0);
  // The wheel position at power-up is the centre until the game sends CENTER.
  lastSteeringRaw = analogRead(STEERING_PIN);
  Serial.begin(BAUD_RATE);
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
    updateSteering();
    uint8_t frame[FFB_STATE_SIZE];
    ffb_encode_state(frame, steeringCounts - centreOffset, readPedal(THROTTLE_PIN, THROTTLE_OFFSET),
                     readPedal(BRAKE_PIN, BRAKE_OFFSET), 0, lastSequence);
    // Skip a report rather than wait when nobody is reading the port, so the
    // loop keeps serving the motor watchdog.
    if (Serial.availableForWrite() >= FFB_STATE_SIZE) {
      Serial.write(frame, FFB_STATE_SIZE);
    }
  }
}
