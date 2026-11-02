#pragma once
#include "Config.h"
#include <stdint.h>
#include <math.h>

enum class TestState : uint8_t { BOOT, WAIT_PACK, HANDSHAKE, OBSERVE, READY, DISCHARGING, COMPLETE, FAULT, COOLING };
enum class Profile : uint8_t { EGO, BENCH };
inline const char *profileName(Profile p) { return p == Profile::BENCH ? "BENCH" : "EGO"; }
enum class Fault : uint8_t {
  NONE, USER_STOP, CUTOFF, RMT_INIT, RMT_DRIVER, RMT_REARM, RMT_CAPTURE_DROP,
  RMT_OVERFLOW, TX_BUSY, TX_WATCHDOG, QUERY_TIMEOUT, SESSION_LOST,
  CRITICAL_DROP, INA_INIT, INA_IO, INA_CONFIG, INA_NOT_READY, INA_FLAGS,
  INA_SATURATION, INA_MISMATCH, INA_STALE, CELL_STALE,
  TEMP_STALE, BAD_CELL, BAD_TEMP, TOPOLOGY, CAPACITY, OVER_TEMP,
  OVER_CURRENT, REVERSE_CURRENT, RUN_LIMIT, NO_LOAD, SWITCH_OFF,
  MAKITA_UNIMPLEMENTED, WATCHDOG_SETUP, DISPLAY_INIT, EVENT_ORDER,
  BENCH_VOLTAGE, BENCH_DONE, BENCH_ARMING, INA_TIMING, PACK_SHUTDOWN, PACK_LOW, LINK_EXPIRED, LOAD_SENSOR, STORAGE, COOLING
};
enum class EventKind : uint8_t { TRANSPORT_READY, HANDSHAKE, SESSION, SPC, CAP, TEMP, CELL, INA, FAULT, RAW, TRANSPORT_PAUSED, LOAD_TEMP, RECOVERY_PROBE, RECOVERY_RESUME };
enum class CommandKind : uint8_t { START, RESET, RAW_ON, RAW_OFF, MAKITA, SET_CUTOFF, SET_TEMP, SET_CURRENT, SET_HOURS, PROFILE_EGO, PROFILE_BENCH, SET_BENCHVOLTS, START_FULL };
struct Command { CommandKind kind; float value = 0; uint64_t at = 0; uint32_t generation = 0, requestId = 0, archiveId = 0; char testId[33] = {}; };

struct InaSample {
  uint64_t at = 0;
  float busV = NAN, shuntV = NAN, currentA = NAN, powerW = NAN, registerPowerW = NAN, dieC = NAN;
  uint16_t flags = 0;
  uint16_t errorDetail = 0; // I/O: register<<8 | stage/status; timing: elapsed ms.
  uint32_t readUs = 0;
  bool valid = false, fresh = false;
  Fault error = Fault::NONE;
};
struct CriticalEvent {
  EventKind kind = EventKind::FAULT;
  uint32_t generation = 0;
  uint64_t at = 0, requestedAt = 0;
  uint16_t value = 0, detail = 0;
  uint8_t index = 0;
  Fault fault = Fault::NONE;
  InaSample ina;
  float temperature = NAN;
};
struct Cell {
  float volts = NAN, currentA = NAN;
  uint64_t at = 0;
  uint32_t currentAgeUs = 0;
  bool valid = false, currentValid = false;
};
struct Sweep {
  Cell cell[14];
  uint64_t first = 0, last = 0, requestedAt = 0;
  uint32_t number = 0;
  float sum = NAN, minV = NAN, maxV = NAN, spreadV = NAN;
  uint8_t minIndex = 0, maxIndex = 0;
  bool valid = false;
};
struct Sag {
  float volts = NAN, ohms = NAN, currentA = NAN;
  uint64_t at = 0;
  uint32_t currentAgeUs = 0;
  bool valid = false;
};
struct Totals {
  double ah = 0, wh = 0, shuntAh = 0, registerWh = 0;
  uint64_t started = 0, stopped = 0, baseAt = 0, finalAt = 0, coveredUs = 0;
  bool startedOnce = false, finalPending = false, incomplete = false;
};
// Positive measured load-branch delivery since reset/profile selection,
// including measured current while LEN is OFF. Independent of run totals.
struct SessionEnergy {
  double ah = 0, wh = 0;
  double overheadAh = 0, overheadWh = 0;
  bool overheadIncomplete = false;
  uint64_t started = 0, lastAt = 0, coveredUs = 0;
  bool incomplete = false;
  uint32_t gaps = 0, readErrors = 0;
  uint64_t missingUs = 0, longestGapUs = 0;
  Fault lastError = Fault::NONE;
};
struct NetworkSnapshot {
  bool connected = false, available = false;
  char ip[16] = {};
  int8_t rssi = 0;
  uint32_t historyCapacity = 0;
};
enum class EgoLinkState : uint8_t { INIT, WAIT_START, WAIT_ADJUST, QUERY, STOPPED, PAUSED, FAULT };
struct EgoDiagnostics {
  uint32_t generation = 0;
  uint64_t at = 0, activityAt = 0, frameAt = 0;
  EgoLinkState state = EgoLinkState::INIT;
  bool lineHigh = false, receiving = false, transmitting = false, halted = false;
  uint32_t frames = 0, commands = 0, status = 0, starts = 0, adjusts = 0, sent = 0;
  uint32_t crcErrors = 0, timingErrors = 0, lengthErrors = 0;
  uint16_t symbols = 0, bits = 0, shortestLow = 0, longestLow = 0;
  uint8_t lastKind = 255; // V8 FrameKind numeric value; 255 means no capture.
  char lastWire[7] = {};
  uint16_t lastValue = 0;
  uint64_t callbackAt = 0;
  uint32_t callbacks = 0, idleCallbacks = 0, lowCallbacks = 0, queued = 0, staleEpochs = 0;
  uint32_t callbackFirst = 0, hardwareStatus = 0, hardwareInterrupts = 0;
  uint16_t callbackSymbols = 0, clockDivider = 0, idleTicks = 0, filterTicks = 0;
  int16_t inputGpio = -1, rxChannel = -1;
  uint8_t memoryBlocks = 0;
  bool hardwareEnabled = false, filterEnabled = false;
};
const char *egoLinkName(EgoLinkState state);
const char *egoFrameName(uint8_t kind);
struct Snapshot {
  TestState state = TestState::BOOT;
  Profile profile = Profile::EGO; // Boot always defaults to EGO; never persisted.
  Fault reason = Fault::NONE;
  uint16_t detail = 0;
  bool load = false, switchOffLatched = false, session = false, haveTopology = false, haveCapacity = false;
  uint16_t parallel = 0, capacity = 0;
  uint8_t series = 0, observations = 0, page = 0;
  uint8_t benchSamples = 0;
  bool transportPaused = false;
  uint32_t generation = 1;
  uint32_t sessionId = 1; // User session; stable through automatic link recovery.
  uint32_t recoveryCount = 0;
  uint8_t recoveryAttempts = 0;
  uint64_t retryAt = 0;
  Fault lastLinkFault = Fault::NONE;
  uint16_t lastLinkDetail = 0;
  uint64_t lastLinkFaultAt = 0;
  bool linkRecovering = false, cutoffLatched = false;
  bool fullRun = false, runActive = false, runFinalPending = false;
  uint32_t archiveId = 0;
  uint8_t pulsePhase = 0, pulseBatch = 0;
  uint64_t pulseAt = 0, pulseNextAt = 0;
  char testId[33] = {};
  float loadC = NAN;
  uint64_t loadTempAt = 0, coolingAt = 0, lastPackHealthy = 0, runStarted = 0, runEnded = 0;
  SessionEnergy runEnergy;
  uint64_t at = 0;
  float tempC[2] = {NAN, NAN};
  uint64_t tempAt[2] = {};
  Cell latest[14];
  Sweep complete;
  float baseline[14] = {};
  uint64_t baselineAt[3][14] = {};
  Sag sag[14];
  InaSample ina;
  EgoDiagnostics ego;
  Totals totals;
  SessionEnergy energy;
  // Normal OFF preserves the diagnostic session and the pre-OFF group values.
  uint64_t stopRequestedAt = 0, recoveryStarted = 0, activeLoadUs = 0;
  uint64_t pulseScanGraceUntil = 0;
  uint64_t pulseOffAt = 0;
  Cell loadedAtOff[14];
  uint32_t controlRequestId = 0;
  bool controlAccepted = false;
  cfg::Policy policy;
  uint32_t badFrames = 0, captureDrops = 0, rearmFailures = 0, logDrops = 0;
};

inline const char *stateName(TestState s) {
  static const char *names[] = {"BOOT","WAIT_PACK","HANDSHAKE","OBSERVE","READY","DISCHARGING","COMPLETE","FAULT","COOLING"};
  return unsigned(s)<sizeof(names)/sizeof(names[0])?names[unsigned(s)]:"UNKNOWN";
}
const char *faultName(Fault f);
