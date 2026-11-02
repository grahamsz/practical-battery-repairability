#pragma once
#include "InaMath.h"
#include "SessionMeter.h"
#include "RunMeter.h"
#include <string.h>
#include <algorithm>

// No Arduino dependencies: the exact production state machine is host tested.
// Only this model, called by TestController, may invoke the LEN writer.
class ControllerModel {
public:
  Snapshot s;
  using LoadWriter = bool (*)(bool on, uint64_t &actualTime);
  explicit ControllerModel(LoadWriter writer = nullptr) : writeLoad(writer) {}

  void reset(uint64_t now, uint32_t generation) {
    drive(false, now);
    const bool stuck = s.switchOffLatched;
    const auto policy = s.policy;
    const auto profile = s.profile;
    const float loadC=s.loadC;const uint64_t loadAt=s.loadTempAt;
    s = Snapshot{};
    s.loadC=loadC;s.loadTempAt=loadAt;
    s.policy = policy; s.profile = profile; s.generation = s.sessionId = generation; s.at = now;
    s.switchOffLatched = stuck;
    s.state = stuck ? TestState::FAULT : (profile == Profile::BENCH ? TestState::OBSERVE : TestState::WAIT_PACK);
    s.reason = stuck ? Fault::SWITCH_OFF : Fault::NONE;
    resetAt = offAt = observeAfter = lastLoadEdgeAt = now; expectedCell = historyCount = historyNext = 0;
    working = Sweep{}; workingStartCell=0; prior = InaSample{}; meter.reset();
    transportReady = false;
    benchFirstAt = benchLastAt = 0;
    for (auto &v : history) v = InaSample{};
  }

  void selectProfile(Profile profile, uint64_t now, uint32_t generation) {
    drive(false, now);
    s.profile = profile;
    reset(now, generation); // Clears all pack metadata, totals, ages and arming.
  }

  void stop(uint64_t now) {
    if(s.runActive){finish(Fault::USER_STOP,0,now);s.stopRequestedAt=now;return;}
    const bool wasLoaded=s.load;
    drive(false, now); // Always writes LOW, including in BOOT/FAULT.
    s.stopRequestedAt=now;
    if (s.state!=TestState::FAULT && s.state!=TestState::COMPLETE &&
        (wasLoaded || s.state==TestState::READY)) {
      // OFF ends this run, not the pack's diagnostic session. Keep query
      // ordering/working sweep intact; reject its transition-spanning data
      // for the next unloaded baseline. A later START is always explicit.
      s.state=TestState::OBSERVE;s.reason=Fault::USER_STOP;s.detail=0;
      observeAfter=(wasLoaded?offAt:now)+cfg::OFF_SETTLE_US;
      s.observations=0;s.benchSamples=0;benchFirstAt=benchLastAt=0;
      for(auto &v:s.baseline)v=0;
      for(auto &row:s.baselineAt)for(auto &v:row)v=0;
    }
  }

  void fail(Fault f, uint16_t detail, uint64_t now) {
    if(s.runActive && graceFault(f)) {
      s.lastLinkFault=f;s.lastLinkDetail=detail;s.lastLinkFaultAt=now;s.linkRecovering=true;
      if(!s.retryAt)s.retryAt=now+cfg::LINK_RETRY_DELAY_US;
      return;
    }
    const bool wasRunning=s.runActive,wasLoaded=s.load;
    if(s.fullRun && (f==Fault::STORAGE || f==Fault::INA_STALE || f==Fault::INA_IO))s.runEnergy.incomplete=true;
    drive(false, now);
    if(wasRunning)endRun(wasLoaded?offAt:now);
    if (s.totals.startedOnce && (s.load || s.totals.finalPending || f == Fault::SWITCH_OFF)) s.totals.incomplete = true;
    // A failed-off switch survives RESET and later faults. Power cycle is
    // required after physically repairing/disconnecting the load.
    if (f == Fault::SWITCH_OFF) s.switchOffLatched = true;
    if (s.switchOffLatched) { f = Fault::SWITCH_OFF; detail = 0; }
    const bool replace=s.state!=TestState::FAULT || f==Fault::SWITCH_OFF ||
      (recoverableLinkFault(s.reason) && !recoverableLinkFault(f));
    if (replace) {
      s.reason = f; s.detail = detail;
      s.retryAt=0;s.linkRecovering=false;
      if(!s.fullRun && s.profile==Profile::EGO && !s.cutoffLatched && recoverableLinkFault(f)) {
        s.lastLinkFault=f;s.lastLinkDetail=detail;s.lastLinkFaultAt=now;
        if(s.recoveryAttempts<cfg::LINK_MAX_RETRIES) {
          s.retryAt=now+cfg::LINK_RETRY_DELAY_US*(1ULL<<s.recoveryAttempts);
          s.linkRecovering=true;
        }
      }
    }
    s.state = TestState::FAULT;
  }

  static bool graceFault(Fault f) {
    return f==Fault::QUERY_TIMEOUT || f==Fault::TX_BUSY || f==Fault::SESSION_LOST ||
      f==Fault::CELL_STALE || f==Fault::TEMP_STALE;
  }
  bool restartFullLink(uint64_t now) {
    if(!s.runActive || !s.retryAt || now<s.retryAt)return false;
    if(s.recoveryAttempts>=cfg::LINK_MAX_RETRIES){s.retryAt=0;return false;}
    ++s.recoveryAttempts;++s.generation;++s.recoveryCount;s.session=false;
    transportReady=false;fullHandshake=false;recoveryAt=now;
    expectedCell=workingStartCell=0;working=Sweep{};
    if(s.recoveryAttempts<cfg::LINK_MAX_RETRIES)
      s.retryAt=now+cfg::LINK_HANDSHAKE_TIMEOUT_US+(cfg::LINK_RETRY_DELAY_US<<s.recoveryAttempts);
    else s.retryAt=0;
    return true;
  }
  bool startFull(const char *name,uint32_t archiveId,uint64_t now) {
    if(s.profile!=Profile::EGO || s.state!=TestState::READY || s.runActive || !archiveId || !name[0])return false;
    if(!loadTemperatureGood(now) || s.loadC>=cfg::LOAD_PAUSE_C)return false;
    s.fullRun=true;
    if(!start(now)){s.fullRun=false;return false;}
    s.archiveId=archiveId;strncpy(s.testId,name,sizeof(s.testId)-1);
    s.runActive=true;s.runStarted=s.totals.started;s.runEnded=0;s.runFinalPending=false;
    s.pulsePhase=0;s.pulseBatch=0;s.pulseAt=0;s.pulseNextAt=s.runStarted+cfg::PULSE_FIRST_US;
    s.pulseScanGraceUntil=0;s.pulseOffAt=0;s.recoveryAttempts=0;
    s.lastPackHealthy=s.complete.last;recoveryAt=0;fullHandshake=false;
    runMeter.begin(s.runStarted,s.ina,s.runEnergy);return true;
  }
  void finish(Fault reason,uint16_t detail,uint64_t now) {
    const bool wasLoaded=s.load;drive(false,now);endRun(wasLoaded?offAt:now);s.state=TestState::COMPLETE;s.reason=reason;s.detail=detail;
    s.retryAt=0;s.linkRecovering=false;s.cutoffLatched=true;
  }
  bool loadTemperatureGood(uint64_t now) const {
    return fresh(now,s.loadTempAt,cfg::LOAD_TEMP_FRESH_US) && isfinite(s.loadC) && s.loadC>=-55 && s.loadC<=125;
  }
  static bool recoverableLinkFault(Fault f) {
    return f==Fault::QUERY_TIMEOUT || f==Fault::TX_BUSY || f==Fault::SESSION_LOST ||
      f==Fault::CELL_STALE || f==Fault::TEMP_STALE || f==Fault::RMT_OVERFLOW || f==Fault::RMT_CAPTURE_DROP;
  }
  // Fresh transport generation + START/ADJUST, never a retry of an ambiguous
  // outstanding cell query. Only monitoring resumes; START stays explicit.
  bool recoverLink(uint64_t now) {
    if(s.state!=TestState::FAULT || !s.retryAt || now<s.retryAt || s.load ||
       s.profile!=Profile::EGO || s.cutoffLatched || s.switchOffLatched || !recoverableLinkFault(s.reason)) return false;
    const auto independent=independentPrerequisites(now,true);
    if(independent!=Fault::NONE){fail(independent,0,now);return false;}
    drive(false,now);
    ++s.generation;++s.recoveryCount;++s.recoveryAttempts;
    s.controlRequestId=0;s.controlAccepted=false;
    s.stopRequestedAt=now;s.retryAt=0;s.reason=Fault::NONE;s.detail=0;
    s.state=TestState::WAIT_PACK;s.session=s.haveTopology=s.haveCapacity=false;
    s.series=0;s.parallel=s.capacity=0;s.observations=0;
    s.tempC[0]=s.tempC[1]=NAN;s.tempAt[0]=s.tempAt[1]=0;
    for(auto &c:s.latest)c=Cell{};
    for(auto &c:s.loadedAtOff)c=Cell{};
    for(auto &r:s.sag)r=Sag{};
    for(auto &v:s.baseline)v=0;
    for(auto &row:s.baselineAt)for(auto &v:row)v=0;
    s.complete=Sweep{};s.ego=EgoDiagnostics{};
    working=Sweep{};expectedCell=workingStartCell=0;transportReady=false;
    resetAt=observeAfter=now;
    // Preserve session energy/history and the stopped run. INA samples keep
    // accounting continuously; missing intervals still mark results partial.
    return true;
  }

  Fault prerequisites(uint64_t now, uint16_t &detail, bool forStart = false) const {
    detail = 0;
    if (s.profile == Profile::BENCH) {
      if (!s.transportPaused) return Fault::BENCH_ARMING;
      return independentPrerequisites(now, forStart);
    }
    if(s.runActive && !forStart)return independentPrerequisites(now,false);
    if (!transportReady || !s.session) return Fault::SESSION_LOST;
    if (!s.haveTopology || s.series != 14) return Fault::TOPOLOGY;
    if (!s.haveCapacity || !s.capacity) return Fault::CAPACITY;
    for (unsigned i = 0; i < 14; ++i) {
      detail = i + 1;
      if (!s.latest[i].valid || !validCell(s.latest[i].volts)) return Fault::BAD_CELL;
      if (s.latest[i].volts <= s.policy.cutoffV) return Fault::CUTOFF;
      if (!fresh(now, s.latest[i].at, cfg::CELL_FRESH_US)) return Fault::CELL_STALE;
    }
    for (unsigned i = 0; i < 2; ++i) {
      detail = i;
      if (!isfinite(s.tempC[i])) return Fault::BAD_TEMP;
      if (!fresh(now, s.tempAt[i], cfg::TEMP_FRESH_US)) return Fault::TEMP_STALE;
      if (s.tempC[i] >= s.policy.maxPackC) return Fault::OVER_TEMP;
    }
    detail = 0;
    return independentPrerequisites(now, forStart);
  }

  Fault independentPrerequisites(uint64_t now, bool forStart) const {
    if (!s.ina.valid || (forStart && !s.ina.fresh) || !fresh(now, s.ina.at, forStart ? cfg::START_INA_FRESH_US : cfg::INA_FRESH_US))
      return Fault::INA_STALE;
    if(!isfinite(s.ina.currentA) || !isfinite(s.ina.busV))return Fault::INA_STALE;
    if(s.fullRun) {
      if(!loadTemperatureGood(now))return Fault::LOAD_SENSOR;
      if(s.ina.busV<=cfg::PACK_CUTOFF_V)return Fault::PACK_LOW;
    }
    if (s.ina.currentA < cfg::REVERSE_A) return Fault::REVERSE_CURRENT;
    if (s.ina.currentA > s.policy.maxCurrentA) return Fault::OVER_CURRENT;
    if (forStart && fabsf(s.ina.currentA) > cfg::OFF_CURRENT_A) return Fault::SWITCH_OFF;
    if (s.switchOffLatched) return Fault::SWITCH_OFF;
    if (s.profile == Profile::BENCH && (!isfinite(s.ina.busV) ||
        s.ina.busV < cfg::BENCH_MIN_V || s.ina.busV > s.policy.benchMaxV)) return Fault::BENCH_VOLTAGE;
    return Fault::NONE;
  }

  bool start(uint64_t now) {
    uint16_t detail = 0;
    if (s.state != TestState::READY) return false;
    if (s.totals.finalPending) return false;
    if(s.activeLoadUs>=s.policy.maxRunUs){fail(Fault::RUN_LIMIT,0,now);return false;}
    if (s.profile == Profile::EGO && s.observations != 3) return false;
    if (s.profile == Profile::BENCH && s.benchSamples < cfg::BENCH_SAMPLES) return false;
    Fault f = prerequisites(now, detail, true);
    if (f != Fault::NONE) { fail(f, detail, now); return false; }
    // INA238 has no hardware accumulators. Integrate only valid samples.
    s.totals = Totals{};
    segmentCoveredAtStart=0;
    s.totals.baseAt = s.ina.at;
    uint64_t actual=now;
    if (writeLoad && !writeLoad(true, actual)) { stop(now); return false; }
    lastLoadEdgeAt=actual;
    s.load = true; s.totals.startedOnce = true; s.totals.started = actual;
    s.state = TestState::DISCHARGING; s.reason = Fault::NONE;
    for (auto &v : s.sag) v = Sag{};
    return true;
  }

  void event(const CriticalEvent &e, uint64_t now) {
    if(e.kind==EventKind::LOAD_TEMP) {
      if(e.at>s.loadTempAt && e.at<=now){s.loadC=e.temperature;s.loadTempAt=e.at;}
      return;
    }
    // Pack reconnection never invalidates independent INA acquisition.
    if(e.kind==EventKind::INA){if(e.at>=resetAt && e.at<=now)sample(e.ina,now);return;}
    if (e.generation != s.generation || e.at < resetAt || e.at>now) return;
    if (e.kind == EventKind::INA) { sample(e.ina, now); return; }
    if (e.kind == EventKind::FAULT) { fail(e.fault, e.detail, now); return; }
    if (s.state == TestState::FAULT || (s.state == TestState::COMPLETE && !monitoringCutoff())) return;
    if (s.profile == Profile::BENCH) {
      if (e.kind == EventKind::TRANSPORT_PAUSED) { s.transportPaused = true; benchReady(now); }
      return; // Never create pack/cell/temperature metadata in BENCH mode.
    }
    switch (e.kind) {
      case EventKind::TRANSPORT_READY:
        transportReady = true;
        if (s.state == TestState::BOOT) s.state = TestState::WAIT_PACK;
        break;
      case EventKind::HANDSHAKE:
        if(s.runActive && s.linkRecovering){fullHandshake=true;s.retryAt=0;break;}
        if (s.state != TestState::WAIT_PACK) { fail(Fault::SESSION_LOST, 0, now); break; }
        s.state = TestState::HANDSHAKE; break;
      case EventKind::SESSION:
        if(s.runActive && s.linkRecovering){if(fullHandshake)s.session=true;else fail(Fault::EVENT_ORDER,0,now);break;}
        if (s.state != TestState::HANDSHAKE) { fail(Fault::EVENT_ORDER, 0, now); break; }
        s.session = true; break;
      case EventKind::RECOVERY_PROBE:
        if(s.runActive && s.linkRecovering) {
          // Configuration proves the command link answers, not that cell
          // telemetry is safe. Keep the original 60s deadline until a fresh
          // complete cell + temperature scan lands in completeSweep().
          s.session=true;s.retryAt=0;fullHandshake=true;
        }
        break;
      case EventKind::RECOVERY_RESUME:
        if(s.runActive && s.linkRecovering && e.index<14) {
          working=Sweep{};workingStartCell=e.index;expectedCell=e.index;
        }
        break;
      case EventKind::SPC: {
        uint8_t series = e.value >> 8;
        uint16_t parallel = (e.value & 255) + 1;
        if (series != 14 || (s.haveTopology && (series != s.series || parallel != s.parallel))) {
          fail(Fault::TOPOLOGY, e.value, now); break;
        }
        s.series = series; s.parallel = parallel; s.haveTopology = true; break;
      }
      case EventKind::CAP:
        if (!e.value) { fail(Fault::CAPACITY, 0, now); break; }
        s.capacity = e.value; s.haveCapacity = true; break;
      case EventKind::TEMP: {
        if (e.index > 1) { fail(Fault::EVENT_ORDER, e.index, now); break; }
        const float t = (float(e.value) - 32) * 5 / 9;
        if (t < -40 || t > 100) {
          s.tempC[e.index] = NAN; s.tempAt[e.index] = 0;
          fail(Fault::BAD_TEMP, e.index, now); break;
        }
        s.tempC[e.index] = t; s.tempAt[e.index] = e.at;
        if (t >= s.policy.maxPackC) { fail(Fault::OVER_TEMP, e.index, now); break; }
        if (s.state == TestState::HANDSHAKE && s.session && s.haveTopology && s.haveCapacity && s.tempAt[0] && s.tempAt[1])
          s.state = TestState::OBSERVE;
        break;
      }
      case EventKind::CELL: cell(e.index, e.value * 0.01f, e.at, now, e.requestedAt); break;
      default: break;
    }
  }

  void tick(uint64_t now) {
    s.at = now;
    meter.tick(s.energy,now);
    if(s.runFinalPending && now-s.runEnded>cfg::INA_FRESH_US){
      s.runFinalPending=false;s.runEnergy.incomplete=true;
      const auto last=std::max(s.runStarted,s.runEnergy.lastAt);
      if(s.runEnded>last){const auto missing=s.runEnded-last;++s.runEnergy.gaps;s.runEnergy.missingUs+=missing;s.runEnergy.longestGapUs=std::max(s.runEnergy.longestGapUs,missing);}
    }
    if(s.runActive) {
      const Fault independent=independentPrerequisites(now,false);
      if(independent==Fault::PACK_LOW){finish(independent,0,now);return;}
      if(independent!=Fault::NONE){fail(independent,0,now);return;}
      if(now<s.lastPackHealthy || now-s.lastPackHealthy>=cfg::PACK_GRACE_US){fail(Fault::LINK_EXPIRED,0,now);return;}
      if(now>=s.pulseScanGraceUntil && (!fresh(now,s.complete.last,cfg::CELL_FRESH_US) || !fresh(now,s.tempAt[0],cfg::TEMP_FRESH_US) || !fresh(now,s.tempAt[1],cfg::TEMP_FRESH_US))) {
        if(!s.linkRecovering)fail(Fault::CELL_STALE,0,now);
      }
      if(s.load && s.loadC>=cfg::LOAD_PAUSE_C){drive(false,now);s.state=TestState::COOLING;s.coolingAt=now;s.reason=Fault::COOLING;
        s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;}
      if(s.runActive && !s.load && s.state!=TestState::COOLING && s.pulsePhase && s.loadC>=cfg::LOAD_PAUSE_C) {
        s.state=TestState::COOLING;s.coolingAt=now;s.reason=Fault::COOLING;
        s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;
      }
      if(s.state==TestState::COOLING && now-s.coolingAt>=cfg::COOL_MIN_US && s.loadC<cfg::LOAD_RESUME_C && !s.totals.finalPending) {
        uint16_t detail=0;
        if(!s.linkRecovering && prerequisites(now,detail,true)==Fault::NONE) {
          if(s.activeLoadUs>=s.policy.maxRunUs){fail(Fault::RUN_LIMIT,0,now);return;}
          uint64_t actual=now;
          if(writeLoad && !writeLoad(true,actual)){stop(now);return;}
          lastLoadEdgeAt=actual;
          s.totals=Totals{};s.totals.startedOnce=true;s.totals.started=now;s.totals.baseAt=s.ina.at;segmentCoveredAtStart=0;
          s.load=true;s.state=TestState::DISCHARGING;s.reason=Fault::NONE;
        }
      }
      if(s.runActive && s.state!=TestState::COOLING && s.pulsePhase==0 && s.load && now>=s.pulseNextAt) {
        drive(false,now);s.pulsePhase=3;s.pulseOffAt=now;s.pulseAt=now+cfg::PULSE_REST_US;
      } else if(s.runActive && s.state!=TestState::COOLING && s.pulsePhase==3 && now>=s.pulseAt) {
        if(s.loadC>=cfg::LOAD_PAUSE_C) {
          s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;
          s.state=TestState::COOLING;s.reason=Fault::COOLING;s.coolingAt=now;
        } else {
          const Fault resumeFault=resumePulseLoad(now);
          if(resumeFault==Fault::COOLING){s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;s.state=TestState::COOLING;s.reason=Fault::COOLING;s.coolingAt=now;}
          else if(resumeFault==Fault::USER_STOP)stop(now);
          else if(resumeFault!=Fault::NONE){fail(resumeFault,0,now);return;}
          else {s.pulsePhase=1;s.pulseAt=now+cfg::PULSE_ON_US;s.pulseScanGraceUntil=s.pulseAt+cfg::PULSE_SCAN_RESUME_US;}
        }
      } else if(s.runActive && s.state!=TestState::COOLING && s.pulsePhase==1 && now>=s.pulseAt) {
        drive(false,now);s.pulsePhase=2;s.pulseOffAt=now;s.pulseAt=now+cfg::PULSE_OFF_US;
      } else if(s.runActive && s.state!=TestState::COOLING && s.pulsePhase==2 && now>=s.pulseAt) {
        if(s.loadC>=cfg::LOAD_PAUSE_C || !loadTemperatureGood(now)) {
          s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;
          s.state=TestState::COOLING;s.reason=Fault::COOLING;s.coolingAt=now;
        } else {
          const Fault resumeFault=resumePulseLoad(now);
          if(resumeFault==Fault::COOLING){s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt=now+cfg::PULSE_PERIOD_US;s.state=TestState::COOLING;s.reason=Fault::COOLING;s.coolingAt=now;}
          else if(resumeFault==Fault::USER_STOP)stop(now);
          else if(resumeFault!=Fault::NONE){fail(resumeFault,0,now);return;}
          else if(++s.pulseBatch>=cfg::PULSE_BATCHES) {
          s.pulsePhase=0;s.pulseAt=0;s.pulseNextAt+=cfg::PULSE_PERIOD_US;
          if(s.pulseNextAt<=now)s.pulseNextAt=now+cfg::PULSE_PERIOD_US;
          } else { s.pulsePhase=1;s.pulseAt=now+cfg::PULSE_ON_US;s.pulseScanGraceUntil=s.pulseAt+cfg::PULSE_SCAN_RESUME_US; }
        }
      }
    }
    if (s.totals.finalPending && now - s.totals.stopped > cfg::INA_FRESH_US) {
      s.totals.finalPending = false; s.totals.incomplete = true;
    }
    if (s.load || s.state == TestState::READY) {
      uint16_t detail;
      const Fault f = prerequisites(now, detail);
      if (f != Fault::NONE) { fail(f, detail, now); return; }
    }
    if (s.state == TestState::OBSERVE && (s.ina.at || now-resetAt > cfg::INA_FRESH_US) &&
        (!s.ina.valid || !fresh(now, s.ina.at, cfg::INA_FRESH_US))) {
      fail(Fault::INA_STALE, 0, now); return;
    }
    if (s.profile == Profile::BENCH && s.state == TestState::OBSERVE &&
        !s.transportPaused && now-resetAt > 1000000) { fail(Fault::BENCH_ARMING, 0, now); return; }
    if (s.load) {
      const uint64_t loadedFor=now>=s.totals.started?now-s.totals.started:0;
      if (s.profile == Profile::BENCH && loadedFor >= cfg::BENCH_RUN_US) {
        drive(false, now); s.state = TestState::COMPLETE; s.reason = Fault::BENCH_DONE; s.detail = 0;
      } else if (s.activeLoadUs + loadedFor >= s.policy.maxRunUs) fail(Fault::RUN_LIMIT, 0, now);
      else if (loadedFor > cfg::LOAD_SETTLE_US && s.ina.currentA < cfg::MIN_LOAD_A)
        fail(Fault::NO_LOAD, 0, now);
    }
  }

  static bool fresh(uint64_t now, uint64_t then, uint64_t maxAge) { return then && now >= then && now - then <= maxAge; }
  static bool validCell(float v) { return isfinite(v) && v >= 0.50f && v <= 4.50f; }
  bool monitoringCutoff() const { return !s.fullRun && s.profile==Profile::EGO && s.state==TestState::COMPLETE && s.reason==Fault::CUTOFF; }
  bool haltTransport() const { return s.state==TestState::FAULT || (s.state==TestState::COMPLETE && !monitoringCutoff()); }

private:
  LoadWriter writeLoad;
  SessionMeter meter;
  RunMeter runMeter;
  bool fullHandshake=false;
  uint64_t recoveryAt=0;
  void endRun(uint64_t now) {
    if(!s.runActive)return;
    s.runActive=false;s.runEnded=now;s.runFinalPending=true;runMeter.end(now);
  }
  bool transportReady = false;
  uint64_t resetAt = 0, offAt = 0, observeAfter = 0, lastLoadEdgeAt = 0;
  uint64_t segmentCoveredAtStart = 0;
  uint64_t benchFirstAt = 0, benchLastAt = 0;
  Sweep working;
  uint8_t expectedCell = 0, workingStartCell = 0;
  InaSample history[cfg::HISTORY_SIZE], prior;
  unsigned historyCount = 0, historyNext = 0;

  void drive(bool on, uint64_t now) {
    if (on) return; // The sole ON path is start(), after all checks.
    uint64_t actual=now;
    if (writeLoad) writeLoad(false, actual);
    if (s.load) {
      offAt = lastLoadEdgeAt = actual; s.totals.stopped = actual; s.totals.finalPending = true;
      s.activeLoadUs+=actual-s.totals.started;
      s.recoveryStarted=actual;
      for(unsigned i=0;i<14;++i){
        s.loadedAtOff[i]=s.latest[i];
        if(!fresh(actual,s.latest[i].at,cfg::CELL_FRESH_US) || s.latest[i].at<=s.totals.started+cfg::LOAD_SETTLE_US)
          s.loadedAtOff[i].valid=false;
      }
    }
    s.load = false;
  }

  Fault resumePulseLoad(uint64_t now) {
    if(!s.runActive || s.state==TestState::FAULT || s.state==TestState::COMPLETE)return Fault::EVENT_ORDER;
    if(!loadTemperatureGood(now))return Fault::LOAD_SENSOR;
    if(s.loadC>=cfg::LOAD_PAUSE_C)return Fault::COOLING;
    if(!s.lastPackHealthy || now<s.lastPackHealthy || now-s.lastPackHealthy>=cfg::PACK_GRACE_US)return Fault::LINK_EXPIRED;
    if(s.activeLoadUs>=s.policy.maxRunUs)return Fault::RUN_LIMIT;
    // During the allowed pack-link grace, the latest complete cell/pack
    // readings remain usable for cutoff checks. Requiring fresh cell replies
    // here would turn a permitted timeout into an immediate pulse failure.
    bool packFresh=fresh(now,s.complete.last,cfg::CELL_FRESH_US) &&
      fresh(now,s.tempAt[0],cfg::TEMP_FRESH_US) && fresh(now,s.tempAt[1],cfg::TEMP_FRESH_US);
    for(unsigned i=0;i<14;++i)packFresh &= fresh(now,s.latest[i].at,cfg::CELL_FRESH_US);
    if(packFresh) {
      uint16_t detail=0;const Fault f=prerequisites(now,detail,true);if(f!=Fault::NONE)return f;
    } else {
      for(unsigned i=0;i<14;++i) {
        if(!s.latest[i].valid || !validCell(s.latest[i].volts))return Fault::BAD_CELL;
        if(s.latest[i].volts<=s.policy.cutoffV)return Fault::CUTOFF;
      }
      for(unsigned i=0;i<2;++i) {
        if(!isfinite(s.tempC[i]))return Fault::BAD_TEMP;
        if(s.tempC[i]>=s.policy.maxPackC)return Fault::OVER_TEMP;
      }
      const Fault f=independentPrerequisites(now,true);if(f!=Fault::NONE)return f;
    }
    if(fabsf(s.ina.currentA)>cfg::OFF_CURRENT_A)return Fault::SWITCH_OFF;
    uint64_t actual=now;
    if(writeLoad && !writeLoad(true,actual))return Fault::USER_STOP;
    // Keep cumulative Ah/Wh totals; reset only the current LEN interval.
    s.totals.startedOnce=true;s.totals.started=actual;s.totals.stopped=0;
    s.totals.finalPending=false;s.totals.finalAt=0;s.totals.baseAt=s.ina.at;
    segmentCoveredAtStart=s.totals.coveredUs;
    lastLoadEdgeAt=actual;s.load=true;s.state=TestState::DISCHARGING;s.reason=Fault::NONE;
    return Fault::NONE;
  }

  void sample(const InaSample &v, uint64_t now) {
    if (v.at < resetAt) return;
    meter.sample(s.energy,v);
    if(s.runActive || s.runFinalPending)runMeter.sample(v,s.runEnergy,s.runFinalPending);
    if (!v.valid) {
      // Either load edge can split the INA238's sequential ADC conversions,
      // leaving shunt/current/power registers from different load states.
      // Ignore only that transient mismatch for two conversion intervals;
      // preserve accounting gaps and independent current/voltage cutoffs.
      if(v.error==Fault::INA_MISMATCH && lastLoadEdgeAt && v.at>=lastLoadEdgeAt &&
         v.at-lastLoadEdgeAt<cfg::INA_MISMATCH_SETTLE_US) {
        if(v.currentA>s.policy.maxCurrentA){fail(Fault::OVER_CURRENT,0,now);return;}
        if(v.currentA<cfg::REVERSE_A){fail(Fault::REVERSE_CURRENT,0,now);return;}
        if(s.fullRun && v.busV<=cfg::PACK_CUTOFF_V){finish(Fault::PACK_LOW,0,now);return;}
        s.ina.fresh=false;s.ina.readUs=v.readUs;s.ina.errorDetail=v.errorDetail;
        return;
      }
      if(v.error!=Fault::NONE || v.fresh) {
        if (s.totals.startedOnce && (s.load || s.totals.finalPending)) s.totals.incomplete = true;
        prior.valid = false;
      }
      if (s.profile == Profile::BENCH && s.state == TestState::OBSERVE) {
        s.benchSamples = 0; benchFirstAt = benchLastAt = 0;
      }
      // An old conversion is not a new sample: do not advance its age.
      s.ina.fresh = false;
      s.ina.readUs = v.readUs; s.ina.errorDetail = v.errorDetail;
      if (v.error != Fault::NONE) { s.ina.valid = false; s.ina.error = v.error; s.ina.flags = v.flags; }
      if (v.error != Fault::NONE) fail(v.error, v.errorDetail?v.errorDetail:v.flags, now);
      return;
    }
    if(s.ina.at && v.at<=s.ina.at) return; // Old deliveries cannot alter safety readings.
    s.ina = v; // Retain measured current even after an OFF command.
    if (v.currentA > s.policy.maxCurrentA) fail(Fault::OVER_CURRENT, 0, now);
    if (v.currentA < cfg::REVERSE_A) fail(Fault::REVERSE_CURRENT, 0, now);
    if (!s.load && v.at >= offAt + cfg::OFF_SETTLE_US && v.currentA > cfg::OFF_CURRENT_A)
      fail(Fault::SWITCH_OFF, 0, now);
    if (s.profile == Profile::BENCH && (s.load || s.state == TestState::READY || s.state == TestState::OBSERVE)) {
      if (!isfinite(v.busV) || v.busV < cfg::BENCH_MIN_V || v.busV > s.policy.benchMaxV)
        fail(Fault::BENCH_VOLTAGE, 0, now);
      if (s.state == TestState::OBSERVE && v.at>=observeAfter) {
        const bool consecutive = v.fresh && fabsf(v.currentA) <= cfg::OFF_CURRENT_A &&
          (!benchLastAt || (v.at > benchLastAt && v.at-benchLastAt <= cfg::MAX_INTEGRATE_GAP_US));
        if (!consecutive) { s.benchSamples = 0; benchFirstAt = 0; }
        if (v.fresh && fabsf(v.currentA) <= cfg::OFF_CURRENT_A) {
          if (!s.benchSamples) benchFirstAt = v.at;
          if (s.benchSamples < cfg::BENCH_SAMPLES) ++s.benchSamples;
          benchLastAt = v.at;
          benchReady(now);
        } else benchLastAt = 0;
      }
    }

    if (s.totals.startedOnce && (s.load || s.totals.finalPending)) {
      if (prior.valid && v.at > prior.at) {
        const uint64_t lo = std::max(prior.at, s.totals.started);
        const uint64_t hi = s.totals.stopped ? std::min(v.at, s.totals.stopped) : v.at;
        if (hi > lo) {
          if (v.at - prior.at <= cfg::MAX_INTEGRATE_GAP_US) {
            // Clip the trapezoid to the actual LEN transition times. Endpoint
            // interpolation is approximate (50.5ms ADC conversion window).
            const double a = double(lo - prior.at) / double(v.at - prior.at);
            const double b = double(hi - prior.at) / double(v.at - prior.at);
            const double hours = double(hi - lo) / 3.6e9;
            const auto integrate = [a,b,hours](double x, double y) {
              return (x + (y-x)*(a+b)*0.5) * hours;
            };
            s.totals.ah += integrate(prior.currentA, v.currentA);
            s.totals.wh += integrate(prior.powerW, v.powerW);
            s.totals.shuntAh += integrate(prior.shuntV/cfg::SHUNT_OHMS, v.shuntV/cfg::SHUNT_OHMS);
            s.totals.registerWh += integrate(prior.registerPowerW, v.registerPowerW);
            s.totals.coveredUs += hi-lo;
          } else { s.totals.incomplete = true; fail(Fault::INA_STALE, 0, now); }
        }
      } else s.totals.incomplete = true;
      if (s.totals.finalPending && v.at >= s.totals.stopped + cfg::CONVERSION_US) {
        s.totals.finalPending = false; s.totals.finalAt = v.at;
        if (s.totals.coveredUs-segmentCoveredAtStart != s.totals.stopped-s.totals.started) s.totals.incomplete = true;
      }
    }
    history[historyNext] = v;
    historyNext = (historyNext + 1) % cfg::HISTORY_SIZE;
    if (historyCount < cfg::HISTORY_SIZE) ++historyCount;
    prior = v;
  }

  void benchReady(uint64_t now) {
    if (s.state == TestState::OBSERVE && s.transportPaused && s.benchSamples >= cfg::BENCH_SAMPLES &&
        benchLastAt >= benchFirstAt + cfg::BENCH_OBSERVE_US &&
        independentPrerequisites(now, true) == Fault::NONE && !s.totals.finalPending) { s.state = TestState::READY; s.reason=Fault::NONE; }
  }

  void matchCurrent(Cell &c) const {
    const InaSample *best = nullptr, *neighbor = nullptr;
    uint64_t distance = UINT64_MAX;
    for (unsigned i = 0; i < historyCount; ++i) {
      const auto &v = history[i];
      if (!v.valid) continue;
      const uint64_t d = v.at > c.at ? v.at - c.at : c.at - v.at;
      if (d < distance) { distance = d; best = &v; }
    }
    if (!best || distance > cfg::CURRENT_MATCH_US) return;
    uint64_t near = UINT64_MAX;
    for (unsigned i = 0; i < historyCount; ++i) {
      const auto &v = history[i];
      if (&v == best || !v.valid) continue;
      const uint64_t d = v.at > best->at ? v.at - best->at : best->at - v.at;
      if (d < near) { near = d; neighbor = &v; }
    }
    c.currentA = best->currentA; c.currentAgeUs = uint32_t(distance);
    c.currentValid = neighbor && near <= cfg::MAX_INTEGRATE_GAP_US &&
      fabsf(best->currentA - neighbor->currentA) <= cfg::CURRENT_CHANGE_A;
    if (s.load && (best->at < s.totals.started + cfg::LOAD_SETTLE_US ||
                  (neighbor && neighbor->at < s.totals.started + cfg::LOAD_SETTLE_US))) c.currentValid = false;
  }

  void cell(unsigned i, float volts, uint64_t at, uint64_t now, uint64_t requestedAt) {
    if (i >= 14 || i != expectedCell || !(s.state == TestState::OBSERVE || s.state == TestState::READY || s.load || s.state==TestState::COOLING || s.runActive || monitoringCutoff())) {
      fail(Fault::EVENT_ORDER, i + 1, now); return;
    }
    if (!validCell(volts)) { s.latest[i].valid = false; fail(Fault::BAD_CELL, i + 1, now); return; }
    Cell c; c.volts = volts; c.at = at; c.valid = true;
    matchCurrent(c); s.latest[i] = c;
    if (volts <= s.policy.cutoffV && !monitoringCutoff()) {
      if(s.runActive){finish(Fault::CUTOFF,i+1,now);return;}
      if (s.load) { drive(false, now); s.state = TestState::COMPLETE; s.reason = Fault::CUTOFF; s.detail = i + 1; s.cutoffLatched=true; }
      else { fail(Fault::CUTOFF, i + 1, now); return; }
    }
    if (i==workingStartCell) { working = Sweep{}; working.first = at; working.requestedAt = requestedAt ? requestedAt : at; }
    working.cell[i] = c;
    expectedCell = (i + 1) % 14;
    if (i != (unsigned(workingStartCell)+13)%14) return;
    working.last = at; working.valid = true; working.number = s.complete.number + 1;
    working.sum = 0; working.minV = 100; working.maxV = -1;
    for (unsigned j = 0; j < 14; ++j) {
      const float v = working.cell[j].volts;
      working.sum += v;
      if (v < working.minV) { working.minV = v; working.minIndex = j + 1; }
      if (v > working.maxV) { working.maxV = v; working.maxIndex = j + 1; }
    }
    working.spreadV = working.maxV - working.minV;
    s.complete = working;
    expectedCell=workingStartCell=0;
    if(s.runActive && s.session && transportReady && working.first>=recoveryAt &&
       fresh(now,working.first,cfg::CELL_FRESH_US) &&
       s.tempAt[0]>=recoveryAt && s.tempAt[1]>=recoveryAt &&
       fresh(now,s.tempAt[0],cfg::TEMP_FRESH_US) && fresh(now,s.tempAt[1],cfg::TEMP_FRESH_US)) {
      s.lastPackHealthy=working.last;s.linkRecovering=false;s.retryAt=0;s.recoveryAttempts=0;
    }
    if (s.state == TestState::OBSERVE) {
      if(working.requestedAt<observeAfter || working.first<observeAfter) return;
      uint16_t detail;
      const Fault f = prerequisites(now, detail);
      if (f != Fault::NONE) { fail(f, detail, now); return; }
      if (fabsf(s.ina.currentA) > cfg::OFF_CURRENT_A) { fail(Fault::SWITCH_OFF, 0, now); return; }
      for (unsigned j = 0; j < 14; ++j) {
        if (!working.cell[j].currentValid || fabsf(working.cell[j].currentA) > cfg::OFF_CURRENT_A) {
          fail(Fault::INA_STALE, j + 1, now); return;
        }
        s.baseline[j] += working.cell[j].volts / 3.0f;
        s.baselineAt[s.observations][j] = working.cell[j].at;
      }
      if (++s.observations == 3) {s.state = TestState::READY;s.reason=Fault::NONE;s.linkRecovering=false;s.recoveryAttempts=0;}
    } else if (s.load && working.first > s.totals.started + cfg::LOAD_SETTLE_US) {
      // Entire steady-load sweep must be after the transition/settling time.
      for (unsigned j = 0; j < 14; ++j) {
        auto &r = s.sag[j]; const auto &v = working.cell[j];
        r = Sag{}; r.at = v.at; r.currentA = v.currentA; r.currentAgeUs = v.currentAgeUs;
        r.volts = s.baseline[j] - v.volts;
        r.valid = v.currentValid && v.currentA >= cfg::MIN_RESISTANCE_A;
        if (r.valid) r.ohms = r.volts / v.currentA;
      }
    }
  }
};
