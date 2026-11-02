#pragma once
#include "Types.h"

struct DebouncedButton {
  bool rawHigh = true, high = true;
  uint64_t changed = 0;
  bool update(bool inputHigh, uint64_t now) {
    if (inputHigh != rawHigh) { rawHigh = inputHigh; changed = now; }
    if (high != rawHigh && now-changed >= cfg::DEBOUNCE_US) { high = rawHigh; return true; }
    return false;
  }
};
enum class PageGesture { NONE, PAGE, PROFILE };
// A release must be observed after boot before a press becomes a gesture.
class PageButtonGestures {
  DebouncedButton button;
  bool released = false, pressed = false, profileAllowed = false;
  uint64_t pressedAt = 0;
public:
  PageGesture update(bool high, bool load, bool runHigh, uint64_t now) {
    const bool edge = button.update(high,now);
    if (button.high && button.rawHigh && now-button.changed >= cfg::DEBOUNCE_US) released = true;
    if (pressed && (load || !runHigh)) profileAllowed = false;
    if (edge && !button.high && released) {
      pressed = true; pressedAt = now; profileAllowed = !load && runHigh;
    }
    if (edge && button.high && pressed) {
      pressed = false;
      if (now-pressedAt >= cfg::PROFILE_HOLD_US) return profileAllowed ? PageGesture::PROFILE : PageGesture::NONE;
      return PageGesture::PAGE;
    }
    return PageGesture::NONE;
  }
};

// Changing state/generation resets hold/release arming, so a STOP press or
// a held button through a profile change cannot become START/REARM.
class RunButtonGestures {
  DebouncedButton button;
  bool contextSet = false, armed = false, pressed = false;
  TestState state = TestState::BOOT;
  uint32_t generation = 0;
  uint64_t contextAt = 0, pressedAt = 0;
public:
  bool update(bool high, TestState current, uint32_t session, bool eligible, uint64_t now) {
    const bool edge = button.update(high,now);
    if (!contextSet || state != current || generation != session) {
      contextSet = true; state = current; generation = session;
      contextAt = now; armed = pressed = false;
    }
    if (!eligible) { armed = pressed = false; return false; }
    if (button.high && button.rawHigh && now-contextAt >= cfg::DEBOUNCE_US &&
        now-button.changed >= cfg::DEBOUNCE_US && !pressed) armed = true;
    if (edge && !button.high && armed) { pressed = true; pressedAt = now; }
    if (edge && button.high && pressed) {
      const bool trigger = armed && now-pressedAt >= cfg::HOLD_US;
      pressed = armed = false;
      return trigger;
    }
    return false;
  }
};
