#pragma once
#include <stdint.h>
#include "alarm.h"

// What happened, when, and who did it. No Arduino code here either, so it's
// tested on a computer with the alarm rules.

enum class By : uint8_t { Sensor, Keypad, Card, Phone, System };

// The ESP32 doesn't know the time until the internet or a phone tells it.
enum class Clock : uint8_t {
  SinceStart,   // seconds since the ESP32 started
  Real,         // seconds since 1970
  Lost          // from before a restart, so the time can't be worked out
};

struct Entry {
  uint32_t id = 0;
  uint32_t seconds = 0;
  Clock clock = Clock::SinceStart;
  Event event = Event::None;
  By by = By::System;
  bool waiting = false;         // an alert that hasn't reached the phone yet
};

inline bool isIntrusion(Event e) {
  return e == Event::EntryTimeout || e == Event::WindowOpened ||
         e == Event::Motion1 || e == Event::Motion2;
}

inline bool needsAlert(Event e) {
  return isIntrusion(e) || e == Event::LockedOut || e == Event::PhoneLocked;
}

inline const char* name(By by) {
  switch (by) {
    case By::Sensor: return "";
    case By::Keypad: return "keypad";
    case By::Card: return "card";
    case By::Phone: return "phone";
    case By::System: return "";
  }
  return "";
}

class History {
 public:
  static constexpr uint8_t SIZE = 40;

  struct Saved {
    uint32_t version = 1;       // change this if Entry or Event changes
    uint32_t count = 0;
    Entry entries[SIZE];
  };

  uint8_t count() const { return data.count; }
  uint32_t lastId() const { return data.count ? data.entries[data.count - 1].id : 0; }
  const Entry& at(uint8_t i) const { return data.entries[i]; }   // 0 is the oldest

  void add(Event event, By by, uint32_t secondsSinceStart) {
    Entry e;
    e.id = lastId() + 1;
    e.seconds = startedAt + secondsSinceStart;
    e.clock = startedAt ? Clock::Real : Clock::SinceStart;
    e.event = event;
    e.by = by;
    e.waiting = needsAlert(event);
    if (data.count == SIZE) {
      for (uint8_t i = 1; i < SIZE; i++) data.entries[i - 1] = data.entries[i];
      data.count--;
    }
    data.entries[data.count++] = e;
  }

  // Call once, with the real time at which the ESP32 started.
  void clockFound(uint32_t started) {
    startedAt = started;
    for (uint8_t i = 0; i < data.count; i++) {
      Entry& e = data.entries[i];
      if (e.clock != Clock::SinceStart) continue;
      e.seconds += started;
      e.clock = Clock::Real;
    }
  }
  bool clockKnown() const { return startedAt != 0; }

  bool nextAlert(Entry& out) const {
    for (uint8_t i = 0; i < data.count; i++) {
      if (!data.entries[i].waiting) continue;
      out = data.entries[i];
      return true;
    }
    return false;
  }
  void markSent(uint32_t id) {
    for (uint8_t i = 0; i < data.count; i++) {
      if (data.entries[i].id == id) data.entries[i].waiting = false;
    }
  }

  Saved save() const { return data; }
  bool load(const Saved& saved) {
    if (saved.version != Saved().version || saved.count > SIZE) return false;
    data = saved;
    for (uint8_t i = 0; i < data.count; i++) {
      if (data.entries[i].clock == Clock::SinceStart) data.entries[i].clock = Clock::Lost;
    }
    return true;
  }

 private:
  Saved data;
  uint32_t startedAt = 0;
};
