#pragma once
#include "Config.h"
#include <math.h>

// Not a sensor or correction. Efficiency lumps converter loss into the
// assumed 5V-board demand; do not add its quiescent loss a second time.
inline double estimatedOverheadW(double busV) {
  if(!cfg::ESTIMATE_OVERHEAD) return 0;
  if(!isfinite(busV) || busV<6) return NAN; // Buck is outside its operating range.
  return cfg::EST_BOARD_5V_W/cfg::EST_BUCK_EFFICIENCY;
}
inline double estimatedOverheadA(double busV) {
  const double watts=estimatedOverheadW(busV);
  return isfinite(watts) && busV>0 ? watts/busV : NAN;
}
