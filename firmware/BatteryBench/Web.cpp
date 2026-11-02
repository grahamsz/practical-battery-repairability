#include "Runtime.h"
#include "ArchiveRuntime.h"
#include "WebModel.h"
#include "JsonWriter.h"
#include "WebSerialization.h"
#include "WifiCredentials.h"
#include "Dashboard.h"
#include <esp_wifi.h>
#include <esp_netif.h>
#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include <algorithm>
#include <time.h>

namespace {
esp_netif_t *station=nullptr;
httpd_handle_t server=nullptr;
std::atomic<bool> connected{false}, connecting{false};
bool initialized=false;
char token[33];
uint32_t nextRequest=0;
ChartHistory history;
StaticSemaphore_t historyControl;
SemaphoreHandle_t historyMutex;
ChartPoint *batch=nullptr;
char *json=nullptr;
constexpr size_t JSON_SIZE=256*1024; // Bounded history response includes 14 groups.
unsigned historyCapacity=0;
EgoTrace traceSnapshot; // HTTP task-owned buffer; keep large copies off its stack.

void wifiEvent(void *, esp_event_base_t base, int32_t id, void *) {
  if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) { connected=false; connecting=false; }
  if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) { connected=true; connecting=false; }
  if(base==IP_EVENT && id==IP_EVENT_STA_LOST_IP) connected=false;
}
void headers(httpd_req_t *req, const char *type="application/json") {
  httpd_resp_set_type(req,type);
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
  httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
  httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
}
esp_err_t reply(httpd_req_t *r, JsonWriter &j) {
  if(!j.ok()) return httpd_resp_send_err(r,HTTPD_500_INTERNAL_SERVER_ERROR,"response overflow");
  headers(r); return httpd_resp_send(r,j.data(),j.size());
}
esp_err_t unavailable(httpd_req_t *r, const char *message) {
  headers(r,"text/plain"); httpd_resp_set_status(r,"503 Service Unavailable");
  return httpd_resp_sendstr(r,message);
}
esp_err_t root(httpd_req_t *r) {
  headers(r,"text/html; charset=utf-8");
  httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline' https://fonts.googleapis.com; font-src 'self' https://fonts.gstatic.com; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'");
  return httpd_resp_send(r,DASHBOARD_HTML,sizeof(DASHBOARD_HTML)-1);
}
esp_err_t state(httpd_req_t *r) {
  const auto s=readSnapshot(); const uint64_t now=nowUs64();
  const auto net=readNetwork();
  JsonWriter j(json,JSON_SIZE);
  writeStateJson(j,s,net,now,token,historyCapacity);
  return reply(r,j);
}
esp_err_t diagnostics(httpd_req_t *r) {
  const auto s=readSnapshot();
  const auto d=readEgoDiagnostics();
  JsonWriter j(json,JSON_SIZE);
  writeDiagnosticsJson(j,s,d,nowUs64());
  return reply(r,j);
}
esp_err_t egoTrace(httpd_req_t *r) {
  readEgoTrace(traceSnapshot);
  JsonWriter j(json,JSON_SIZE);writeEgoTraceJson(j,traceSnapshot,nowUs64(),time(nullptr));
  return reply(r,j);
}
esp_err_t charts(httpd_req_t *r) {
  char query[64]={},after[16]={};uint32_t since=0;
  if(httpd_req_get_url_query_len(r)>=sizeof(query)) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"query too long");
  if(httpd_req_get_url_query_str(r,query,sizeof(query))==ESP_OK && httpd_query_key_value(query,"after",after,sizeof(after))==ESP_OK) {
    char *end; unsigned long n=strtoul(after,&end,10);
    if(!*after || *end || n>UINT32_MAX) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"bad sequence");
    since=n;
  }
  unsigned n=0; uint32_t gen=readSnapshot().sessionId; bool reduced=false;
  if(xSemaphoreTake(historyMutex,pdMS_TO_TICKS(30))!=pdTRUE) return unavailable(r,"history busy");
  unsigned begin=0,total=history.size();gen=history.epoch();
  while(begin<total && history.at(begin).sequence<=since) ++begin;
  unsigned stride=std::max(1U,(total-begin+cfg::WEB_HISTORY_BATCH-1)/cfg::WEB_HISTORY_BATCH);reduced=stride>1;
  for(unsigned i=begin;i<total && n<cfg::WEB_HISTORY_BATCH;i+=stride) batch[n++]=history.at(i);
  if(n && batch[n-1].sequence!=history.at(total-1).sequence) batch[n-1]=history.at(total-1);
  xSemaphoreGive(historyMutex); // No lock during JSON formatting or socket writes.
  JsonWriter j(json,JSON_SIZE);j.add("{\"boot\":\"%s\",\"generation\":%lu,\"reduced\":%s,\"points\":[",token,(unsigned long)gen,reduced?"true":"false");
  for(unsigned i=0;i<n;++i){if(i)j.add(",");writeChartPointJson(j,batch[i]);}
  j.add("]}");return reply(r,j);
}
bool authorized(httpd_req_t *r) {
  char supplied[40]={},origin[100]={},host[80]={},expected[100]={};
  if(httpd_req_get_hdr_value_str(r,"X-Control-Token",supplied,sizeof(supplied))!=ESP_OK || strcmp(supplied,token)) return false;
  if(httpd_req_get_hdr_value_len(r,"Origin")) {
    if(httpd_req_get_hdr_value_str(r,"Origin",origin,sizeof(origin))!=ESP_OK ||
       httpd_req_get_hdr_value_str(r,"Host",host,sizeof(host))!=ESP_OK) return false;
    snprintf(expected,sizeof(expected),"http://%s",host);
    if(strcmp(origin,expected)) return false;
  }
  return true;
}
esp_err_t control(httpd_req_t *r) {
  if(!authorized(r)) return httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"open the dashboard on this device to control it");
  // Empty POSTs only: a stalled request body never delays the stop latch.
  if(r->content_len) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"body not accepted");
  JsonWriter j(json,JSON_SIZE);
  if(!strcmp(r->uri,"/api/stop")) { requestStop();j.add("{\"message\":\"Load OFF requested\"}"); }
  else if(!strcmp(r->uri,"/api/reset")) {
    requestReset();j.add("{\"message\":\"New session requested; load OFF, totals clear, wake the pack again\"}");
  } else if(!strcmp(r->uri,"/api/start")) {
    const auto s=readSnapshot();char generation[16]={};
    if(httpd_req_get_hdr_value_str(r,"X-Session",generation,sizeof(generation))!=ESP_OK) return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"session required");
    char *end;unsigned long g=strtoul(generation,&end,10);
    if(!*generation || *end || g!=s.generation || s.state!=TestState::READY) {
      httpd_resp_set_status(r,"409 Conflict");headers(r);
      return httpd_resp_sendstr(r,"{\"message\":\"Load ON requires READY in the current session\"}");
    }
    Command c;c.kind=s.profile==Profile::EGO?CommandKind::START_FULL:CommandKind::START;
    c.at=nowUs64();c.generation=s.generation;c.requestId=++nextRequest;
    if(c.kind==CommandKind::START_FULL) {
      if(httpd_req_get_hdr_value_str(r,"X-Test-ID",c.testId,sizeof(c.testId))!=ESP_OK || !archive::validName(c.testId))
        return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Test identifier: 1-32 letters, digits, spaces, dots, hyphens or underscores; start with a letter or digit.");
      c.archiveId=prepareArchive(c.testId,s,c.at);
      if(!c.archiveId)return unavailable(r,"Run storage unavailable, busy or full. Existing runs are retained.");
    }
    if(!c.requestId)c.requestId=++nextRequest;
    if(!postCommand(c)){rejectArchive(c.archiveId,nowUs64());return unavailable(r,"command queue busy");}
    j.add("{\"message\":\"Checking load prerequisites\",\"requestId\":%lu}",(unsigned long)c.requestId);
  } else return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"unknown command");
  httpd_resp_set_status(r,"202 Accepted");return reply(r,j);
}
esp_err_t deleteRun(httpd_req_t *r) {
  if(!authorized(r))return httpd_resp_send_err(r,HTTPD_403_FORBIDDEN,"open the dashboard on this device to manage recordings");
  return archiveDelete(r);
}
bool startServer() {
  httpd_config_t config=HTTPD_DEFAULT_CONFIG();config.core_id=0;config.task_priority=2;config.stack_size=12288;
  config.task_caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
  config.max_open_sockets=4;config.lru_purge_enable=true;config.recv_wait_timeout=1;config.send_wait_timeout=1;
  config.max_uri_handlers=11;
  if(httpd_start(&server,&config)!=ESP_OK) return false;
  httpd_uri_t routes[11]={};
  const char *paths[]={"/","/api/state","/api/history","/api/start","/api/stop","/api/reset","/api/runs","/api/run.csv","/api/delete-run","/api/diagnostics","/api/ego-trace"};
  for(unsigned i=0;i<11;++i){routes[i].uri=paths[i];routes[i].method=(i<3 || i==6 || i==7 || i>=9)?HTTP_GET:HTTP_POST;routes[i].handler=i==0?root:i==1?state:i==2?charts:i==6?archiveList:i==7?archiveDownload:i==8?deleteRun:i==9?diagnostics:i==10?egoTrace:control;}
  for(const auto &route:routes) if(httpd_register_uri_handler(server,&route)!=ESP_OK){httpd_stop(server);server=nullptr;return false;}
  return true;
}
}

void initializeNetwork() {
  if(esp_netif_init()!=ESP_OK) return;
  esp_err_t err=esp_event_loop_create_default();if(err!=ESP_OK && err!=ESP_ERR_INVALID_STATE) return;
  station=esp_netif_create_default_wifi_sta();if(!station)return;
  esp_netif_set_hostname(station,"battery-tester");
  wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;init.wifi_task_core_id=0;
  if(esp_wifi_init(&init)!=ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK)return;
  if(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifiEvent,nullptr)!=ESP_OK ||
     esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,wifiEvent,nullptr)!=ESP_OK)return;
  wifi_config_t config={};
  static_assert(sizeof(wifi_credentials::SSID)<=sizeof(config.sta.ssid));
  static_assert(sizeof(wifi_credentials::PASSWORD)<=sizeof(config.sta.password));
  memcpy(config.sta.ssid,wifi_credentials::SSID,sizeof(wifi_credentials::SSID));
  memcpy(config.sta.password,wifi_credentials::PASSWORD,sizeof(wifi_credentials::PASSWORD));
  config.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;config.sta.pmf_cfg.capable=true;
  if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK || esp_wifi_set_config(WIFI_IF_STA,&config)!=ESP_OK || esp_wifi_start()!=ESP_OK)return;
  // Keep the radio running; reconnects use RAM credentials, never stop/reinit
  // the radio or persist settings during an EGO exchange/discharge.
  esp_wifi_set_ps(WIFI_PS_NONE);
  configTime(0,0,"pool.ntp.org","time.cloudflare.com");
  for(unsigned i=0;i<4;++i)snprintf(token+i*8,9,"%08lx",(unsigned long)esp_random());
  initialized=true;
}

void runNetwork(void *) {
  if(!initialized){logEvent("WiFi initialization failed; local testing remains available");vTaskDelete(nullptr);return;}
  historyMutex=xSemaphoreCreateMutexStatic(&historyControl);
  auto points=static_cast<ChartPoint *>(heap_caps_malloc(sizeof(ChartPoint)*cfg::WEB_HISTORY_SIZE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(points)historyCapacity=cfg::WEB_HISTORY_SIZE;
  history.init(points,historyCapacity);
  batch=static_cast<ChartPoint *>(heap_caps_malloc(sizeof(ChartPoint)*cfg::WEB_HISTORY_BATCH,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  json=static_cast<char *>(heap_caps_malloc(JSON_SIZE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  const bool webAvailable=batch && json && startServer();
  if(!webAvailable)logEvent("Web server unavailable; local controls remain active");
  uint64_t lastPoint=0,lastConnect=0;bool wasConnected=false;
  for(;;){
    const uint64_t now=nowUs64();
    if(!connected && !connecting && (!lastConnect || now-lastConnect>=10000000)){
      connecting=true;lastConnect=now;if(esp_wifi_connect()!=ESP_OK)connecting=false;
    }
    if(!connected && connecting && now-lastConnect>20000000){esp_wifi_disconnect();connecting=false;}
    NetworkSnapshot net;net.connected=connected.load();net.available=webAvailable;net.historyCapacity=historyCapacity;
    if(net.connected){esp_netif_ip_info_t ip={};wifi_ap_record_t ap={};
      if(esp_netif_get_ip_info(station,&ip)==ESP_OK)snprintf(net.ip,sizeof(net.ip),IPSTR,IP2STR(&ip.ip));
      if(esp_wifi_sta_get_ap_info(&ap)==ESP_OK)net.rssi=ap.rssi;
      if(!wasConnected){char message[72];snprintf(message,sizeof(message),"Dashboard: http://%s",net.ip);logEvent(message);}
    }
    wasConnected=net.connected;publishNetwork(net);
    if(now-lastPoint>=1000000){const auto s=readSnapshot();const auto p=chartPoint(s,now);
      if(xSemaphoreTake(historyMutex,pdMS_TO_TICKS(10))==pdTRUE){history.push(p);xSemaphoreGive(historyMutex);}lastPoint=now;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
