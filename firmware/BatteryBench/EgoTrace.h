#pragma once
#include <stdint.h>

// Task-side diagnostic ring. Freeze the first failure across link recovery;
// a device reboot starts a new trace. No protocol decisions use this data.
enum class EgoTraceKind : uint8_t { RX, TX, TX_DONE, FAULT };
struct EgoTraceEntry {
  uint64_t at = 0;
  uint32_t generation = 0, epoch = 0;
  EgoTraceKind kind = EgoTraceKind::RX;
  uint8_t result = 255;
  uint16_t detail = 0, count = 0;
  uint32_t gpioEdges = 0;
  uint16_t outputSignal = 0;
  bool outputEnabled = false, openDrain = false;
  uint8_t bytes[9] = {};
  uint32_t symbols[96] = {};
};
struct EgoTrace {
  static constexpr unsigned CAPACITY = 12;
  EgoTraceEntry entries[CAPACITY];
  unsigned next = 0, count = 0;
  bool frozen = false;
  void push(const EgoTraceEntry &e) {
    if(frozen)return;
    entries[next]=e;next=(next+1)%CAPACITY;
    if(count<CAPACITY)++count;
    frozen=e.kind==EgoTraceKind::FAULT;
  }
  const EgoTraceEntry &at(unsigned i) const { return entries[(next+CAPACITY-count+i)%CAPACITY]; }
};
