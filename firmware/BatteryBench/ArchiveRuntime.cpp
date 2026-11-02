#include "ArchiveRuntime.h"
#include "JsonWriter.h"
#include "ArchiveCsv.h"
#include <esp_partition.h>
#include <esp_flash.h>
#include <freertos/semphr.h>
#include <cstdio>
namespace {
const esp_partition_t *partition=nullptr;
archive::Journal journal;
StaticSemaphore_t mutexControl;
SemaphoreHandle_t mutex=nullptr;
StaticQueue_t queueControl;
alignas(8) uint8_t queueStorage[64*sizeof(archive::Packet)];
QueueHandle_t queue=nullptr;
std::atomic<uint32_t> reservation{0},active{0};
std::atomic<bool> lost{false},closing{false};
std::atomic<bool> scanComplete{false};
portMUX_TYPE endMux=portMUX_INITIALIZER_UNLOCKED;
archive::Packet endPacket;
uint64_t preparedAt=0,lastSummary=0;
TestState lastState=TestState::BOOT;Fault lastReason=Fault::NONE;
uint32_t lastRecovery=0;
uint8_t lastPulsePhase=0,lastPulseBatch=0;
bool lastLoad=false,pulseMarkerStarted=false;
bool readFlash(uint32_t off,void *p,size_t n){return esp_partition_read(partition,off,p,n)==ESP_OK;}
bool writeFlash(uint32_t off,const void *p,size_t n){return esp_partition_write(partition,off,p,n)==ESP_OK;}
bool eraseFlash(uint32_t off,size_t n){return esp_partition_erase_range(partition,off,n)==ESP_OK;}
archive::Summary summary(const Snapshot &s) {
 archive::Summary p{};p.ah=s.runEnergy.ah;p.wh=s.runEnergy.wh;p.started=s.runStarted;p.ended=s.runEnded;
 p.activeUs=s.activeLoadUs+(s.load?s.at-s.totals.started:0);p.missingUs=s.runEnergy.missingUs;
 p.gaps=s.runEnergy.gaps;p.readErrors=s.runEnergy.readErrors;p.state=uint8_t(s.state);p.reason=uint8_t(s.reason);
 p.load=s.load;p.incomplete=s.runEnergy.incomplete||lost.load();p.lastLinkFault=uint8_t(s.lastLinkFault);p.detail=s.detail;p.recoveryCount=s.recoveryCount;p.lastPackHealthy=s.lastPackHealthy;return p;
}
void enqueue(const archive::Packet &p) {
 if(closing.load())return;
 if(xQueueSend(queue,&p,0)!=pdTRUE){lost=true;latchFault(Fault::STORAGE);}
}
void close(const archive::Packet &p) {
 portENTER_CRITICAL(&endMux);endPacket=p;closing=true;portEXIT_CRITICAL(&endMux);
}
}
void initializeArchive() {
 mutex=xSemaphoreCreateMutexStatic(&mutexControl);
 queue=xQueueCreateStatic(64,sizeof(archive::Packet),queueStorage,&queueControl);
 // Only create synchronization here. Reading the whole recording partition
 // before EGO starts can miss the battery's initial handshake.
}
bool archiveBusy(){return !scanComplete.load() || reservation.load() || active.load() || closing.load();}
uint32_t prepareArchive(const char *name,const Snapshot &s,uint64_t now) {
 if(!scanComplete.load() || !archive::validName(name) || !mutex || s.load || s.runActive || s.state!=TestState::READY)return 0;
 if(xSemaphoreTake(mutex,pdMS_TO_TICKS(50))!=pdTRUE)return 0;
 uint32_t id=0;
 if(!archiveBusy() && journal.healthy) {
  archive::Begin b{};strncpy(b.name,name,32);strncpy(b.version,cfg::VERSION,7);
  b.cellV=s.policy.cutoffV;b.packV=cfg::PACK_CUTOFF_V;b.hotC=cfg::LOAD_PAUSE_C;b.coolC=cfg::LOAD_RESUME_C;
  b.packC=s.policy.maxPackC;b.currentA=s.policy.maxCurrentA;b.coolUs=cfg::COOL_MIN_US;b.graceUs=cfg::PACK_GRACE_US;b.maxUs=s.policy.maxRunUs;
  b.series=s.series;b.parallel=s.parallel;b.capacity=s.capacity;
  id=journal.begin(b,now);
  if(id){preparedAt=now;lastSummary=0;lastLoad=s.load;lastPulsePhase=255;lastPulseBatch=255;pulseMarkerStarted=false;lost=false;reservation.store(id);}
 }
 xSemaphoreGive(mutex);return id;
}
bool claimArchive(uint32_t id) {
 if(!id || !reservation.compare_exchange_strong(id,0))return false;
 active.store(id);return true;
}
void rejectArchive(uint32_t id,uint64_t now) {
 if(!id)return;
 uint32_t expected=id;
 if(reservation.compare_exchange_strong(expected,0))active.store(id);
 if(active.load()!=id)return;
 archive::Summary p{};p.reason=uint8_t(Fault::USER_STOP);p.state=uint8_t(TestState::COMPLETE);p.ended=now;
 close(archive::packet(archive::Kind::End,now,p));
}
void archiveEvent(const Snapshot &s,const CriticalEvent &e) {
 if(!s.archiveId || active.load()!=s.archiveId || closing.load())return;
 using namespace archive;
 switch(e.kind) {
 case EventKind::INA: {
  const auto &v=e.ina;Ina p{};p.voltage=v.busV;p.shunt=v.shuntV;p.current=v.currentA;p.power=v.powerW;p.registerPower=v.registerPowerW;
  p.dieC=v.dieC;p.readUs=v.readUs;p.flags=v.flags;p.errorDetail=v.errorDetail;p.error=uint8_t(v.error);p.valid=v.valid;p.fresh=v.fresh;
  enqueue(packet(Kind::Ina,e.at,p));break;}
 case EventKind::CELL: {
  if(e.generation!=s.generation || e.index>=14)break;
  const auto &v=s.latest[e.index];archive::Cell p{};p.index=e.index;p.voltage=v.volts;p.current=v.currentA;p.currentAgeUs=v.currentAgeUs;p.valid=v.valid;p.currentValid=v.currentValid;
  enqueue(packet(Kind::Cell,e.at,p));break;}
 case EventKind::TEMP: case EventKind::LOAD_TEMP: {
  if(e.kind==EventKind::TEMP && (e.generation!=s.generation || e.index>1))break;
  Temperature p{};p.index=e.kind==EventKind::LOAD_TEMP?2:e.index;p.c=p.index==2?e.temperature:s.tempC[e.index];
  enqueue(packet(Kind::Temperature,e.at,p));break;}
 default: {
  Event p{};p.requestedAt=e.requestedAt;p.generation=e.generation;p.value=e.value;p.detail=e.detail;p.kind=uint8_t(e.kind);p.index=e.index;p.fault=uint8_t(e.fault);
  enqueue(packet(Kind::Event,e.at,p));break;}
 }
}
void archiveUpdate(const Snapshot &s,bool forceClose) {
 if(!s.archiveId || active.load()!=s.archiveId || closing.load())return;
 auto p=summary(s);
 if(forceClose || (!s.runActive && !s.runFinalPending)) {
  if(forceClose && (s.runActive || s.runFinalPending))p.incomplete=true;
  close(archive::packet(archive::Kind::End,s.at,p));return;
 }
 if(!lastSummary || s.at-lastSummary>=10000000 || s.state!=lastState || s.reason!=lastReason || s.recoveryCount!=lastRecovery || s.load!=lastLoad) {
  enqueue(archive::packet(archive::Kind::Summary,s.at,p));lastSummary=s.at;lastState=s.state;lastReason=s.reason;lastRecovery=s.recoveryCount;
  lastLoad=s.load;
 }
 if(!pulseMarkerStarted || s.pulsePhase!=lastPulsePhase || s.pulseBatch!=lastPulseBatch) {
  archive::Pulse marker{};marker.phase=s.pulsePhase;marker.batch=s.pulseBatch;marker.load=s.load;
  if(s.pulsePhase==2){marker.firstGroup=uint8_t(s.pulseBatch*4+1);marker.groupCount=s.pulseBatch==3?2:4;}
  enqueue(archive::packet(archive::Kind::Pulse,s.at,marker));
  pulseMarkerStarted=true;lastPulsePhase=s.pulsePhase;lastPulseBatch=s.pulseBatch;
 }
}
void runArchive(void *) {
 // setup starts this low-priority worker after the EGO task. Keep all journal
 // users gated until the read-only scan has finished; never expose a partial
 // index or allow a new recording to overwrite unscanned sectors.
 xSemaphoreTake(mutex,portMAX_DELAY);
 partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,esp_partition_subtype_t(0x40),"runs");
 uint32_t size=0;
 if(partition && esp_flash_get_size(nullptr,&size)==ESP_OK && partition->address+partition->size<=size)
  journal.scan(readFlash,writeFlash,partition->size,eraseFlash);
 xSemaphoreGive(mutex);
 scanComplete.store(true);
 static archive::Packet batch[32];
 unsigned batchCount=0;uint64_t batchStarted=0;
 auto commit=[&]() {
  if(!batchCount)return true;
  xSemaphoreTake(mutex,portMAX_DELAY);
  const bool ok=!lost.load() && journal.appendBatch(batch,batchCount);
  xSemaphoreGive(mutex);
  if(!ok){lost=true;latchFault(Fault::STORAGE);}
  batchCount=0;batchStarted=0;return ok;
 };
 for(;;) {
  auto pending=reservation.load();
  if(pending && nowUs64()-preparedAt>5000000 && reservation.compare_exchange_strong(pending,0)) {
   active.store(pending);archive::Summary cancelled{};cancelled.reason=uint8_t(Fault::USER_STOP);
   cancelled.state=uint8_t(TestState::COMPLETE);cancelled.ended=nowUs64();
   close(archive::packet(archive::Kind::End,cancelled.ended,cancelled));
  }
  archive::Packet p;
  const TickType_t wait=batchCount?pdMS_TO_TICKS(100):pdMS_TO_TICKS(1000);
  if(xQueueReceive(queue,&p,wait)==pdTRUE) {
   if(!batchCount)batchStarted=nowUs64();
   batch[batchCount++]=p;
   if(batchCount==32)commit();
  }
  if(batchCount && nowUs64()-batchStarted>=5000000)commit();
  if(closing.load() && uxQueueMessagesWaiting(queue)==0) {
   portENTER_CRITICAL(&endMux);p=endPacket;portEXIT_CRITICAL(&endMux);
   if(lost.load()){auto value=archive::payload<archive::Summary>(p);value.incomplete=true;value.reason=uint8_t(Fault::STORAGE);p=archive::packet(archive::Kind::End,archive::header(p).at,value);}
   if(batchCount==32)commit();
   batch[batchCount++]=p;
   commit();
   active=0;closing=false;
  }
 }
}

esp_err_t archiveList(httpd_req_t *r) {
 if(!scanComplete.load()) {
  httpd_resp_set_type(r,"application/json");httpd_resp_set_hdr(r,"Cache-Control","no-store");
  return httpd_resp_sendstr(r,"{\"available\":false,\"initializing\":true,\"busy\":true,\"runs\":[]}");
 }
 static char buffer[16384];JsonWriter j(buffer,sizeof(buffer));
 xSemaphoreTake(mutex,portMAX_DELAY);
 j.add("{\"available\":%s,\"busy\":%s,\"capacityBytes\":%lu,\"usedBytes\":%lu,\"freeBytes\":%lu,\"largestFreeBytes\":%lu,\"runs\":[",journal.healthy?"true":"false",archiveBusy()?"true":"false",(unsigned long)journal.capacity,(unsigned long)journal.usedBytes,(unsigned long)journal.freeBytes,(unsigned long)journal.largestFreeBytes);
 for(unsigned i=0;i<journal.count;++i){const auto &v=journal.runs[i];if(i)j.add(",");
  const bool inProgress=(active.load()==v.id || reservation.load()==v.id);
  const auto reason=Fault(v.summary.reason);
  const char *status=inProgress?"recording":!v.closed?"interrupted":!v.summary.started?"cancelled":
   (reason==Fault::CUTOFF || reason==Fault::PACK_LOW || reason==Fault::PACK_SHUTDOWN)?"completed":reason==Fault::USER_STOP?"stopped":"faulted";
  j.add("{\"id\":%lu,\"name\":\"%s\",\"status\":\"%s\",\"reason\":\"%s\",\"ah\":%.6f,\"wh\":%.6f,\"partial\":%s,\"bytes\":%lu,\"recordBytes\":%lu}",
   (unsigned long)v.id,v.name,status,faultName(Fault(v.summary.reason)),v.summary.ah,v.summary.wh,
   (!v.closed || v.summary.incomplete)?"true":"false",(unsigned long)(archive::Journal::align(v.end)-v.begin),(unsigned long)(v.end-v.begin));}
 j.add("]}");xSemaphoreGive(mutex);
 httpd_resp_set_type(r,"application/json");httpd_resp_set_hdr(r,"Cache-Control","no-store");
 if(!j.ok())return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"archive list overflow");
 return httpd_resp_send(r,j.data(),j.size());
}
esp_err_t archiveDelete(httpd_req_t *r) {
 if(!scanComplete.load()){httpd_resp_set_status(r,"503 Service Unavailable");return httpd_resp_sendstr(r,"Reading saved recordings; retry shortly.");}
 char query[48]={},number[16]={};
 if(httpd_req_get_url_query_str(r,query,sizeof(query))!=ESP_OK||httpd_query_key_value(query,"id",number,sizeof(number))!=ESP_OK)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"run id required");
 char *end=nullptr;unsigned long id=strtoul(number,&end,10);if(!*number||*end||!id||id>UINT32_MAX)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid run id");
 if(r->content_len)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"body not accepted");
 if(archiveBusy()||readSnapshot().load){httpd_resp_set_status(r,"409 Conflict");return httpd_resp_sendstr(r,"Wait until recording and saving finish.");}
 if(xSemaphoreTake(mutex,pdMS_TO_TICKS(50))!=pdTRUE){httpd_resp_set_status(r,"409 Conflict");return httpd_resp_sendstr(r,"Archive busy; retry.");}
 bool exists=false;for(unsigned i=0;i<journal.count;++i)exists|=journal.runs[i].id==id;
 const bool removed=exists&&journal.eraseRun(uint32_t(id));xSemaphoreGive(mutex);
 if(!exists)return httpd_resp_send_err(r,HTTPD_404_NOT_FOUND,"run not found");
 if(!removed){httpd_resp_set_status(r,"409 Conflict");return httpd_resp_sendstr(r,"Flash erase failed; run metadata was retained.");}
 httpd_resp_set_status(r,"200 OK");httpd_resp_set_type(r,"application/json");return httpd_resp_sendstr(r,"{\"message\":\"Recording deleted and flash space reclaimed.\"}");
}
esp_err_t archiveDownload(httpd_req_t *r) {
 if(!scanComplete.load()){httpd_resp_set_status(r,"503 Service Unavailable");return httpd_resp_sendstr(r,"Reading saved recordings; retry shortly.");}
 char query[32]={},number[16]={};
 if(httpd_req_get_url_query_str(r,query,sizeof(query))!=ESP_OK || httpd_query_key_value(query,"id",number,sizeof(number))!=ESP_OK)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"run id required");
 char *end;unsigned long id=strtoul(number,&end,10);if(!*number || *end || id>UINT32_MAX)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"invalid run id");
 archive::Run run;bool found=false;
 xSemaphoreTake(mutex,portMAX_DELAY);
 for(unsigned i=0;i<journal.count;++i)if(journal.runs[i].id==id){run=journal.runs[i];found=true;break;}
 bool busy=archiveBusy();xSemaphoreGive(mutex);
 if(!found)return httpd_resp_send_err(r,HTTPD_404_NOT_FOUND,"run not found");
 if(busy || readSnapshot().load){httpd_resp_set_status(r,"409 Conflict");return httpd_resp_sendstr(r,"Wait until the run finishes saving.");}
 char disposition[96];snprintf(disposition,sizeof(disposition),"attachment; filename=run-%lu.csv",id);
 httpd_resp_set_type(r,"text/csv; charset=utf-8");httpd_resp_set_hdr(r,"Content-Disposition",disposition);httpd_resp_set_hdr(r,"Cache-Control","no-store");
 // One wide row per binary record avoids repeating run metadata and timestamps
 // for every field, while retaining all measurements and their original time.
 static const char *columns[]={"firmware","cell_cutoff_V","pack_cutoff_V","pause_C","resume_C","pack_limit_C","current_limit_A","cool_min_us","pack_grace_us","max_active_us","series","parallel","nominal_Ah","voltage_V","shunt_V","current_A","power_W","register_power_W","die_C","flags","valid","fresh","read_us","error_detail","error","group","matched_current_A","current_age_us","current_valid","resistor_C","pack1_C","pack2_C","kind","generation","index","value","detail","requested_at_us","fault","Ah","Wh","active_us","started_us","ended_us","missing_us","gaps","read_errors","load","recovery_count","last_pack_healthy_us","incomplete","state","reason","last_link_fault","archive_status"};
 if(httpd_resp_sendstr_chunk(r,"test_id,run_id,sequence,time_us,record,firmware,cell_cutoff_V,pack_cutoff_V,pause_C,resume_C,pack_limit_C,current_limit_A,cool_min_us,pack_grace_us,max_active_us,series,parallel,nominal_Ah,voltage_V,shunt_V,current_A,power_W,register_power_W,die_C,flags,valid,fresh,read_us,error_detail,error,group,matched_current_A,current_age_us,current_valid,resistor_C,pack1_C,pack2_C,kind,generation,index,value,detail,requested_at_us,fault,Ah,Wh,active_us,started_us,ended_us,missing_us,gaps,read_errors,load,recovery_count,last_pack_healthy_us,incomplete,state,reason,last_link_fault,archive_status\r\n")!=ESP_OK)return ESP_FAIL;
 char line[2048],chunk[2048],fieldNames[20][40],fieldValues[20][64],recordName[20];size_t used=0;bool ok=true;
 auto appendLine=[&](size_t n){if(!ok)return;if(used+n>sizeof(chunk)){ok=httpd_resp_send_chunk(r,chunk,used)==ESP_OK;used=0;}if(ok){memcpy(chunk+used,line,n);used+=n;}};
 auto csvCell=[&](size_t &n,const char *value){
  auto put=[&](char c){if(n+1<sizeof(line))line[n++]=c;else ok=false;};
  bool quote=strpbrk(value,",\"\r\n")!=nullptr;if(quote)put('"');
  for(const char *c=value;*c&&ok;++c){if(*c=='"')put('"');if(ok)put(*c);}
  if(quote&&ok)put('"');
 };
 auto row=[&](const archive::Header &h,const char *record,unsigned count){
  size_t n=0;char number[32];csvCell(n,run.name);line[n++]=',';snprintf(number,sizeof(number),"%lu",id);csvCell(n,number);
  snprintf(number,sizeof(number),"%lu",(unsigned long)h.sequence);line[n++]=',';csvCell(n,number);
  snprintf(number,sizeof(number),"%llu",(unsigned long long)h.at);line[n++]=',';csvCell(n,number);line[n++]=',';csvCell(n,record);
  for(const char *column:columns){line[n++]=',';const char *value="";for(unsigned i=0;i<count;++i)if(!strcmp(fieldNames[i],column)){value=fieldValues[i];break;}csvCell(n,value);}
  line[n++]='\r';line[n++]='\n';appendLine(n);
 };
 archive::Packet p;
 for(uint32_t pos=run.begin;pos<run.end && ok;) {
  if(!journal.get(pos,p))return ESP_FAIL;
  const auto h=archive::header(p);pos+=h.length;
  unsigned count=0;recordName[0]=0;
  auto emit=[&](const archive::Header &,const char *record,const char *field,const char *value){
   if(count>=20)return;
   snprintf(recordName,sizeof(recordName),"%s",record);
   snprintf(fieldNames[count],sizeof(fieldNames[count]),"%s",field);
   snprintf(fieldValues[count],sizeof(fieldValues[count]),"%s",value);++count;};
  auto num=[&](const archive::Header &header,const char *record,const char *field,double value){char text[48];if(isfinite(value))snprintf(text,sizeof(text),"%.12g",value);else text[0]=0;emit(header,record,field,text);};
  archiveCsvFields(p,emit,num);row(h,recordName,count);
 }
 archive::Header last{};snprintf(fieldNames[0],sizeof(fieldNames[0]),"archive_status");snprintf(fieldValues[0],sizeof(fieldValues[0]),"%s",run.closed?"closed":"interrupted");row(last,"ARCHIVE",1);
 if(ok && used)ok=httpd_resp_send_chunk(r,chunk,used)==ESP_OK;
 return ok?httpd_resp_send_chunk(r,nullptr,0):ESP_FAIL;
}
