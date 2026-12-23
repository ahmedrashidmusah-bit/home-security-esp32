#pragma once
#include <stdint.h>

// The alarm's rules, with no Arduino code in them. The sketch reads the
// hardware, passes in what it saw, and switches the siren. That lets the rules
// be tested on a computer (tests/alarm_test.cpp) before any part is wired.

enum class State : uint8_t { Disarmed, ExitDelay, Armed, EntryDelay, Alarm };

enum class Event : uint8_t {
  None, Arming, Armed, Disarmed, AlarmReset, RefusedOpen, EntryStarted,
  EntryTimeout, WindowOpened, Motion1, Motion2, SirenTimeout, BadCode,
  LockedOut, StillLocked, PhoneLocked, Resumed
};

struct Settings {
  uint32_t exitMs = 30000;
  uint32_t entryMs = 15000;
  uint32_t sirenMs = 180000;    // the siren rests after this, the alarm stays on
  uint32_t lockoutMs = 60000;
  uint8_t maxBadCodes = 5;
};

struct Readings {
  bool doorOpen = false;        // the way in and out, so it gets an entry delay
  bool windowOpen = false;      // nobody should use this, so it alarms at once
  bool motion1 = false;
  bool motion2 = false;
};

// Counts wrong tries. After too many in a row, everything is refused for a while.
class TryLimit {
 public:
  TryLimit(uint8_t most, uint32_t waitMs) : most(most), waitMs(waitMs) {}

  bool locked(uint32_t now) {
    if (shut && now - shutAt >= waitMs) shut = false;
    return shut;
  }
  // True when this wrong try is the one that locks it.
  bool fail(uint32_t now) {
    if (++wrong < most) return false;
    wrong = 0;
    shut = true;
    shutAt = now;
    return true;
  }
  void clear() { wrong = 0; }

 private:
  uint8_t most;
  uint32_t waitMs;
  uint32_t shutAt = 0;
  uint8_t wrong = 0;
  bool shut = false;
};

class Alarm {
 public:
  explicit Alarm(Settings s = Settings()) : settings(s), tries(s.maxBadCodes, s.lockoutMs) {}

  State state() const { return current; }
  bool sirenOn() const { return siren; }
  bool guarding() const { return current != State::Disarmed && current != State::ExitDelay; }

  // After a power cut, carry on guarding instead of waking up switched off.
  void resumeArmed(uint32_t now) { enter(State::Armed, now); }

  // Whole seconds left to leave or to identify yourself, rounded up.
  uint32_t secondsLeft(uint32_t now) const {
    uint32_t total = 0;
    if (current == State::ExitDelay) total = settings.exitMs;
    if (current == State::EntryDelay) total = settings.entryMs;
    const uint32_t passed = now - since;
    return passed >= total ? 0 : (total - passed + 999) / 1000;
  }

  // A correct PIN or an enrolled card: arm if off, otherwise switch off.
  Event authorise(uint32_t now, const Readings& r) {
    if (tries.locked(now)) return Event::StillLocked;
    tries.clear();
    return current == State::Disarmed ? arm(now, r) : disarm(now);
  }

  // The phone says which one it wants, so a late tap can't do the opposite.
  Event arm(uint32_t now, const Readings& r) {
    if (current != State::Disarmed) return Event::None;
    if (r.windowOpen) return Event::RefusedOpen;
    enter(State::ExitDelay, now);
    return Event::Arming;
  }

  Event disarm(uint32_t now) {
    if (current == State::Disarmed) return Event::None;
    const bool wasAlarm = current == State::Alarm;
    enter(State::Disarmed, now);
    return wasAlarm ? Event::AlarmReset : Event::Disarmed;
  }

  Event badCode(uint32_t now) {
    if (tries.locked(now)) return Event::StillLocked;
    return tries.fail(now) ? Event::LockedOut : Event::BadCode;
  }

  // Call this often. Subtracting times stays correct when millis() wraps.
  Event update(uint32_t now, const Readings& r) {
    const uint32_t passed = now - since;
    switch (current) {
      case State::Disarmed:
        return Event::None;

      case State::ExitDelay:
        if (passed < settings.exitMs) return Event::None;
        enter(State::Armed, now);
        return Event::Armed;

      case State::Armed:
        if (r.windowOpen) return raise(now, Event::WindowOpened);
        if (r.doorOpen) {
          enter(State::EntryDelay, now);
          return Event::EntryStarted;
        }
        if (r.motion1) return raise(now, Event::Motion1);
        if (r.motion2) return raise(now, Event::Motion2);
        return Event::None;

      case State::EntryDelay:
        // You walk past the motion sensors to reach the keypad, so only the
        // window and the clock count here.
        if (r.windowOpen) return raise(now, Event::WindowOpened);
        if (passed >= settings.entryMs) return raise(now, Event::EntryTimeout);
        return Event::None;

      case State::Alarm:
        if (siren && passed >= settings.sirenMs) {
          siren = false;
          return Event::SirenTimeout;
        }
        return Event::None;
    }
    return Event::None;
  }

 private:
  void enter(State next, uint32_t now) {
    current = next;
    since = now;
    siren = next == State::Alarm;
  }

  Event raise(uint32_t now, Event why) {
    enter(State::Alarm, now);
    return why;
  }

  Settings settings;
  TryLimit tries;
  State current = State::Disarmed;
  uint32_t since = 0;
  bool siren = false;
};

inline const char* name(State s) {
  switch (s) {
    case State::Disarmed: return "Disarmed";
    case State::ExitDelay: return "Exit delay";
    case State::Armed: return "Armed";
    case State::EntryDelay: return "Entry delay";
    case State::Alarm: return "ALARM";
  }
  return "?";
}

inline const char* name(Event e) {
  switch (e) {
    case Event::None: return "";
    case Event::Arming: return "Arming, please leave";
    case Event::Armed: return "Armed";
    case Event::Disarmed: return "Disarmed";
    case Event::AlarmReset: return "Alarm switched off";
    case Event::RefusedOpen: return "Not armed: close the window first";
    case Event::EntryStarted: return "Door opened, countdown started";
    case Event::EntryTimeout: return "ALARM: door opened, nobody disarmed it";
    case Event::WindowOpened: return "ALARM: window opened";
    case Event::Motion1: return "ALARM: movement in the living room";
    case Event::Motion2: return "ALARM: movement in the bedroom";
    case Event::SirenTimeout: return "Siren resting, alarm still on";
    case Event::BadCode: return "Wrong PIN or card";
    case Event::LockedOut: return "Locked: too many wrong tries";
    case Event::StillLocked: return "Still locked, wait a minute";
    case Event::PhoneLocked: return "Phone app: too many wrong passwords";
    case Event::Resumed: return "Power came back, still armed";
  }
  return "?";
}
