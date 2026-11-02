#pragma once
#include "Types.h"
#include <stdlib.h>

// INA238 only. The INA228's 20/40-bit formats and accumulators do NOT apply.
namespace ina {
inline int32_t signed16(uint16_t raw) { return raw & 0x8000 ? int32_t(raw)-65536 : int32_t(raw); }
inline uint32_t bigEndian(const uint8_t *p, unsigned n) {
  uint32_t v = 0;
  while (n--) v = (v << 8) | *p++;
  return v;
}
inline InaSample decode(uint16_t bus, uint16_t shunt, uint16_t current, uint16_t die,
                        uint32_t power, uint16_t flags, uint64_t at) {
  InaSample s;
  s.at = at; s.flags = flags;
  s.busV = bus * 0.003125;
  s.shuntV = signed16(shunt) * 0.000005;
  s.currentA = signed16(current) * cfg::CURRENT_LSB;
  s.dieC = (signed16(die & 0xFFF0) / 16) * 0.125;
  s.powerW = s.busV * s.currentA;
  s.registerPowerW = (power & 0xFFFFFF) * 0.2 * cfg::CURRENT_LSB;
  s.fresh = flags & 2;
  if (!(flags & 1) || (flags & 0x0200)) s.error = Fault::INA_FLAGS;
  else if (abs(signed16(shunt)) >= 32760 || abs(signed16(current)) >= 32760 || s.busV > 85.0f)
    s.error = Fault::INA_SATURATION;
  else if (fabsf(s.currentA - s.shuntV / cfg::SHUNT_OHMS) > 0.03f + fabsf(s.currentA) * 0.02f)
    s.error = Fault::INA_MISMATCH;
  s.valid = s.fresh && s.error == Fault::NONE;
  return s;
}
}
