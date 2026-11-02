#pragma once
#include "Types.h"
#include "OverheadEstimate.h"

// Integrate every new healthy INA sample, regardless of commanded LEN.
// Never invent zero samples or bridge long gaps. ADC endpoint uncertainty
// remains approximately one conversion window; these are software estimates.
class SessionMeter {
  InaSample previous;
  uint64_t gapCountedUntil = 0;
  bool gapOpen = false;
  static double positiveAverage(double a, double b) {
    if (a >= 0 && b >= 0) return (a+b)*0.5;
    if (a <= 0 && b <= 0) return 0;
    return a > 0 ? a*a/(2*(a-b)) : b*b/(2*(b-a));
  }
public:
  void reset() { previous = InaSample{}; gapCountedUntil=0; gapOpen=false; }
  void gap(SessionEnergy &e, uint64_t at) {
    if(!e.lastAt || at<=e.lastAt) return;
    e.incomplete=true;
    if(!gapOpen){++e.gaps;gapOpen=true;gapCountedUntil=e.lastAt;}
    if(at>gapCountedUntil){e.missingUs+=at-gapCountedUntil;gapCountedUntil=at;}
    if(at-e.lastAt>e.longestGapUs)e.longestGapUs=at-e.lastAt;
  }
  void sample(SessionEnergy &e, const InaSample &v) {
    // Conversion-ready may be clear between results. This is not a read
    // error or evidence of missing time; retain the last valid integration
    // endpoint and decide from the next actual sample's timestamp.
    if(!v.valid && !v.fresh && v.error==Fault::NONE) return;
    if(e.lastAt && v.at<=e.lastAt) return; // Duplicate/old delivery adds nothing.
    if (!v.valid || !v.fresh || !isfinite(v.currentA) || !isfinite(v.powerW)) {
      if (e.started) { gap(e,v.at);++e.readErrors;e.lastError=v.error; }
      previous.valid = false;
      return;
    }
    if (!e.started) e.started = v.at;
    if (previous.valid && !gapOpen) {
      const uint64_t dt = v.at-previous.at;
      if (dt <= cfg::MAX_INTEGRATE_GAP_US) {
        const double hours = double(dt)/3.6e9;
        e.ah += positiveAverage(previous.currentA,v.currentA)*hours;
        e.wh += positiveAverage(previous.powerW,v.powerW)*hours;
        const double a0=estimatedOverheadA(previous.busV),a1=estimatedOverheadA(v.busV);
        const double w0=estimatedOverheadW(previous.busV),w1=estimatedOverheadW(v.busV);
        if(isfinite(a0)&&isfinite(a1)&&isfinite(w0)&&isfinite(w1)) {
          e.overheadAh+=(a0+a1)*0.5*hours;e.overheadWh+=(w0+w1)*0.5*hours;
        } else e.overheadIncomplete=true;
        e.coveredUs += dt;
      } else gap(e,v.at);
    } else if(e.lastAt) gap(e,v.at);
    gapOpen=false;
    previous = v; e.lastAt = v.at;
  }
  void tick(SessionEnergy &e, uint64_t now) {
    // Allow bounded task delivery latency. Pairwise integration still rejects
    // gaps >250ms by acquisition timestamps; an absent stream becomes visibly
    // incomplete once the independent 500ms freshness limit is exceeded.
    if (e.lastAt && now >= e.lastAt && now-e.lastAt > cfg::INA_FRESH_US) gap(e,now);
  }
};
