#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

union rmt_symbol_word_t {
  struct { uint32_t duration0:15, level0:1, duration1:15, level1:1; };
  uint32_t val;
};
#include "EgoCodec.h"
#include "EgoDiagnostics.h"
#include "ControllerModel.h"
#include "ButtonGestures.h"
#include "ControlRequests.h"
#include "JsonWriter.h"
#include "InaAcquisition.h"

static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while(0)
static bool pin=false, rejectOn=false;
static uint64_t loadWriterSkew=0;
static unsigned highWrites=0, lowWrites=0;
static bool loadWriter(bool on,uint64_t &at) {
  if(on && rejectOn) { pin=false; return false; }
  if(on)at+=loadWriterSkew;
  pin=on; on ? ++highWrites : ++lowWrites; return true;
}
static CriticalEvent event(EventKind kind,uint64_t at,uint16_t value=0,unsigned index=0,uint32_t generation=1) {
  CriticalEvent e; e.kind=kind; e.at=at; e.value=value; e.index=index; e.generation=generation; return e;
}
static void sample(ControllerModel &m,uint64_t t,float amps=0,float bus=56) {
  auto e=event(EventKind::INA,t,0,0,m.s.generation);
  e.ina.at=t; e.ina.busV=bus; e.ina.currentA=amps; e.ina.shuntV=amps*0.01f;
  e.ina.powerW=e.ina.registerPowerW=amps*bus; e.ina.dieC=25;
  e.ina.valid=e.ina.fresh=true; e.ina.flags=0x8003; m.event(e,t);
}
static void emit(ControllerModel &m, EventKind k,uint64_t t,uint16_t v=0,unsigned i=0) {
  m.event(event(k,t,v,i,m.s.generation),t);
}
static uint64_t makeReady(ControllerModel &m,uint64_t base=1000000) {
  m.reset(base,1);
  sample(m,base+100000); sample(m,base+200000);
  emit(m,EventKind::TRANSPORT_READY,base+210000);
  emit(m,EventKind::HANDSHAKE,base+220000);
  emit(m,EventKind::SESSION,base+230000);
  emit(m,EventKind::SPC,base+240000,0x0E01); // 14S2P
  emit(m,EventKind::CAP,base+250000,250);
  emit(m,EventKind::TEMP,base+260000,77,0);
  emit(m,EventKind::TEMP,base+270000,77,1);
  uint64_t t=base+300000;
  for(unsigned sweep=0;sweep<3;++sweep) for(unsigned i=0;i<14;++i) {
    t+=130000; sample(m,t-1000);
    emit(m,EventKind::CELL,t,400,i);
  }
  CHECK(m.s.state==TestState::READY); CHECK(!m.s.load); CHECK(!pin);
  CHECK(m.s.parallel==2 && m.s.capacity==250 && m.s.observations==3);
  CHECK(fabs(m.s.baseline[0]-4)<1e-6 && m.s.baselineAt[2][13]==t);
  return t;
}
static void testInaAcquisition() {
  CHECK(!ina::needsImmediateLatch(Fault::INA_MISMATCH));
  CHECK(ina::needsImmediateLatch(Fault::INA_IO));
  CHECK(ina::needsImmediateLatch(Fault::INA_FLAGS));
  struct Registers {
    uint64_t time=1000000,extraDelay=0;
    unsigned calls=0,failAt=0;
    uint16_t errorDetail=0;
    uint32_t values[12]={cfg::INA_CONFIG,cfg::INA_ADC,cfg::INA_CAL,0,2000,17920,3200,2048,573440,0,0,0x8003};
    bool read(uint8_t reg,unsigned size,uint32_t &value) {
      ++calls;time+=500;if(calls==5)time+=extraDelay;
      CHECK(size==(reg==8?3U:2U));
      if(calls==failAt){errorDetail=(uint16_t(reg)<<8)|0x20;return false;}
      value=values[reg];return true;
    }
  };
  Registers healthy;
  auto good=ina::acquire(healthy,[&](){return healthy.time;});
  CHECK(good.valid && good.fresh && good.error==Fault::NONE && good.readUs==4500);
  CHECK(good.at==healthy.time && good.busV==56 && good.currentA==1 && good.dieC==25);
  // Fail each production read in turn: config/ready/data. Stop immediately,
  // retain the register/stage, and never decode any partial sample as valid.
  const uint8_t registers[]={0,1,2,0x0B,4,5,6,7,8};
  for(unsigned n=1;n<=9;++n){
    Registers bad;bad.failAt=n;
    const auto value=ina::acquire(bad,[&](){return bad.time;});
    CHECK(value.error==Fault::INA_IO && !value.valid && !value.fresh && isnan(value.currentA));
    CHECK(bad.calls==n && value.errorDetail==((uint16_t(registers[n-1])<<8)|0x20));
  }
  Registers old;old.values[0x0B]=0x8001;
  auto noConversion=ina::acquire(old,[&](){return old.time;});
  CHECK(!noConversion.valid && !noConversion.fresh && noConversion.error==Fault::NONE && old.calls==4);
  Registers config;config.values[2]=0;
  auto changed=ina::acquire(config,[&](){return config.time;});
  CHECK(changed.error==Fault::INA_CONFIG && !changed.valid && config.calls==3);
  Registers overflow;overflow.values[0x0B]=0x8203;
  auto flagged=ina::acquire(overflow,[&](){return overflow.time;});
  CHECK(flagged.error==Fault::INA_FLAGS && !flagged.valid && overflow.calls==4);
  Registers boundary;boundary.extraDelay=15500;
  auto onTime=ina::acquire(boundary,[&](){return boundary.time;});
  CHECK(onTime.valid && onTime.readUs==20000);
  Registers late;late.extraDelay=15501;
  auto tooSlow=ina::acquire(late,[&](){return late.time;});
  CHECK(!tooSlow.valid && !tooSlow.fresh && tooSlow.error==Fault::INA_TIMING);
  CHECK(tooSlow.readUs==20001 && tooSlow.errorDetail==20 && isnan(tooSlow.currentA));
  // A slow success still faults OFF; diagnostic accuracy cannot weaken safety.
  for(bool timing : {false,true}){
    ControllerModel m(loadWriter);auto t=makeReady(m);CHECK(m.start(t));
    Registers bad;bad.time=t+100000;if(timing)bad.extraDelay=16000;else bad.failAt=6;
    auto e=event(EventKind::INA,bad.time);e.ina=ina::acquire(bad,[&](){return bad.time;});
    m.event(e,bad.time);
    CHECK(!pin && !m.s.load && m.s.state==TestState::FAULT);
    CHECK(m.s.reason==(timing?Fault::INA_TIMING:Fault::INA_IO) && m.s.detail==e.ina.errorDetail);
    CHECK(!m.s.linkRecovering && !m.s.retryAt && !m.s.ina.valid && m.s.ina.readUs==e.ina.readUs);
    sample(m,bad.time+100000,0); // Fresh readings do not automatically clear a fault or re-enable LEN.
    CHECK(m.s.state==TestState::FAULT && m.s.ina.valid && !m.start(bad.time+100001) && !pin);
  }
}
static void testCodec() {
  uint8_t b[9]; const uint8_t adjust[9]={0,0,0x54,0x53,0x55,0x4A,0x44,0x41,0x93};
  const uint8_t cell[9]={0,0,0x4C,0x4F,0x56,0x5F,0x44,0x52,0xBC};
  EgoCodec::command("TSUJDA",0,b); CHECK(!memcmp(b,adjust,9));
  EgoCodec::command("LOV_DR",0,b); CHECK(!memcmp(b,cell,9));
  rmt_symbol_word_t symbols[73]; EgoCodec::encode(b,symbols);
  unsigned duration=0; for(auto &s:symbols) duration+=s.duration0+s.duration1;
  CHECK(duration==58400); CHECK(symbols[0].duration0==600);
  auto frame=EgoCodec::decode(symbols,73,false); CHECK(frame.kind==FrameKind::COMMAND && !memcmp(frame.bytes,b,9));
  b[8]^=1; EgoCodec::encode(b,symbols); CHECK(EgoCodec::decode(symbols,73,false).kind==FrameKind::BAD_CRC);
  CHECK(EgoCodec::decode(symbols,73,true).kind==FrameKind::OVERFLOW);
  CHECK(EgoCodec::decode(symbols,72,false).kind==FrameKind::BAD_LENGTH);
  EgoCodec::command("TSUJDA",0,b); EgoCodec::encode(b,symbols); symbols[4].duration0=950;
  CHECK(EgoCodec::decode(symbols,73,false).kind==FrameKind::BAD_TIMING);
  EgoCodec::command("LOV_DR",0x0D00,b); CHECK(b[0]==0 && b[1]==13);
  EgoCodec::encode(b,symbols); symbols[0]=EgoCodec::bitSymbol(true);
  CHECK(EgoCodec::decode(symbols,73,false).kind==FrameKind::BAD_START);
  EgoCodec::encode(b,symbols);
  rmt_symbol_word_t noisy[74]; noisy[0]={}; noisy[0].duration0=79; noisy[0].level0=0;
  memcpy(noisy+1,symbols,sizeof(symbols));
  auto decoded=EgoCodec::decode(noisy,74,false);
  CHECK(decoded.kind==FrameKind::COMMAND && decoded.glitches==1);
  uint8_t status[5]={0xAA,0x01,0x02,0x03,0};status[4]=EgoCodec::crc8(status,4);
  rmt_symbol_word_t statusSymbols[40];
  for(unsigned i=0;i<40;++i) statusSymbols[i]=EgoCodec::bitSymbol((status[i/8]>>(i%8))&1);
  CHECK(EgoCodec::decode(statusSymbols,40,false).kind==FrameKind::STATUS40);
  CHECK(responseInWindow(4,4,0x20,0xfffffff0));
  CHECK(!responseInWindow(3,4,0x20,0xfffffff0));
  CHECK(!responseInWindow(4,4,99,100));
  CHECK(responseInWindow(4,4,425100,100));
  CHECK(!responseInWindow(4,4,425101,100));
}
static void testIna238() {
  CHECK(ina::signed16(0xFFFF)==-1); CHECK(ina::signed16(0x8000)==-32768);
  CHECK(ina::signed16(0x7FFF)==32767);
  CHECK(fabs(819.2e6*cfg::CURRENT_LSB*cfg::SHUNT_OHMS-4000)<1e-9);
  const uint8_t powerBytes[3]={0x12,0x34,0x56}; CHECK(ina::bigEndian(powerBytes,3)==0x123456);
  auto s=ina::decode(17920,4000,4096,3200,1146880,0x8003,1000);
  CHECK(s.valid && s.fresh); CHECK(fabs(s.busV-56)<1e-6);
  CHECK(fabs(s.currentA-2)<1e-6 && fabs(s.shuntV-0.020)<1e-6);
  CHECK(fabs(s.dieC-25)<1e-6 && fabs(s.powerW-112)<1e-6 && fabs(s.registerPowerW-112)<1e-6);
  s=ina::decode(17920,uint16_t(-4000),uint16_t(-4096),uint16_t(-1280),0,0x8003,2000);
  CHECK(s.valid && fabs(s.currentA+2)<1e-6 && fabs(s.dieC+10)<1e-6);
  CHECK(ina::decode(0,0,0,0,0,0x8001,1).valid==false);
  CHECK(ina::decode(0,0,0,0,0,0x8203,1).error==Fault::INA_FLAGS);
  CHECK(ina::decode(0,0,0,0,0,0x8002,1).error==Fault::INA_FLAGS);
  CHECK(ina::decode(0,0x7FFF,0,0,0,0x8003,1).error==Fault::INA_SATURATION);
  CHECK(ina::decode(0,4000,0,0,0,0x8003,1).error==Fault::INA_MISMATCH);
}
static void testCutoffAndReset() {
  ControllerModel m(loadWriter); uint64_t t=makeReady(m);
  CHECK(m.start(t+100)); CHECK(pin && m.s.load);
  emit(m,EventKind::CELL,t+130000,300,0);
  CHECK(m.s.state==TestState::COMPLETE && m.s.reason==Fault::CUTOFF && m.s.detail==1);
  CHECK(!pin && !m.s.load); CHECK(!m.start(t+140000));
  CHECK(m.monitoringCutoff() && !m.haltTransport());
  m.stop(t+150000);CHECK(m.s.state==TestState::COMPLETE && m.s.reason==Fault::CUTOFF);
  // Keep query association and live recovery values after an early-group cutoff.
  for(unsigned i=1;i<14;++i)emit(m,EventKind::CELL,t+150000+i*1000,390,i);
  emit(m,EventKind::CELL,t+180000,299,0);
  CHECK(m.s.complete.valid && m.s.latest[0].volts<3 && m.s.reason==Fault::CUTOFF);
  CHECK(!m.start(t+190000) && !m.haltTransport());
  sample(m,t+230000,0); CHECK(!m.s.totals.finalPending);
  m.reset(t+300000,2); CHECK(!pin && !m.s.haveCapacity && !m.s.haveTopology && !m.s.latest[0].valid);
  CHECK(m.s.observations==0 && !m.s.totals.startedOnce && !m.s.complete.valid);
  m.event(event(EventKind::CELL,t+400000,400,0,1),t+400000); CHECK(!m.s.latest[0].valid);
}
static void testFaults() {
  const Fault faults[]={Fault::INA_IO,Fault::INA_CONFIG,Fault::INA_FLAGS,Fault::RMT_REARM,Fault::RMT_CAPTURE_DROP,
    Fault::RMT_DRIVER,Fault::CRITICAL_DROP,Fault::QUERY_TIMEOUT,Fault::SESSION_LOST,Fault::MAKITA_UNIMPLEMENTED};
  for(Fault f:faults) {
    ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100));
    auto e=event(EventKind::FAULT,t+200);e.fault=f;e.detail=101;m.event(e,t+200);
    CHECK(!pin && !m.s.load && m.s.state==TestState::FAULT && m.s.reason==f && m.s.detail==101);
    CHECK(!m.start(t+300)); m.stop(t+400); CHECK(m.s.state==TestState::FAULT);
  }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); sample(m,t+100000,3.6f); CHECK(!pin&&m.s.reason==Fault::OVER_CURRENT); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); sample(m,t+100000,-0.2f); CHECK(!pin&&m.s.reason==Fault::REVERSE_CURRENT); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); emit(m,EventKind::TEMP,t+10000,122,1); CHECK(!pin&&m.s.reason==Fault::OVER_TEMP); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); emit(m,EventKind::CELL,t+10000,65535,0); CHECK(!pin&&m.s.reason==Fault::BAD_CELL); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); emit(m,EventKind::SPC,t+10000,0x0E02); CHECK(!pin&&m.s.reason==Fault::TOPOLOGY); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); m.tick(t+600000); CHECK(!pin&&m.s.reason==Fault::INA_STALE); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); m.s.latest[0].at=t-3000001; CHECK(!m.start(t+100)&&!pin&&m.s.reason==Fault::CELL_STALE); }
  { ControllerModel m(loadWriter); auto t=makeReady(m,12000000); m.s.tempAt[0]=t-10000001; CHECK(!m.start(t+100)&&!pin&&m.s.reason==Fault::TEMP_STALE); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100)); for(unsigned i=1;i<=11;++i) sample(m,t+i*100000,0); m.tick(t+1100001); CHECK(!pin&&m.s.reason==Fault::NO_LOAD); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); m.s.policy.maxRunUs=1000; CHECK(m.start(t+100)); m.tick(t+1101); CHECK(!pin&&m.s.reason==Fault::RUN_LIMIT); }
  { ControllerModel m(loadWriter); auto t=makeReady(m); rejectOn=true; CHECK(!m.start(t+100)&&!pin); rejectOn=false; }
}
static void testFailedOff() {
  ControllerModel m(loadWriter); auto t=makeReady(m); CHECK(m.start(t+100));
  sample(m,t+100000,2.5f); m.stop(t+120000); CHECK(!pin);
  sample(m,t+300000,2.5f); CHECK(m.s.reason==Fault::USER_STOP);
  sample(m,t+400000,2.5f); CHECK(m.s.reason==Fault::SWITCH_OFF&&m.s.switchOffLatched);
  CHECK(m.s.ina.currentA==2.5f && !pin);
  m.reset(t+500000,2); CHECK(m.s.state==TestState::FAULT&&m.s.switchOffLatched);
  CHECK(!m.start(t+600000));
}
static void testIntegration() {
  ControllerModel m(loadWriter); auto t=makeReady(m); sample(m,t,0); CHECK(m.start(t));
  sample(m,t+100000,2); sample(m,t+200000,2); sample(m,t+300000,2);
  m.stop(t+350000); sample(m,t+400000,0); sample(m,t+450000,0);
  CHECK(!m.s.totals.finalPending && !m.s.totals.incomplete);
  CHECK(m.s.totals.coveredUs==350000);
  // Trapezoids clipped to start/stop: 0.1 + 0.2 + 0.2 + 0.075 amp-seconds.
  CHECK(fabs(m.s.totals.ah-0.575/3600)<1e-7);
  CHECK(fabs(m.s.totals.wh-m.s.totals.ah*56)<1e-7);
  double saved=m.s.totals.ah; sample(m,t+600000,0); CHECK(m.s.totals.ah==saved);
  ControllerModel gap(loadWriter); t=makeReady(gap); CHECK(gap.start(t));
  sample(gap,t+100000,2); double before=gap.s.totals.ah;
  sample(gap,t+500000,2); CHECK(gap.s.totals.incomplete && gap.s.totals.ah==before);
  auto bad=event(EventKind::INA,t+600000);bad.ina.at=bad.at;bad.ina.error=Fault::INA_IO;
  gap.event(bad,bad.at); CHECK(!pin&&gap.s.totals.incomplete);
}
static void testOldConversionAndSavedResult() {
  ControllerModel m(loadWriter); auto t=makeReady(m);
  const auto validAt=m.s.ina.at;
  auto old=event(EventKind::INA,t+100000); old.ina.at=old.at; old.ina.flags=0x8001;
  m.event(old,old.at);
  CHECK(m.s.ina.at==validAt && !m.s.ina.fresh && m.s.ina.valid);
  CHECK(!m.start(t+100001) && !pin);
  ControllerModel complete(loadWriter);t=makeReady(complete);sample(complete,t,0);
  CHECK(complete.start(t));sample(complete,t+100000,2);complete.stop(t+150000);sample(complete,t+250000,0);
  CHECK(!complete.s.totals.incomplete && !complete.s.totals.finalPending);
  auto before=complete.s.totals.ah;
  auto failure=event(EventKind::INA,t+700000);failure.ina.at=failure.at;failure.ina.error=Fault::INA_IO;
  complete.event(failure,failure.at);
  CHECK(!complete.s.totals.incomplete && complete.s.totals.ah==before);
}
static void testSag() {
  ControllerModel m(loadWriter); uint64_t t=makeReady(m); CHECK(m.start(t));
  const uint64_t start=t;
  for(unsigned sweep=0;sweep<2;++sweep) {
    for(unsigned i=0;i<14;++i) { t+=130000;sample(m,t-1000,2);emit(m,EventKind::CELL,t,390,i); }
    if(sweep==0) CHECK(!m.s.sag[13].valid); // Sweep crosses settling interval.
  }
  CHECK(m.s.sag[0].valid && fabs(m.s.sag[0].ohms-0.05)<1e-5);
  CHECK(m.s.sag[0].at>start+cfg::LOAD_SETTLE_US && m.s.sag[0].currentAgeUs==1000);
}
static uint64_t makeBenchReady(ControllerModel &m, uint64_t base=1000000) {
  m.selectProfile(Profile::BENCH,base,m.s.generation+1);
  CHECK(!pin && m.s.state==TestState::OBSERVE && !m.start(base));
  emit(m,EventKind::TRANSPORT_PAUSED,base+1000);
  for(unsigned i=1;i<=cfg::BENCH_SAMPLES;++i) {
    sample(m,base+i*100000,0,12);
    m.tick(base+i*100000);
    if(i<cfg::BENCH_SAMPLES) CHECK(m.s.state==TestState::OBSERVE && !m.start(base+i*100000));
  }
  CHECK(m.s.state==TestState::READY && !pin && !m.s.load);
  CHECK(m.s.transportPaused && !m.s.session && !m.s.haveTopology && !m.s.haveCapacity);
  CHECK(!m.s.latest[0].valid && !m.s.tempAt[0] && !m.s.complete.valid);
  return base+cfg::BENCH_SAMPLES*100000;
}
static void testBenchProfilesAndArming() {
  ControllerModel m(loadWriter); m.reset(1000000,1);
  emit(m,EventKind::TRANSPORT_READY,1001000);
  for(unsigned i=1;i<=15;++i) sample(m,1000000+i*100000,0,12);
  CHECK(m.s.profile==Profile::EGO && m.s.state==TestState::WAIT_PACK && !m.start(2500000));
  auto t=makeBenchReady(m,3000000);
  emit(m,EventKind::HANDSHAKE,t+1); emit(m,EventKind::SESSION,t+2);
  emit(m,EventKind::SPC,t+3,0x0E01); emit(m,EventKind::CAP,t+4,250);
  emit(m,EventKind::TEMP,t+5,77); emit(m,EventKind::CELL,t+6,400);
  CHECK(m.s.state==TestState::READY && !m.s.session && !m.s.haveTopology && !m.s.latest[0].valid);
  CHECK(m.start(t+100)); CHECK(pin);
  m.selectProfile(Profile::EGO,t+1000,m.s.generation+1);
  CHECK(!pin && !m.s.load && m.s.state==TestState::WAIT_PACK && !m.s.totals.startedOnce);
  CHECK(!m.s.transportPaused && !m.s.benchSamples && !m.start(t+1001));
  ControllerModel waiting(loadWriter); waiting.selectProfile(Profile::BENCH,1000000,2);
  for(unsigned i=1;i<=10;++i) sample(waiting,1000000+i*100000,0,12);
  CHECK(waiting.s.benchSamples==10 && waiting.s.state==TestState::OBSERVE && !waiting.start(2000000));
  waiting.tick(2000001); CHECK(!pin && waiting.s.reason==Fault::BENCH_ARMING);
  ControllerModel stale(loadWriter); t=makeBenchReady(stale);
  CHECK(!stale.start(t+cfg::START_INA_FRESH_US+1) && !pin && stale.s.reason==Fault::INA_STALE);
  ControllerModel denied(loadWriter); t=makeBenchReady(denied); rejectOn=true;
  CHECK(!denied.start(t+10) && !pin); rejectOn=false;
  ControllerModel boot; CHECK(boot.s.profile==Profile::EGO && !boot.s.load);
}
static void testBenchObservation() {
  ControllerModel m(loadWriter); m.selectProfile(Profile::BENCH,1000000,2);
  emit(m,EventKind::TRANSPORT_PAUSED,1001000);
  m.tick(1005000); CHECK(m.s.state==TestState::OBSERVE); // Initial read grace.
  for(unsigned i=1;i<=4;++i) sample(m,1000000+i*100000,0,12);
  CHECK(m.s.benchSamples==4);
  auto old=event(EventKind::INA,1500000,0,0,2);old.ina.at=old.at;
  m.event(old,old.at); CHECK(m.s.benchSamples==0 && m.s.ina.at==1400000 && !m.s.ina.fresh);
  sample(m,1600000,0,12);sample(m,1700000,0,12);CHECK(m.s.benchSamples==2);
  sample(m,2100000,0,12);CHECK(m.s.benchSamples==1); // Gap restarts observation.
  sample(m,2100000,0,12);CHECK(m.s.benchSamples==1); // Duplicate cannot accumulate.
  for(unsigned i=1;i<=8;++i) sample(m,2100000+i*100000,0,12);
  CHECK(m.s.benchSamples==9 && m.s.state==TestState::OBSERVE);
  sample(m,3000000,0,12);CHECK(m.s.state==TestState::READY);
  m.reset(3100000,3); CHECK(m.s.profile==Profile::BENCH && m.s.state==TestState::OBSERVE);
  CHECK(!m.s.benchSamples && !m.s.transportPaused && !m.start(3100001));
  m.event(event(EventKind::TRANSPORT_PAUSED,3200000,0,0,2),3200000);
  CHECK(!m.s.transportPaused); // Old producer acknowledgement cannot arm.
  m.tick(3600001);CHECK(m.s.reason==Fault::INA_STALE && !pin);
}
static void testBenchTimerAndStop() {
  ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
  for(unsigned i=1;i<=100;++i) {
    sample(m,t+i*100000,0.6f,12);m.tick(t+i*100000);
    if(i<100) CHECK(pin && m.s.load && m.s.state==TestState::DISCHARGING);
  }
  CHECK(!pin && !m.s.load && m.s.reason==Fault::BENCH_DONE && m.s.state==TestState::COMPLETE);
  CHECK(m.s.totals.stopped-m.s.totals.started==cfg::BENCH_RUN_US);
  CHECK(!m.start(t+cfg::BENCH_RUN_US+1));
  sample(m,t+cfg::BENCH_RUN_US+100000,0,12);
  CHECK(!m.s.totals.finalPending && !m.s.totals.incomplete && m.s.totals.coveredUs==cfg::BENCH_RUN_US);
  CHECK(fabs(m.s.totals.ah-5.97/3600)<1e-8 && fabs(m.s.totals.wh-m.s.totals.ah*12)<1e-8);
  m.tick(t+cfg::BENCH_RUN_US+200000);CHECK(!pin && m.s.state==TestState::COMPLETE);
  t=makeBenchReady(m,t+cfg::BENCH_RUN_US+300000);CHECK(m.start(t));
  sample(m,t+100000,0.6f,12);m.stop(t+110000);
  CHECK(!pin && m.s.reason==Fault::USER_STOP && m.s.totals.stopped==t+110000);
}
static void testBenchFaults() {
  struct Case { float amps, volts; Fault fault; };
  for(const auto &c : {Case{3.6f,12,Fault::OVER_CURRENT},Case{-0.2f,12,Fault::REVERSE_CURRENT},
                      Case{0.6f,15.1f,Fault::BENCH_VOLTAGE},Case{0.6f,5.9f,Fault::BENCH_VOLTAGE}}) {
    ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    sample(m,t+100000,c.amps,c.volts);
    CHECK(!pin && !m.s.load && m.s.reason==c.fault && m.s.state==TestState::FAULT);
    CHECK(!m.start(t+100001));
  }
  for(Fault f : {Fault::INA_IO,Fault::INA_CONFIG,Fault::INA_FLAGS,Fault::CRITICAL_DROP}) {
    ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    auto e=event(EventKind::FAULT,t+1000,0,0,m.s.generation);e.fault=f;m.event(e,e.at);
    CHECK(!pin && !m.s.load && m.s.reason==f);
  }
  { ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    m.tick(t+cfg::INA_FRESH_US+1);CHECK(!pin && m.s.reason==Fault::INA_STALE); }
  { ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    for(unsigned i=1;i<=11;++i) { sample(m,t+i*100000,0,12);m.tick(t+i*100000); }
    CHECK(!pin && m.s.reason==Fault::NO_LOAD); }
  { ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    sample(m,t+100000,0.6f,12);m.stop(t+110000);sample(m,t+400000,0.6f,12);
    CHECK(!pin && m.s.switchOffLatched && m.s.reason==Fault::SWITCH_OFF && m.s.ina.currentA==0.6f);
    m.selectProfile(Profile::EGO,t+500000,m.s.generation+1);
    CHECK(!pin && m.s.switchOffLatched && m.s.state==TestState::FAULT);
    m.selectProfile(Profile::BENCH,t+600000,m.s.generation+1);
    CHECK(!pin && m.s.switchOffLatched && !m.start(t+600001)); }
  { ControllerModel m(loadWriter);auto t=makeBenchReady(m);CHECK(m.start(t));
    auto old=event(EventKind::INA,t+100000,0,0,m.s.generation);old.ina.at=old.at;m.event(old,old.at);
    m.tick(t+cfg::INA_FRESH_US+1);CHECK(!pin && m.s.reason==Fault::INA_STALE && m.s.totals.incomplete); }
  { ControllerModel m(loadWriter);m.selectProfile(Profile::BENCH,1000000,2);
    sample(m,1100000,0,24);CHECK(!pin && m.s.reason==Fault::BENCH_VOLTAGE); }
}
static void testButtonGestures() {
  PageButtonGestures p;
  CHECK(p.update(false,false,true,1000000)==PageGesture::NONE);
  CHECK(p.update(false,false,true,1040000)==PageGesture::NONE);
  p.update(true,false,true,5000000);
  CHECK(p.update(true,false,true,5040000)==PageGesture::NONE); // Boot-held release ignored.
  p.update(false,false,true,5100000);p.update(false,false,true,5140000);
  p.update(true,false,true,5240000);
  CHECK(p.update(true,false,true,5280000)==PageGesture::PAGE);
  p.update(false,false,true,5400000);p.update(false,false,true,5440000);
  CHECK(p.update(false,false,true,8500000)==PageGesture::NONE); // Long hold needs release.
  p.update(true,false,true,8500001);
  CHECK(p.update(true,false,true,8540001)==PageGesture::PROFILE);
  p.update(false,true,true,9000000);p.update(false,true,true,9040000);
  p.update(true,false,true,12100000);
  CHECK(p.update(true,false,true,12140000)==PageGesture::NONE); // Hold began during load.
  p.update(false,false,true,13000000);p.update(false,false,true,13040000);
  p.update(false,false,false,14000000);p.update(true,false,true,16200000);
  CHECK(p.update(true,false,true,16240000)==PageGesture::NONE); // Both buttons cancels profile gesture.
  p.update(false,false,true,17000000);p.update(true,false,true,17010000);
  CHECK(p.update(true,false,true,17100000)==PageGesture::NONE); // Bounce.

  RunButtonGestures r;
  CHECK(!r.update(false,TestState::READY,1,true,1000000));
  CHECK(!r.update(false,TestState::READY,1,true,1040000));
  r.update(true,TestState::READY,1,true,2500000);
  CHECK(!r.update(true,TestState::READY,1,true,2540000)); // Held on arming cannot START.
  r.update(false,TestState::READY,1,true,2600000);r.update(false,TestState::READY,1,true,2640000);
  r.update(true,TestState::READY,1,true,3000000);
  CHECK(!r.update(true,TestState::READY,1,true,3040000)); // Short press cannot START.
  r.update(true,TestState::READY,1,true,3050000);
  r.update(false,TestState::READY,1,true,3100000);r.update(false,TestState::READY,1,true,3140000);
  CHECK(!r.update(false,TestState::READY,1,true,4240000));
  r.update(true,TestState::READY,1,true,4300000);
  CHECK(r.update(true,TestState::READY,1,true,4340000)); // Hold then release START.
  r.update(true,TestState::DISCHARGING,1,false,4400000);
  r.update(false,TestState::COMPLETE,1,true,4500000);r.update(false,TestState::COMPLETE,1,true,4540000);
  r.update(true,TestState::COMPLETE,1,true,6000000);
  CHECK(!r.update(true,TestState::COMPLETE,1,true,6040000)); // STOP press cannot become REARM.
  r.update(false,TestState::COMPLETE,1,true,6200000);r.update(false,TestState::COMPLETE,1,true,6240000);
  r.update(true,TestState::COMPLETE,1,true,7400000);
  CHECK(r.update(true,TestState::COMPLETE,1,true,7440000));
  r.update(true,TestState::OBSERVE,2,false,7440001);r.update(true,TestState::READY,2,true,8500000);
  r.update(false,TestState::READY,2,true,8510000);r.update(false,TestState::READY,2,true,8550000);
  r.update(true,TestState::READY,2,true,9600000);
  CHECK(!r.update(true,TestState::READY,2,true,9640000)); // Must observe release after READY.
  r.update(false,TestState::READY,2,true,9700000);r.update(false,TestState::READY,2,true,9740000);
  r.update(false,TestState::READY,3,true,9800000);r.update(true,TestState::READY,3,true,11000000);
  CHECK(!r.update(true,TestState::READY,3,true,11040000)); // Generation change cancels hold.
}
static void testEgoDiagnostics() {
  EgoDiagnostics d;
  CHECK(!d.frames && !d.activityAt && !strcmp(egoFrameName(d.lastKind),"NONE"));
  uint8_t bytes[9];rmt_symbol_word_t symbols[73];
  EgoCodec::command("_TRATS",0,bytes);EgoCodec::encode(bytes,symbols);
  recordEgoCapture(d,EgoCodec::decode(symbols,73,false),73,1000000);
  CHECK(d.frames==1 && d.starts==1 && d.commands==1 && !d.adjusts);
  CHECK(!strcmp(d.lastWire,"_TRATS") && d.bits==73 && d.shortestLow==200 && d.longestLow==600);
  CHECK(d.frameAt==1000000 && !d.activityAt); // RX capture is not a GPIO ISR observation.
  bytes[8]^=1;EgoCodec::encode(bytes,symbols);
  recordEgoCapture(d,EgoCodec::decode(symbols,73,false),73,1100000);
  CHECK(d.frames==2 && d.crcErrors==1 && d.starts==1 && d.commands==1);
  CHECK(!d.lastWire[0] && !strcmp(egoFrameName(d.lastKind),"CRC"));
  EgoCodec::command("TSUJDA",0x1234,bytes);EgoCodec::encode(bytes,symbols);
  recordEgoCapture(d,EgoCodec::decode(symbols,73,false),73,1200000);
  CHECK(d.adjusts==1 && d.lastValue==0x1234 && !strcmp(d.lastWire,"TSUJDA"));
  symbols[3].duration0=950;
  recordEgoCapture(d,EgoCodec::decode(symbols,73,false),73,1300000);
  CHECK(d.timingErrors==1 && !strcmp(egoFrameName(d.lastKind),"TIMING") && d.commands==2);
  EgoCodec::encode(bytes,symbols);
  recordEgoCapture(d,EgoCodec::decode(symbols,72,false),72,1400000);
  CHECK(d.lengthErrors==1 && d.bits==72 && !strcmp(egoFrameName(d.lastKind),"LENGTH"));
  uint8_t status[5]={0xAA,0,0,0,0};status[4]=EgoCodec::crc8(status,4);
  rmt_symbol_word_t shortSymbols[40];
  for(unsigned i=0;i<40;++i) shortSymbols[i]=EgoCodec::bitSymbol((status[i/8]>>(i%8))&1);
  recordEgoCapture(d,EgoCodec::decode(shortSymbols,40,false),40,1500000);
  CHECK(d.status==1 && d.starts==1 && d.frames==6 && !strcmp(egoFrameName(d.lastKind),"AA40"));
  CHECK(egoActivityTime(0xfffffff0,0x100000020ULL)==0xfffffff0ULL);
  CHECK(egoActivityTime(0x10,0x100000020ULL)==0x100000010ULL);
  ControllerModel m(loadWriter);m.s.ego=d;
  m.selectProfile(Profile::BENCH,2000000,2);
  CHECK(!m.s.ego.frames && !m.s.ego.frameAt && !m.s.ego.starts && !m.s.load);
  CHECK(!m.start(2100000)); // Diagnostic START counts never satisfy protocol/session prerequisites.
}
static void testSessionMeter() {
  SessionMeter meter;SessionEnergy energy;InaSample v;
  v.valid=v.fresh=true;v.currentA=2;v.powerW=112;v.busV=56;v.at=1000000;
  meter.sample(energy,v);
  for(unsigned i=0;i<36000;++i){v.at+=100000;meter.sample(energy,v);}
  CHECK(fabs(energy.ah-2)<1e-9);CHECK(fabs(energy.wh-112)<1e-8);
  CHECK(energy.coveredUs==3600000000ULL && !energy.incomplete);
  CHECK(fabs(energy.overheadWh-1.25)<1e-9 && fabs(energy.overheadAh-1.25/56)<1e-9 && !energy.overheadIncomplete);
  const double ah=energy.ah;
  v.at+=1000000;meter.sample(energy,v);CHECK(energy.incomplete && energy.ah==ah);
  v.at+=100000;v.valid=false;meter.sample(energy,v);
  v.at+=100000;v.valid=true;meter.sample(energy,v);CHECK(energy.ah==ah);
  v.at+=100000;meter.sample(energy,v);CHECK(energy.ah>ah);
  const double later=energy.ah;meter.sample(energy,v);CHECK(energy.ah==later);
  v.at-=10000;meter.sample(energy,v);CHECK(energy.ah==later);
  meter.reset();energy=SessionEnergy{};v.at=1000000;v.currentA=-2;v.powerW=-112;meter.sample(energy,v);
  v.at+=100000;v.currentA=2;v.powerW=112;meter.sample(energy,v);
  CHECK(fabs(energy.ah-0.5*0.1/3600)<1e-12); // Integrate only the positive triangular portion.
  CHECK(fabs(energy.wh-28*0.1/3600)<1e-12);
  meter.tick(energy,v.at+cfg::INA_FRESH_US+1);CHECK(energy.incomplete);

  ControllerModel m(loadWriter);uint64_t t=makeReady(m);
  CHECK(m.s.energy.started && m.s.energy.ah==0);
  CHECK(m.start(t+1));sample(m,t+100000,2);sample(m,t+200000,2);
  const double on=m.s.energy.ah;m.stop(t+210000);sample(m,t+300000,0.03);sample(m,t+400000,0.03);
  CHECK(!m.s.load && m.s.energy.ah>on);
  const double saved=m.s.totals.ah,session=m.s.energy.ah;
  sample(m,t+500000,0.03);CHECK(m.s.totals.ah==saved && m.s.energy.ah>session);
  auto before=m.s.energy.ah;sample(m,t+600000,0.5);
  CHECK(m.s.switchOffLatched && m.s.energy.ah>before && m.s.ina.currentA==0.5f);
  m.reset(t+700000,2);CHECK(m.s.energy.ah==0 && !m.s.energy.started && m.s.switchOffLatched);
}
static void testWebControlAndHistory() {
  ControllerModel m(loadWriter);uint64_t t=makeReady(m);Command c;
  c.kind=CommandKind::START;c.at=t+100;c.generation=m.s.generation;c.requestId=71;
  CHECK(!applyStartRequest(m,c,t,true)); // Future request.
  c.generation=2;CHECK(!applyStartRequest(m,c,t+100,true));
  c.generation=1;CHECK(!applyStartRequest(m,c,t+cfg::WEB_COMMAND_MAX_AGE_US+101,true));
  CHECK(!applyStartRequest(m,c,t+101,false)); // Button held LOW.
  CHECK(!m.s.load && m.s.controlRequestId==71 && !m.s.controlAccepted);
  rejectOn=true;CHECK(!applyStartRequest(m,c,t+102,true));rejectOn=false;CHECK(!pin);
  t=makeReady(m);c.at=t+100;
  CHECK(applyStartRequest(m,c,t+101,true));CHECK(pin && m.s.controlAccepted);
  m.stop(t+102);CHECK(!applyStartRequest(m,c,t+103,true) && !pin);
  t=makeReady(m);c.at=t+100;m.s.latest[4].at=1;
  CHECK(!applyStartRequest(m,c,t+101,true) && !pin && m.s.reason==Fault::CELL_STALE);
  m.reset(t+1000,3);CHECK(!applyStartRequest(m,c,t+1100,true));

  Snapshot s;s.generation=7;s.ina.valid=s.ina.fresh=true;s.ina.at=1000000;s.ina.busV=53;s.ina.currentA=2;s.ina.powerW=106;s.ina.dieC=31;
  s.tempC[0]=27;s.tempAt[0]=1000000;auto p=chartPoint(s,1100000);
  CHECK(p.voltage==53 && p.current==2 && p.board==31 && p.pack0==27 && isnan(p.pack1));
  s.load=false;p=chartPoint(s,1100000);CHECK(p.current==2); // OFF never replaces measured current with zero.
  p=chartPoint(s,1600001);CHECK(isnan(p.voltage)&&isnan(p.board)&&p.pack0==27);
  p=chartPoint(s,12000000);CHECK(isnan(p.pack0));
  s.profile=Profile::BENCH;p=chartPoint(s,1100000);CHECK(isnan(p.pack0));
  s.profile=Profile::EGO;s.latest[0].valid=true;s.latest[0].volts=3.81;s.latest[0].at=1000000;
  s.ina.fresh=false;s.ina.currentA=-0.002;s.ina.powerW=-0.106;
  p=chartPoint(s,1100000);CHECK(p.current<0 && p.power<0 && p.groupV[0]==3.81f && p.groupAgeMs[0]==100 && isnan(p.groupV[1]));
  p=chartPoint(s,4000001);CHECK(isnan(p.groupV[0]));
  ChartPoint storage[3];ChartHistory h;h.init(storage,3);
  for(unsigned i=0;i<5;++i){p.at=i*1000000;h.push(p);}
  CHECK(h.size()==3 && h.at(0).sequence==3 && h.at(2).sequence==5);
  p.generation=8;h.push(p);CHECK(h.size()==1&&h.epoch()==8&&h.at(0).sequence==6);
  h.init(nullptr,0);h.push(p);CHECK(h.size()==0);
  char text[128];JsonWriter j(text,sizeof(text));j.add("[");j.number(NAN);j.add(",");j.number(INFINITY);j.add(",");j.number(-1.25,2);j.add("]");
  CHECK(j.ok() && !strcmp(text,"[null,null,-1.25]"));
  char tiny[4];JsonWriter shortJson(tiny,sizeof(tiny));shortJson.add("12345");CHECK(!shortJson.ok());
}

static void testOffRecoveryAndRestart() {
  ControllerModel m(loadWriter);uint64_t t=makeReady(m);CHECK(m.start(t));
  for(unsigned sweep=0;sweep<2;++sweep)for(unsigned i=0;i<14;++i){
    t+=130000;sample(m,t-1000,2);emit(m,EventKind::CELL,t,390,i);
  }
  CHECK(m.s.sag[0].valid);
  t+=130000;sample(m,t-1000,2);emit(m,EventKind::CELL,t,390,0);
  const auto gen=m.s.generation;const auto energyStart=m.s.energy.started;
  const auto sagAt=m.s.sag[0].at;const double ah=m.s.energy.ah;
  const uint64_t off=t+1; m.stop(off);
  CHECK(!pin && !m.s.load && m.s.state==TestState::OBSERVE && m.s.reason==Fault::USER_STOP);
  CHECK(m.s.session && !m.haltTransport() && m.s.observations==0);
  CHECK(m.s.recoveryStarted==off && m.s.loadedAtOff[0].valid && fabs(m.s.loadedAtOff[0].volts-3.90)<1e-5);
  CHECK(!m.start(off+1));
  t+=100000;sample(m,t,0);t+=100000;sample(m,t,0);
  for(unsigned i=1;i<14;++i){t+=130000;sample(m,t-1000);emit(m,EventKind::CELL,t,394,i);}
  CHECK(m.s.observations==0 && m.s.latest[13].at==t && !m.s.totals.finalPending);
  // The sweep spanning OFF was visible but did not contaminate the baseline.
  for(unsigned sweep=0;sweep<3;++sweep){
    emit(m,EventKind::TEMP,t,77,0);emit(m,EventKind::TEMP,t,78,1);
    for(unsigned i=0;i<14;++i){t+=130000;sample(m,t-1000);emit(m,EventKind::CELL,t,395+sweep,i);}
    CHECK(m.s.observations==sweep+1 && !pin && !m.haltTransport());
    if(sweep==0){m.stop(t+1);CHECK(m.s.observations==1);} // Repeated OFF is idempotent.
  }
  CHECK(m.s.state==TestState::READY && m.s.reason==Fault::NONE);
  CHECK(m.s.generation==gen && m.s.energy.started==energyStart && m.s.energy.ah>=ah);
  CHECK(!m.s.energy.incomplete && !m.s.totals.incomplete);
  CHECK(fabs(m.s.baseline[0]-3.96)<1e-5 && m.s.baselineAt[0][0]>off);
  CHECK(m.s.latest[0].at>off && m.s.sag[0].at==sagAt); // Last loaded estimate retained with its age.
  Command old;old.kind=CommandKind::START;old.at=off-1;
  CHECK(!applyStartRequest(m,old,t+1,true) && !pin); // Pre-OFF local request cannot restart later.
  Command start;start.kind=CommandKind::START;start.at=t+1;start.generation=gen;start.requestId=79;
  CHECK(applyStartRequest(m,start,t+2,true) && pin && m.s.load);
  CHECK(!m.s.sag[0].valid && m.s.energy.started==energyStart && m.s.energy.ah>=ah);
  m.stop(t+3);
}
static void testConversionGapsAndSignedIdle() {
  SessionMeter meter;SessionEnergy e;InaSample v;
  v.valid=v.fresh=true;v.currentA=-0.002;v.powerW=-0.1066;v.at=1060000;
  meter.sample(e,v);
  InaSample notReady;notReady.at=1100000;meter.sample(e,notReady);
  CHECK(!e.incomplete && e.lastAt==1060000 && e.gaps==0);
  v.at=1200000;meter.sample(e,v);
  CHECK(!e.incomplete && e.coveredUs==140000 && e.ah==0 && e.wh==0);
  v.currentA=2;v.powerW=106.6;v.at=1300000;meter.sample(e,v);
  CHECK(e.ah>0 && e.wh>0 && !e.incomplete);
  const double ah=e.ah;
  InaSample bad;bad.error=Fault::INA_IO;bad.at=1400000;meter.sample(e,bad);
  bad.at=1500000;meter.sample(e,bad);
  v.at=1600000;meter.sample(e,v);
  CHECK(e.incomplete && e.gaps==1 && e.readErrors==2 && e.lastError==Fault::INA_IO);
  CHECK(e.missingUs==300000 && e.longestGapUs==300000 && e.ah==ah);
  v.at=1700000;meter.sample(e,v);CHECK(e.ah>ah);
  v.at=2200000;meter.sample(e,v);CHECK(e.gaps==2 && e.missingUs==800000 && e.longestGapUs==500000);
  meter.tick(e,2800000);meter.tick(e,2900000);
  v.at=3000000;meter.sample(e,v);
  CHECK(e.gaps==3 && e.missingUs==1600000 && e.longestGapUs==800000);
  // Real driver raw signed values: -4 codes is about -1.95mA, not an unsigned overflow.
  auto idle=ina::decode(17056,uint16_t(-4),uint16_t(-4),3200,0,0x8003,1000000);
  CHECK(idle.valid && idle.currentA<0 && idle.powerW<0 && fabs(idle.busV-53.3)<1e-4);
  ControllerModel m(loadWriter);auto t=makeReady(m);
  sample(m,t,-0.002);CHECK(m.s.ina.currentA<0 && m.s.ina.powerW<0 && m.s.state==TestState::READY);
  CHECK(m.start(t+1));sample(m,t+100000,2);
  auto old=event(EventKind::INA,t+140000);old.ina.at=old.at;m.event(old,old.at);
  CHECK(m.s.load && m.s.ina.at==t+100000 && !m.s.ina.fresh);
  sample(m,t+200000,2);m.stop(t+250000);sample(m,t+300000,0);sample(m,t+400000,-0.002);
  CHECK(!m.s.energy.incomplete && !m.s.totals.incomplete && m.s.ina.currentA<0 && m.s.ina.powerW<0);
}
static void testRepeatedRunTimeLimit() {
  ControllerModel m(loadWriter);auto t=makeBenchReady(m);m.s.policy.maxRunUs=1500000;
  CHECK(m.start(t));
  for(unsigned i=0;i<6;++i){t+=100000;sample(m,t,.6,12);m.tick(t);}
  m.stop(t);CHECK(m.s.activeLoadUs==600000);
  for(unsigned i=0;i<20;++i){t+=100000;sample(m,t,0,12);m.tick(t);}
  CHECK(m.s.state==TestState::READY && !pin);
  CHECK(m.start(t));
  for(unsigned i=0;i<9;++i){t+=100000;sample(m,t,.6,12);m.tick(t);}
  CHECK(!pin && m.s.reason==Fault::RUN_LIMIT && m.s.activeLoadUs==1500000);
  CHECK(m.haltTransport() && !m.start(t+1));
}


static void advanceIdle(ControllerModel &m,uint64_t &t,uint64_t until) {
  while(t<until){t=std::min(t+100000,until);sample(m,t,0);m.tick(t);}
}
static void testAutomaticLinkRecovery() {
  ControllerModel m(loadWriter);uint64_t t=makeReady(m);CHECK(m.start(t));
  t+=100000;sample(m,t,2);const auto oldGeneration=m.s.generation,session=m.s.sessionId;
  const auto started=m.s.energy.started;
  t+=100000;m.fail(Fault::QUERY_TIMEOUT,3,t);
  CHECK(!pin && m.s.state==TestState::FAULT && m.s.linkRecovering && m.s.retryAt==t+250000);
  CHECK(!m.recoverLink(t+1) && !m.start(t+1));
  const auto due=m.s.retryAt;
  m.fail(Fault::QUERY_TIMEOUT,3,t+1000);CHECK(m.s.retryAt==due); // Repeated fault cannot postpone recovery.
  advanceIdle(m,t,due-1);CHECK(!m.recoverLink(t) && !pin);
  t=due;const double ah=m.s.energy.ah;const double overhead=m.s.energy.overheadWh;
  CHECK(m.recoverLink(t) && !pin && m.s.state==TestState::WAIT_PACK);
  CHECK(m.s.generation==oldGeneration+1 && m.s.sessionId==session && m.s.recoveryCount==1);
  CHECK(m.s.lastLinkDetail==3 && m.s.lastLinkFaultAt==due-cfg::LINK_RETRY_DELAY_US);
  CHECK(m.s.energy.started==started && m.s.energy.ah==ah && m.s.energy.overheadWh==overhead);
  CHECK(!m.s.haveTopology && !m.s.haveCapacity && !m.s.latest[0].valid && !m.s.complete.valid && !m.s.tempAt[0]);
  m.event(event(EventKind::CELL,t+1,400,0,oldGeneration),t+1);CHECK(!m.s.latest[0].valid);
  CHECK(!m.start(t+1) && !pin); // No fast resume using old pack values.
  emit(m,EventKind::TRANSPORT_READY,t+1);emit(m,EventKind::HANDSHAKE,t+2);emit(m,EventKind::SESSION,t+3);
  emit(m,EventKind::SPC,t+4,0x0E01);emit(m,EventKind::CAP,t+5,250);
  emit(m,EventKind::TEMP,t+6,77,0);emit(m,EventKind::TEMP,t+7,77,1);
  for(unsigned sweep=0;sweep<3;++sweep)for(unsigned i=0;i<14;++i){t+=130000;sample(m,t-1000);emit(m,EventKind::CELL,t,399,i);}
  CHECK(m.s.state==TestState::READY && !m.s.linkRecovering && !pin && m.s.recoveryAttempts==0);
  CHECK(m.s.recoveryCount==1 && m.s.lastLinkFault==Fault::QUERY_TIMEOUT && m.s.energy.ah>=ah);
  Command c;c.kind=CommandKind::START;c.at=t+1;c.requestId=3;c.generation=oldGeneration;
  CHECK(!applyStartRequest(m,c,t+2,true) && !pin);
  c.generation=m.s.generation;CHECK(applyStartRequest(m,c,t+3,true) && pin);
  m.stop(t+4);

  ControllerModel retry(loadWriter);t=makeReady(retry);
  const uint64_t expectedDelays[]={250000,500000,1000000};
  CHECK(cfg::LINK_MAX_RETRIES==3);
  for(unsigned i=0;i<=cfg::LINK_MAX_RETRIES;++i){
    retry.fail(Fault::SESSION_LOST,0,t);
    CHECK(!pin && retry.s.state==TestState::FAULT);
    if(i==cfg::LINK_MAX_RETRIES){CHECK(!retry.s.retryAt && !retry.s.linkRecovering && !retry.recoverLink(t+10000000));break;}
    CHECK(retry.s.retryAt==t+expectedDelays[i]);
    advanceIdle(retry,t,retry.s.retryAt);CHECK(retry.recoverLink(t));t+=100000;sample(retry,t);
  }
  const Fault nonrecoverable[]={Fault::INA_IO,Fault::INA_TIMING,Fault::OVER_TEMP,Fault::OVER_CURRENT,Fault::TOPOLOGY,Fault::RMT_DRIVER,Fault::SWITCH_OFF};
  for(auto f:nonrecoverable){ControllerModel x(loadWriter);t=makeReady(x);x.fail(Fault::QUERY_TIMEOUT,0,t);x.fail(f,0,t+1);
    CHECK(x.s.reason==f && !x.s.retryAt && !x.s.linkRecovering && !x.recoverLink(t+10000000));}
  ControllerModel cut(loadWriter);t=makeReady(cut);CHECK(cut.start(t));emit(cut,EventKind::CELL,t+100000,300,0);
  cut.fail(Fault::QUERY_TIMEOUT,2,t+200000);CHECK(cut.s.cutoffLatched && !cut.s.retryAt && !cut.recoverLink(t+10000000));

  // The shorter delay still rejects stale INA data, or residual load current
  // just before the settle deadline. Neither may be hidden by link recovery.
  ControllerModel stale(loadWriter);t=makeReady(stale);stale.fail(Fault::QUERY_TIMEOUT,1,t);
  CHECK(!stale.recoverLink(stale.s.retryAt) && stale.s.reason==Fault::INA_STALE);
  CHECK(!stale.s.linkRecovering && !stale.s.retryAt && !pin);
  ControllerModel conducting(loadWriter);t=makeReady(conducting);CHECK(conducting.start(t));
  t+=100000;sample(conducting,t,2);conducting.fail(Fault::QUERY_TIMEOUT,1,t);
  const auto offDeadline=conducting.s.retryAt;
  sample(conducting,offDeadline-1,.2f);
  CHECK(conducting.s.reason==Fault::QUERY_TIMEOUT); // Not yet the settled OFF check.
  CHECK(!conducting.recoverLink(offDeadline) && conducting.s.reason==Fault::SWITCH_OFF);
  CHECK(conducting.s.switchOffLatched && !conducting.s.linkRecovering && conducting.s.ina.currentA==.2f && !pin);
  // Faster recovery is not implemented by shortening the proven wire timings.
  CHECK(cfg::QUERY_TIMEOUT_US==425000 && cfg::PENDING_TX_TIMEOUT_US==20000 && cfg::TX_WATCHDOG_US==200000);
}
static void testOverheadEstimate() {
  CHECK(fabs(estimatedOverheadW(53.3)-1.25)<1e-12);
  CHECK(fabs(estimatedOverheadA(53.3)-1.25/53.3)<1e-12);
  CHECK(isnan(estimatedOverheadW(0)) && isnan(estimatedOverheadA(NAN)));
  SessionMeter meter;SessionEnergy e;InaSample v;
  v.valid=v.fresh=true;v.at=1000000;v.busV=50;v.currentA=0;v.powerW=0;meter.sample(e,v);
  v.at+=100000;v.busV=40;meter.sample(e,v);
  CHECK(e.ah==0 && e.wh==0 && fabs(e.overheadWh-1.25*0.1/3600)<1e-14);
  CHECK(fabs(e.overheadAh-((1.25/50+1.25/40)*0.5)*0.1/3600)<1e-14);
  const double measured=e.overheadWh;v.at+=1000000;meter.sample(e,v);
  CHECK(e.incomplete && e.overheadWh==measured); // No estimated energy across missing intervals.
  Snapshot s;s.ina=v;s.energy=e;s.ina.currentA=-.002;s.ina.powerW=-.08;
  auto p=chartPoint(s,v.at);CHECK(p.current<0 && p.power<0 && p.estimatedCurrent>0 && p.estimatedPower>1);
  CHECK(p.estimatedIncomplete && p.estimatedWh==float(e.wh+e.overheadWh));
  ++s.generation;CHECK(chartPoint(s,v.at).generation==s.sessionId); // Link retry keeps chart history.
}

#include "full_run_cases.h"
int main() {
  testFullDischarge();
  testInaAcquisition();
  testCodec(); testIna238(); testCutoffAndReset(); testFaults(); testFailedOff(); testIntegration(); testOldConversionAndSavedResult(); testSag();
  testBenchProfilesAndArming();testBenchObservation();testBenchTimerAndStop();testBenchFaults();testButtonGestures();
  testEgoDiagnostics();
  testSessionMeter();testWebControlAndHistory();
  testOffRecoveryAndRestart();testConversionGapsAndSignedIdle();testRepeatedRunTimeLimit();testAutomaticLinkRecovery();testOverheadEstimate();
  printf("PASS: %u assertions (codec, INA238, production controller, BENCH, buttons, EGO diagnostics, run/session integration, web controls/history, sag)\n",checks);
}
