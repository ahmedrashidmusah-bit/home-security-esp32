// Runs on a computer, not on the ESP32.
#include <cstdio>
#include <cstdlib>
#include "../security/alarm.h"
#include "../security/history.h"

static int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static const Readings quiet;
static Readings with(bool door, bool window, bool motion, bool motion2 = false) {
  Readings r;
  r.doorOpen = door;
  r.windowOpen = window;
  r.motion1 = motion;
  r.motion2 = motion2;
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
    CHECK(b.update(40000, with(false, false, true)) == Event::Motion1);
    Alarm c = armedAt(0);
    CHECK(c.update(40000, with(false, false, false, true)) == Event::Motion2);
    CHECK(a.sirenOn() && b.sirenOn() && c.sirenOn());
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
    CHECK(a.authorise(300001, quiet) == Event::AlarmReset);
  }
  { // Five wrong tries lock it, even for the right PIN, and never stop an alarm.
    Alarm a = armedAt(0);
    a.update(40000, with(false, false, true));
    for (int i = 0; i < 4; i++) CHECK(a.badCode(41000) == Event::BadCode);
    CHECK(a.badCode(41000) == Event::LockedOut);
    CHECK(a.badCode(50000) == Event::StillLocked);
    CHECK(a.authorise(100999, quiet) == Event::StillLocked);
    CHECK(a.sirenOn());
    CHECK(a.authorise(101000, quiet) == Event::AlarmReset);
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
  { // The phone asks for one thing. A late or repeated tap changes nothing.
    Alarm a;
    CHECK(a.disarm(0) == Event::None && a.state() == State::Disarmed);
    CHECK(a.arm(0, with(false, true, false)) == Event::RefusedOpen);
    CHECK(a.arm(0, quiet) == Event::Arming);
    CHECK(a.arm(1000, quiet) == Event::None && a.state() == State::ExitDelay);
    a.update(30000, quiet);
    CHECK(a.arm(31000, quiet) == Event::None && a.state() == State::Armed);
    CHECK(a.disarm(32000) == Event::Disarmed);
  }
  { // The phone can still switch it off while the keypad is locked.
    Alarm a = armedAt(0);
    for (int i = 0; i < 5; i++) a.badCode(40000);
    CHECK(a.authorise(41000, quiet) == Event::StillLocked);
    CHECK(a.disarm(41000) == Event::Disarmed);
  }
  { // Countdown shown on the phone.
    Alarm a;
    CHECK(a.secondsLeft(0) == 0);
    a.arm(1000, quiet);
    CHECK(a.secondsLeft(1000) == 30);
    CHECK(a.secondsLeft(1001) == 30);
    CHECK(a.secondsLeft(30500) == 1);
    CHECK(a.secondsLeft(31000) == 0);
  }
  { // History: newest kept, oldest dropped, numbers keep rising.
    History h;
    for (int i = 0; i < History::SIZE + 5; i++) h.add(Event::Armed, By::Keypad, i);
    CHECK(h.count() == History::SIZE);
    CHECK(h.at(0).seconds == 5);
    CHECK(h.lastId() == History::SIZE + 5u);
  }
  { // Alerts wait until they're sent, oldest first, each once.
    History h;
    Entry e;
    CHECK(!h.nextAlert(e));
    h.add(Event::Armed, By::Phone, 1);
    h.add(Event::WindowOpened, By::Sensor, 2);
    h.add(Event::Motion2, By::Sensor, 3);
    CHECK(h.nextAlert(e) && e.event == Event::WindowOpened);
    CHECK(h.nextAlert(e) && e.event == Event::WindowOpened);
    h.markSent(e.id);
    CHECK(h.nextAlert(e) && e.event == Event::Motion2);
    h.markSent(e.id);
    CHECK(!h.nextAlert(e));
  }
  { // Times are filled in once the real clock is known.
    History h;
    h.add(Event::Armed, By::Phone, 10);
    CHECK(h.at(0).clock == Clock::SinceStart);
    h.clockFound(1800000000u);           // the moment the ESP32 started
    CHECK(h.at(0).clock == Clock::Real && h.at(0).seconds == 1800000010u);
    h.add(Event::Disarmed, By::Phone, 20);
    CHECK(h.at(1).clock == Clock::Real && h.at(1).seconds == 1800000020u);
  }
  { // Saved and loaded through a restart, with an unsent alert still waiting.
    History before;
    before.add(Event::Armed, By::Phone, 10);
    before.add(Event::WindowOpened, By::Sensor, 60);
    History::Saved saved = before.save();
    History after;
    CHECK(after.load(saved));
    CHECK(after.count() == 2 && after.lastId() == 2);
    CHECK(after.at(0).clock == Clock::Lost);
    after.clockFound(1800000000u);
    CHECK(after.at(0).clock == Clock::Lost);   // it can't be known any more
    Entry e;
    CHECK(after.nextAlert(e) && e.event == Event::WindowOpened);
    after.add(Event::AlarmReset, By::Phone, 5);
    CHECK(after.lastId() == 3);
    saved.count = History::SIZE + 1;
    CHECK(!after.load(saved));                 // damaged data is refused
    CHECK(after.count() == 3);
  }
  std::printf("All %d checks passed.\n", checks);
}
