#pragma once
#include "Runtime.h"
#include "RunArchive.h"
#include <esp_http_server.h>
void initializeArchive();
void runArchive(void *);
uint32_t prepareArchive(const char *name,const Snapshot &s,uint64_t now);
bool claimArchive(uint32_t id);
void archiveEvent(const Snapshot &s,const CriticalEvent &e);
void archiveUpdate(const Snapshot &s,bool forceClose=false);
void rejectArchive(uint32_t id,uint64_t now);
bool archiveBusy();
esp_err_t archiveList(httpd_req_t *r);
esp_err_t archiveDownload(httpd_req_t *r);
esp_err_t archiveDelete(httpd_req_t *r);
