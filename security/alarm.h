#pragma once
#include <stdint.h>

// The alarm's rules, with no Arduino code in them. The sketch reads the
// hardware, passes in what it saw, and switches the siren. That lets the rules
// be tested on a computer (tests/alarm_test.cpp) before any part is wired.

enum class State : uint8_t { Disarmed, ExitDelay, Armed, EntryDelay, Alarm };

enum class Event : uint8_t {
  None, Arming, Armed, Disarmed, RefusedOpen, EntryStarted,
  EntryTimeout, WindowOpened, Motion, SirenTimeout, BadCode, LockedOut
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

class Alarm {
 public:
  explicit Alarm(Settings s = Settings()) : settings(s) {}

  State state() const { return current; }
  bool sirenOn() const { return siren; }
  bool guarding() const { return current != State::Disarmed && current != State::ExitDelay; }

  // After a power cut, carry on guarding instead of waking up switched off.
  void resumeArmed(uint32_t now) { enter(State::Armed, now); }

  // A correct PIN or an enrolled card: arm if off, otherwise switch off.
  Event authorise(uint32_t now, const Readings& r) {
    if (lockedOut(now)) return Event::LockedOut;
    badCodes = 0;
    if (current != State::Disarmed) {
      enter(State::Disarmed, now);
      return Event::Disarmed;
    }
    if (r.windowOpen) return Event::RefusedOpen;
    enter(State::ExitDelay, now);
    return Event::Arming;
  }

  Event badCode(uint32_t now) {
    if (lockedOut(now)) return Event::LockedOut;
    if (++badCodes < settings.maxBadCodes) return Event::BadCode;
    badCodes = 0;
    locked = true;
    lockedAt = now;
    return Event::LockedOut;
  }

  bool lockedOut(uint32_t now) {
    if (locked && now - lockedAt >= settings.lockoutMs) locked = false;
    return locked;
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
        if (r.motion1 || r.motion2) return raise(now, Event::Motion);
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
  State current = State::Disarmed;
  uint32_t since = 0;
  uint32_t lockedAt = 0;
  uint8_t badCodes = 0;
  bool locked = false;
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
    case Event::RefusedOpen: return "Not armed: close the window first";
    case Event::EntryStarted: return "Door opened, waiting for a PIN or card";
    case Event::EntryTimeout: return "ALARM: nobody disarmed in time";
    case Event::WindowOpened: return "ALARM: window opened";
    case Event::Motion: return "ALARM: movement";
    case Event::SirenTimeout: return "Siren resting, alarm still on";
    case Event::BadCode: return "Wrong PIN or card";
    case Event::LockedOut: return "Locked: too many wrong tries";
  }
  return "?";
}
