# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Master Design Document (v2.2)

Document set: Master Design v2.2, Curriculum v2.2, Patch Spec v2.2, Engineering Notes v1.2. Hardware reference: `knowledge-base.md` and the fm1-dev wiki snapshot (`fm1-wiki/`).

---

### 0. Revision notes

**v2.2:**
* An independent project, specified against the fm1-dev wiki.
* One core by default; core 1 only if measurement needs it (section 7).
* Teardown facts added: TRS MIDI is input only, every key and button has an LED, and the speaker is weak below ~250 Hz.

**v2.1:**
* The control surface is the original design again: direct knobs plus the **SEL shift layer**.
* The 12 open points from review are resolved within this design (section 9).

**Hardware facts checked against the fm1-dev wiki and a unit:**

| Earlier draft said | The FM-1 has | Consequence |
| :--- | :--- | :--- |
| 8 ADC knobs; `SELECT` push = confirm | **MASTER pot + 7 relative encoders with no push switch** (SELECT, PRESETS, ALGORITHM, KNOB 1–4) | No "push to confirm" (OCT+ / SAVE confirm instead). No Jump/Pickup: relative encoders always continue from the stored value. |
| — | **14 buttons:** OCT−, OCT+, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY/STOP, REC | SEL is an ordinary button; the firmware makes it the shift key. |
| 27 keys, "middle C3" | 27 keys **F3–G5** (16 white); **no velocity sensor** | Key shortcuts removed (section 3D). Velocity only through the optional Velo mod. |
| 240 MHz, Q15/Q31 fixed point | **360 MHz** (V15 and m-bootloader bootloaders; V16's gives 320, so set 360 at power-on); **single-precision FPU** | DSP in `float`. Q31 maths needs 32×32→64 multiplies, which the chip's erratum makes unsafe. |
| 44.1 kHz, 64-sample blocks | **44,117.6 Hz**, I2S halves of **128 frames (2.9 ms)** | Control rate every 32 frames (0.73 ms). |
| 578 KB SRAM | 512 KB window used by firmware | Budget in section 7. |
| 60 FPS visualizers | ST7789, SPI, **no tearing line**; full frame ~21 ms (fast clock), ~77 ms (12 MHz, newer panels' fallback) | **30 FPS** target; send only changed strips. |
| Patches "at the end of flash" | `0xFF000+` is the unit's key_mac reservation | Storage at `0xD0000–0xD3FFF` (section 7). |
| USB/TRS MIDI I/O | USB MIDI in and out; **TRS MIDI is input only** (an input optocoupler; no firmware sends on the jack, Open Question 14) | MIDI out and clock out over USB only. |
| — | **An LED in every key and button,** driven through the key-scan matrix | Used for state (section 3F). |
| — | DAC is a **CS4344** on I2S; the **speaker has almost no output below ~250 Hz** | Bass patches and lessons say "headphones"; earcons sit above 400 Hz. |

---

### 1. Project Vision & Core Philosophy
Transform the M-VAVE FM-1 from a 6-operator FM pocket synth into a **dedicated subtractive synthesizer** with an optional, built-in learning mode.

* **Instrument First:** Powers straight into a playable **2-Oscillator Subtractive Synthesizer** with Chorus, Stereo Delay and Reverb.
* **Zero Menu Diving:** Every core sound parameter is on a faceplate knob or the **SEL** layer. The finer settings sit in three **Focus** views, one button each.
* **Predictable Navigation:** `HOME` cycles the visualizers and is the universal way out (of Focus, latched SEL, menus, lessons). `SEL` holds the secondary hubs: Lessons (`SEL + HOME`) and Global Settings (`SEL + GLO`).
* **Intentional, Toggleable Accessibility:** High-Contrast Zoom, Low-Motion UI, Musical Earcons and Curve Sonification are switches in `SEL + GLO`. Their only shortcuts are guarded holds.

---

### 2. Operating Modes & Navigation
1. **Free Synth Mode (default):** the 6-voice engine, Chorus/Delay/Reverb, patch browser (`SELECT`), Note Latch (`ARP`) and Loop Recorder (`REC`).
   * `HOME` returns here from anywhere.
   * `HOME` again cycles **View A** (Split Scope + Spectrum, default) and **View B** (Signal Chain).
2. **Guided Lessons (`SEL + HOME` → Lessons):** step-by-step exercises with dotted yellow "ghost" targets, and unrelated knobs soft-locked. See the Curriculum.
3. **Ear Trainer (`SEL + HOME` → Ear Trainer):** visuals hidden behind a lock card; `PLAY/STOP` to listen, `OCT+` to check the match.
4. **Global Settings (`SEL + GLO`):** saved to flash when you leave.
   * **MIDI & Sync:** channel (`1–16` / `Omni`), Local Control, Clock (`Internal` / `Auto`: follows MIDI clock from USB or TRS when present), Clock Out over USB (`Off/On`).
   * **Tempo** (`40–240` BPM, default 120) and **Metronome** (`Off` / `Record only` / `Always`), for the loop recorder and arpeggiator.
   * **Keys:** Velocity (`Off` default / `On` with Velo) and Velocity Curve. Master Tune (`440 Hz` ± 50 c).
   * **Accessibility & UI:** High-Contrast Zoom (`Off/On`), Low-Motion (`Off/On`), Musical Earcons (`Off` / `Detents Only` / `Full`), Curve Sonification (`Off/On`).
   * **Hardware:** Screen Brightness, Screen Clock (`Fast` / `Safe 12 MHz`, for newer panels showing wrong colours), Key LEDs (`Off` / `State` / `State + Lessons`). A Second Core setting appears only if Phase 2 adds the core-1 job.

---

### 3. Hardware Control Surface Mapping

#### A. Knobs (MASTER pot + 7 encoders)
| Control | Direct turn | `SEL` + turn |
| :--- | :--- | :--- |
| **MASTER** | Output volume | — |
| **SELECT** | Patch scroll `F01–F16`, `U01–U16` / menu navigate | — (reserved) |
| **PRESETS** | **OSC 1 Wave Morph** (Sine → Tri → Saw → Square) | **OSC 1 / OSC 2 Mix** (center detent = 50/50) |
| **ALGORITHM** | **OSC 2 Fine Detune** (± 50 c, center detent) | **OSC 2 Semitone** (−12, −7, 0, +7, +12) |
| **KNOB 1** | **Filter Cutoff** (20 Hz – 20 kHz) | **Filter Mode** (LPF 24 → LPF 12 → BPF → HPF) |
| **KNOB 2** | **Filter Resonance** (0–100%) | **Filter Env Amount** (−100% to +100%) |
| **KNOB 3** | **Env Shape A/R** (macro) | **Env Shape D/S** (macro) |
| **KNOB 4** | **LFO Rate** (0.1–20 Hz) | **LFO Depth** |

**Envelope macros (KNOB 3), defined:** both write the Amp and Filter envelopes together. ENV Focus edits each envelope's real A/D/S/R.
* **A/R:** one position *m* (0–127) sets Attack = *m* and Release = *m* + 9 (capped at 127), so the tail rings about 1.5× the swell. Left = instant pluck/gate; *m* = 59 gives 600 ms attack / 880 ms release.
* **D/S:** two zones, center detent at 64:
  * **0–63:** Sustain 0, Decay 30 ms → 2 s (how long a pluck rings).
  * **64–127:** Decay fixed at 400 ms, Sustain 0 → 100% (from pluck to organ).

#### B. Function Buttons (14)
| Button | Direct press | `SEL` + press |
| :--- | :--- | :--- |
| **OCT− / OCT+** | Octave −2..+2. Both together: reset. In hubs: OCT+ = next/confirm, OCT− = back | Transpose ±1 semitone |
| **FX** | **A/B Compare** (stored A ↔ edited B) | **FX Focus** on/off |
| **SEL** | Momentary **shift**. Double-tap: latch (SEL LED solid); tap again or HOME to release | — |
| **ENV** | **ENV Focus:** Amp → Filter → off | Envelope Retrigger, mono legato only (`On`: each overlapping note restarts the attack, from the level it is at / `Off`: the envelope continues) |
| **LFO** | LFO Destination (Pitch → Cutoff → Shape) | LFO Wave (Sine → Tri → Sq → S&H) |
| **EDIT** | Osc Mode (Mix → Sync → X-FM → Sub) | Poly (6 voices) ↔ Mono Legato |
| **GLO** | **Hold 1.5 s:** High-Contrast Zoom on/off | **Global Settings** |
| **HOME** | Universal return; cycles View A ↔ B | **Learning Hub** |
| **SAVE** | **Save:** SELECT picks a U-slot, KNOB 1/2 edit the name, SAVE again stores, HOME cancels | Load **Init Patch** (F01) into the edit buffer |
| **ARP** | **Note Latch** | Up/Down Arpeggiator (1/16 at Tempo) |
| **SEQ** | **Detail Focus** on/off. **Hold 1 s:** Sonify the current curve (when enabled) | — (reserved) |
| **PLAY/STOP** | Loop play/stop. Lessons: play the reference. Ear Trainer: listen | — |
| **REC** | Loop record / overdub | Clear loop |

**A/B compare:**
* FX toggles between the stored patch (A) and your edit (B); the header shows `A` or `B`.
* Turning a knob while on A switches back to B first, so the stored patch is never edited by mistake.

#### C. Focus views (only KNOB 1–4 change; nothing else does)
| Focus | Entered by | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | `SEL` + KNOB |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **ENV** | `ENV` (Amp, then Filter) | Attack | Decay | Sustain | Release | — |
| **FX** | `SEL + FX` | Delay Time | Delay Mix/FB | Reverb Size | Reverb Mix | K1: **Chorus** Off / I / II |
| **Detail** | `SEQ` | OSC 2 Wave | Mod Depth (sync sweep / FM index / sub level) | Filter Keytrack | Filter Drive | K1: Sub Octave (−1/−2); K2: Glide Time |

**Exit strategy:**
1. **One Focus at a time.** Entering another Focus replaces the current one.
2. **Visible state.** While a Focus is open, its button's LED is lit and the screen header names it (`FX FOCUS`).
3. **Three ways out:** press its button again (ENV: after Filter), press `HOME`, or open another Focus. All three return the knobs to the table in 3A.
4. **No timeout by default,** because a knob that changes meaning on its own is a surprise. GLO offers `Focus auto-exit: Off / 8 s idle`.
5. **The same rules apply to latched SEL:** its LED is solid, and a SEL tap or HOME releases it.
6. **Always available, whatever the state:** keys, MASTER, PRESETS, ALGORITHM and SELECT never change meaning in a Focus.

#### D. Keyboard
The 27 keys **always play notes.** The `SEL` + key shortcuts are removed (no patch or chapter jumping, and OSC 2 Wave moved to Detail Focus), so a key can never change a setting. Chapters and patches are chosen with `SELECT`.

#### E. Loop Recorder (note events, not audio)
* **Recording:**
  * `REC` gives a one-bar count-in (metronome clicks), then records **4 bars** at Tempo (or MIDI clock) and plays them back automatically.
  * `REC` during playback toggles overdub. `PLAY/STOP` starts and stops the loop. `SEL + REC` clears it.
* **Storage:** note on/off events at control-step resolution (0.73 ms), up to 512 events (2 KB of RAM). It plays through the current patch, survives patch changes, and is not saved to flash.
* **Why not audio:** 4 bars of audio at 120 BPM would need about 700 KB of RAM.
* **The arpeggiator shares Tempo.** Arp and loop notes start on control-step boundaries, so the render never has to split a block (see Engineering Notes §6).

#### F. LEDs
The panel has an LED in every key and button [wiki: Controls, Teardown]:
* **Buttons:** lit while a Focus, latched SEL, Note Latch or the arpeggiator is on. REC blinks while recording, and PLAY/STOP is lit while the loop plays.
* **Keys** (optional, GLO > Key LEDs):
  * Held notes stay lit while Note Latch is on.
  * The loop's count-in blinks on the first key.
  * In lessons, a step that asks for a note or interval lights the keys to press.

#### G. Power-on keys
REC, PLAY, OCT− and OCT− + OCT+ held at power-on belong to bootloaders and rescue tools. This firmware claims no power-on combination.

---

### 4. Subtractive Synth & Space FX Engine
* **Polyphony:** 6 voices, or Mono Legato. **Glide works in both modes:**
  * Mono: glides between overlapping notes.
  * Poly: each new note glides from the last note played.
  * Both settings are per patch (`SEL + EDIT`, Detail Focus).
* **OSC 1:** PolyBLEP continuous morph (Sine → Triangle → Saw → Square/Pulse).
* **OSC 2:** PolyBLEP Sine, Tri, Saw, Square, Noise; ±50 c detune, semitones −12 / −7 / 0 / +7 / +12.
* **Oscillator modes (`EDIT`):** Mix, Hard Sync, Cross-FM (OSC 2 phase-modulates OSC 1), Sub (square at −1 or −2 octaves). Mod Depth sets the sync sweep, FM index or sub level.
* **Filter:** ZDF state-variable filter:
  * LPF / BPF / HPF at 12 dB/oct, plus LPF 24 dB (two stages in series).
  * Self-oscillating resonance, bipolar envelope amount, keytrack, and pre-filter drive.
* **Modulation:**
  * Two ADSRs on one time curve, **1 ms – 6 s**, computed every control step and ramped across it.
  * One LFO (Sine, Tri, Square, S&H; **0.1–20 Hz** log) at control rate. Destination Shape = pulse width in Mix, sync sweep in Sync, FM index in X-FM.
* **Space FX (stereo, after the VCA): Chorus → Delay → Reverb.**
  * **Chorus:** Off / I / II. Two modulated short delays; I is slow and subtle, II faster and deeper. About 4 KB.
  * **Ping-Pong Delay:** 40–350 ms, Mix/FB macro (wet 0–60%, feedback 0–65%), damping on repeats. Two 16-bit lines, **62 KB**, so the full 350 ms fits in stereo.
  * **Reverb:** 4 combs + 2 all-pass per side; Size `Small Room` → `Warm Hall`, Wet 0–60%. About 28 KB.

---

### 5. 240×240 Display UI
16-row strips over SPI DMA; only changed strips are sent; 30 FPS target.
1. **Split Visualizer (View A):** scope on top, 14-bar spectrum with the filter curve below. Header: patch name, `A/B`, the Focus name, a SEL badge. Footer: live values (`CUT 1.4k  RES 65%  ENV +40`).
2. **Signal Chain (View B):** `OSC1+OSC2 → MIX/MODE → FILTER → VCA → CHORUS → DELAY → REVERB → OUT`, with modulation arrows. The block for the knob being turned gets a yellow border.
3. **Pop-up and Focus views:**
   * KNOB 3 shows the envelope; KNOB 4 the LFO wave; FX Focus the echo/reverb tail; Detail Focus the oscillator and filter detail.
   * A Focus view stays up while the Focus is open. Pop-ups return after 2 s, or at once on HOME.
4. **High-Contrast Zoom:** the parameter name (yellow), the value in 32 px digits, a 16-segment bar and a 2-line explanation.
5. **Low-Motion:** static visuals redrawn only on change; no pop-ups (ENV, SEQ and SEL + FX switch views by hand); no blinking.

---

### 6. Tactile & Non-Visual Accessibility (all opt-in)
* **Musical Earcons:**
  * Woodblock tick at detents (0 c, 50/50, 0% env amount, D/S center).
  * Double-tap at a parameter's limit.
  * Triad when a lesson step is complete.
  * Distinct short tones entering and leaving a Focus.
  * All earcons sit above 400 Hz, so the built-in speaker (weak below ~250 Hz) reproduces them.
* **Curve Sonification:** hold `SEQ` 1 s to hear the curve of what you last touched:
  * envelope as a pitch sweep;
  * filter as swept noise;
  * detune as slowed beating;
  * LFO shape.

  When disabled, holding does nothing.
* **Guarded shortcuts only:** GLO hold 1.5 s (Zoom), SEQ hold 1 s (Sonify).
* **Landmarks:** the screen bezel, the OCT corner, the black-key groups.

---

### 7. Technical & Firmware Architecture (JieLi AC791N)
* **Base:** fm1-base (MPL-2.0), a firmware base on felucca-bsp, as a submodule. It supplies the host simulator and browser emulator too, and the clock, voltage raise, panel set-up for both screen types, input scan, codec, flash driver, USB-MIDI, update entry and package builder.
* **Core 0, audio interrupt:**
  * 128-frame blocks (fm1-base's `APP_BLOCK`), 32-frame control steps inside, float DSP for voices, FX and earcons; hot code in `.ram_text`.
  * Key scan on a 5 kHz timer.
  * **Overload is handled here:** over 85% of a half, fade one voice; 4 halves in a row over, hard silence.
* **Core 0, main loop:** UI, display, MIDI, lessons, storage, and putting voices back after an overload.
* **Core 1: not used by default.** The estimated worst case is 25–50% of one core (Engineering Notes §2).
  * If the Phase 1–2 load test exceeds ~60%, core 1 takes the space FX of the previous half as a checked job (+2.9 ms latency), with fallback to core 0.
  * v1.5's "core 1 = UI" is ruled out (Engineering Notes §2).
* **RAM (of 512 KB):** delay 62 KB, reverb 28 KB, chorus 4 KB, voices ~8 KB, screen strips ~15 KB, loop 2 KB, spectrum tap 1 KB, RAM code ≤ 24 KB, data/stacks ~45 KB. **About 190 KB.**
* **Flash:**
  * App + factory bank in the app slot (≤ 581,564 bytes).
  * Through fm1-base's store (each object an A/B sector pair, written whole, checked on load): user patches `OBJ_USER` at `0xD0000`, settings + lesson progress `OBJ_SETTINGS` at `0xD2000`, the unit's panel calibration `OBJ_PANEL` at `0xDC000` (where fm1-base firmwares keep it).
  * Each patch also carries its own magic, version and CRC-16; one that fails becomes INIT SAW.
  * Avoided: `0xE0000–0xE4FFF` (update staging), `0xE6000` (V15 loader), `0xFA000–0xFBFFF` (V15 settings), `0xFF000+` (key_mac).
  * An erase silences audio ~17 ms, so writes happen only on SAVE, leaving GLO, or leaving the Learning Hub.
* **Install & recovery:** felucca-bsp package installed over Web MIDI. Rescue is the chip's update mode.

---

### 8. Build Phases
0. **Bring-up:** clock, voltages, panel (both types), keys/encoders/MASTER, key and button LEDs, codec tone, flash ID, install and rescue round trip, TIMER4 load meter.
1. **Voice engine** on one core: oscillators, modes, filter, envelopes, LFO, poly/mono/glide, overload handling.
2. **Space FX** on core 0. **Core decision:** add the core-1 FX job only if the busiest case exceeds ~60%.
3. **Controls & patches:** direct + SEL layer, Focus views, A/B, patch format v2, factory and user banks, GLO, MIDI.
4. **Display:** View A/B, pop-ups, Focus views, Zoom, Low-Motion.
5. **Latch, arpeggiator, loop recorder.**
6. **Earcons & sonification.**
7. **Learning Hub:** lesson engine, 10 chapters, Ear Trainer.
8. **Release:** loudness pass over F01–F16 on headphones and the speaker, soak tests, both flash parts, both screen types.

**Public pages (from Phase 1, published at release):**
* **Install page:** connect, install, back up and restore over Web MIDI (Chrome/Edge). It covers requirements, a backup first (M-Flasher), how to go back to stock, and a troubleshooting table, with licence and package hash in the footer.
* **Browser emulator:** the same app compiled to WebAssembly. It has an on-screen panel (all 14 buttons, 7 encoders, MASTER), computer-keyboard and MIDI-keyboard input, and patch save/backup. It is built from Phase 1 on, so every change can be heard and tested before it reaches a unit.
* **Guide / manual:** quick start, the panel map (direct + SEL), reading the screen, each Focus view, saving, the loop recorder, lessons, accessibility settings, MIDI, emulator keys, update and recovery, and a troubleshooting table.
* All three come from the firmware's own build (the base's web emulator and site tools), so they never drift from the firmware.

---

### 9. Resolution of the review points
| # | Point | Resolution |
| :--- | :--- | :--- |
| 1 | Chorus | Added, with no button of its own: `SEL + KNOB 1` in FX Focus (Off/I/II), one byte in the patch |
| 2 | Delay memory | Full stereo 350 ms fits (62 KB) |
| 3 | Loop recorder | Note-event loop, 4 bars at Tempo/MIDI clock, count-in, overdub |
| 4 | Jumping | Key shortcuts and patch/chapter jumps removed; Knob Catch removed (relative encoders) |
| 5 | Envelope pairs | Macros defined (3A); one time curve, 1 ms – 6 s; real ADSR in ENV Focus |
| 6 | LFO | The wiki gives no LFO curve, only "compute at control rate". Kept the 0.1–20 Hz log curve; factory bytes recomputed |
| 7 | Exit strategy | Focus rules (3C) |
| 8 | Filter extras | LPF 24/12 on `SEL + KNOB 1`; Keytrack, Drive, Sub Octave and Glide on the **SEQ** button (Detail Focus) |
| 9 | Lessons vs patches | All targets matched to the factory bank (Curriculum v2.1) |
| 10 | Mono & glide | Not mutually exclusive: glide works in mono and poly. Both are per patch only (removed from Global) |
| 11 | Lesson engine | Specified in the Curriculum |
| 12 | Cleanup | Versions aligned; struct comments fixed |
