#pragma once
#include "Types.h"
#include <cstring>
#include <algorithm>
namespace archive {
constexpr uint16_t Magic=0xB711;
constexpr uint32_t Sector=4096;
enum class Kind:uint8_t { Begin=1, Ina, Cell, Temperature, Event, Summary, End, Pulse };
struct Header { uint16_t magic;uint8_t length,kind;uint32_t sequence;uint64_t at; };
static_assert(sizeof(Header)==16);
struct Packet { uint8_t bytes[128]={}; };
struct Begin { char name[33]={},version[8]={};float cellV=0,packV=0,hotC=0,coolC=0,packC=0,currentA=0;uint64_t coolUs=0,graceUs=0,maxUs=0;uint16_t parallel=0,capacity=0;uint8_t series=0; };
struct Ina {float voltage,shunt,current,power,registerPower,dieC;uint32_t readUs;uint16_t flags,errorDetail;uint8_t error,valid,fresh;};
struct Cell {float voltage,current;uint32_t currentAgeUs;uint8_t index,valid,currentValid;};
struct Temperature {float c;uint8_t index;}; // 0/1 pack, 2 resistor
struct Event {uint64_t requestedAt;uint32_t generation;uint16_t value,detail;uint8_t kind,index,fault;};
struct Pulse {uint8_t phase,batch,load,firstGroup,groupCount,reserved[3];};
struct Summary {double ah,wh;uint64_t activeUs,started,ended,missingUs;uint32_t gaps,readErrors;uint8_t state,reason,load,incomplete,lastLinkFault;uint16_t detail;uint32_t recoveryCount;uint64_t lastPackHealthy;};
static_assert(sizeof(Begin)<=108 && sizeof(Summary)<=108);
inline uint32_t crc(const void *data,size_t n) {
 auto p=static_cast<const uint8_t *>(data);uint32_t c=~0U;
 for(size_t i=0;i<n;++i){c^=p[i];for(unsigned b=0;b<8;++b)c=(c>>1)^(0xEDB88320U & (0U-(c&1)));}return ~c;
}
inline Header header(const Packet &p){Header h;memcpy(&h,p.bytes,sizeof(h));return h;}
template<class T> Packet packet(Kind kind,uint64_t at,const T &value) {
 static_assert(sizeof(T)<=108);Packet p;Header h{Magic,uint8_t((sizeof(Header)+sizeof(T)+4+3)&~3),uint8_t(kind),0,at};
 memcpy(p.bytes,&h,sizeof(h));memcpy(p.bytes+sizeof(h),&value,sizeof(T));return p;
}
template<class T> T payload(const Packet &p){T v{};memcpy(&v,p.bytes+sizeof(Header),sizeof(T));return v;}
inline void seal(Packet &p,uint32_t sequence) {
 auto h=header(p);h.sequence=sequence;memcpy(p.bytes,&h,sizeof(h));auto c=crc(p.bytes,h.length-4);memcpy(p.bytes+h.length-4,&c,4);
}
inline unsigned expectedLength(unsigned kind) {
 unsigned payloadSize=0;
 switch(Kind(kind)){case Kind::Begin:payloadSize=sizeof(Begin);break;case Kind::Ina:payloadSize=sizeof(Ina);break;
 case Kind::Cell:payloadSize=sizeof(Cell);break;case Kind::Temperature:payloadSize=sizeof(Temperature);break;
 case Kind::Event:payloadSize=sizeof(Event);break;case Kind::Summary:case Kind::End:payloadSize=sizeof(Summary);break;case Kind::Pulse:payloadSize=sizeof(Pulse);break;default:return 0;}
 return (sizeof(Header)+payloadSize+4+3)&~3;
}
inline bool valid(const Packet &p) {
 auto h=header(p);if(h.magic!=Magic || h.length<20 || h.length>128 || h.length%4 || h.kind<1 || h.kind>8 || h.length!=expectedLength(h.kind))return false;
 uint32_t c;memcpy(&c,p.bytes+h.length-4,4);return c==crc(p.bytes,h.length-4);
}
inline bool validName(const char *s) {
 if(!s || !((s[0]>='A'&&s[0]<='Z')||(s[0]>='a'&&s[0]<='z')||(s[0]>='0'&&s[0]<='9')))return false;
 unsigned n=0;for(;n<33 && s[n];++n){char c=s[n];if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c==' '||c=='-'||c=='_'||c=='.'))return false;}
 return n>0 && n<=32;
}
struct Run {uint32_t id=0,begin=0,end=0;char name[33]={};bool closed=false;Summary summary{};};
// Portable append-only journal. No erases and no automatic overwrites.
class Journal {
public:
 using Read=bool(*)(uint32_t,void*,size_t);using Write=bool(*)(uint32_t,const void*,size_t);
 using Erase=bool(*)(uint32_t,size_t);
 static constexpr unsigned MaxSectors=4096;
 Run runs[64];unsigned count=0;uint32_t tail=0,capacity=0,sequence=0,usedBytes=0,freeBytes=0,largestFreeBytes=0,largestFreeStart=0;bool healthy=false,open=false;
 uint8_t sectorUsed[MaxSectors/8]{};
 Read read=nullptr;Write write=nullptr;Erase erase=nullptr;
 bool used(unsigned sector) const {return (sectorUsed[sector>>3]>>(sector&7))&1;}
 void mark(unsigned sector,bool value){if(value)sectorUsed[sector>>3]|=uint8_t(1u<<(sector&7));else sectorUsed[sector>>3]&=uint8_t(~(1u<<(sector&7)));}
 void accountSpace(){usedBytes=freeBytes=largestFreeBytes=largestFreeStart=0;unsigned run=0,runStart=0;const unsigned sectors=capacity/Sector;
  for(unsigned i=0;i<sectors;++i){if(used(i)){usedBytes+=Sector;if(run>largestFreeBytes/Sector){largestFreeBytes=run*Sector;largestFreeStart=runStart*Sector;}run=0;}else{freeBytes+=Sector;if(!run)runStart=i;++run;}}
  if(run>largestFreeBytes/Sector){largestFreeBytes=run*Sector;largestFreeStart=runStart*Sector;}}
 static uint32_t align(uint32_t n){return (n+Sector-1)&~(Sector-1);}
 bool get(uint32_t offset,Packet &p) const {
  if(offset>capacity || capacity-offset<sizeof(Header))return false;
  Header h;if(!read(offset,&h,sizeof(h)))return false;
  if(h.magic!=Magic || h.length<20 || h.length>128 || h.length%4 || h.length>capacity-offset)return false;
  return read(offset,p.bytes,h.length) && valid(p);
 }
 bool scan(Read rd,Write wr,uint32_t bytes,Erase er=nullptr) {
  read=rd;write=wr;erase=er;capacity=std::min(bytes,MaxSectors*Sector);count=tail=sequence=0;open=false;healthy=true;memset(sectorUsed,0,sizeof(sectorUsed));
  // Begin records always lie on sector boundaries. A torn record only loses
  // the suffix of that run; a later intact run is still discoverable.
  for(uint32_t sector=0;sector<capacity;sector+=Sector) {
   uint8_t block[256];bool erased=true;for(unsigned pos=0;pos<Sector;pos+=sizeof(block)){if(!read(sector+pos,block,sizeof(block))){healthy=false;return false;}for(uint8_t b:block)erased &= b==255;}
   if(!erased){mark(sector/Sector,true);tail=std::max(tail,sector+Sector);}
   Packet p;if(!get(sector,p) || header(p).kind!=uint8_t(Kind::Begin) || header(p).sequence!=0)continue;
   auto b=payload<Begin>(p);b.name[32]=0;if(!validName(b.name) || count==64){healthy=false;return false;}
   Run &run=runs[count++];run=Run{};run.id=sector/Sector+1;run.begin=sector;strncpy(run.name,b.name,32);
   uint32_t pos=sector,seq=0;
   while(get(pos,p) && header(p).sequence==seq && (seq==0 || header(p).kind!=uint8_t(Kind::Begin))) {
    const auto ph=header(p);pos+=ph.length;++seq;run.end=pos;
    if(ph.kind==uint8_t(Kind::Summary)||ph.kind==uint8_t(Kind::End))run.summary=payload<Summary>(p);
    if(ph.kind==uint8_t(Kind::End)){run.closed=true;break;}
   }
   tail=std::max(tail,align(pos));
  }
  accountSpace();return healthy;
 }
 bool eraseRun(uint32_t id){
  if(!healthy||open||!erase)return false;
  unsigned index=count;for(unsigned i=0;i<count;++i)if(runs[i].id==id){index=i;break;}
  if(index==count)return false;
  const uint32_t start=runs[index].begin;
  uint32_t end=tail;
  for(unsigned i=0;i<count;++i)if(runs[i].begin>start)end=std::min(end,runs[i].begin);
  end=std::max(end,align(runs[index].end));
  if(start%Sector||end<=start||end>capacity||!erase(start,end-start)){healthy=false;return false;}
  return scan(read,write,capacity,erase);
 }
 uint32_t begin(const Begin &b,uint64_t at) {
  if(!healthy || open || count>=64 || !validName(b.name) || largestFreeBytes<2*Sector)return 0;
  const uint32_t start=largestFreeStart;Run &r=runs[count++];r=Run{};r.id=start/Sector+1;r.begin=r.end=start;strncpy(r.name,b.name,32);
  tail=start;sequence=0;open=true;auto p=packet(Kind::Begin,at,b);
  if(!append(p)){open=false;return 0;}return r.id;
 }
 bool append(Packet p) { return appendBatch(&p,1); }
 // Serialize queued records into one physical partition write. A torn batch is
 // treated like a torn suffix by scan(); it is never exposed as valid data.
 bool appendBatch(const Packet *packets,unsigned countIn) {
  if(!healthy || !open || !packets || !countIn)return false;
  static uint8_t batch[4096];
  uint32_t bytes=0;bool terminal=false;
  for(unsigned i=0;i<countIn;++i) {
   Packet p=packets[i];auto h=header(p);terminal=h.kind==uint8_t(Kind::End);
   if(terminal && i+1!=countIn)return false;
   if(h.magic!=Magic || h.length!=expectedLength(h.kind) || h.length>sizeof(batch)-bytes)return false;
   const uint32_t reserve=terminal?0:256;
   if(tail>capacity || capacity-tail<bytes+h.length+reserve)return false;
   uint8_t erased[128];if(!read(tail+bytes,erased,h.length)){healthy=false;return false;}
   for(unsigned j=0;j<h.length;++j)if(erased[j]!=255){healthy=false;return false;}
   seal(p,sequence+i);memcpy(batch+bytes,p.bytes,h.length);bytes+=h.length;
  }
  if(!write(tail,batch,bytes)){healthy=false;return false;}
  uint32_t offset=tail;
  for(unsigned i=0;i<countIn;++i) {
   Packet verify;auto h=header(packets[i]);
   if(!read(offset,verify.bytes,h.length) || !valid(verify) || memcmp(verify.bytes,batch+(offset-tail),h.length)!=0){healthy=false;return false;}
   if(h.kind==uint8_t(Kind::Summary)||h.kind==uint8_t(Kind::End))runs[count-1].summary=payload<Summary>(verify);
   ++sequence;offset+=h.length;
  }
  const uint32_t oldTail=tail;tail=offset;runs[count-1].end=tail;
  for(unsigned sector=oldTail/Sector;sector<align(tail)/Sector;++sector)mark(sector,true);
  accountSpace();
  if(terminal){runs[count-1].closed=true;open=false;tail=align(tail);}return true;
 }
};
}
