#include "Types.h"
const char *egoLinkName(EgoLinkState s) {
  switch(s) {
    case EgoLinkState::INIT: return "INIT";
    case EgoLinkState::WAIT_START: return "WAIT START";
    case EgoLinkState::WAIT_ADJUST: return "WAIT ADJUST";
    case EgoLinkState::QUERY: return "QUERY";
    case EgoLinkState::STOPPED: return "STOPPED";
    case EgoLinkState::PAUSED: return "PAUSED";
    case EgoLinkState::FAULT: return "FAULT";
  }
  return "UNKNOWN";
}
const char *egoFrameName(uint8_t kind) {
  static const char *names[] = {"EMPTY","AA40","COMMAND","TIMING","LENGTH","START BIT","CRC","OVERFLOW"};
  return kind < sizeof(names)/sizeof(names[0]) ? names[kind] : "NONE";
}
const char *faultName(Fault f) {
  switch (f) {
#define F(k,t) case Fault::k: return t
    F(PACK_SHUTDOWN,"pack status shutdown"); F(PACK_LOW,"total pack voltage cutoff");
    F(LINK_EXPIRED,"pack telemetry unavailable for 60s"); F(LOAD_SENSOR,"load sensor missing or invalid");
    F(STORAGE,"run storage unavailable or full"); F(COOLING,"resistor cooling");
    F(NONE,"none"); F(USER_STOP,"user stop"); F(CUTOFF,"low group cutoff");
    F(RMT_INIT,"RMT initialization"); F(RMT_DRIVER,"RMT driver"); F(RMT_REARM,"RMT RX rearm");
    F(RMT_CAPTURE_DROP,"RMT capture queue loss"); F(RMT_OVERFLOW,"RMT capture overflow");
    F(TX_BUSY,"EGO bus busy 20ms"); F(TX_WATCHDOG,"EGO TX watchdog");
    F(QUERY_TIMEOUT,"EGO query timeout"); F(SESSION_LOST,"EGO session lost");
    F(CRITICAL_DROP,"critical event queue loss"); F(INA_INIT,"INA238 ID/init failed");
    F(INA_IO,"INA238 I2C read failed"); F(INA_CONFIG,"INA238 config changed");
    F(INA_TIMING,"INA238 read took too long");
    F(INA_NOT_READY,"INA238 repeated old conversion"); F(INA_FLAGS,"INA238 overflow/trim fault");
    F(INA_SATURATION,"INA238 saturation"); F(INA_MISMATCH,"INA current/shunt mismatch");
    F(INA_STALE,"INA238 stale");
    F(CELL_STALE,"group telemetry stale"); F(TEMP_STALE,"pack temperature stale");
    F(BAD_CELL,"invalid group voltage"); F(BAD_TEMP,"invalid pack temperature");
    F(TOPOLOGY,"requires unchanged 14S topology"); F(CAPACITY,"invalid nominal CAP");
    F(OVER_TEMP,"pack temperature limit"); F(OVER_CURRENT,"load current limit");
    F(REVERSE_CURRENT,"reverse load current"); F(RUN_LIMIT,"maximum run duration");
    F(NO_LOAD,"load not conducting"); F(SWITCH_OFF,"load failed to switch off");
    F(MAKITA_UNIMPLEMENTED,"Makita not implemented"); F(WATCHDOG_SETUP,"control watchdog setup");
    F(DISPLAY_INIT,"display initialization"); F(EVENT_ORDER,"invalid event order");
    F(BENCH_VOLTAGE,"bench supply voltage limit"); F(BENCH_DONE,"bench timer complete");
    F(BENCH_ARMING,"waiting for EGO transport pause");
#undef F
  }
  return "unknown fault";
}
