#include <stdint.h>

const uint8_t MOTOR_PWM = 3;
const uint8_t MOTOR_DIR = 4;

const uint8_t STEERING_PIN = A0;
const uint8_t THROTTLE_PIN = A1;
const uint8_t BRAKE_PIN = A3;
const uint8_t SHIFT_UP_PIN = 5;
const uint8_t SHIFT_DOWN_PIN = 6;

const unsigned long BAUD_RATE = 1000000;
const unsigned long REPORT_INTERVAL_US = 1000;
const unsigned long COMMAND_TIMEOUT_MS = 200;

unsigned long lastReportUs = 0;
unsigned long lastCommandMs = 0;
uint8_t buffer[8];
uint8_t length = 0;

void setMotor(long command) {
  command = constrain(command, -32767L, 32767L);
  if (command == 0) {
    analogWrite(MOTOR_PWM, 0);
    return;
  }

  digitalWrite(MOTOR_DIR, command > 0 ? HIGH : LOW);
  long magnitude = command > 0 ? command : -command;
  analogWrite(MOTOR_PWM, (int)map(magnitude, 0, 32767L, 0, 48));
}

void setup() {
  pinMode(MOTOR_PWM, OUTPUT);
  pinMode(MOTOR_DIR, OUTPUT);
  pinMode(SHIFT_UP_PIN, INPUT);
  pinMode(SHIFT_DOWN_PIN, INPUT);
  setMotor(0);
  Serial.begin(BAUD_RATE);
}

void loop() {
  while (Serial.available() > 0) {
      buffer[length++] = (uint8_t)Serial.read();
      while(length > 0 && buffer[0] != 0xA5) {
          for(int i = 1; i < length; i++) buffer[i - 1] = buffer[i];
          length--;
      }
      if (length == 3) {
          int16_t command = (int16_t)((uint16_t)buffer[1] | (uint16_t)buffer[2] << 8);
          setMotor((long)command);
          length = 0;
          lastCommandMs = millis();
      }
  }

  // Safety: no commands from the game, no motor torque.
  if (millis() - lastCommandMs > COMMAND_TIMEOUT_MS) {
    setMotor(0);
  }

  unsigned long now = micros();
  if (now - lastReportUs >= REPORT_INTERVAL_US) {
    lastReportUs = now;

    int handle = analogRead(STEERING_PIN);
    int throttle = analogRead(THROTTLE_PIN);
    int brake = analogRead(BRAKE_PIN);

    uint8_t frame[9];
    frame[0] = 0xA5;
    frame[1] = (uint8_t)handle;
    frame[2] = (uint8_t)(handle >> 8);
    frame[3] = (uint8_t)throttle;
    frame[4] = (uint8_t)(throttle >> 8);
    frame[5] = (uint8_t)brake;
    frame[6] = (uint8_t)(brake >> 8);
    frame[7] = (uint8_t)!digitalRead(SHIFT_UP_PIN);
    frame[8] = (uint8_t)!digitalRead(SHIFT_DOWN_PIN);
    if (Serial.availableForWrite() >= 9) {
      Serial.write(frame, 9);
    }
  }
}
