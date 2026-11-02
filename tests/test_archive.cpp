#include "RunArchive.h"
#include "ArchiveCsv.h"
#include <map>
#include <string>
#include <vector>
#include <cassert>
#include <cstdio>
static std::vector<uint8_t> flash(32768,255);
static int failAfter=-1;static unsigned writes=0;
static bool rd(uint32_t off,void *p,size_t n){if(off+n>flash.size())return false;memcpy(p,flash.data()+off,n);return true;}
static bool wr(uint32_t off,const void *p,size_t n){++writes;if(off+n>flash.size())return false;auto b=(const uint8_t*)p;for(size_t i=0;i<n;++i){if(failAfter==0)return false;if(failAfter>0)--failAfter;assert(flash[off+i]==255);flash[off+i]=b[i];}return true;}
static bool er(uint32_t off,size_t n){if(off+n>flash.size()||off%archive::Sector||n%archive::Sector)return false;memset(flash.data()+off,255,n);return true;}
int main(){using namespace archive;Begin b{};strcpy(b.name,"pack-A");strcpy(b.version,"1.11");Summary sum{};sum.ah=2.1;sum.wh=100;sum.reason=uint8_t(Fault::PACK_LOW);
 Journal j;assert(j.scan(rd,wr,flash.size()));auto id=j.begin(b,100);assert(id==1);Ina i{};i.voltage=56;assert(j.append(packet(Kind::Ina,110,i)));assert(j.append(packet(Kind::End,120,sum)));
 Journal reboot;assert(reboot.scan(rd,wr,flash.size()));assert(reboot.count==1 && reboot.runs[0].closed && reboot.runs[0].summary.wh==100);assert(reboot.begin(b,200)==2);
 assert(reboot.append(packet(Kind::Ina,210,i)));const auto goodEnd=reboot.runs[1].end;failAfter=7;assert(!reboot.append(packet(Kind::Ina,220,i)));failAfter=-1;
 Journal torn;assert(torn.scan(rd,wr,flash.size()));assert(torn.count==2 && !torn.runs[1].closed && torn.runs[1].end==goodEnd);assert(torn.begin(b,300)==3);assert(torn.append(packet(Kind::End,310,sum)));
 Journal recovered;assert(recovered.scan(rd,wr,flash.size()));assert(recovered.count==3 && recovered.runs[2].closed);assert(!validName("../escape") && !validName("=formula") && !validName("x\"bad") && validName("Pack 1-2026.10"));
 auto p=packet(Kind::Ina,1,i);seal(p,1);assert(valid(p));p.bytes[20]^=1;assert(!valid(p));
 assert(recovered.begin(b,400));unsigned records=0;while(recovered.append(packet(Kind::Ina,401+records,i)))++records;
 assert(records>0 && recovered.append(packet(Kind::End,999,sum)));assert(!recovered.begin(b,1000));
 std::map<std::string,std::string> fields;
 auto emit=[&](const Header &,const char *record,const char *field,const char *value){fields[std::string(record)+"."+field]=value;};
 auto num=[&](const Header &h,const char *record,const char *field,double value){char text[40];snprintf(text,sizeof(text),"%.12g",value);emit(h,record,field,text);};
 i.current=-.002;i.readUs=12345;archiveCsvFields(packet(Kind::Ina,123,i),emit,num);
 assert(fields["INA.current_A"]=="-0.00200000009499" || std::stod(fields["INA.current_A"])<0);
 assert(fields["INA.read_us"]=="12345" && fields.count("INA.register_power_W"));
 archiveCsvFields(packet(Kind::End,124,sum),emit,num);assert(fields["END.Wh"]=="100" && fields["END.reason"]=="total pack voltage cutoff");
 Pulse pulse{};pulse.phase=2;pulse.batch=1;pulse.load=0;pulse.firstGroup=5;pulse.groupCount=4;auto pulsePacket=packet(Kind::Pulse,124,pulse);seal(pulsePacket,0);assert(valid(pulsePacket));
 archiveCsvFields(pulsePacket,emit,num);assert(fields["PULSE.phase"]=="2" && fields["PULSE.batch"]=="1" && fields["PULSE.load"]=="0" && fields["PULSE.group_first"]=="5" && fields["PULSE.group_count"]=="4");
 Temperature temperature{};temperature.index=2;temperature.c=80;archiveCsvFields(packet(Kind::Temperature,125,temperature),emit,num);assert(fields["TEMPERATURE.resistor_C"]=="80");
 // A queued batch is committed with one physical write and survives reboot.
 flash.assign(32768,255);Journal grouped;assert(grouped.scan(rd,wr,flash.size()));assert(grouped.begin(b,500));const auto afterBegin=writes;
 Packet queued[3]={packet(Kind::Ina,510,i),packet(Kind::Temperature,520,temperature),packet(Kind::End,530,sum)};
 assert(grouped.appendBatch(queued,3));assert(writes==afterBegin+1);
 Journal groupedReboot;assert(groupedReboot.scan(rd,wr,flash.size()));assert(groupedReboot.count==1 && groupedReboot.runs[0].closed && groupedReboot.runs[0].summary.wh==100);
 flash.assign(32768,255);Journal reclaim;assert(reclaim.scan(rd,wr,flash.size(),er));assert(reclaim.freeBytes==flash.size()&&reclaim.usedBytes==0&&reclaim.largestFreeBytes==flash.size());
 auto reclaimId=reclaim.begin(b,600);assert(reclaimId&&reclaim.append(packet(Kind::End,610,sum)));const auto allocated=reclaim.usedBytes;assert(allocated==Sector&&reclaim.freeBytes+reclaim.usedBytes==flash.size());
 assert(reclaim.eraseRun(reclaimId));assert(reclaim.count==0&&reclaim.usedBytes==0&&reclaim.freeBytes==flash.size());auto reused=reclaim.begin(b,620);assert(reused==reclaimId);assert(reclaim.append(packet(Kind::End,630,sum)));
 flash.assign(32768,255);Journal partial;assert(partial.scan(rd,wr,flash.size(),er));auto partialId=partial.begin(b,640);failAfter=9;assert(!partial.append(packet(Kind::Ina,650,i)));failAfter=-1;
 Journal interrupted;assert(interrupted.scan(rd,wr,flash.size(),er));assert(interrupted.count==1&&!interrupted.runs[0].closed&&interrupted.usedBytes==Sector);assert(interrupted.eraseRun(partialId));assert(interrupted.count==0&&interrupted.freeBytes==flash.size());
 // Every possible interruption within an INA record preserves only complete records.
 for(int cut=0;cut<56;++cut){flash.assign(32768,255);Journal first;assert(first.scan(rd,wr,flash.size()));assert(first.begin(b,100));const auto prefix=first.runs[0].end;
  failAfter=cut;assert(!first.append(packet(Kind::Ina,110,i)));failAfter=-1;Journal after;assert(after.scan(rd,wr,flash.size()));assert(after.count==1 && after.runs[0].end==prefix && !after.runs[0].closed);}
 // Startup discovery must be read-only and reserve even a sector with an
 // erased header but a programmed suffix (e.g. an interrupted erase).
 flash.assign(32768,255);flash[Sector-1]=0;
 const auto beforeScan=flash;const auto writesBeforeScan=writes;
 Journal dirtySuffix;assert(dirtySuffix.scan(rd,wr,flash.size(),er));
 assert(flash==beforeScan && writes==writesBeforeScan);
 assert(dirtySuffix.usedBytes==Sector && dirtySuffix.freeBytes==flash.size()-Sector);
 assert(dirtySuffix.begin(b,700)==2);
 puts("PASS: archive reboot, torn-write recovery, deletion/reuse, read-only discovery, dirty-sector accounting, subsequent runs, CRC, identifiers, capacity and reserved final record");
}
