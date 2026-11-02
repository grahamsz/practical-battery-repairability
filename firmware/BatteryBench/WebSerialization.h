#pragma once
#include "WebModel.h"
#include "JsonWriter.h"
#include "EgoTrace.h"
#include <time.h>

inline void writeEgoTraceJson(JsonWriter &j,const EgoTrace &trace,uint64_t nowUs,time_t unixNow) {
  const bool clockSynced=unixNow>=1704067200;
  j.add("{\"version\":\"%s\",\"frozen\":%s,\"clockSynced\":%s,\"entries\":[",cfg::VERSION,trace.frozen?"true":"false",clockSynced?"true":"false");
  for(unsigned i=0;i<trace.count;++i) {
    if(i)j.add(",");
    const auto &e=trace.at(i);
    const char *kind=e.kind==EgoTraceKind::RX?"RX":e.kind==EgoTraceKind::TX?"TX":e.kind==EgoTraceKind::TX_DONE?"TX_DONE":"FAULT";
    j.add("{\"kind\":\"%s\",\"atUs\":%llu,\"atUtc\":",kind,(unsigned long long)e.at);
    if(clockSynced && e.at<=nowUs) {
      const time_t stamp=unixNow-time_t((nowUs-e.at)/1000000ULL);
      struct tm utc={};char text[24];
      if(gmtime_r(&stamp,&utc) && strftime(text,sizeof(text),"%Y-%m-%dT%H:%M:%SZ",&utc))j.add("\"%s\"",text);
      else j.add("null");
    } else j.add("null");
    j.add(",\"generation\":%lu,\"epoch\":%lu,\"detail\":%u,\"result\":\"%s\",\"bytesHex\":\"",
      (unsigned long)e.generation,(unsigned long)e.epoch,e.detail,
      e.kind==EgoTraceKind::RX?egoFrameName(e.result):e.kind==EgoTraceKind::FAULT?faultName(Fault(e.result)):"none");
    for(unsigned b=0;b<9;++b)j.add("%02x",unsigned(e.bytes[b]));
    j.add("\",\"gpioEdges\":%lu,\"outputSignal\":%u,\"outputEnabled\":%s,\"openDrain\":%s,\"symbols\":[",
      (unsigned long)e.gpioEdges,e.outputSignal,e.outputEnabled?"true":"false",e.openDrain?"true":"false");
    for(unsigned n=0;n<e.count && n<96;++n){if(n)j.add(",");j.add("%lu",(unsigned long)e.symbols[n]);}
    j.add("]}");
  }
  j.add("]}");
}

// Read-only transport diagnostics for pack-powered operation without USB.
// Controller and transport are separate snapshots: expose both generations.
inline void writeDiagnosticsJson(JsonWriter &j, const Snapshot &s, const EgoDiagnostics &d, uint64_t now) {
  j.add("{\"version\":\"%s\",\"nowUs\":%llu,\"generation\":%lu,\"state\":\"%s\",\"load\":%s,\"reason\":\"%s\",\"detail\":%u,",
    cfg::VERSION,(unsigned long long)now,(unsigned long)s.generation,stateName(s.state),s.load?"true":"false",faultName(s.reason),s.detail);
  j.add("\"lastLinkFault\":\"%s\",\"lastLinkDetail\":%u,\"lastLinkFaultAtUs\":%llu,\"ego\":{\"generation\":%lu,\"state\":\"%s\",\"gpio\":%d",
    faultName(s.lastLinkFault),s.lastLinkDetail,(unsigned long long)s.lastLinkFaultAt,(unsigned long)d.generation,egoLinkName(d.state),cfg::EGO);
  const auto number=[&](const char *name,uint64_t value){j.add(",\"%s\":%llu",name,(unsigned long long)value);};
  const auto flag=[&](const char *name,bool value){j.add(",\"%s\":%s",name,value?"true":"false");};
  number("atUs",d.at);number("activityAtUs",d.activityAt);number("frameAtUs",d.frameAt);
  flag("lineHigh",d.lineHigh);flag("receiving",d.receiving);flag("transmitting",d.transmitting);flag("halted",d.halted);
  number("frames",d.frames);number("commands",d.commands);number("status",d.status);
  number("starts",d.starts);number("adjusts",d.adjusts);number("sent",d.sent);
  number("crcErrors",d.crcErrors);number("timingErrors",d.timingErrors);number("lengthErrors",d.lengthErrors);
  number("symbols",d.symbols);number("bits",d.bits);number("shortestLowUs",d.shortestLow);number("longestLowUs",d.longestLow);
  j.add(",\"lastKind\":\"%s\",\"lastWireHex\":\"",egoFrameName(d.lastKind));
  // Wire bytes can contain arbitrary characters; hex keeps JSON well-formed.
  for(unsigned i=0;i<6;++i)j.add("%02x",unsigned(uint8_t(d.lastWire[i])));
  j.add("\"");number("lastValue",d.lastValue);
  number("callbackAtUs",d.callbackAt);number("callbacks",d.callbacks);number("idleCallbacks",d.idleCallbacks);
  number("lowCallbacks",d.lowCallbacks);number("queued",d.queued);number("staleEpochs",d.staleEpochs);
  number("callbackSymbols",d.callbackSymbols);number("callbackFirst",d.callbackFirst);
  j.add(",\"rxChannel\":%d,\"inputGpio\":%d",int(d.rxChannel),int(d.inputGpio));
  flag("hardwareEnabled",d.hardwareEnabled);flag("filterEnabled",d.filterEnabled);
  number("clockDivider",d.clockDivider);number("idleTicks",d.idleTicks);number("filterTicks",d.filterTicks);
  number("memoryBlocks",d.memoryBlocks);number("hardwareStatus",d.hardwareStatus);number("hardwareInterrupts",d.hardwareInterrupts);
  j.add("},\"captureDrops\":%lu,\"rearmFailures\":%lu}",(unsigned long)s.captureDrops,(unsigned long)s.rearmFailures);
}

// Same bounded serializer is compiled into firmware and host contract tests.
inline void writeStateJson(JsonWriter &j, const Snapshot &s, const NetworkSnapshot &net, uint64_t now, const char *token, unsigned historyCapacity) {
  const auto p=chartPoint(s,now);
  j.add("{\"version\":\"%s\",\"boot\":\"%s\",\"token\":\"%s\",\"generation\":%lu,\"now\":%llu,\"state\":\"%s\",\"profile\":\"%s\",\"reason\":\"%s\",\"detail\":%u,\"load\":%s,\"canStart\":%s,\"switchOffLatched\":%s,",
    cfg::VERSION,token,token,(unsigned long)s.generation,(unsigned long long)(now/1000),stateName(s.state),profileName(s.profile),faultName(s.reason),s.detail,s.load?"true":"false",s.state==TestState::READY?"true":"false",s.switchOffLatched?"true":"false");
  j.add("\"sessionId\":%lu,\"linkRecovering\":%s,\"retryAt\":%llu,\"recoveryAttempts\":%u,\"recoveryCount\":%lu,\"lastLinkFault\":\"%s\",",
    (unsigned long)s.sessionId,s.linkRecovering?"true":"false",(unsigned long long)(s.retryAt/1000),s.recoveryAttempts,(unsigned long)s.recoveryCount,faultName(s.lastLinkFault));
  j.add("\"observations\":%u,\"series\":%u,\"parallel\":%u,\"nominalAh\":",s.observations,s.haveTopology?s.series:0,s.haveTopology?s.parallel:0);
  j.number(s.haveTopology&&s.haveCapacity?s.capacity*s.parallel*0.01:NAN,2);
  j.add(",\"voltage\":");j.number(p.voltage);j.add(",\"current\":");j.number(p.current);j.add(",\"power\":");j.number(p.power);
  j.add(",\"pack0\":");j.number(p.pack0,1);j.add(",\"pack1\":");j.number(p.pack1,1);j.add(",\"board\":");j.number(p.board,1);
  j.add(",\"shuntV\":");j.number(isfinite(p.current)?s.ina.shuntV:NAN,6);
  j.add(",\"loadStarted\":%llu,\"recoveryStarted\":%llu,\"stopRequestedAt\":%llu,\"activeLoadSeconds\":%.3f,",
    (unsigned long long)(s.totals.startedOnce?s.totals.started/1000:0),
    (unsigned long long)(s.recoveryStarted/1000),(unsigned long long)(s.stopRequestedAt/1000),
    (s.activeLoadUs+(s.load?now-s.totals.started:0))*1e-6);
  j.add("\"reobserving\":%s",s.state==TestState::OBSERVE && s.reason==Fault::USER_STOP?"true":"false");
  j.add(",\"loadTemperature\":");j.number(p.resistor,2);
  j.add(",\"loadSensorFitted\":%s,\"inaAge\":",isfinite(p.resistor)?"true":"false");j.number(s.ina.at?(now-s.ina.at)*1e-6:NAN);
  j.add(",\"inaReadUs\":%lu,\"inaLastError\":\"%s\"",(unsigned long)s.ina.readUs,faultName(s.ina.error));
  j.add(",\"tempAge\":[");for(unsigned i=0;i<2;++i){if(i)j.add(",");j.number(s.tempAt[i]?(now-s.tempAt[i])*1e-6:NAN);}j.add("]");
  j.add(",\"energy\":{\"ah\":");j.number(s.energy.ah,6);j.add(",\"wh\":");j.number(s.energy.wh,6);
  j.add(",\"started\":%llu,\"coveredSeconds\":%.3f,\"incomplete\":%s,\"gaps\":%lu,\"missingSeconds\":%.3f,\"longestGapSeconds\":%.3f,\"readErrors\":%lu,\"lastError\":\"%s\"},\"run\":{\"ah\":%.6f,\"wh\":%.6f,\"seconds\":%.1f,\"incomplete\":%s},",
    (unsigned long long)(s.energy.started/1000),s.energy.coveredUs*1e-6,s.energy.incomplete?"true":"false",
    (unsigned long)s.energy.gaps,s.energy.missingUs*1e-6,s.energy.longestGapUs*1e-6,(unsigned long)s.energy.readErrors,faultName(s.energy.lastError),s.totals.ah,s.totals.wh,
    s.totals.startedOnce?((s.totals.stopped?s.totals.stopped:now)-s.totals.started)*1e-6:0,s.totals.incomplete?"true":"false");
  j.add("\"discharge\":{\"id\":%lu,\"name\":\"%s\",\"active\":%s,\"saving\":%s,\"ah\":%.9f,\"wh\":%.9f,\"incomplete\":%s,\"seconds\":%.1f,\"packGraceSeconds\":%.1f,\"coolMinSeconds\":%.1f,\"pulsePhase\":%u,\"pulseBatch\":%u,\"pulseNextSeconds\":%.1f},",
    (unsigned long)s.archiveId,s.testId,s.runActive?"true":"false",s.runFinalPending?"true":"false",s.runEnergy.ah,s.runEnergy.wh,s.runEnergy.incomplete?"true":"false",
    s.runStarted?((s.runEnded?s.runEnded:now)-s.runStarted)*1e-6:0,
    s.runActive && now>=s.lastPackHealthy && now-s.lastPackHealthy<cfg::PACK_GRACE_US?(cfg::PACK_GRACE_US-(now-s.lastPackHealthy))*1e-6:0,
    s.state==TestState::COOLING && now>=s.coolingAt && now-s.coolingAt<cfg::COOL_MIN_US?(cfg::COOL_MIN_US-(now-s.coolingAt))*1e-6:0,
    s.pulsePhase,s.pulseBatch,s.pulseNextAt>now?(s.pulseNextAt-now)*1e-6:0);
  j.add("\"estimate\":{\"enabled\":%s,\"board5VW\":%.3f,\"buckEfficiency\":%.3f,\"overheadW\":",cfg::ESTIMATE_OVERHEAD?"true":"false",cfg::EST_BOARD_5V_W,cfg::EST_BUCK_EFFICIENCY);
  j.number(p.overheadW);j.add(",\"overheadA\":");j.number(estimatedOverheadA(p.voltage),6);
  j.add(",\"current\":");j.number(p.estimatedCurrent);j.add(",\"power\":");j.number(p.estimatedPower);
  j.add(",\"ah\":%.6f,\"wh\":%.6f,\"incomplete\":%s},",s.energy.ah+s.energy.overheadAh,s.energy.wh+s.energy.overheadWh,p.estimatedIncomplete?"true":"false");
  j.add("\"control\":{\"id\":%lu,\"accepted\":%s},\"wifi\":{\"ip\":\"%s\",\"rssi\":%d,\"historySeconds\":%u},\"policy\":{\"cutoffV\":%.2f,\"maxPackC\":%.1f,\"maxCurrentA\":%.2f,\"maxHours\":%.2f},\"cells\":[",
    (unsigned long)s.controlRequestId,s.controlAccepted?"true":"false",net.ip,int(net.rssi),historyCapacity,double(s.policy.cutoffV),double(s.policy.maxPackC),double(s.policy.maxCurrentA),s.policy.maxRunUs/3.6e9);
  for(unsigned i=0;i<14;++i){
    if(i)j.add(",");
    const auto &c=s.latest[i];
    j.add("{\"v\":");j.number(c.valid?c.volts:NAN,2);j.add(",\"age\":");j.number(c.at?(now-c.at)*1e-6:NAN,1);
    j.add(",\"stale\":%s,\"sag\":",telemetryFresh(now,c.at,cfg::CELL_FRESH_US)?"false":"true");j.number(s.sag[i].at?s.sag[i].volts:NAN);
    j.add(",\"mohm\":");j.number(s.sag[i].valid?s.sag[i].ohms*1000:NAN,1);
    j.add(",\"resistanceAge\":");j.number(s.sag[i].at?(now-s.sag[i].at)*1e-6:NAN,1);
    const bool rebound=!s.load && s.recoveryStarted && c.valid && c.at>s.recoveryStarted && s.loadedAtOff[i].valid &&
      telemetryFresh(now,c.at,cfg::CELL_FRESH_US);
    j.add(",\"reboundMV\":");j.number(rebound?(c.volts-s.loadedAtOff[i].volts)*1000:NAN,0);
    j.add(",\"reboundSeconds\":");j.number(rebound?(c.at-s.recoveryStarted)*1e-6:NAN,2);
    j.add(",\"beforeOffAge\":");j.number(s.loadedAtOff[i].valid?(s.recoveryStarted-s.loadedAtOff[i].at)*1e-6:NAN,2);j.add("}");
  }
  j.add("]}");
}

inline void writeChartPointJson(JsonWriter &j, const ChartPoint &p) {
  j.add("[%llu,%lu,",(unsigned long long)(p.at/1000),(unsigned long)p.sequence);
  const float values[]={p.voltage,p.current,p.power,p.pack0,p.pack1,p.board,p.ah,p.wh};
  for(unsigned k=0;k<8;++k){if(k)j.add(",");j.number(values[k],k>=6?6:3);}
  j.add(",%u,%u,[",p.load,p.incomplete);
  for(unsigned group=0;group<14;++group){
    if(group)j.add(",");
    j.add("[");j.number(p.groupV[group],2);
    j.add(",%lu]",(unsigned long)p.groupAgeMs[group]);
  }
  j.add("],");j.number(p.estimatedCurrent);j.add(",");j.number(p.estimatedPower);
  j.add(",");j.number(p.estimatedAh,6);j.add(",");j.number(p.estimatedWh,6);
  j.add(",");j.number(p.overheadW);j.add(",%u,",p.estimatedIncomplete);j.number(p.resistor,2);j.add("]");
}
