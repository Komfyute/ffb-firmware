// Binary serial protocol shared by the firmware and FFB Game
// (scripts/arduino_link.gd). Every frame is
//
//   0xA5  type  payload...  crc
//
// crc is CRC-8/SMBUS (polynomial 0x07, initial value 0) over type and payload.
// Multi-byte values are little-endian.
//
//   STATE  0x01  Arduino -> PC, 13 bytes
//          int32 encoder counts, uint16 throttle ADC, uint16 brake ADC,
//          uint8 buttons, uint8 sequence of the last FORCE frame received
//   FORCE  0x02  PC -> Arduino, 6 bytes
//          uint8 sequence, int16 force (-32767..32767, positive = clockwise)
//   CENTER 0x03  PC -> Arduino, 3 bytes
//          the current wheel position becomes the centre
//
// Plain C so the same file builds for AVR and for the host test in test/.
#ifndef FFB_PROTOCOL_H
#define FFB_PROTOCOL_H

#include <stdint.h>

#define FFB_SYNC 0xA5
#define FFB_STATE 0x01
#define FFB_FORCE 0x02
#define FFB_CENTER 0x03
#define FFB_STATE_SIZE 13
#define FFB_FORCE_SIZE 6
#define FFB_CENTER_SIZE 3
#define FFB_MAX_FRAME_SIZE 13

static inline uint8_t ffb_crc8(const uint8_t *data, uint8_t length) {
  uint8_t crc = 0;
  while (length--) {
    crc ^= *data++;
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

// Total frame size for a frame type, 0 for unknown types.
static inline uint8_t ffb_frame_size(uint8_t type) {
  switch (type) {
    case FFB_STATE: return FFB_STATE_SIZE;
    case FFB_FORCE: return FFB_FORCE_SIZE;
    case FFB_CENTER: return FFB_CENTER_SIZE;
    default: return 0;
  }
}

static inline void ffb_encode_state(uint8_t *out, int32_t encoder, uint16_t throttle,
                                    uint16_t brake, uint8_t buttons, uint8_t sequence) {
  uint32_t counts = (uint32_t)encoder;
  out[0] = FFB_SYNC;
  out[1] = FFB_STATE;
  out[2] = (uint8_t)counts;
  out[3] = (uint8_t)(counts >> 8);
  out[4] = (uint8_t)(counts >> 16);
  out[5] = (uint8_t)(counts >> 24);
  out[6] = (uint8_t)throttle;
  out[7] = (uint8_t)(throttle >> 8);
  out[8] = (uint8_t)brake;
  out[9] = (uint8_t)(brake >> 8);
  out[10] = buttons;
  out[11] = sequence;
  out[12] = ffb_crc8(out + 1, FFB_STATE_SIZE - 2);
}

// Receive state: bytes of a frame that has started but not finished.
typedef struct {
  uint8_t buffer[FFB_MAX_FRAME_SIZE];
  uint8_t length;
} FfbParser;

// Feeds one received byte. Returns the frame type once a whole frame with a
// valid crc is in parser->buffer (read it before the next call), otherwise 0.
// Noise and broken frames are skipped by sliding to the next 0xA5.
static inline uint8_t ffb_parse_byte(FfbParser *parser, uint8_t byte) {
  parser->buffer[parser->length++] = byte;
  for (;;) {
    uint8_t size = 0;
    if (parser->length == 0) return 0;
    if (parser->buffer[0] == FFB_SYNC) {
      if (parser->length < 2) return 0;
      size = ffb_frame_size(parser->buffer[1]);
      if (size != 0) {
        if (parser->length < size) return 0;
        if (ffb_crc8(parser->buffer + 1, size - 2) == parser->buffer[size - 1]) {
          parser->length = 0;
          return parser->buffer[1];
        }
      }
    }
    // Not a frame start: drop the first byte and look again.
    for (uint8_t i = 1; i < parser->length; i++) parser->buffer[i - 1] = parser->buffer[i];
    parser->length--;
  }
}

static inline uint8_t ffb_force_sequence(const uint8_t *frame) { return frame[2]; }

static inline int16_t ffb_force_value(const uint8_t *frame) {
  return (int16_t)((uint16_t)frame[3] | ((uint16_t)frame[4] << 8));
}

#endif
