# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Master Design Document (v2.4)

Document set: Master Design v2.4, Curriculum v3.1, Patch Spec v2.3, Engineering Notes v1.3. Hardware reference: `knowledge-base.md` and the fm1-dev wiki snapshot (`fm1-wiki/`).

---

### 0. Revision notes

**v2.4 (pages):**
* **KNOB 1–4 work pages.** SEL + KNOB 1/2 left KNOB 3/4 idle while reaching the next setting, so each part of the
  synth is now a page of four, in signal order: Filter (HOME), Oscillators (EDIT), Amp and Filter Envelope (ENV),
  LFO (LFO), Effects (FX), Voice (SEQ). SEL keeps a few extras (keytrack, drive, sub octave, chorus). Section 3.
* **The envelope macros (A/R, D/S) are gone:** the envelope pages set each stage. The ENV, LFO and EDIT cycle
  presses are gone too: their settings are knobs on their pages, a few choices moving one per click.
* **A/B compare moves to SEL + FX;** FX opens Effects.
* **One screen for playing and learning.** Every page draws its curve above four compact cells (section 5). The
  lessons and the Ear Trainer use the same pages, with the target dotted cyan on the curve and in cyan in its cell,
  so a learner meets each lesson's controls where they will find them later. Text stays small (FONT_T / FONT_XS);
  large print waits for High-Contrast Zoom.
* GLO's Focus Auto-Exit is now **Page Auto-Exit**.

**v2.3 (after the first run on an FM-1):**
* **Learning and accessibility first.** The loop recorder and the arpeggiator are removed, and with them Tempo, the
  metronome and MIDI clock. Note Latch stays on `ARP`: it lets you hear a sound without holding the keys. `REC` and
  `SEL + ARP` are reserved; `PLAY/STOP` belongs to the lessons and the Ear Trainer.
* **Patch Level** (the patch's loudness trim, ±dB) is on the panel (v2.4: the Voice page, KNOB 4).
* **GLO settings built:** MIDI Channel, Local Control, Master Tune, Button Glow, Focus (v2.4: Page) Auto-Exit (section 2). Brightness
  was built and withdrawn: dimming the backlight upset the knobs (section 2).
* **A silent OSC 2 says so.** Turning OSC 2's detune, interval or wave (or Sync's depth) while the mix is 0, so OSC 2
  can't be heard, shows "OSC2 SILENT: SEL+PRESETS" (v2.4: "RAISE MIX"; spoken too), instead of a change nobody hears.
* Measured on a unit: six voices of F09 with the FX at **45%** of core 0. One core stays.
* Curriculum v3.0 accounts for every parameter, every value of every switch, and every control (its Appendix A).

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
* **Zero Menu Diving:** Every core sound parameter is on a faceplate knob or the **SEL** layer. Each part of the synth is a page of four knobs, one button each (3C).
* **Predictable Navigation:** `HOME` is the universal way out (of a page, latched SEL, menus, lessons). `SEL` holds the secondary hubs: Lessons (`SEL + HOME`) and Global Settings (`SEL + GLO`).
* **Intentional, Toggleable Accessibility:** High-Contrast Zoom, Low-Motion UI, Musical Earcons and Curve Sonification are switches in `SEL + GLO`. Their only shortcuts are guarded holds.

---

### 2. Operating Modes & Navigation
1. **Free Synth Mode (default):** the 6-voice engine, Chorus/Delay/Reverb, patch browser (`SELECT`) and Note Latch (`ARP`).
   * `HOME` returns here from anywhere.
   * `HOME` returns to the Filter page (section 3C).
2. **Guided Lessons (`SEL + HOME` → Lessons):** step-by-step exercises on the same pages, with dotted cyan "ghost" targets (your sound in white over them), and unrelated knobs soft-locked. See the Curriculum.
3. **Ear Trainer (`SEL + HOME` → Ear Trainer):** the page's curve hidden behind a lock card; `PLAY/STOP` to listen, `OCT+` to check the match.
4. **Global Settings (`SEL + GLO`):** `SELECT` picks a setting, `KNOB 1` changes it, `HOME` leaves; saved to flash
   when you leave, only if something changed. The keys keep playing. Each setting is spoken.
   * **Built (v2.3):** MIDI Channel (`Omni` / `1–16`: in, and out on that channel), Local Control (`On/Off`), Master
     Tune (± 50 c, shown as A in Hz), Button Glow (`Off` / `Low` / `High`: the buttons in use, REC never), Page
     Auto-Exit (`Off` / `8 s`: back to the Filter page).
   * **Brightness: withdrawn.** The FM-1's backlight pin (PA2) is also the key and knob matrix's enable, so
     fm1-base's dimming (PA2 switched on 16-tick cycles) blanks the matrix while dark: at 25 % the knobs missed steps
     on a unit (2026-12-11), and every dimmed level blanks it some of the time. The screen stays full until dimming
     that keeps the matrix lit during its reads exists in fm1-base.
   * **Added with their features:** Velocity (`Off` default / `On` with Velo) and Velocity Curve; High-Contrast Zoom,
     Low-Motion, Musical Earcons (`Off` / `Detents Only` / `Full`), Curve Sonification; Key LEDs (`Off` / `State` /
     `State + Lessons`). A setting appears when what it switches exists, never before.
   * **Not a setting:** the screen clock. fm1-base sets the newer panels' 12 MHz at build time; there is nothing to
     switch while running.

---

### 3. Hardware Control Surface Mapping

#### A. Knobs (MASTER pot + 7 encoders)
| Control | Direct turn | `SEL` + turn |
| :--- | :--- | :--- |
| **MASTER** | Output volume | — |
| **SELECT** | Patch scroll `F01–F16`, `U01–U16` / menu navigate | — (reserved) |
| **PRESETS** | **OSC 1 Wave Morph** (Sine → Tri → Saw → Square), on every page | **OSC 1 / OSC 2 Mix** (center detent = 50/50) |
| **ALGORITHM** | **OSC 2 Fine Detune** (± 50 c, center detent), on every page | **OSC 2 Semitone** (−12, −7, 0, +7, +12) |
| **KNOB 1–4** | The open page's four settings (3C) | The page's extras (3C) |

A setting with 8 values or fewer (a type, wave, mode, destination, switch) moves one value per click.

#### B. Function Buttons (14)
| Button | Direct press | `SEL` + press |
| :--- | :--- | :--- |
| **OCT− / OCT+** | Octave −2..+2. Both together: reset. In hubs: OCT+ = next/confirm, OCT− = back | Transpose ±1 semitone |
| **SEL** | Momentary **shift**. Double-tap: latch (SEL LED solid); tap again or HOME to release | — |
| **HOME** | **Filter page**, from anywhere (closes a page, releases SEL, cancels a save) | **Learning Hub** |
| **EDIT** | **Oscillators** page on/off | — |
| **ENV** | **Amp Envelope** → **Filter Envelope** → Filter page | — |
| **LFO** | **LFO** page on/off | — |
| **FX** | **Effects** page on/off | **A/B Compare** (as it was, A ↔ edited, B) |
| **SEQ** | **Voice** page on/off. **Hold 1 s:** Sonify the current curve (when enabled) | — (reserved) |
| **GLO** | **Hold 1.5 s:** High-Contrast Zoom on/off | **Global Settings** |
| **SAVE** | **Save:** SELECT picks a U-slot, KNOB 1/2 edit the name, SAVE again stores, HOME cancels | Load **Init Patch** (F01) into the edit buffer |
| **ARP** | **Note Latch**: notes keep sounding after you let go; a new chord replaces them; ARP again releases | — (reserved) |
| **PLAY/STOP** | Lessons: play the step's reference. Ear Trainer: listen. Free Synth: — (reserved) | — |
| **REC** | — (reserved) | — |

**A/B compare:**
* SEL + FX toggles between the patch as it was (A) and your edit (B); the header shows `A` or `B`.
* Turning a knob while on A switches back to B first, so the stored patch is never edited by mistake.

#### C. Pages (only KNOB 1–4 change; nothing else does)
| Page | Opened by | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | `SEL` + KNOB |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Filter** (home) | `HOME` | Cutoff | Resonance | Env Amount (−100% … +100%) | Type (LPF 24 → LPF 12 → BPF → HPF) | K1: Keytrack; K2: Drive |
| **Oscillators** | `EDIT` | Mode (Mix → Sync → X-FM → Sub) | Mod Depth (sync sweep / FM index / sub level) | OSC 2 Wave | Mix | K2: Sub Octave (−1/−2) |
| **Amp Envelope** | `ENV` | Attack | Decay | Sustain | Release | — |
| **Filter Envelope** | `ENV` twice | Attack | Decay | Sustain | Release | — |
| **LFO** | `LFO` | Rate (0.1–20 Hz) | Depth | Wave (Sine → Tri → Sq → S&H) | Destination (Pitch → Cutoff → Shape) | — |
| **Effects** | `FX` | Delay Time | Delay Mix/FB | Reverb Size | Reverb Mix | K1: **Chorus** Off / I / II |
| **Voice** | `SEQ` | Poly (6) / Mono Legato | Glide Time | Retrigger (mono: `On` restarts the attack from where it is / `Off` continues) | **Patch Level** (−50 … +13.5 dB, 0 dB detent) | — |

The order follows the sound: the filter first, because it is what a player reaches for most, then the source, the
envelopes, the movement, the space, and how the keys play.

**Exit strategy:**
1. **One page at a time.** Opening another replaces the current one.
2. **Visible state.** The page's button LED is lit (the Filter page lights none) and the screen names the page.
3. **Three ways out:** press its button again (ENV: after Filter Envelope), press `HOME`, or open another page.
4. **No timeout by default,** because a knob that changes meaning on its own is a surprise. GLO offers `Page auto-exit: Off / 8 s idle`.
5. **The same rules apply to latched SEL:** its LED is solid, and a SEL tap or HOME releases it.
6. **Always available, whatever the state:** keys, MASTER, PRESETS, ALGORITHM and SELECT never change meaning on a page.

#### D. Keyboard
The 27 keys **always play notes.** The `SEL` + key shortcuts are removed (no patch or chapter jumping; OSC 2 Wave is on the Oscillators page), so a key can never change a setting. Chapters and patches are chosen with `SELECT`.

#### E. LEDs
The panel has an LED in every key and button [wiki: Controls, Teardown]:
* **Buttons:** lit while their page, latched SEL or Note Latch is on, and SAVE while the patch has unsaved edits. Every button also lights while pressed. In lessons, PLAY/STOP is lit while a reference plays.
* **Keys** (optional, GLO > Key LEDs):
  * Held notes stay lit while Note Latch is on.
  * In lessons, a step that asks for a note or interval lights the keys to press.

#### F. Power-on keys
REC, PLAY, OCT− and OCT− + OCT+ held at power-on belong to bootloaders and rescue tools. This firmware claims no power-on combination.

---

### 4. Subtractive Synth & Space FX Engine
* **Polyphony:** 6 voices, or Mono Legato. **Glide works in both modes:**
  * Mono: glides between overlapping notes.
  * Poly: each new note glides from the last note played.
  * Both settings are per patch (the Voice page).
* **OSC 1:** PolyBLEP continuous morph (Sine → Triangle → Saw → Square/Pulse).
* **OSC 2:** PolyBLEP Sine, Tri, Saw, Square, Noise; ±50 c detune, semitones −12 / −7 / 0 / +7 / +12.
* **Oscillator modes (Oscillators page, KNOB 1):** Mix, Hard Sync, Cross-FM (OSC 2 phase-modulates OSC 1), Sub (square at −1 or −2 octaves). Mod Depth sets the sync sweep, FM index or sub level.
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
1. **The page (v2.4), top to bottom:**
   * Header: the slot and patch name (for a moment, what just changed), badges `A`/`B` and `SEL`.
   * The page's name (in a lesson: step n/N and its title, the page's name at the right), then one line for PRESETS and ALGORITHM.
   * **The curve** (58 px): what the page shapes, live — the filter's response, one cycle of the wave, the envelope, two seconds of the LFO, the echo and reverb tail, the glide.
   * **Four cells** (56 × 50 px): label in FONT_T, value in FONT_XS, a 2 px bar for the range; the cell just turned lit.
   * The bottom strip: in Free Synth a slim scope; in a lesson the step's instruction (three lines); in the Ear Trainer the tries, stars and a hint. A status line under it.
   * Text is deliberately small and sparse (no full-screen grid of every value): large print belongs to High-Contrast Zoom.
2. **Targets (lessons, a revealed Ear Trainer round):** dotted cyan ghost on the curve, a cyan frame and `> value` in the cell, `> value` on the encoder line. A target on another page is named in the status line (`RESONANCE: ON FILTER PAGE`).
3. **Planned:** a 14-bar spectrum (View A) and the Signal Chain (View B), as alternatives to the scope.
4. **High-Contrast Zoom:** the parameter name (yellow), the value in 32 px digits, a 16-segment bar and a 2-line explanation.
5. **Low-Motion:** static visuals redrawn only on change; no blinking.

---

### 6. Tactile & Non-Visual Accessibility (all opt-in)
* **Musical Earcons:**
  * Woodblock tick at detents (0 c, 50/50, 0% env amount, 0 dB level).
  * Double-tap at a parameter's limit.
  * Triad when a lesson step is complete.
  * Distinct short tones opening and leaving a page.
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
* **RAM (of 512 KB):** delay 62 KB, reverb 28 KB, chorus 4 KB, voices ~8 KB, screen strips ~15 KB, spectrum tap 1 KB, RAM code ≤ 24 KB, data/stacks ~45 KB. **About 190 KB.**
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
3. **Controls & patches:** pages and the SEL extras, A/B, patch format v2, factory and user banks, GLO, MIDI.
4. **Display:** the pages and their curves, Zoom, Low-Motion; View A/B planned.
5. **Note Latch** (done), and the screen redesign: View A/B, spectrum, ghost curves.
6. **Earcons & sonification.**
7. **Learning Hub:** lesson engine, 15 chapters (Curriculum v3.0), ghost curves and the Ear Trainer: **built**.
8. **Release:** loudness pass over F01–F16 on headphones and the speaker, soak tests, both flash parts, both screen types.

**Public pages (from Phase 1, published at release):**
* **Install page:** connect, install, back up and restore over Web MIDI (Chrome/Edge). It covers requirements, a backup first (M-Flasher), how to go back to stock, and a troubleshooting table, with licence and package hash in the footer.
* **Browser emulator:** the same app compiled to WebAssembly. It has an on-screen panel (all 14 buttons, 7 encoders, MASTER), computer-keyboard and MIDI-keyboard input, and patch save/backup. It is built from Phase 1 on, so every change can be heard and tested before it reaches a unit.
* **Guide / manual:** quick start, the panel map, reading the screen, each page, saving, lessons, accessibility settings, MIDI, emulator keys, update and recovery, and a troubleshooting table.
* All three come from the firmware's own build (the base's web emulator and site tools), so they never drift from the firmware.

---

### 9. Resolution of the review points
| # | Point | Resolution |
| :--- | :--- | :--- |
| 1 | Chorus | Added, with no button of its own: `SEL + KNOB 1` on the Effects page (Off/I/II), one byte in the patch |
| 2 | Delay memory | Full stereo 350 ms fits (62 KB) |
| 3 | Loop recorder | v2.2: a note-event loop. **v2.3: removed** with the arpeggiator: Subtract 101 is for learning and accessibility |
| 4 | Jumping | Key shortcuts and patch/chapter jumps removed; Knob Catch removed (relative encoders) |
| 5 | Envelope pairs | One time curve, 1 ms – 6 s; real ADSR on the envelope pages (v2.4: the A/R and D/S macros removed) |
| 6 | LFO | The wiki gives no LFO curve, only "compute at control rate". Kept the 0.1–20 Hz log curve; factory bytes recomputed |
| 7 | Exit strategy | Page rules (3C) |
| 8 | Filter extras | v2.4: Type on the Filter page's KNOB 4, Keytrack and Drive its SEL extras; Sub Octave on the Oscillators page; Glide on the Voice page (SEQ) |
| 9 | Lessons vs patches | All targets matched to the factory bank (Curriculum v2.1) |
| 10 | Mono & glide | Not mutually exclusive: glide works in mono and poly. Both are per patch only (removed from Global) |
| 11 | Lesson engine | Specified in the Curriculum |
| 12 | Cleanup | Versions aligned; struct comments fixed |
