// Runs on a computer, not on the ESP32.
#include <cstdio>
#include <cstdlib>
#include "../security/alarm.h"

static int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static const Readings quiet;
static Readings with(bool door, bool window, bool motion) {
  Readings r;
  r.doorOpen = door;
  r.windowOpen = window;
  r.motion1 = motion;
  return r;
}

static Alarm armedAt(uint32_t t) {
  Alarm a;
  CHECK(a.authorise(t, quiet) == Event::Arming);
  CHECK(a.update(t + 30000, quiet) == Event::Armed);
  return a;
}

int main() {
  { // Disarmed: sensors do nothing.
    Alarm a;
    CHECK(a.update(1, with(true, true, true)) == Event::None);
    CHECK(!a.sirenOn());
  }
  { // Exit delay lasts exactly 30 s, and leaving doesn't set it off.
    Alarm a;
    a.authorise(1000, quiet);
    CHECK(a.update(30999, with(true, false, true)) == Event::None);
    CHECK(a.state() == State::ExitDelay);
    CHECK(a.update(31000, quiet) == Event::Armed);
  }
  { // An open window refuses to arm.
    Alarm a;
    CHECK(a.authorise(0, with(false, true, false)) == Event::RefusedOpen);
    CHECK(a.state() == State::Disarmed);
  }
  { // Coming home: door, walk past the sensor, PIN in time.
    Alarm a = armedAt(0);
    CHECK(a.update(40000, with(true, false, false)) == Event::EntryStarted);
    CHECK(a.update(45000, with(false, false, true)) == Event::None);
    CHECK(!a.sirenOn());
    CHECK(a.authorise(54999, quiet) == Event::Disarmed);
  }
  { // Closing the door again doesn't cancel the countdown.
    Alarm a = armedAt(0);
    a.update(40000, with(true, false, false));
    CHECK(a.update(54999, quiet) == Event::None);
    CHECK(a.update(55000, quiet) == Event::EntryTimeout);
    CHECK(a.sirenOn());
  }
  { // Window and movement alarm at once.
    Alarm a = armedAt(0);
    CHECK(a.update(40000, with(false, true, false)) == Event::WindowOpened);
    Alarm b = armedAt(0);
    CHECK(b.update(40000, with(false, false, true)) == Event::Motion);
    CHECK(a.sirenOn() && b.sirenOn());
  }
  { // A window opened during the entry delay doesn't wait.
    Alarm a = armedAt(0);
    a.update(40000, with(true, false, false));
    CHECK(a.update(41000, with(true, true, false)) == Event::WindowOpened);
  }
  { // The siren rests after 3 minutes, but the alarm stays until someone resets it.
    Alarm a = armedAt(0);
    a.update(40000, with(false, false, true));
    CHECK(a.update(219999, quiet) == Event::None);
    CHECK(a.update(220000, quiet) == Event::SirenTimeout);
    CHECK(!a.sirenOn() && a.state() == State::Alarm);
    CHECK(a.update(300000, quiet) == Event::None);
    CHECK(a.authorise(300001, quiet) == Event::Disarmed);
  }
  { // Five wrong tries lock it, even for the right PIN, and never stop an alarm.
    Alarm a = armedAt(0);
    a.update(40000, with(false, false, true));
    for (int i = 0; i < 4; i++) CHECK(a.badCode(41000) == Event::BadCode);
    CHECK(a.badCode(41000) == Event::LockedOut);
    CHECK(a.authorise(100999, quiet) == Event::LockedOut);
    CHECK(a.sirenOn());
    CHECK(a.authorise(101000, quiet) == Event::Disarmed);
  }
  { // A right PIN clears earlier mistakes.
    Alarm a;
    for (int i = 0; i < 4; i++) a.badCode(0);
    a.authorise(1, quiet);
    CHECK(a.badCode(2) == Event::BadCode);
  }
  { // Timers survive millis() wrapping round after 49.7 days.
    const uint32_t late = 0xFFFFFFFFu - 10000;
    Alarm a;
    a.authorise(late, quiet);
    CHECK(a.update(late + 29999, quiet) == Event::None);
    CHECK(a.update(late + 30000, quiet) == Event::Armed);
  }
  { // Power comes back while armed.
    Alarm a;
    a.resumeArmed(5);
    CHECK(a.update(6, with(false, true, false)) == Event::WindowOpened);
  }
  std::printf("All %d checks passed.\n", checks);
}
