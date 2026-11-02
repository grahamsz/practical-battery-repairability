#pragma once
#include "RunArchive.h"
// The firmware and host tests use this exact CSV field mapping.
template<class Emit,class Number> void archiveCsvFields(const archive::Packet &p,Emit emit,Number num) {
 const auto h=archive::header(p);
  using namespace archive;
  switch(Kind(h.kind)) {
  case Kind::Begin:{auto b=payload<Begin>(p);emit(h,"BEGIN","firmware",b.version);num(h,"BEGIN","cell_cutoff_V",b.cellV);num(h,"BEGIN","pack_cutoff_V",b.packV);num(h,"BEGIN","pause_C",b.hotC);num(h,"BEGIN","resume_C",b.coolC);num(h,"BEGIN","pack_limit_C",b.packC);num(h,"BEGIN","current_limit_A",b.currentA);num(h,"BEGIN","cool_min_us",b.coolUs);num(h,"BEGIN","pack_grace_us",b.graceUs);num(h,"BEGIN","max_active_us",b.maxUs);num(h,"BEGIN","series",b.series);num(h,"BEGIN","parallel",b.parallel);num(h,"BEGIN","nominal_Ah",b.capacity*b.parallel*.01);break;}
  case Kind::Ina:{auto v=payload<Ina>(p);num(h,"INA","voltage_V",v.voltage);num(h,"INA","shunt_V",v.shunt);num(h,"INA","current_A",v.current);num(h,"INA","power_W",v.power);num(h,"INA","register_power_W",v.registerPower);num(h,"INA","die_C",v.dieC);num(h,"INA","flags",v.flags);num(h,"INA","valid",v.valid);num(h,"INA","fresh",v.fresh);num(h,"INA","read_us",v.readUs);num(h,"INA","error_detail",v.errorDetail);emit(h,"INA","error",faultName(Fault(v.error)));break;}
  case Kind::Cell:{auto v=payload<archive::Cell>(p);num(h,"CELL","group",v.index+1);num(h,"CELL","voltage_V",v.voltage);num(h,"CELL","matched_current_A",v.current);num(h,"CELL","current_age_us",v.currentAgeUs);num(h,"CELL","valid",v.valid);num(h,"CELL","current_valid",v.currentValid);break;}
  case Kind::Temperature:{auto v=payload<Temperature>(p);num(h,"TEMPERATURE",v.index==2?"resistor_C":v.index==0?"pack1_C":"pack2_C",v.c);break;}
  case Kind::Event:{auto v=payload<Event>(p);num(h,"EVENT","kind",v.kind);num(h,"EVENT","generation",v.generation);num(h,"EVENT","index",v.index);num(h,"EVENT","value",v.value);num(h,"EVENT","detail",v.detail);num(h,"EVENT","requested_at_us",v.requestedAt);emit(h,"EVENT","fault",faultName(Fault(v.fault)));break;}
  case Kind::Pulse:{auto v=payload<Pulse>(p);num(h,"PULSE","phase",v.phase);num(h,"PULSE","batch",v.batch);num(h,"PULSE","load",v.load);num(h,"PULSE","group_first",v.firstGroup);num(h,"PULSE","group_count",v.groupCount);break;}
  case Kind::Summary:case Kind::End:{auto v=payload<Summary>(p);const char *kind=Kind(h.kind)==Kind::End?"END":"SUMMARY";num(h,kind,"Ah",v.ah);num(h,kind,"Wh",v.wh);num(h,kind,"active_us",v.activeUs);num(h,kind,"started_us",v.started);num(h,kind,"ended_us",v.ended);num(h,kind,"missing_us",v.missingUs);num(h,kind,"gaps",v.gaps);num(h,kind,"read_errors",v.readErrors);num(h,kind,"load",v.load);num(h,kind,"detail",v.detail);num(h,kind,"recovery_count",v.recoveryCount);num(h,kind,"last_pack_healthy_us",v.lastPackHealthy);num(h,kind,"incomplete",v.incomplete);emit(h,kind,"state",stateName(TestState(v.state)));emit(h,kind,"reason",faultName(Fault(v.reason)));emit(h,kind,"last_link_fault",faultName(Fault(v.lastLinkFault)));break;}
  }
}
