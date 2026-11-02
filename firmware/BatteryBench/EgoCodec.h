#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
// rmt_symbol_word_t is supplied by IDF, or by the host-test harness.
// BEGIN TESTABLE CODEC -- standalone, independent of Arduino/FreeRTOS.
static constexpr uint32_t FRAME_GAP_US = 1500;
static constexpr uint32_t GLITCH_MAX_US = 80;
static constexpr uint32_t BIT_1_MAX_US = 400;
static constexpr uint32_t BIT_0_MAX_US = 900;
static constexpr size_t COMMAND_BITS = 73;
static constexpr size_t CAPTURE_SYMBOLS = 96;

enum class FrameKind : uint8_t { EMPTY, STATUS40, COMMAND, BAD_TIMING, BAD_LENGTH, BAD_START, BAD_CRC, OVERFLOW };

struct DecodedFrame {
  FrameKind kind = FrameKind::EMPTY;
  uint8_t bytes[9] = {};
  uint16_t bits = 0;
  uint16_t shortestLow = 0xFFFF;
  uint16_t longestLow = 0;
  uint16_t glitches = 0;
};

struct EgoCodec {
  static uint8_t crc8(const uint8_t *data, size_t length) {
    uint8_t crc = 0;
    while (length--) {
      uint8_t value = *data++;
      for (uint8_t i = 0; i < 8; ++i) {
        const bool mix = (crc ^ value) & 1U;
        crc >>= 1;
        if (mix) crc ^= 0x8C;
        value >>= 1;
      }
    }
    return crc;
  }

  static void command(const char *wire, uint16_t argument, uint8_t out[9]) {
    out[0] = argument & 0xFF;
    out[1] = argument >> 8;
    memcpy(out + 2, wire, 6);
    out[8] = crc8(out, 8);
  }

  static rmt_symbol_word_t bitSymbol(bool bit) {
    rmt_symbol_word_t s = {};
    s.level0 = 0;
    s.duration0 = bit ? 200 : 600;
    s.level1 = 1;  // Open-drain HIGH means release, never drive HIGH.
    s.duration1 = bit ? 600 : 200;
    return s;
  }

  static void encode(const uint8_t bytes[9], rmt_symbol_word_t out[COMMAND_BITS]) {
    out[0] = bitSymbol(false);
    for (size_t i = 0; i < 72; ++i) out[i + 1] = bitSymbol((bytes[i / 8] >> (i % 8)) & 1U);
  }

  static DecodedFrame decode(const rmt_symbol_word_t *symbols, size_t count, bool overflow) {
    DecodedFrame out;
    if (overflow || count >= CAPTURE_SYMBOLS) {
      out.kind = FrameKind::OVERFLOW;
      return out;
    }
    uint8_t bits[16] = {};
    bool badTiming = false;
    bool ended = false;
    // RMT can start with either polarity. Decode LOW intervals, not symbol
    // indices; ignore trailing zero-duration hardware terminators.
    for (size_t i = 0; i < count; ++i) {
      for (uint8_t half = 0; half < 2; ++half) {
        const uint32_t duration = half ? symbols[i].duration1 : symbols[i].duration0;
        const uint8_t level = half ? symbols[i].level1 : symbols[i].level0;
        if (!duration) continue;
        if (level) {
          if (duration >= FRAME_GAP_US && out.bits) ended = true;
          continue;
        }
        if (duration < GLITCH_MAX_US) { ++out.glitches; continue; }
        if (ended || duration >= BIT_0_MAX_US) { badTiming = true; continue; }
        if (duration < out.shortestLow) out.shortestLow = duration;
        if (duration > out.longestLow) out.longestLow = duration;
        if (out.bits >= sizeof(bits) * 8) {
          out.kind = FrameKind::OVERFLOW;
          return out;
        }
        if (duration < BIT_1_MAX_US) bits[out.bits / 8] |= 1U << (out.bits % 8);
        ++out.bits;
      }
    }
    if (badTiming) { out.kind = FrameKind::BAD_TIMING; return out; }
    if (!out.bits) return out;
    if (out.bits == 40) {
      memcpy(out.bytes, bits, 5);
      out.kind = (out.bytes[0] == 0xAA && crc8(out.bytes, 4) == out.bytes[4])
                   ? FrameKind::STATUS40 : FrameKind::BAD_CRC;
      return out;
    }
    if (out.bits != COMMAND_BITS) { out.kind = FrameKind::BAD_LENGTH; return out; }
    if (bits[0] & 1U) { out.kind = FrameKind::BAD_START; return out; }
    for (size_t i = 0; i < 72; ++i) {
      if (bits[(i + 1) / 8] & (1U << ((i + 1) % 8))) out.bytes[i / 8] |= 1U << (i % 8);
    }
    out.kind = crc8(out.bytes, 8) == out.bytes[8] ? FrameKind::COMMAND : FrameKind::BAD_CRC;
    return out;
  }
};
// END TESTABLE CODEC

// Added boundary validation; codec above is byte-for-byte V8.
inline bool responseInWindow(uint32_t captureEpoch, uint32_t epoch, uint32_t ended, uint32_t txEnd) {
  return captureEpoch == epoch && int32_t(ended - txEnd) >= 0 && uint32_t(ended - txEnd) <= 425000;
}
