#include "LoadTemperatureCodec.h"
static void loadTemperature(ControllerModel &m,uint64_t at,float c=25) {
 auto e=event(EventKind::LOAD_TEMP,at);e.temperature=c;m.event(e,at);
}
static uint64_t fullReady(ControllerModel &m) {
 auto t=makeReady(m);loadTemperature(m,t);CHECK(m.startFull("pack-A",1,t));return t;
}
static void fullStep(ControllerModel &m,uint64_t &t,unsigned &cellIndex,float c=25,bool pack=true) {
 t+=100000;loadTemperature(m,t,c);sample(m,t,m.s.load?2.5f:0);
 if(pack){emit(m,EventKind::TEMP,t,77,0);emit(m,EventKind::TEMP,t,77,1);emit(m,EventKind::CELL,t,400,cellIndex);cellIndex=(cellIndex+1)%14;}
 m.tick(t);
}
static void testFullDischarge() {
 {uint8_t scratch[9]={0,5,0,0,0x3F,0xFF,0x0C,0x10,0};scratch[8]=loadtemp::crc8(scratch,8);CHECK(loadtemp::decode(scratch)==80);
  scratch[0]=0x60;scratch[1]=0xFF;scratch[8]=loadtemp::crc8(scratch,8);CHECK(loadtemp::decode(scratch)==-10);
  scratch[8]^=1;CHECK(isnan(loadtemp::decode(scratch)));memset(scratch,0,9);CHECK(isnan(loadtemp::decode(scratch)));
  memset(scratch,255,9);CHECK(isnan(loadtemp::decode(scratch)));}

 {ControllerModel m(loadWriter);auto t=makeReady(m);CHECK(!m.startFull("x",1,t));loadTemperature(m,t,80);CHECK(!m.startFull("x",1,t));loadTemperature(m,t+1);CHECK(!m.startFull("",1,t+1));CHECK(!m.startFull("x",0,t+1));}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;
  for(unsigned i=0;i<20;++i)fullStep(m,t,cell);
  const auto energy=m.s.runEnergy.ah;CHECK(energy>0);
  fullStep(m,t,cell,80);CHECK(!m.s.load && m.s.runActive && m.s.state==TestState::COOLING);
  const auto cooled=m.s.coolingAt;
  for(unsigned i=0;i<599;++i)fullStep(m,t,cell,64);
  CHECK(!m.s.load && t-cooled<cfg::COOL_MIN_US);
  fullStep(m,t,cell,65);CHECK(!m.s.load);
  fullStep(m,t,cell,64.9f);CHECK(m.s.load && m.s.runActive && m.s.runEnergy.ah>=energy);
  fullStep(m,t,cell,80);CHECK(!m.s.load);m.stop(t);CHECK(!m.s.runActive && m.s.reason==Fault::USER_STOP);
  for(unsigned i=0;i<650;++i){t+=100000;loadTemperature(m,t);sample(m,t);m.tick(t);}
  CHECK(!m.s.load && !m.s.runActive);}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;loadWriterSkew=10;m.s.pulseNextAt=t+200000;
  const double initial=m.s.runEnergy.ah;bool sawBaseline=false,sawOn=false,sawOff=false;
  for(unsigned i=0;i<800 && (m.s.pulseBatch<cfg::PULSE_BATCHES || m.s.pulsePhase);++i){
   fullStep(m,t,cell);
   sawBaseline|=m.s.pulsePhase==3;sawOn|=m.s.pulsePhase==1;sawOff|=m.s.pulsePhase==2;
  }
  CHECK(sawBaseline&&sawOn&&sawOff&&m.s.pulseBatch==cfg::PULSE_BATCHES&&m.s.pulsePhase==0);
  CHECK(m.s.load&&m.s.runActive&&m.s.state==TestState::DISCHARGING);
  CHECK(m.s.runEnergy.ah>initial&&m.s.totals.ah>0&&!m.s.totals.incomplete);
  CHECK(m.s.pulseNextAt>t && m.s.latest[13].valid && t-m.s.latest[13].at<cfg::CELL_FRESH_US);
  loadWriterSkew=0;
 }
 {ControllerModel m(loadWriter);auto t=fullReady(m);InaSample mismatch=m.s.ina;
  mismatch.at=t+9700;mismatch.fresh=true;mismatch.valid=false;mismatch.error=Fault::INA_MISMATCH;
  mismatch.currentA=1.3f;mismatch.busV=56;mismatch.shuntV=0;mismatch.powerW=72.8f;
  auto badEvent=event(EventKind::INA,mismatch.at,0,0,m.s.generation);badEvent.ina=mismatch;m.event(badEvent,mismatch.at);
  CHECK(m.s.runActive&&m.s.load&&m.s.state==TestState::DISCHARGING);
  mismatch.at=t+73500;badEvent.at=mismatch.at;badEvent.ina=mismatch;m.event(badEvent,mismatch.at);
  CHECK(m.s.runActive&&m.s.load&&m.s.reason==Fault::NONE);
  sample(m,t+125000,2.5f);CHECK(m.s.runActive&&m.s.load&&m.s.reason==Fault::NONE);
  CHECK(m.s.runEnergy.readErrors==2&&m.s.runEnergy.missingUs>0);
  mismatch.at=t+200000;badEvent.at=mismatch.at;badEvent.ina=mismatch;m.event(badEvent,mismatch.at);
  CHECK(!m.s.runActive&&!m.s.load&&m.s.reason==Fault::INA_MISMATCH);
 }
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;m.s.pulseNextAt=t+100000;
  fullStep(m,t,cell);CHECK(!m.s.load&&m.s.pulsePhase==3&&m.s.pulseOffAt==t);
  InaSample mismatch=m.s.ina;mismatch.at=t+20000;mismatch.valid=false;mismatch.fresh=true;
  mismatch.error=Fault::INA_MISMATCH;mismatch.currentA=1.48f;mismatch.busV=54;
  mismatch.shuntV=.02736f;mismatch.powerW=79.92f;mismatch.registerPowerW=147.96f;
  auto bad=event(EventKind::INA,mismatch.at);bad.ina=mismatch;m.event(bad,mismatch.at);
  CHECK(m.s.runActive&&!m.s.load&&m.s.reason==Fault::NONE&&m.s.runEnergy.readErrors==1);
  sample(m,t+120000,0,54);CHECK(m.s.runActive&&!m.s.load&&m.s.reason==Fault::NONE);
  mismatch.at=t+200000;bad.at=mismatch.at;bad.ina=mismatch;m.event(bad,mismatch.at);
  CHECK(!m.s.runActive&&!m.s.load&&m.s.reason==Fault::INA_MISMATCH);
 }
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;m.s.pulseNextAt=t+40000000;
  m.fail(Fault::QUERY_TIMEOUT,0,t);
  for(unsigned i=0;i<430;++i)fullStep(m,t,cell,25,false);
  CHECK(m.s.runActive&&m.s.load&&m.s.pulsePhase==1&&t-m.s.lastPackHealthy<cfg::PACK_GRACE_US);
  while(t+100000<m.s.lastPackHealthy+cfg::PACK_GRACE_US)fullStep(m,t,cell,25,false);
  fullStep(m,t,cell,25,false);CHECK(!m.s.runActive&&!m.s.load&&m.s.reason==Fault::LINK_EXPIRED);
 }
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;const auto deadline=m.s.lastPackHealthy+cfg::PACK_GRACE_US;
  m.fail(Fault::QUERY_TIMEOUT,0,t);CHECK(m.s.load && m.s.runActive);
  for(unsigned i=0;i<3;++i){fullStep(m,t,cell,25,false);}
  CHECK(m.restartFullLink(t));
  const auto gen=m.s.generation;CHECK(gen==2 && m.s.load);
  while(t+100000<deadline)fullStep(m,t,cell,25,false);
  CHECK(m.s.load);t=deadline;loadTemperature(m,t);sample(m,t,2.5);m.tick(t);
  CHECK(!m.s.load && m.s.reason==Fault::LINK_EXPIRED && !m.s.runActive);}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;m.fail(Fault::QUERY_TIMEOUT,0,t);
  // Keep INA continuous through recovery; an old transport generation INA is accepted.
  for(unsigned i=0;i<3;++i)fullStep(m,t,cell,25,false);
  const auto lastHealthy=m.s.lastPackHealthy;
  CHECK(m.restartFullLink(t));emit(m,EventKind::TRANSPORT_READY,t);emit(m,EventKind::RECOVERY_PROBE,t+1);
  CHECK(m.s.session&&m.s.linkRecovering&&m.s.lastPackHealthy==lastHealthy&&!m.s.retryAt);
  emit(m,EventKind::SPC,t,0x0E01);emit(m,EventKind::CAP,t,250);
  emit(m,EventKind::RECOVERY_RESUME,t,0,5);cell=5;
  for(unsigned i=0;i<14;++i)fullStep(m,t,cell);
  CHECK(m.s.load && !m.s.linkRecovering && m.s.lastPackHealthy>lastHealthy);
  emit(m,EventKind::CELL,t+1,400,0);CHECK(m.s.load&&m.s.reason==Fault::NONE);
  auto old=event(EventKind::CELL,t,250,0,1);m.event(old,t);CHECK(m.s.load);
  auto independent=event(EventKind::INA,t+100000,0,0,1);independent.ina=m.s.ina;independent.ina.at=independent.at;m.event(independent,independent.at);CHECK(m.s.ina.at==independent.at);}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;m.fail(Fault::QUERY_TIMEOUT,0,t);
  for(unsigned i=0;i<3;++i)fullStep(m,t,cell,25,false);
  CHECK(m.restartFullLink(t)&&m.s.recoveryAttempts==1&&m.s.retryAt==t+cfg::LINK_HANDSHAKE_TIMEOUT_US+2*cfg::LINK_RETRY_DELAY_US);
  t=m.s.retryAt;CHECK(m.restartFullLink(t)&&m.s.recoveryAttempts==2&&m.s.retryAt==t+cfg::LINK_HANDSHAKE_TIMEOUT_US+4*cfg::LINK_RETRY_DELAY_US);
  t=m.s.retryAt;CHECK(m.restartFullLink(t)&&m.s.recoveryAttempts==3&&!m.s.retryAt);
  CHECK(m.s.runActive&&m.s.load);}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;
  m.fail(Fault::TX_BUSY,200,t);CHECK(m.s.runActive&&m.s.load&&m.s.linkRecovering&&m.s.retryAt);
  CHECK(m.s.lastLinkFault==Fault::TX_BUSY&&m.s.reason==Fault::NONE);
  while(t+100000<m.s.lastPackHealthy+cfg::PACK_GRACE_US)fullStep(m,t,cell,25,false);
  CHECK(m.s.runActive&&m.s.load);fullStep(m,t,cell,25,false);
  CHECK(!m.s.runActive&&!m.s.load&&m.s.reason==Fault::LINK_EXPIRED);}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;m.s.pulseNextAt=t+100000;
  fullStep(m,t,cell,25,false);CHECK(m.s.pulsePhase==3&&!m.s.load);
  while(m.s.pulsePhase!=1)fullStep(m,t,cell,25,false);
  CHECK(m.s.pulsePhase==1&&m.s.load&&m.s.pulseScanGraceUntil==m.s.pulseAt+cfg::PULSE_SCAN_RESUME_US);
  const auto grace=m.s.pulseScanGraceUntil;
  while(t+100000<grace)fullStep(m,t,cell,25,false);
  CHECK(m.s.runActive&&m.s.reason==Fault::NONE);
  t=grace;loadTemperature(m,t);sample(m,t,2.5);m.tick(t);
  CHECK(!m.s.load);}
 for(unsigned fault=0;fault<7;++fault){ControllerModel m(loadWriter);auto t=fullReady(m);m.fail(Fault::QUERY_TIMEOUT,0,t);t+=100000;
  loadTemperature(m,t);sample(m,t,2.5,fault==0?42:56);
  if(fault==1)m.finish(Fault::PACK_SHUTDOWN,0,t);
  if(fault==2)loadTemperature(m,t+1,NAN);
  if(fault==3)m.fail(Fault::STORAGE,0,t);
  if(fault==4)emit(m,EventKind::CELL,t,300,0);
  if(fault==5)emit(m,EventKind::TEMP,t,140,0);
  if(fault==6)m.fail(Fault::RMT_DRIVER,0,t);
  m.tick(t+1);CHECK(!m.s.load && !m.s.runActive);CHECK(!m.restartFullLink(t+1000000));}
 {ControllerModel m(loadWriter);auto t=fullReady(m);unsigned cell=0;fullStep(m,t,cell,80);
  for(unsigned i=0;i<600;++i)fullStep(m,t,cell,65);
  rejectOn=true;fullStep(m,t,cell,64);rejectOn=false;CHECK(!m.s.load && !m.s.runActive);}
 {RunMeter meter;SessionEnergy e;InaSample v;v.at=1000000;v.valid=v.fresh=true;v.currentA=2;v.powerW=100;bool pending=false;
  meter.begin(1050000,v,e);v.at=1100000;meter.sample(v,e,pending);CHECK(e.coveredUs==50000);
  meter.end(1150000);pending=true;v.at=1200000;meter.sample(v,e,pending);
  CHECK(!pending && e.coveredUs==100000 && fabs(e.ah-2*.1/3600)<1e-12 && fabs(e.wh-100*.1/3600)<1e-12);
  auto ah=e.ah;v.at+=100000;meter.sample(v,e,pending);CHECK(e.ah==ah);}
 {RunMeter meter;SessionEnergy e;InaSample v;v.at=1000000;v.valid=v.fresh=true;v.currentA=2;v.powerW=100;bool pending=false;
  meter.begin(v.at,v,e);v.at+=1000000;meter.sample(v,e,pending);CHECK(e.incomplete && e.ah==0 && e.missingUs==1000000);}
}
