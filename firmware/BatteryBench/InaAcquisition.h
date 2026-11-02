#pragma once
#include "InaMath.h"

// Hardware-independent acquisition used by the actual INA task and fault tests.
// Registers supplies read(reg,bytes,value) and errorDetail. No retry or cached
// sample can turn a failed/late acquisition into a valid measurement.
namespace ina {
// Current/shunt mismatch is evaluated by ControllerModel, which can account
// for the INA238 conversion settling interval after a load edge. Other faults
// must still trigger the asynchronous hard latch immediately.
inline bool needsImmediateLatch(Fault error) { return error != Fault::INA_MISMATCH; }

template<class Registers>
Fault checkConfiguration(Registers &registers) {
  uint32_t config, adc, cal;
  if (!registers.read(0,2,config) || !registers.read(1,2,adc) || !registers.read(2,2,cal)) return Fault::INA_IO;
  return config == cfg::INA_CONFIG && adc == cfg::INA_ADC && cal == cfg::INA_CAL ? Fault::NONE : Fault::INA_CONFIG;
}

template<class Registers, class Clock>
InaSample acquire(Registers &registers, Clock now) {
  InaSample s; s.at = now();
  const auto finish = [&](Fault error) {
    const uint64_t elapsed = now()-s.at;
    s.readUs = uint32_t(elapsed > UINT32_MAX ? UINT32_MAX : elapsed);
    s.error = error;
    if(error == Fault::INA_IO) s.errorDetail = registers.errorDetail;
    if(error == Fault::INA_TIMING) s.errorDetail = uint16_t(elapsed/1000 > UINT16_MAX ? UINT16_MAX : elapsed/1000);
    return s;
  };
  const Fault config = checkConfiguration(registers);
  if(config != Fault::NONE) return finish(config);
  uint32_t diag, bus, shunt, current, temp, power;
  if(!registers.read(0x0B,2,diag)) return finish(Fault::INA_IO);
  s.flags = diag;
  if((diag & 0xF000) != cfg::INA_DIAG) return finish(Fault::INA_CONFIG);
  if(!(diag & 1) || (diag & 0x0200)) return finish(Fault::INA_FLAGS);
  if(!(diag & 2)) return finish(Fault::NONE); // No new conversion; no timestamp refresh.
  if(!registers.read(4,2,shunt) || !registers.read(5,2,bus) || !registers.read(6,2,temp) ||
     !registers.read(7,2,current) || !registers.read(8,3,power)) return finish(Fault::INA_IO);
  const uint64_t ended = now();
  if(ended-s.at > cfg::INA_READ_BUDGET_US) return finish(Fault::INA_TIMING);
  const uint32_t elapsed = uint32_t(ended-s.at);
  s = decode(bus,shunt,current,temp,power,diag,ended);
  s.readUs = elapsed;
  return s;
}
}
