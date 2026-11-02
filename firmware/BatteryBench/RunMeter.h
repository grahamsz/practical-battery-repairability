#pragma once
#include "Types.h"
#include <algorithm>
// Acquisition-time integration over one named run, including cooling intervals.
class RunMeter {
  InaSample prior;
  uint64_t beginAt=0,endAt=0;
public:
  void begin(uint64_t now,const InaSample &seed,SessionEnergy &e) {
    prior=seed;prior.valid=seed.valid && seed.fresh && isfinite(seed.currentA) && isfinite(seed.powerW);beginAt=now;endAt=0;e=SessionEnergy{};e.started=now;
  }
  void end(uint64_t now){if(!endAt)endAt=now;}
  static double positiveArea(double a,double b) {
    if(a>=0 && b>=0)return (a+b)/2;
    if(a<=0 && b<=0)return 0;
    return a>0?a*a/(2*(a-b)):b*b/(2*(b-a));
  }
  void sample(const InaSample &v,SessionEnergy &e,bool &pending) {
    if(!beginAt || (endAt && !pending))return;
    if(!v.valid && !v.fresh && v.error==Fault::NONE)return;
    if(v.at<=prior.at)return;
    const uint64_t lo=std::max(prior.at,beginAt),hi=endAt?std::min(v.at,endAt):v.at;
    const bool valid=v.valid && v.fresh && isfinite(v.currentA) && isfinite(v.powerW);
    if(hi>lo) {
      if(prior.valid && valid && v.at-prior.at<=cfg::MAX_INTEGRATE_GAP_US) {
        const double a=double(lo-prior.at)/(v.at-prior.at),b=double(hi-prior.at)/(v.at-prior.at);
        const auto area=[a,b](double x,double y){return positiveArea(x+(y-x)*a,x+(y-x)*b);};
        e.ah+=area(prior.currentA,v.currentA)*double(hi-lo)/3.6e9;
        e.wh+=area(prior.powerW,v.powerW)*double(hi-lo)/3.6e9;e.coveredUs+=hi-lo;
      } else {e.incomplete=true;++e.gaps;e.missingUs+=hi-lo;e.longestGapUs=std::max(e.longestGapUs,hi-lo);}
    }
    if(!valid){++e.readErrors;e.lastError=v.error;}
    prior=v;prior.valid=valid;e.lastAt=hi;
    if(endAt && v.at>=endAt)pending=false;
  }
};
