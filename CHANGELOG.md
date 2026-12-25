# Changelog

Changes to Subtract 101's firmware and pages, newest first. Each release's own notes are in
[docs/release-notes.md](docs/release-notes.md).

## Unreleased

### Fixed

- **Timers that could read an early stamp as "long ago".** Every elapsed-time check in `app/app.c` now goes
  through `ms_since()`, which counts a stamp a millisecond or two ahead of the frame's clock as just now instead of
  letting the unsigned subtraction wrap to about 4 billion. On a real FM-1 this could make:
  - a setting or lesson progress be written the moment the sound stopped, instead of after 400 ms of quiet
    (`quiet_since` is stamped `now | 1u`, then checked in the same frame);
  - a lesson's reference phrase (PLAY in a step, or the Ear Trainer's target) stop as soon as it started
    (`les.ref_t0` is stamped `plat_ms() | 1u` after the frame read its clock);
  - a lesson step finished by a button skip its 800 ms DONE pause, when the clock ticked during that frame.

  The other checks (SEL held, double tap, GLO held, tap tempo, the rest reminder, the knob highlights, the frame
  timer) take their stamps before the clock they are compared with, so they could not slip; they use `ms_since()`
  too, so none can later.

  Nothing else changes: no protocol, parameter keys, save format or behaviour. Subtract 101 has no "the computer has
  gone" timer, so buttons held from the computer (Controls, the Claude helper) were never let go by a timer.
- New host test `app/tests/timers.txt`: SEL + a knob and SEL + a button sent from the computer act as the
  combination, settings wait 400 ms of quiet, and a lesson's reference plays. The simulator's frames land on odd
  milliseconds, so the old code passes it too.
