#include "Runtime.h"
#include <driver/gpio.h>

std::atomic<bool> fullRunActive{false};
std::atomic<bool> diagnosticPulseOn{false};
std::atomic<uint32_t> acquisitionGeneration{1};
QueueHandle_t criticalQueue = nullptr, commandQueue = nullptr, logQueue = nullptr;
TaskHandle_t controllerTaskHandle = nullptr;
std::atomic<uint32_t> requestedGeneration{1}, transportHalt{0}, rawEnabled{0};
std::atomic<uint32_t> requestedProfile{uint32_t(Profile::EGO)};
std::atomic<uint32_t> badFramesCount{0}, captureDropsCount{0}, rearmFailuresCount{0}, logDropsCount{0};
std::atomic<uint32_t> protocolHeartbeatMs{0};
static StaticQueue_t criticalControl, commandControl, logControl;
alignas(8) static uint8_t criticalStorage[cfg::CRITICAL_QUEUE_SIZE * sizeof(CriticalEvent)];
alignas(8) static uint8_t commandStorage[8 * sizeof(Command)];
alignas(8) static uint8_t logStorage[cfg::LOG_QUEUE_SIZE * sizeof(LogRecord)];
static portMUX_TYPE safetyMux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE snapshotMux = portMUX_INITIALIZER_UNLOCKED;
static bool stopLatched = false, resetLatched = false;
static uint32_t faultLatched = 0;
static Snapshot publicSnapshot;
static portMUX_TYPE egoSnapshotMux = portMUX_INITIALIZER_UNLOCKED;
static EgoDiagnostics publicEgoDiagnostics;
static portMUX_TYPE egoTraceMux = portMUX_INITIALIZER_UNLOCKED;
static EgoTrace publicEgoTrace;
static portMUX_TYPE networkMux = portMUX_INITIALIZER_UNLOCKED;
static NetworkSnapshot publicNetwork;

uint64_t nowUs64() { return uint64_t(esp_timer_get_time()); }
void initializeRuntime() {
  criticalQueue = xQueueCreateStatic(cfg::CRITICAL_QUEUE_SIZE, sizeof(CriticalEvent), criticalStorage, &criticalControl);
  commandQueue = xQueueCreateStatic(8, sizeof(Command), commandStorage, &commandControl);
  logQueue = xQueueCreateStatic(cfg::LOG_QUEUE_SIZE, sizeof(LogRecord), logStorage, &logControl);
}
static void wakeController() { if (controllerTaskHandle) xTaskNotifyGive(controllerTaskHandle); }
void requestStop() {
  portENTER_CRITICAL(&safetyMux); stopLatched = true; portEXIT_CRITICAL(&safetyMux);
  wakeController();
}
void requestReset() {
  portENTER_CRITICAL(&safetyMux); stopLatched = resetLatched = true; portEXIT_CRITICAL(&safetyMux);
  wakeController();
}
void latchFault(Fault fault, uint16_t detail) {
  portENTER_CRITICAL(&safetyMux);
  if (!faultLatched || fault == Fault::SWITCH_OFF) faultLatched = (uint32_t(detail) << 8) | uint8_t(fault);
  portEXIT_CRITICAL(&safetyMux);
  wakeController();
}
bool takeStop() {
  portENTER_CRITICAL(&safetyMux); bool b = stopLatched; stopLatched = false; portEXIT_CRITICAL(&safetyMux); return b;
}
bool takeReset() {
  portENTER_CRITICAL(&safetyMux); bool b = resetLatched; resetLatched = false; portEXIT_CRITICAL(&safetyMux); return b;
}
uint32_t takeFault() {
  portENTER_CRITICAL(&safetyMux); auto f = faultLatched; faultLatched = 0; portEXIT_CRITICAL(&safetyMux); return f;
}
bool emergencyPending() {
  portENTER_CRITICAL(&safetyMux); bool b = stopLatched || resetLatched || faultLatched; portEXIT_CRITICAL(&safetyMux); return b;
}
bool writeLoadPin(bool on, uint64_t &at) {
  // Check asynchronous STOP/fault atomically with the only HIGH write.
  portENTER_CRITICAL(&safetyMux);
  bool allowed = !on || (!stopLatched && !resetLatched && !faultLatched);
  gpio_set_level(gpio_num_t(cfg::LEN), on && allowed);
  at = nowUs64();
  portEXIT_CRITICAL(&safetyMux);
  return allowed;
}
bool postCritical(const CriticalEvent &event) {
  if (xQueueSend(criticalQueue, &event, 0) != pdTRUE) { latchFault(Fault::CRITICAL_DROP); return false; }
  wakeController(); return true;
}
bool postCommand(const Command &command) {
  if (xQueueSend(commandQueue, &command, 0) != pdTRUE) { logEvent("ordinary command queue full"); return false; }
  wakeController(); return true;
}
void logRecord(const LogRecord &r) {
  if (xQueueSend(logQueue, &r, 0) != pdTRUE) ++logDropsCount;
}
void logEvent(const char *message, Fault fault, uint16_t detail) {
  LogRecord r; r.at = nowUs64(); r.fault = fault; r.detail = detail;
  r.profile = Profile(requestedProfile.load());
  strlcpy(r.message, message, sizeof(r.message)); logRecord(r);
}
void publishSnapshot(const Snapshot &s) {
  portENTER_CRITICAL(&snapshotMux); publicSnapshot = s; portEXIT_CRITICAL(&snapshotMux);
}
Snapshot readSnapshot() {
  Snapshot s;
  portENTER_CRITICAL(&snapshotMux); s = publicSnapshot; portEXIT_CRITICAL(&snapshotMux);
  return s;
}
void publishEgoDiagnostics(const EgoDiagnostics &d) {
  portENTER_CRITICAL(&egoSnapshotMux); publicEgoDiagnostics = d; portEXIT_CRITICAL(&egoSnapshotMux);
}
EgoDiagnostics readEgoDiagnostics() {
  EgoDiagnostics d;
  portENTER_CRITICAL(&egoSnapshotMux); d = publicEgoDiagnostics; portEXIT_CRITICAL(&egoSnapshotMux);
  return d;
}
void recordEgoTrace(const EgoTraceEntry &e) {
  portENTER_CRITICAL(&egoTraceMux);publicEgoTrace.push(e);portEXIT_CRITICAL(&egoTraceMux);
}
void readEgoTrace(EgoTrace &out) {
  portENTER_CRITICAL(&egoTraceMux);out=publicEgoTrace;portEXIT_CRITICAL(&egoTraceMux);
}
void publishNetwork(const NetworkSnapshot &s) {
  portENTER_CRITICAL(&networkMux); publicNetwork=s; portEXIT_CRITICAL(&networkMux);
}
NetworkSnapshot readNetwork() {
  NetworkSnapshot s;
  portENTER_CRITICAL(&networkMux); s=publicNetwork; portEXIT_CRITICAL(&networkMux);
  return s;
}
