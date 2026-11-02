#include "Runtime.h"
#include <stdarg.h>
#include <stdlib.h>
#include <ctype.h>

namespace {
char output[2304]; size_t length=0, offset=0;
char input[80]; unsigned inputLength=0; bool inputOverflow=false;
bool reportRequested=false;
Snapshot report;
int reportPhase=-1;
void append(const char *format, ...) __attribute__((format(printf,1,2)));
void append(const char *format, ...) {
  if(length>=sizeof(output)-2) return;
  va_list ap; va_start(ap,format); int n=vsnprintf(output+length,sizeof(output)-length,format,ap); va_end(ap);
  if(n>0) length+=std::min(size_t(n),sizeof(output)-length-1);
}
void endLine() { if(length<sizeof(output)-1) output[length++]='\n'; }
void help() {
  logEvent("HELP REPORT START STOP RESET RAW ON/OFF PROFILE EGO/BENCH/MAKITA");
  logEvent("V1.11: start named EGO runs in dashboard; DS18B20 on GPIO2 required.");
  logEvent("BENCH: supply only; 10s run. B1 hold 3s/release changes mode OFF.");
  logEvent("SET BENCHVOLTS 10..65 sets bench upper V while OFF; forces RESET.");
  logEvent("SET CUTOFF 3..4.2; TEMP 5..50; CURRENT .2..3.5; HOURS .01..4");
  logEvent("SET only OFF and forces RESET. BENCH B2 hold/release rearms OFF.");
  logEvent("INA238: software Ah/Wh; no hardware accumulators. USB XOR pack 5V.");
}
void parse() {
  input[inputLength]=0;
  for(unsigned i=0;i<inputLength;++i) input[i]=toupper((unsigned char)input[i]);
  char *line=input;
  while(*line==' ') ++line;
  char *end=line+strlen(line); while(end>line && end[-1]==' ') *--end=0;
  if(!strcmp(line,"STOP")) { requestStop(); return; }
  if(!strcmp(line,"RESET")) { requestReset(); return; }
  if(!strcmp(line,"HELP") || !strcmp(line,"?")) { help(); return; }
  if(!strcmp(line,"REPORT")) { reportRequested=true; return; }
  Command c; c.at=nowUs64();
  if(!strcmp(line,"START")) c.kind=CommandKind::START;
  else if(!strcmp(line,"PROFILE EGO")) { requestStop(); c.kind=CommandKind::PROFILE_EGO; }
  else if(!strcmp(line,"PROFILE BENCH")) { requestStop(); c.kind=CommandKind::PROFILE_BENCH; }
  else if(!strcmp(line,"RAW ON")) c.kind=CommandKind::RAW_ON;
  else if(!strcmp(line,"RAW OFF")) c.kind=CommandKind::RAW_OFF;
  else if(!strcmp(line,"PROFILE MAKITA") || !strcmp(line,"MAKITA")) {
    requestStop(); logEvent("Makita not implemented; LEN OFF",Fault::MAKITA_UNIMPLEMENTED); c.kind=CommandKind::MAKITA;
  }
  else if(!strncmp(line,"SET ",4)) {
    char *name=line+4, *value=strchr(name,' ');
    if(!value) { logEvent("SET requires key and value"); return; }
    *value++=0; char *tail=nullptr; c.value=strtof(value,&tail);
    if(tail==value || *tail || !isfinite(c.value)) { logEvent("invalid SET number"); return; }
    if(!strcmp(name,"CUTOFF")) c.kind=CommandKind::SET_CUTOFF;
    else if(!strcmp(name,"TEMP")) c.kind=CommandKind::SET_TEMP;
    else if(!strcmp(name,"CURRENT")) c.kind=CommandKind::SET_CURRENT;
    else if(!strcmp(name,"HOURS")) c.kind=CommandKind::SET_HOURS;
    else if(!strcmp(name,"BENCHVOLTS")) c.kind=CommandKind::SET_BENCHVOLTS;
    else { logEvent("unknown SET key"); return; }
  } else { if(*line) logEvent("unknown command; HELP"); return; }
  postCommand(c);
}
void formatRecord(const LogRecord &r) {
  switch(r.kind) {
    case LogKind::INA:
      append("INA,%llu,%.6f,%.8f,%.6f,%.6f,%.9f,%.9f,%.3f,0x%04X,%u,%u,%s,%u,%s,%llu,%u,%.9f,%.9f,%.6f",
        r.at,double(r.ina.busV),double(r.ina.shuntV),double(r.ina.currentA),double(r.ina.powerW),r.totals.ah,r.totals.wh,
        double(r.ina.dieC),r.ina.flags,r.ina.valid,r.ina.fresh,stateName(r.state),r.load,faultName(r.ina.error),
        r.totals.coveredUs,r.totals.incomplete,r.totals.shuntAh,r.totals.registerWh,double(r.ina.registerPowerW)); break;
    case LogKind::CELL:
      append("CELL,%llu,%u,%.2f,%.6f,%lu,%u,%s,%u",r.at,r.detail,double(r.cell.volts),double(r.cell.currentA),
        (unsigned long)r.cell.currentAgeUs,r.cell.currentValid,stateName(r.state),r.load); break;
    case LogKind::SWEEP:
      append("SWEEP,%llu,%lu,%.2f,%.2f,%u,%.2f,%u,%.2f,%llu,%llu,%llu",r.at,(unsigned long)r.sweep.number,
        double(r.sweep.sum),double(r.sweep.minV),r.sweep.minIndex,double(r.sweep.maxV),r.sweep.maxIndex,double(r.sweep.spreadV),
        r.sweep.first,r.sweep.last,r.sweep.last-r.sweep.requestedAt);
      append(",%llu,%llu",r.sweep.requestedAt,r.sweep.last-r.sweep.first);
      for(const auto &v:r.sweep.cell) append(",%.2f",double(v.volts));
      for(const auto &v:r.sweep.cell) append(",%llu",v.at);
      for(const auto &v:r.sweep.cell) append(",%llu",r.at>=v.at?r.at-v.at:0);
      break;
    case LogKind::EVENT:
      append("EVENT,%llu,%s,%u,%s,%u,%s,%lu,%.9f,%.9f,%u,%llu,%llu",r.at,stateName(r.state),r.load,
        faultName(r.fault),r.detail,r.message,(unsigned long)r.sweep.number,r.totals.ah,r.totals.wh,r.totals.incomplete,
        r.totals.started,r.totals.stopped); break;
    case LogKind::RAW:
      append("RAW,%llu,%s",r.at,r.message);
      for(unsigned i=0;i<r.detail && i<9;++i) append(",%02X",uint8_t(r.message[8+i]));
      break;
  }
  append(",%s",profileName(r.profile));
  endLine();
}
void formatReport() {
  const auto &s=report;
  if(reportPhase==0) {
    char topology[20];
    if(s.haveTopology) snprintf(topology,sizeof(topology),"%uS%uP",s.series,s.parallel);
    else strlcpy(topology,"N/A",sizeof(topology));
    append("REPORT,%llu,%s,%s,%u,LEN=%u,SW_Ah=%.9f,SW_Wh=%.9f,INCOMPLETE=%u,FINAL_PENDING=%u,NOMINAL_Ah=%.2f,SP=%s,TEMP_C=%.2f/%.2f,TEMP_AT=%llu/%llu",
      s.at,stateName(s.state),faultName(s.reason),s.detail,s.load,s.totals.ah,s.totals.wh,s.totals.incomplete,s.totals.finalPending,
      s.haveCapacity?s.capacity*s.parallel*0.01:NAN,topology,double(s.tempC[0]),double(s.tempC[1]),s.tempAt[0],s.tempAt[1]);
  } else if(reportPhase<=14) {
    unsigned i=reportPhase-1; const auto &v=s.latest[i]; const auto &r=s.sag[i];
    append("REPORT_GROUP,%llu,%u,%.2f,%llu,BASELINE_V=%.4f,BASELINE_AT=%llu/%llu/%llu,SAG_V=%.4f,R_OHM=%.6f,R_VALID=%u,R_AT=%llu,I_AGE_US=%lu",
      s.at,i+1,double(v.volts),v.at,s.observations==3?double(s.baseline[i]):NAN,
      s.baselineAt[0][i],s.baselineAt[1][i],s.baselineAt[2][i],double(r.volts),double(r.ohms),r.valid,r.at,(unsigned long)r.currentAgeUs);
  } else if(reportPhase==15) {
    append("REPORT_POLICY,%llu,CUTOFF_V=%.2f,PACK_LIMIT_C=%.1f,CURRENT_LIMIT_A=%.2f,RUN_US=%llu,INA_AGE_US=%llu,BAD=%lu,CAPTURE_LOST=%lu,REARM=%lu,LOG_LOST=%lu,COVERED_US=%llu,SHUNT_Ah=%.9f,REGPOWER_Wh=%.9f",
      s.at,double(s.policy.cutoffV),double(s.policy.maxPackC),double(s.policy.maxCurrentA),s.policy.maxRunUs,
      s.ina.at?s.at-s.ina.at:UINT64_MAX,(unsigned long)s.badFrames,(unsigned long)s.captureDrops,(unsigned long)s.rearmFailures,
      (unsigned long)s.logDrops,s.totals.coveredUs,s.totals.shuntAh,s.totals.registerWh);
  } else {
    const auto &d=s.ego;
    append("REPORT_EGO,%llu,GEN=%lu,DIAG_AT=%llu,LINK=%s,GPIO=%d,LEVEL=%s,RX_ON=%u,TX_BUSY=%u,HALT=%u,ACTIVITY_AT=%llu,FRAME_AT=%llu,RX=%lu,CMD=%lu,AA40=%lu,START=%lu,ADJUST=%lu,TX=%lu,CRC=%lu,TIMING=%lu,LENGTH=%lu,LAST=%s,SYMBOLS=%u,BITS=%u,LOW_MIN_US=%u,LOW_MAX_US=%u,WIRE=%.6s,VALUE=%u,INA_DIE_C=%.2f",
      s.at,(unsigned long)d.generation,d.at,egoLinkName(d.state),cfg::EGO,d.at?(d.lineHigh?"HIGH":"LOW"):"N/A",
      d.receiving,d.transmitting,d.halted,d.activityAt,d.frameAt,(unsigned long)d.frames,(unsigned long)d.commands,
      (unsigned long)d.status,(unsigned long)d.starts,(unsigned long)d.adjusts,(unsigned long)d.sent,
      (unsigned long)d.crcErrors,(unsigned long)d.timingErrors,(unsigned long)d.lengthErrors,
      egoFrameName(d.lastKind),d.symbols,d.bits,d.shortestLow,d.longestLow,d.lastWire[0]?d.lastWire:"N/A",d.lastValue,
      s.ina.valid?double(s.ina.dieC):NAN);
    append(",CB=%lu,IDLE_CB=%lu,LOW_CB=%lu,QUEUED=%lu,OLD_EPOCH=%lu,CB_AT=%llu,CB_SYMBOLS=%u,CB_FIRST=%08lX,RX_CHANNEL=%d,INPUT_GPIO=%d,HW_RX_ON=%u,DIV=%u,IDLE_TICKS=%u,FILTER_TICKS=%u,FILTER_ON=%u,MEM_BLOCKS=%u,HW_STATUS=%08lX,HW_IRQ=%08lX",
      (unsigned long)d.callbacks,(unsigned long)d.idleCallbacks,(unsigned long)d.lowCallbacks,
      (unsigned long)d.queued,(unsigned long)d.staleEpochs,d.callbackAt,d.callbackSymbols,(unsigned long)d.callbackFirst,
      d.rxChannel,d.inputGpio,d.hardwareEnabled,d.clockDivider,d.idleTicks,d.filterTicks,d.filterEnabled,d.memoryBlocks,
      (unsigned long)d.hardwareStatus,(unsigned long)d.hardwareInterrupts);
  }
  append(",PROFILE=%s,BENCH_MAX_V=%.2f,BENCH_SAMPLES=%u,SESSION_Ah=%.9f,SESSION_Wh=%.9f,SESSION_PARTIAL=%u",profileName(s.profile),double(s.policy.benchMaxV),s.benchSamples,s.energy.ah,s.energy.wh,s.energy.incomplete);
  if(reportPhase==0) append(",SESSION_GAPS=%lu,MISSING_US=%llu,READ_ERRORS=%lu,LAST_READ_ERROR=%s,EST_PACK_Ah=%.9f,EST_PACK_Wh=%.9f,LINK_RECOVERIES=%lu,LAST_LINK_ERROR=%s",
    (unsigned long)s.energy.gaps,s.energy.missingUs,(unsigned long)s.energy.readErrors,faultName(s.energy.lastError),
    s.energy.ah+s.energy.overheadAh,s.energy.wh+s.energy.overheadWh,(unsigned long)s.recoveryCount,faultName(s.lastLinkFault));
  if(reportPhase==0) append(",INA_READ_US=%lu,INA_LAST_ERROR=%s,INA_ERROR_DETAIL=0x%04X,I2C_HZ=%lu,INA_CORE=%u",
    (unsigned long)s.ina.readUs,faultName(s.ina.error),s.ina.errorDetail,(unsigned long)cfg::I2C_HZ,cfg::INA_TASK_CORE);
  endLine(); if(++reportPhase>16) reportPhase=-1;
}
}

void runConsole(void *) {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif
  help();
  for(;;) {
    // Always service input before output; no wait for a connected USB host.
    for(unsigned i=0;i<64 && Serial.available();++i) {
      const char c=Serial.read();
      if(c=='\r' || c=='\n') {
        if(!inputOverflow && inputLength) parse();
        else if(inputOverflow) logEvent("input line too long; discarded");
        inputLength=0; inputOverflow=false;
      } else if(c==8 || c==127) { if(inputLength) --inputLength; }
      else if(c>=32 && c<127) {
        if(inputLength<sizeof(input)-1 && !inputOverflow) input[inputLength++]=c;
        else inputOverflow=true;
      }
    }
    if(!length) {
      if(reportRequested && reportPhase<0) { report=readSnapshot(); reportPhase=0; reportRequested=false; }
      if(reportPhase>=0) formatReport();
      else { LogRecord r; if(xQueueReceive(logQueue,&r,0)==pdTRUE) formatRecord(r); }
    }
    if(length && Serial) {
      int room=Serial.availableForWrite();
      if(room>0) {
        size_t n=std::min(length-offset,size_t(room));
        offset+=Serial.write(reinterpret_cast<const uint8_t *>(output+offset),n);
        if(offset>=length) offset=length=0;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
