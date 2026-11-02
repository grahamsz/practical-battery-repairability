#include "Runtime.h"
#include "ArchiveRuntime.h"
#include "ControllerModel.h"
#include "ButtonGestures.h"
#include "ControlRequests.h"
#include <esp_task_wdt.h>
#include <driver/gpio.h>

namespace {
ControllerModel controller(writeLoadPin);
void stateEvent(const char *message) {
  LogRecord r; r.at = nowUs64(); r.state = controller.s.state; r.load = controller.s.load;
  r.profile = controller.s.profile;
  r.fault = controller.s.reason; r.detail = controller.s.detail; r.totals = controller.s.totals;
  strlcpy(r.message,message,sizeof(r.message)); logRecord(r);
}
void resetSession(uint64_t now, Profile profile) {
  // LOW precedes any metadata clearing or producer reset.
  controller.stop(now);
  controller.s.at=nowUs64();archiveUpdate(controller.s,true);
  xQueueReset(commandQueue);
  const uint32_t generation = controller.s.generation + 1;
  controller.selectProfile(profile,nowUs64(),generation);
  transportHalt.store(controller.s.switchOffLatched);
  requestedProfile.store(uint32_t(profile));
  requestedGeneration.store(generation);
  acquisitionGeneration.fetch_add(1);
  stateEvent(profile == Profile::BENCH ? "BENCH: supply only; checking INA and pausing EGO" : "EGO: wake standalone pack for new handshake");
}
bool setPolicy(const Command &c) {
  if (controller.s.load || !isfinite(c.value)) return false;
  auto &p = controller.s.policy;
  // Current/cell/temperature policies can be tightened. BENCH voltage is
  // explicitly selected for the supply; changing any setting rearms OFF.
  switch (c.kind) {
    case CommandKind::SET_CUTOFF: if (c.value < 3 || c.value > 4.2f) return false; p.cutoffV = c.value; break;
    case CommandKind::SET_TEMP: if (c.value < 5 || c.value > 50) return false; p.maxPackC = c.value; break;
    case CommandKind::SET_CURRENT: if (c.value < 0.2f || c.value > 3.5f) return false; p.maxCurrentA = c.value; break;
    case CommandKind::SET_HOURS: if (c.value < 0.01f || c.value > 4) return false; p.maxRunUs = uint64_t(c.value*3.6e9); break;
    case CommandKind::SET_BENCHVOLTS: if (c.value < 10 || c.value > 65) return false; p.benchMaxV = c.value; break;
    default: return false;
  }
  return true;
}
}

void runController(void *) {
  controllerTaskHandle = xTaskGetCurrentTaskHandle();
  uint64_t startAt = nowUs64();
  // Keep BOOT until the independently initialized transport reports ready.
  esp_task_wdt_config_t config = {};
  config.timeout_ms = cfg::WATCHDOG_MS; config.idle_core_mask = 0; config.trigger_panic = true;
  esp_err_t wdt = esp_task_wdt_init(&config);
  if (wdt == ESP_ERR_INVALID_STATE) wdt = esp_task_wdt_reconfigure(&config);
  if (wdt == ESP_OK) wdt = esp_task_wdt_add(nullptr);
  if (wdt != ESP_OK) controller.fail(Fault::WATCHDOG_SETUP,uint16_t(wdt),startAt);
  PageButtonGestures page;
  RunButtonGestures run;
  uint64_t lastPublish = 0;
  TestState oldState = controller.s.state;
  Fault oldReason = controller.s.reason;
  uint32_t lastDrops = 0;
  for (;;) {
    const uint64_t now = nowUs64();
    // Emergency flags bypass the ordinary queue. A raw button LOW during
    // discharge stops within a control cycle; START alone is debounced.
    const bool runHigh = gpio_get_level(gpio_num_t(cfg::RUN_BUTTON));
    if (takeStop() || ((controller.s.load || controller.s.runActive) && !runHigh)) controller.stop(now);
    const uint32_t f = takeFault();
    if (f) {if(Fault(f & 255)==Fault::PACK_SHUTDOWN)controller.finish(Fault::PACK_SHUTDOWN,f>>8,nowUs64());
      else controller.fail(Fault(f & 255),f>>8,nowUs64());}
    if (takeReset()) resetSession(nowUs64(),controller.s.profile);

    CriticalEvent e;
    for (unsigned i = 0; i < cfg::CRITICAL_QUEUE_SIZE; ++i) {
      if (emergencyPending() || xQueueReceive(criticalQueue,&e,0) != pdTRUE) break;
      const uint32_t previousSweep = controller.s.complete.number;
      controller.event(e,nowUs64());
      archiveEvent(controller.s,e);
      if (e.kind!=EventKind::INA && e.kind!=EventKind::LOAD_TEMP && e.generation != controller.s.generation) continue;
      LogRecord r; r.at = e.at; r.state = controller.s.state; r.load = controller.s.load;
      r.profile = controller.s.profile;
      const auto &runTotals = controller.s.totals;
      r.load = runTotals.startedOnce && e.at >= runTotals.started &&
               (!runTotals.stopped || e.at < runTotals.stopped);
      if (e.kind == EventKind::INA) {
        r.kind = LogKind::INA; r.ina = e.ina; r.totals = controller.s.totals; logRecord(r);
      } else if (e.kind == EventKind::CELL && e.index < 14 && controller.s.latest[e.index].at == e.at) {
        r.kind = LogKind::CELL; r.detail = e.index+1; r.cell = controller.s.latest[e.index]; logRecord(r);
      }
      if (controller.s.complete.number != previousSweep) {
        r.kind = LogKind::SWEEP; r.sweep = controller.s.complete; logRecord(r);
      }
    }

    const auto pageGesture = page.update(gpio_get_level(gpio_num_t(cfg::PAGE_BUTTON)),controller.s.load || controller.s.runActive,runHigh,now);
    if (pageGesture == PageGesture::PAGE) controller.s.page = (controller.s.page+1)%3;
    if (pageGesture == PageGesture::PROFILE)
      resetSession(nowUs64(),controller.s.profile == Profile::EGO ? Profile::BENCH : Profile::EGO);
    const bool canRearmBench = controller.s.profile == Profile::BENCH && !controller.s.switchOffLatched &&
      (controller.s.state == TestState::COMPLETE || controller.s.state == TestState::FAULT);
    if (run.update(runHigh,controller.s.state,controller.s.generation,controller.s.state == TestState::READY || canRearmBench,now)) {
      if (canRearmBench) resetSession(nowUs64(),Profile::BENCH);
      else if(controller.s.profile==Profile::BENCH && !archiveBusy() && controller.loadTemperatureGood(nowUs64()) && controller.s.loadC<cfg::LOAD_PAUSE_C)controller.start(nowUs64());
      else stateEvent("Start a named EGO discharge from the web dashboard");
    }

    Command c;
    // One ordinary request per cycle; STOP/fault latch checked again at ON.
    if (!emergencyPending() && xQueueReceive(commandQueue,&c,0) == pdTRUE) {
      switch (c.kind) {
        case CommandKind::START_FULL: {
          controller.s.controlRequestId=c.requestId;controller.s.controlAccepted=false;
          const bool current=currentControlRequest(c,controller.s,nowUs64()) && c.at>controller.s.stopRequestedAt && runHigh;
          if(current && claimArchive(c.archiveId) && controller.startFull(c.testId,c.archiveId,nowUs64())) {
            controller.s.controlAccepted=true;
            CriticalEvent seed;seed.kind=EventKind::INA;seed.at=controller.s.ina.at;seed.ina=controller.s.ina;archiveEvent(controller.s,seed);
            seed.kind=EventKind::LOAD_TEMP;seed.at=controller.s.loadTempAt;seed.temperature=controller.s.loadC;archiveEvent(controller.s,seed);
            // Persist initial pack/sensor readings with their original acquisition times.
            for(unsigned i=0;i<14;++i){CriticalEvent initial;initial.kind=EventKind::CELL;initial.index=i;initial.at=controller.s.latest[i].at;initial.generation=controller.s.generation;archiveEvent(controller.s,initial);}
            for(unsigned i=0;i<2;++i){CriticalEvent initial;initial.kind=EventKind::TEMP;initial.index=i;initial.at=controller.s.tempAt[i];initial.generation=controller.s.generation;archiveEvent(controller.s,initial);}
          } else rejectArchive(c.archiveId,nowUs64());
          break;
        }
        case CommandKind::START:
          if(controller.s.profile!=Profile::BENCH || archiveBusy() || !controller.loadTemperatureGood(nowUs64()) || controller.s.loadC>=cfg::LOAD_PAUSE_C || !applyStartRequest(controller,c,nowUs64(),runHigh))
            stateEvent("START rejected: current request, READY and prerequisites required");
          break;
        case CommandKind::RESET: resetSession(nowUs64(),controller.s.profile); break;
        case CommandKind::PROFILE_EGO: resetSession(nowUs64(),Profile::EGO); break;
        case CommandKind::PROFILE_BENCH: resetSession(nowUs64(),Profile::BENCH); break;
        case CommandKind::RAW_ON: rawEnabled.store(1); stateEvent("RAW ON"); break;
        case CommandKind::RAW_OFF: rawEnabled.store(0); stateEvent("RAW OFF"); break;
        case CommandKind::MAKITA:
          controller.stop(nowUs64());
          resetSession(nowUs64(),Profile::EGO);
          controller.fail(Fault::MAKITA_UNIMPLEMENTED,0,nowUs64()); break;
        default:
          if (setPolicy(c)) resetSession(nowUs64(),controller.s.profile);
          else stateEvent("SET rejected: load must be OFF; value outside allowed range");
          break;
      }
    }
    if(controller.s.profile==Profile::BENCH && controller.s.load) {
      if(!controller.loadTemperatureGood(nowUs64()))controller.fail(Fault::LOAD_SENSOR,0,nowUs64());
      else if(controller.s.loadC>=cfg::LOAD_PAUSE_C)controller.fail(Fault::COOLING,0,nowUs64());
    }
    controller.tick(nowUs64());
    bool pulseQuiet=controller.s.runActive && controller.s.pulsePhase==1;
    if(controller.s.runActive && (controller.s.pulsePhase==2 || controller.s.pulsePhase==3)) {
      const uint64_t pulseNow=nowUs64();
      pulseQuiet |= (controller.s.pulseOffAt && pulseNow>=controller.s.pulseOffAt && pulseNow-controller.s.pulseOffAt<cfg::PULSE_EDGE_GUARD_US);
      pulseQuiet |= (controller.s.pulseAt>pulseNow && controller.s.pulseAt-pulseNow<=cfg::PULSE_EDGE_GUARD_US);
    }
    diagnosticPulseOn.store(pulseQuiet);
    if (controller.s.load && controller.s.profile == Profile::EGO &&
        uint32_t(uint32_t(nowUs64()/1000)-protocolHeartbeatMs.load()) > 500)
      controller.fail(Fault::RMT_DRIVER,0,nowUs64());
    fullRunActive.store(controller.s.runActive);
    if(!emergencyPending() && controller.restartFullLink(nowUs64())) {
      transportHalt.store(0);requestedGeneration.store(controller.s.generation);
    }
    archiveUpdate(controller.s);
    if (controller.haltTransport()) transportHalt.store(1);
    if (!emergencyPending() && controller.recoverLink(nowUs64())) {
      xQueueReset(commandQueue);
      transportHalt.store(0);
      requestedGeneration.store(controller.s.generation);
      stateEvent("EGO link recovery: fresh handshake, load remains OFF");
    }
    if (controller.s.state != oldState || controller.s.reason != oldReason) stateEvent("state transition");
    oldState = controller.s.state; oldReason = controller.s.reason;
    const uint32_t drops = logDropsCount.load();
    if (drops != lastDrops && uxQueueSpacesAvailable(logQueue) > 1) {
      LogRecord r; r.at = nowUs64(); r.detail = 0; r.sweep.number = drops;
      r.profile = controller.s.profile;
      strlcpy(r.message,"log queue losses",sizeof(r.message)); logRecord(r); lastDrops = drops;
    }
    if (now-lastPublish >= 50000) {
      const auto ego = readEgoDiagnostics();
      controller.s.ego = ego.generation == controller.s.generation ? ego : EgoDiagnostics{};
      controller.s.badFrames = badFramesCount.load(); controller.s.captureDrops = captureDropsCount.load();
      controller.s.rearmFailures = rearmFailuresCount.load(); controller.s.logDrops = logDropsCount.load();
      publishSnapshot(controller.s); lastPublish = now;
    }
    if (wdt == ESP_OK) esp_task_wdt_reset();
    ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(5));
  }
}
