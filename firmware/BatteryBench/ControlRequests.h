#pragma once
#include "ControllerModel.h"
#include "WebModel.h"

// Run only in TestController. HTTP acceptance means queued, never LEN ON.
inline bool applyStartRequest(ControllerModel &controller, const Command &c, uint64_t now, bool buttonReleased) {
  controller.s.controlRequestId=c.requestId;
  controller.s.controlAccepted=false;
  if(c.at<=controller.s.stopRequestedAt) return false;
  if(c.requestId && !currentControlRequest(c,controller.s,now)) return false;
  if(!buttonReleased || !controller.start(now)) return false;
  controller.s.controlAccepted=true;
  return true;
}
