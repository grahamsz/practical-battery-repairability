#pragma once
#include "Types.h"
#include "EgoCodec.h"

// Task-only observer. No protocol decision or ISR work depends on these counts.
inline void recordEgoCapture(EgoDiagnostics &d, const DecodedFrame &frame,
                             uint16_t symbols, uint64_t at) {
  ++d.frames; d.frameAt = at; d.symbols = symbols; d.bits = frame.bits;
  d.lastKind = uint8_t(frame.kind);
  d.shortestLow = frame.shortestLow == 0xFFFF ? 0 : frame.shortestLow;
  d.longestLow = frame.longestLow;
  d.lastWire[0] = 0; d.lastValue = 0;
  switch(frame.kind) {
    case FrameKind::COMMAND:
      ++d.commands;
      memcpy(d.lastWire,frame.bytes+2,6); d.lastWire[6] = 0;
      d.lastValue = uint16_t(frame.bytes[0]) | uint16_t(frame.bytes[1]) << 8;
      if(!memcmp(frame.bytes+2,"_TRATS",6)) ++d.starts;
      if(!memcmp(frame.bytes+2,"TSUJDA",6)) ++d.adjusts;
      break;
    case FrameKind::STATUS40: ++d.status; break;
    case FrameKind::BAD_CRC: ++d.crcErrors; break;
    case FrameKind::BAD_TIMING: ++d.timingErrors; break;
    case FrameKind::BAD_LENGTH: ++d.lengthErrors; break;
    default: break;
  }
}

// Expand a newly observed 32-bit ISR timestamp in the polling task, before
// its first wrap. Once expanded, the displayed age remains monotonic at 64 bits.
inline uint64_t egoActivityTime(uint32_t stamp, uint64_t now) {
  return now - uint32_t(uint32_t(now)-stamp);
}
