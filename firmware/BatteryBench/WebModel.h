#pragma once
#include "Types.h"
#include "OverheadEstimate.h"

inline bool currentControlRequest(const Command &c, const Snapshot &s, uint64_t now) {
  return c.generation == s.generation && c.at && now >= c.at && now-c.at <= cfg::WEB_COMMAND_MAX_AGE_US;
}
struct ChartPoint {
  uint64_t at = 0;
  uint32_t sequence = 0, generation = 0;
  float voltage = NAN, current = NAN, power = NAN;
  float pack0 = NAN, pack1 = NAN, board = NAN, resistor = NAN;
  float ah = 0, wh = 0;
  bool load = false, incomplete = false, estimatedIncomplete = false;
  float estimatedCurrent = NAN, estimatedPower = NAN, overheadW = NAN;
  float estimatedAh = 0, estimatedWh = 0;
  float groupV[14] = {NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN,NAN};
  uint32_t groupAgeMs[14] = {};
};
inline bool telemetryFresh(uint64_t now, uint64_t at, uint64_t age) {
  return at && now >= at && now-at <= age;
}
inline ChartPoint chartPoint(const Snapshot &s, uint64_t now) {
  ChartPoint p; p.at=now; p.generation=s.sessionId; p.load=s.load;
  const bool ina=s.ina.valid && telemetryFresh(now,s.ina.at,cfg::INA_FRESH_US);
  if (ina) { p.voltage=s.ina.busV; p.current=s.ina.currentA; p.power=s.ina.powerW; p.board=s.ina.dieC; }
  if (s.profile==Profile::EGO && telemetryFresh(now,s.tempAt[0],cfg::TEMP_FRESH_US)) p.pack0=s.tempC[0];
  if (s.profile==Profile::EGO && telemetryFresh(now,s.tempAt[1],cfg::TEMP_FRESH_US)) p.pack1=s.tempC[1];
  if(telemetryFresh(now,s.loadTempAt,cfg::LOAD_TEMP_FRESH_US))p.resistor=s.loadC;
  p.ah=s.energy.ah; p.wh=s.energy.wh; p.incomplete=s.energy.incomplete;
  for(unsigned i=0;i<14;++i){
    const auto &c=s.latest[i];
    const bool live=c.valid && telemetryFresh(now,c.at,cfg::CELL_FRESH_US);
    p.groupV[i]=live?c.volts:NAN;
    p.groupAgeMs[i]=live?uint32_t((now-c.at)/1000):0;
  }
  p.overheadW=estimatedOverheadW(p.voltage);
  p.estimatedCurrent=p.current+estimatedOverheadA(p.voltage);
  p.estimatedPower=p.power+p.overheadW;
  p.estimatedAh=s.energy.ah+s.energy.overheadAh;p.estimatedWh=s.energy.wh+s.energy.overheadWh;
  p.estimatedIncomplete=s.energy.incomplete || s.energy.overheadIncomplete;
  return p;
}
// Caller supplies bounded PSRAM storage; only nonessential chart history lives here.
class ChartHistory {
  ChartPoint *points = nullptr;
  unsigned capacity = 0, count = 0, head = 0;
  uint32_t generation = 0, sequence = 0;
public:
  void init(ChartPoint *p, unsigned n) { points=p; capacity=n; count=head=0; }
  void push(ChartPoint p) {
    if (!capacity) return;
    if (p.generation != generation) { generation=p.generation; count=head=0; }
    p.sequence=++sequence; points[head]=p; head=(head+1)%capacity;
    if(count<capacity) ++count;
  }
  unsigned size() const { return count; }
  uint32_t epoch() const { return generation; }
  ChartPoint at(unsigned i) const { return points[(head+capacity-count+i)%capacity]; }
};
