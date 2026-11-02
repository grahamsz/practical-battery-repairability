#pragma once
#include <Arduino.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <atomic>
#include "Types.h"
#include "EgoTrace.h"

enum class LogKind : uint8_t { INA, CELL, SWEEP, EVENT, RAW };
// Bounded POD records; format only in the low-priority console task.
struct LogRecord {
  LogKind kind = LogKind::EVENT;
  uint64_t at = 0;
  TestState state = TestState::BOOT;
  Profile profile = Profile::EGO;
  bool load = false;
  uint16_t detail = 0;
  Fault fault = Fault::NONE;
  char message[72] = {};
  InaSample ina;
  Totals totals;
  Cell cell;
  Sweep sweep;
};
extern QueueHandle_t criticalQueue, commandQueue, logQueue;
extern TaskHandle_t controllerTaskHandle;
extern std::atomic<uint32_t> requestedGeneration, transportHalt, rawEnabled;
extern std::atomic<uint32_t> requestedProfile;
extern std::atomic<uint32_t> badFramesCount, captureDropsCount, rearmFailuresCount, logDropsCount;
extern std::atomic<uint32_t> protocolHeartbeatMs;

extern std::atomic<bool> fullRunActive;
extern std::atomic<bool> diagnosticPulseOn;
extern std::atomic<uint32_t> acquisitionGeneration;
void runLoadTemperature(void *);
uint64_t nowUs64();
bool postCritical(const CriticalEvent &event);
void latchFault(Fault fault, uint16_t detail = 0);
void requestStop();
void requestReset();
bool takeStop();
bool takeReset();
uint32_t takeFault();
bool emergencyPending();
bool writeLoadPin(bool on, uint64_t &at);
bool postCommand(const Command &command);
void logRecord(const LogRecord &record);
void logEvent(const char *message, Fault fault = Fault::NONE, uint16_t detail = 0);
void publishSnapshot(const Snapshot &s);
Snapshot readSnapshot();
void publishEgoDiagnostics(const EgoDiagnostics &d);
EgoDiagnostics readEgoDiagnostics();
void recordEgoTrace(const EgoTraceEntry &e);
void readEgoTrace(EgoTrace &out);
void publishNetwork(const NetworkSnapshot &s);
NetworkSnapshot readNetwork();
void initializeRuntime();
void runController(void *);
void runInaMonitor(void *);
void runEgoTransport(void *);
void runDisplay(void *);
void runConsole(void *);
void runNetwork(void *);
void initializeNetwork();
