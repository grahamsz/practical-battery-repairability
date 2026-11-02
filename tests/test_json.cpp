#include "WebSerialization.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
int main() {
  char buffer[16000];Snapshot s;NetworkSnapshot net;
  { JsonWriter j(buffer,sizeof(buffer));writeStateJson(j,s,net,1000000,"test-only",14400);if(!j.ok())return 1;puts(j.data()); }
  s.state=TestState::READY;s.series=14;s.parallel=2;s.capacity=250;s.haveCapacity=s.haveTopology=true;
  s.ina.valid=s.ina.fresh=true;s.ina.at=1000000;s.ina.busV=53.3;s.ina.currentA=2.5;s.ina.powerW=133.25;s.ina.dieC=32;
  s.tempAt[0]=s.tempAt[1]=1000000;s.tempC[0]=25;s.tempC[1]=26;
  s.energy.ah=1.234567;s.energy.wh=65.4321;s.energy.started=1000;s.energy.coveredUs=999000;
  for(auto &cell:s.latest){cell.valid=true;cell.at=1000000;cell.volts=3.81;}
  { JsonWriter j(buffer,sizeof(buffer));writeStateJson(j,s,net,1100000,"test-only",14400);if(!j.ok())return 1;puts(j.data()); }
  s.state=TestState::FAULT;s.reason=Fault::SWITCH_OFF;s.switchOffLatched=true;s.energy.incomplete=true;
  { JsonWriter j(buffer,sizeof(buffer));writeStateJson(j,s,net,13000000,"test-only",14400);if(!j.ok())return 1;puts(j.data()); }
  s.state=TestState::OBSERVE;s.reason=Fault::USER_STOP;s.switchOffLatched=false;s.recoveryStarted=900000;
  s.totals.startedOnce=true;s.totals.started=500123;s.totals.stopped=900000;
  s.ina.currentA=-0.002;s.ina.powerW=-0.1066;s.ina.shuntV=-0.000020;s.ina.fresh=false;
  s.ina.readUs=12345;
  s.loadedAtOff[0].valid=true;s.loadedAtOff[0].volts=3.71;s.loadedAtOff[0].at=800000;
  s.sag[0].valid=true;s.sag[0].ohms=.05;s.sag[0].at=800000;
  s.energy.gaps=2;s.energy.missingUs=1500000;s.energy.longestGapUs=1000000;
  s.energy.readErrors=1;s.energy.lastError=Fault::INA_IO;
  { JsonWriter j(buffer,sizeof(buffer));writeStateJson(j,s,net,1100000,"test-only",14400);if(!j.ok())return 1;puts(j.data()); }
  auto p=chartPoint(s,1100000);p.sequence=10;
  { JsonWriter j(buffer,sizeof(buffer));writeChartPointJson(j,p);if(!j.ok())return 1;puts(j.data()); }
  // Check maximum production history batch, large session values and nulls.
  static char batch[256*1024];p.at=UINT64_MAX;p.sequence=UINT32_MAX;p.ah=1e6;p.wh=1e6;
  for(unsigned i=0;i<14;++i){p.groupAgeMs[i]=3000;p.groupV[i]=i%2?4.5:NAN;}
  JsonWriter j(batch,sizeof(batch));j.add("[");
  for(unsigned i=0;i<cfg::WEB_HISTORY_BATCH;++i){if(i)j.add(",");writeChartPointJson(j,p);}
  j.add("]");if(!j.ok())return 1;puts(j.data());
  s.loadC=79.75;s.loadTempAt=1000000;s.fullRun=s.runActive=true;s.archiveId=3;snprintf(s.testId,sizeof(s.testId),"Pack-A");s.runStarted=500000;s.lastPackHealthy=1000000;s.runEnergy.ah=2.5;s.runEnergy.wh=125;
  {JsonWriter named(buffer,sizeof(buffer));writeStateJson(named,s,net,1100000,"test-only",14400);if(!named.ok())return 1;puts(named.data());}
  {JsonWriter named(buffer,sizeof(buffer));writeStateJson(named,s,net,13000000,"test-only",14400);if(!named.ok())return 1;puts(named.data());}
  s.lastLinkFault=Fault::QUERY_TIMEOUT;s.lastLinkDetail=300;s.lastLinkFaultAt=1000000;
  EgoDiagnostics d;d.generation=2;d.state=EgoLinkState::WAIT_START;d.at=2000000;
  d.receiving=true;d.lineHigh=true;d.sent=3;d.callbacks=42;d.inputGpio=10;
  memcpy(d.lastWire,"\"\\\n\x01\xffZ",6);
  {JsonWriter diag(buffer,sizeof(buffer));writeDiagnosticsJson(diag,s,d,2100000);if(!diag.ok())return 1;puts(diag.data());}
  EgoTrace trace;EgoTraceEntry entry;entry.count=96;entry.result=3;
  entry.gpioEdges=146;entry.outputSignal=81;entry.outputEnabled=entry.openDrain=true;
  for(unsigned i=0;i<16;++i){entry.at=i;for(unsigned n=0;n<96;++n)entry.symbols[n]=i*1000+n;trace.push(entry);}
  assert(trace.count==12 && trace.at(0).at==4 && !trace.frozen);
  entry.kind=EgoTraceKind::FAULT;entry.at=16;entry.count=0;entry.result=uint8_t(Fault::QUERY_TIMEOUT);entry.detail=300;trace.push(entry);
  entry.at=17;entry.generation=2;trace.push(entry); // Recovery cannot overwrite the first fault.
  assert(trace.frozen && trace.count==12 && trace.at(11).at==16);
  {JsonWriter unsynced(buffer,sizeof(buffer));writeEgoTraceJson(unsynced,trace,20,100);if(!unsynced.ok()||!strstr(unsynced.data(),"\"clockSynced\":false")||!strstr(unsynced.data(),"\"atUtc\":null"))return 1;}
  {JsonWriter captured(buffer,sizeof(buffer));writeEgoTraceJson(captured,trace,20,1735689600);if(!captured.ok())return 1;puts(captured.data());}
}
