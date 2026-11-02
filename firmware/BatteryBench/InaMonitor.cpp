#include "Runtime.h"
#include "InaAcquisition.h"
#include <Wire.h>

namespace {
struct WireRegisters {
uint16_t errorDetail = 0;
bool failed(uint8_t reg, uint8_t status) { errorDetail = (uint16_t(reg)<<8)|status; return false; }
bool read(uint8_t reg, unsigned size, uint32_t &value) {
  errorDetail = 0;
  Wire.beginTransmission(cfg::INA_ADDRESS); Wire.write(reg);
  const uint8_t status = Wire.endTransmission(false);
  if (status != 0) return failed(reg,0x10|status);
  const size_t received = Wire.requestFrom(cfg::INA_ADDRESS, uint8_t(size), true);
  if (received != size) return failed(reg,0x20|uint8_t(received));
  uint8_t bytes[3];
  for (unsigned i = 0; i < size; ++i) { if (!Wire.available()) return failed(reg,0x30|i); bytes[i] = Wire.read(); }
  value = ina::bigEndian(bytes, size); return true;
}
bool write(uint8_t reg, uint16_t value) {
  errorDetail = 0;
  Wire.beginTransmission(cfg::INA_ADDRESS); Wire.write(reg); Wire.write(value >> 8); Wire.write(value & 255);
  const uint8_t status = Wire.endTransmission(true);
  return status == 0 || failed(reg,0x40|status);
}
};
bool initializeIna(WireRegisters &registers) {
  uint32_t manufacturer, device;
  if (!registers.read(0x3E,2,manufacturer) || !registers.read(0x3F,2,device)) return false;
  if (manufacturer != 0x5449) return registers.failed(0x3E,0x50);
  if ((device >> 4) != 0x238) return registers.failed(0x3F,0x50);
  return registers.write(0,cfg::INA_CONFIG) && registers.write(2,cfg::INA_CAL) &&
    registers.write(0x0B,cfg::INA_DIAG) && registers.write(1,cfg::INA_ADC) && ina::checkConfiguration(registers) == Fault::NONE;
}
}

void runInaMonitor(void *) {
  Wire.setTimeOut(cfg::I2C_TIMEOUT_MS);
  bool busOK = Wire.begin(cfg::SDA, cfg::SCL, cfg::I2C_HZ);
  WireRegisters registers;
  uint32_t generation = 0;
  bool configured = false;
  unsigned oldConversions = 0;
  TickType_t next = xTaskGetTickCount();
  for (;;) {
    const uint32_t requested = acquisitionGeneration.load();
    if (requested != generation) {
      generation = requested; oldConversions = 0;
      configured = busOK && initializeIna(registers);
      if (!configured) latchFault(Fault::INA_INIT,busOK?registers.errorDetail:0xFF60);
      vTaskDelay(pdMS_TO_TICKS(60));
      // Rephase after initialization: otherwise reads near 60ms and 100ms
      // can straddle only one ~50.5ms conversion and see CNVRF clear.
      next = xTaskGetTickCount();
    }
    InaSample s;
    if (configured) s = ina::acquire(registers,nowUs64);
    else { s.at = nowUs64(); s.error = Fault::INA_INIT; s.errorDetail=busOK?registers.errorDetail:0xFF60; }
    if (!s.valid && s.error == Fault::NONE) {
      if (++oldConversions >= 2) s.error = Fault::INA_NOT_READY;
    } else if (s.valid) oldConversions = 0;
    if (s.error != Fault::NONE && ina::needsImmediateLatch(s.error))
      latchFault(s.error, s.errorDetail?s.errorDetail:s.flags);
    CriticalEvent e; e.kind = EventKind::INA; e.at = s.at; e.generation = generation; e.ina = s;
    postCritical(e);
    // Config/read failures latch OFF but measurements continue: a shorted
    // switch must remain visible. Reconfiguration needs explicit RESET.
    const TickType_t period=pdMS_TO_TICKS(100);
    // Skip missed scheduling slots instead of issuing back-to-back reads.
    const TickType_t ended=xTaskGetTickCount();
    if(TickType_t(ended-next)>=period) next=ended;
    vTaskDelayUntil(&next,period);
  }
}
