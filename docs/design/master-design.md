# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Master Design Document (v2.7)

Document set: Master Design v2.7, Curriculum v3.3, Patch Spec v2.3, Engineering Notes v1.3. Hardware reference: `knowledge-base.md` and the fm1-dev wiki snapshot (`fm1-wiki/`).

---

### 0. Revision notes

**v2.7 (accessibility, all opt-in):**
* **SEL alone:** a tap (after the 350 ms double-tap window) reads the screen aloud through the screen reader: the page
  and its knobs, a lesson step and its targets, the setting, the save screen. Held 1 s alone: **Sonify**, the page's
  curve (the same functions that draw it, 64 points) played as a pitch line, 330 Hz–1.32 kHz over 1.5 s.
* **Earcons** (GLO: Off / Detents Only / Full): one sine voice mixed in before MASTER (`app/cue.h`), all above
  400 Hz. Detents: detune 0, mix 50/50, env amount 0, level 0 dB. Full adds a knob's ends, page up/down tones and the
  lesson-target triad (C6–E6–G6).
* **Low-Motion** (GLO): no live scope or spectrum, Home's blocks on/off, no LFO pulse or generator step, the screen
  redrawn 4 times a second at most (on change otherwise).
* **The spectrum:** 16 Goertzel bands, 80 Hz–10 kHz, beside the scope in the bottom strip.
* Settings record v3 keeps its 72 bytes: lowmo, earcons and sonify take three of the generator's spare bytes.

**v2.6 (listening comfort, looks, the generator):**
* **The rhythm generator (3G)** returns as a listening aid, not a performance tool: something musical to listen to
  while shaping a sound, instead of one held note. ARP opens four pages (Arpeggio, Chords, Euclid, Turing); PLAY/STOP
  runs the one on screen; SEL + PLAY taps the tempo; note latch moves to SEL + ARP. Its clock runs in the audio
  interrupt at block rate (2.9 ms), one step per block at most, never splitting a block (Engineering Notes §4).
* **Lessons play phrases:** PLAY's reference runs up the chord a note at a time, then plays it (the Ear Trainer: the
  target, then yours), instead of a held chord.
* **Themes (GLO):** Amber, High Contrast, Gruvbox, Nord, Solarized, Phosphor. Each pairs its hue with a target colour
  across the wheel (amber/cyan, yellow/aqua, frost/orange, green/magenta); High Contrast keeps cyan targets and bright
  labels for readability.
* **Ear comfort and the rest reminder (GLO, both off by default).** Comfort: 6 dB/oct above ~6 kHz, resonance capped
  at 85 %, −3 dB. Reminder: after 20, 30 or 45 min of notes sounding (five quiet minutes reset it).
* **High-Contrast Zoom built** (GLO held 1.5 s, or GLO > Zoom; kept): section 5.4.
* **EDITED** replaces the B badge; comparing shows **A: BEFORE**.
* **Naming on the save screen:** KNOB 1 the place, KNOB 2 the letter, KNOB 3 clears.
* The settings record is v3 (72 bytes: theme, comfort, rest, tempo, the generator's 17 bytes, zoom, 6 spare); v1 and v2
  records load with these at their defaults.

**v2.5 (Home and the buttons, for a first-time player):**
* **HOME is a real home:** the whole synth as a live signal chain (OSC 1, OSC 2, mix, filter, amp, effects, out), each
  block lit by what passes through it, the touched block framed, the LFO's line pulsing into what it moves, and under
  each block the button that opens it. KNOB 1–4 on Home: Mix, Detune, Cutoff, Resonance.
* **PRESETS is OSC 1's wave and ALGORITHM OSC 2's,** on every page.
* **A page button never goes Home.** Pressed again it moves to its next page, shown as `1/3`: ENV is Filter → Filter
  Envelope → Amp Envelope (the order the sound flows), FX is Delay and Chorus ↔ Reverb; EDIT, LFO and SEQ have one page.
* **SEL changes no knob.** Every setting has one place on one page; SEL is a shift for buttons (Hub, settings, compare,
  Init, transpose) and is kept for accessibility features to come.
* **Every control explained in plain words** under the page while you turn it (the page's purpose otherwise), and said
  by the reader the first time each control is turned.
* **The battery** at the top right (Evenkeel-FM1's reading: the stock scale, 501 empty to 591 full; a bolt on USB power).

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
* **Zero Menu Diving:** Every core sound parameter is on a faceplate knob or the **SEL** layer. Home shows the whole synth; each part is a page of four knobs behind its button (3C).
* **Predictable Navigation:** `HOME` is the universal way home (from a page, latched SEL, menus, lessons). `SEL` holds the secondary hubs: Lessons (`SEL + HOME`) and Global Settings (`SEL + GLO`).
* **Intentional, Toggleable Accessibility:** High-Contrast Zoom, Low-Motion UI, Musical Earcons and Curve Sonification are switches in `SEL + GLO`. Their only shortcuts are guarded holds.

---

### 2. Operating Modes & Navigation
1. **Free Synth Mode (default):** the 6-voice engine, Chorus/Delay/Reverb, patch browser (`SELECT`) and Note Latch (`ARP`).
   * `HOME` returns here from anywhere.
   * `HOME` returns to Home, the signal chain (section 3C).
2. **Guided Lessons (`SEL + HOME` → Lessons):** step-by-step exercises on the same pages, with dotted cyan "ghost" targets (your sound in white over them), and unrelated knobs soft-locked. See the Curriculum.
3. **Ear Trainer (`SEL + HOME` → Ear Trainer):** the page's curve hidden behind a lock card; `PLAY/STOP` to listen, `OCT+` to check the match.
4. **Global Settings (`SEL + GLO`):** `SELECT` picks a setting, `KNOB 1` changes it, `HOME` leaves; saved to flash
   when you leave, only if something changed. The keys keep playing. Each setting is spoken.
   * **Built (v2.3):** MIDI Channel (`Omni` / `1–16`: in, and out on that channel), Local Control (`On/Off`), Master
     Tune (± 50 c, shown as A in Hz), Button Glow (`Off` / `Low` / `High`: the buttons in use, REC never), Page
     Auto-Exit (`Off` / `8 s`: back to Home).
   * **Built (v2.6):** Tempo (40–240 BPM), Theme (six), Zoom (`Off` / `On`, also GLO held 1.5 s), Ear Comfort (`Off` / `On`), Rest Reminder (`Off` / 20 / 30 /
     45 min).
   * **Brightness: withdrawn.** The FM-1's backlight pin (PA2) is also the key and knob matrix's enable, so
     fm1-base's dimming (PA2 switched on 16-tick cycles) blanks the matrix while dark: at 25 % the knobs missed steps
     on a unit (2026-12-11), and every dimmed level blanks it some of the time. The screen stays full until dimming
     that keeps the matrix lit during its reads exists in fm1-base.
   * **Built (v2.7):** Low-Motion, Earcons (`Off` / `Detents Only` / `Full`), Sonify. The list scrolls six at a time.
   * **Added with their features:** Velocity (`Off` default / `On` with Velo) and Velocity Curve; Key LEDs (`Off` /
     `State` / `State + Lessons`). A setting appears when what it switches exists, never before.
   * **Not a setting:** the screen clock. fm1-base sets the newer panels' 12 MHz at build time; there is nothing to
     switch while running.

---

### 3. Hardware Control Surface Mapping

#### A. Knobs (MASTER pot + 7 encoders)
| Control | Turn |
| :--- | :--- |
| **MASTER** | Output volume |
| **SELECT** | Patch scroll `F01–F64`, `U01–U64` / menu navigate. **SEL + SELECT:** the other bank at the same number |
| **PRESETS** | **OSC 1 Wave Morph** (Sine → Tri → Saw → Square), on every page |
| **ALGORITHM** | **OSC 2 Wave** (Sine, Tri, Saw, Square, Noise), on every page |
| **KNOB 1–4** | The open page's four settings (3C). SEL changes none of them. |

A setting with 8 values or fewer (a type, wave, mode, destination, switch) moves one value per click.

#### B. Function Buttons (14)
| Button | Direct press | `SEL` + press |
| :--- | :--- | :--- |
| **OCT− / OCT+** | Octave −2..+2. Both together: reset. In hubs: OCT+ = next/confirm, OCT− = back | Transpose ±1 semitone |
| **SEL** | **Shift for buttons.** Double-tap: latch (SEL LED solid); tap again or HOME to release. Reserved for accessibility features | — |
| **HOME** | **Home** (the chain), from anywhere: leaves a page, releases SEL, cancels a save | **Learning Hub** |
| **EDIT** | **Oscillators** | — |
| **ENV** | **Filter** (1/3) → **Filter Envelope** (2/3) → **Amp Envelope** (3/3) → Filter … | — |
| **LFO** | **LFO** | — |
| **FX** | **Delay and Chorus** (1/2) ↔ **Reverb** (2/2) | **A/B Compare** (as it was, A ↔ edited, B) |
| **SEQ** | **Voice**. **Hold 1 s:** Sonify the current curve (when enabled) | — (reserved) |
| **GLO** | **Hold 1.5 s:** High-Contrast Zoom on/off | **Global Settings** |
| **SAVE** | **Save:** SELECT picks a U-slot, KNOB 1 the name's place, KNOB 2 its letter, KNOB 3 clears, SAVE again stores, HOME cancels | Load **Init Patch** (F01) into the edit buffer |
| **ARP** | **Rhythm generator** (3G): Arpeggio (1/4) → Chords → Euclid → Turing (4/4) | **Note Latch**: notes keep sounding after you let go; a new chord replaces them; again releases |
| **PLAY/STOP** | Free Synth: start/stop the generator on screen. Lessons: play the step's reference (a phrase). Ear Trainer: listen | Free Synth: tap tempo. Lessons: say the step again |
| **REC** | — (reserved) | — |

**A/B compare:**
* SEL + FX toggles between the patch as it was (A) and your edit (B); the header shows `A` or `B`.
* Turning a knob while on A switches back to B first, so the stored patch is never edited by mistake.

#### C. Pages (only KNOB 1–4 change; nothing else does)
| Page | Opened by | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Home** | `HOME` | Mix (OSC 1 … 50/50 … OSC 2) | Detune (± 50 c) | Cutoff | Resonance |
| **Oscillators** | `EDIT` | Mode (Mix → Sync → X-FM → Sub) | Mod Depth (sync sweep / FM index / sub level) | Semitone (−12, −7, 0, +7, +12) | Sub Octave (−1/−2) |
| **Filter** | `ENV` 1/3 | Type (LPF 24 → LPF 12 → BPF → HPF) | Env Amount (−100% … +100%) | Keytrack | Drive |
| **Filter Envelope** | `ENV` 2/3 | Attack | Decay | Sustain | Release |
| **Amp Envelope** | `ENV` 3/3 | Attack | Decay | Sustain | Release |
| **LFO** | `LFO` | Rate (0.1–20 Hz) | Depth | Wave (Sine → Tri → Sq → S&H) | Destination (Pitch → Cutoff → Shape) |
| **Delay and Chorus** | `FX` 1/2 | Delay Time | Delay Mix/FB | **Chorus** Off / I / II | — |
| **Reverb** | `FX` 2/2 | Reverb Size | Reverb Mix | — | — |
| **Voice** | `SEQ` | Poly (6) / Mono Legato | Glide Time | Retrigger (mono: `On` restarts the attack from where it is / `Off` continues) | **Patch Level** (−50 … +13.5 dB, 0 dB detent) |

The buttons follow the sound: the source (EDIT), then the filter and the two envelopes in the order the signal meets
them (ENV), the movement (LFO), the space (FX), how the keys play (SEQ). Home holds what a first-time player reaches for:
the oscillator mix and the filter's two main controls.

**Rules:**
1. **One page at a time.** Opening another replaces the current one.
2. **No hidden Home.** A page button pressed again goes to its next page (or stays); only `HOME` goes Home.
3. **Visible state.** The page's button LED is lit (HOME's on Home), and the screen names the page and its place (`ENV 2/3`).
4. **No timeout by default,** because a knob that changes meaning on its own is a surprise. GLO offers `Page auto-exit: Off / 8 s idle` (back to Home).
5. **Always available, whatever the state:** keys, MASTER, PRESETS, ALGORITHM and SELECT never change meaning on a page.

#### D. Keyboard
The 27 keys **always play notes.** The `SEL` + key shortcuts are removed (no patch or chapter jumping; OSC 2 Wave is on the Oscillators page), so a key can never change a setting. Chapters and patches are chosen with `SELECT`.

#### E. LEDs
The panel has an LED in every key and button [wiki: Controls, Teardown]:
* **Buttons:** lit while their page, latched SEL or Note Latch is on, and SAVE while the patch has unsaved edits. Every button also lights while pressed. In lessons, PLAY/STOP is lit while a reference plays.
* **Keys** (optional, GLO > Key LEDs):
  * Held notes stay lit while Note Latch is on.
  * In lessons, a step that asks for a note or interval lights the keys to press.

#### G. The rhythm generator (ARP)
| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | The keys, while it runs |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Arpeggio** (1/4) | Pattern: up, down, up-down, random, as played | Rate: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 | Octaves 1–4 | Gate (1/16 steps) | the notes held, in turn |
| **Chords** (2/4) | Progression: pop, jazz, rock, doo-wop, epic, minor, sad pop, 12-bar blues | Voicing: triad, seventh, open, power | Rhythm in a bar of eighths: whole, half, quarter, eighths, offbeat, push | Key | a key sets the key |
| **Euclid** (3/4) | Steps 1–16 | Hits (≤ steps), spread by `(i·hits) mod steps < hits` | Rotate | Rate | the notes held, on each hit (none: the last key) |
| **Turing** (4/4) | Length 2–16 | Change: the chance (n/16) a bit flips as it comes round | Range 1–3 octaves | Rate | the last key: the root of a major pentatonic |

* The page shown is the one that plays; its view (in place of a curve) shows what it will play with the step lit.
* While it runs the keys feed it and do not sound; with note latch the notes held stay held.
* Tempo 40–240 BPM: SEL + PLAY twice, or GLO > Tempo. Its settings are not a patch's: kept in the settings record,
  written when it stops (a quiet moment) or with GLO.
* The Learning Hub stops it (PLAY is the lessons' own there).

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
1. **Every page, top to bottom:**
   * Header: the slot and patch name (for a moment, what just changed); `EDITED` (or `A: BEFORE`), `SEL`, and the battery.
   * The page's name, its button and place at the right (`ENV 1/3`); one line for OSC 1's and OSC 2's waves.
   * **Home: the signal chain** (60 px): OSC 1 and OSC 2 into the mix, the filter (cutoff shown), the amp, the
     effects (what they hold: DRY, CHORUS, ECHO, ROOM), out; each block's fill follows the voices, the envelopes and
     the output; the block just touched has a white frame, a lesson's target block a cyan one; the LFO box (rate) with
     a dotted line to the filter or the oscillators, pulsing with the LFO; the buttons under the blocks.
   * **Other pages: the curve** (58 px): one cycle of the wave, the filter's response, the envelope, two seconds of
     the LFO, the echo and reverb tail, the glide.
   * **Four cells** (56 × 50 px): label in FONT_T, value in FONT_XS, a 2 px bar for the range; the cell just turned lit.
   * The bottom strip: in Free Synth, **what the control just turned does, in plain words** (or what the page is for),
     then the sound, live; in a lesson the step's instruction; in the Ear Trainer the tries, stars and a hint. A
     status line under it.
   * Text is deliberately small and sparse (no full-screen grid of every value): large print belongs to Zoom.
2. **Targets (lessons, a revealed Ear Trainer round):** dotted cyan ghost on the curve, a cyan frame and `> value` in
   the cell, `> value` on the wave line, a cyan frame on Home's block. A target on another page is named in the status
   line (`FILTER: FILTER PAGE, ENV 1`). A hidden Ear Trainer round shows Home's chain without values.
3. **Planned:** a 14-bar spectrum, as an alternative to the scope.
4. **High-Contrast Zoom (built, v2.6):** the same page in large print, a few things at a time. The knob just turned
   (6 s): its name (FONT_M, the theme's value colour), its value (FONT_L, 31 px), a 16-segment bar, a lesson's target
   (cyan, FONT_S), which knob, and its explanation in FONT_XS (mixed case). Otherwise the page's four knobs a row each
   (FONT_S name, FONT_M value); in a lesson the instruction in the largest face it fits (M, S, XS: fit_draw), its
   targets in the footer; the Hub's list four rows in FONT_S; the explanations fitted the same way. No curve or chain, no scope.
   Works in lessons and the Ear Trainer (whose hidden round shows `?`). Any theme; High Contrast pairs best.
5. **Low-Motion:** static visuals redrawn only on change; no blinking.

---

### 6. Tactile & Non-Visual Accessibility (all opt-in)
* **Musical Earcons:**
  * Woodblock tick at detents (0 c, 50/50, 0% env amount, 0 dB level).
  * Double-tap at a parameter's limit.
  * Triad when a lesson step is complete.
  * Distinct short tones opening and leaving a page.
  * All earcons sit above 400 Hz, so the built-in speaker (weak below ~250 Hz) reproduces them.
* **Curve Sonification (built v2.7, on SEL held 1 s alone, not SEQ):** the page's curve as a pitch line;
  originally planned per curve:
  * envelope as a pitch sweep;
  * filter as swept noise;
  * detune as slowed beating;
  * LFO shape.

  When disabled, holding does nothing.
* **Guarded shortcuts only:** GLO hold 1.5 s (Zoom), SEL hold 1 s alone (Sonify); SEL tap alone reads the screen.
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
3. **Controls & patches:** Home and the pages, A/B, patch format v2, factory and user banks, GLO, MIDI.
4. **Display:** the pages and their curves, Zoom, Low-Motion; View A/B planned.
5. **Note Latch** (done), and the screen redesign: View A/B, spectrum, ghost curves.
6. **Earcons & sonification.**
7. **Learning Hub:** lesson engine, 15 chapters (Curriculum v3.0), ghost curves and the Ear Trainer: **built**.
8. **Release:** loudness pass over F01–F64 on headphones and the speaker, soak tests, both flash parts, both screen types.

**Public pages (from Phase 1, published at release):**
* **Install page:** connect, install, back up and restore over Web MIDI (Chrome/Edge). It covers requirements, a backup first (M-Flasher), how to go back to stock, and a troubleshooting table, with licence and package hash in the footer.
* **Browser emulator:** the same app compiled to WebAssembly. It has an on-screen panel (all 14 buttons, 7 encoders, MASTER), computer-keyboard and MIDI-keyboard input, and patch save/backup. It is built from Phase 1 on, so every change can be heard and tested before it reaches a unit.
* **Guide / manual:** quick start, the panel map, reading the screen, each page, saving, lessons, accessibility settings, MIDI, emulator keys, update and recovery, and a troubleshooting table.
* All three come from the firmware's own build (the base's web emulator and site tools), so they never drift from the firmware.

---

### 9. Resolution of the review points
| # | Point | Resolution |
| :--- | :--- | :--- |
| 1 | Chorus | Added, with no button of its own: KNOB 3 on the Delay and Chorus page (Off/I/II), one byte in the patch |
| 2 | Delay memory | Full stereo 350 ms fits (62 KB) |
| 3 | Loop recorder | v2.2: a note-event loop. **v2.3: removed** with the arpeggiator: Subtract 101 is for learning and accessibility |
| 4 | Jumping | Key shortcuts and patch/chapter jumps removed; Knob Catch removed (relative encoders) |
| 5 | Envelope pairs | One time curve, 1 ms – 6 s; real ADSR on the envelope pages (v2.4: the A/R and D/S macros removed) |
| 6 | LFO | The wiki gives no LFO curve, only "compute at control rate". Kept the 0.1–20 Hz log curve; factory bytes recomputed |
| 7 | Exit strategy | Page rules (3C) |
| 8 | Filter extras | v2.5: Type, Keytrack and Drive on the Filter page (ENV 1/3); Sub Octave on the Oscillators page; Glide on the Voice page (SEQ) |
| 9 | Lessons vs patches | All targets matched to the factory bank (Curriculum v2.1) |
| 10 | Mono & glide | Not mutually exclusive: glide works in mono and poly. Both are per patch only (removed from Global) |
| 11 | Lesson engine | Specified in the Curriculum |
| 12 | Cleanup | Versions aligned; struct comments fixed |
