# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Guided Curriculum, Lesson Engine & Ear Trainer (v3.3)

**v3.3 (Master Design v2.6):**
* **References are phrases:** PLAY plays the step's sound running up the chord (root, third, fifth, octave, 170 ms
  each), then the chord; a mono patch the run alone. The Ear Trainer plays it on the target, then on yours. Fewer
  held drones: less tiring to listen to for long.
* Chapter 0 gains **Playing by itself** (step 9, an overview of ARP's four pages; not a rhythm course), and its
  latch step uses SEL + ARP, as does chapter 1's first step. 78 steps.
* Optional Ear Comfort and Rest Reminder (GLO) are taught in chapter 0's settings step with the others.
* (Master Design v2.7) Chapter 0's SEL step teaches SEL tapped alone (the screen read aloud); its settings step names
  Low-Motion, Earcons and Sonify. With Earcons on Full, a target reached plays the rising triad (2.2).
* **Every target step opens the page of its target** when it starts (43 steps), except where the step teaches the
  button itself ("Press EDIT for the Oscillators page"); steps over two pages say how to get between them. The page
  buttons always work in a lesson (EDIT and LFO were wrongly locked by a rule left from before pages).
  `tests/lesson_walk.py` checks all 95 targets with the real buttons and knobs on every build.

**v3.2 (Home and the buttons, Master Design v2.5):**
* Controls follow the new map: PRESETS and ALGORITHM are the two waves; Home's KNOB 1–4 are Mix, Detune, Cutoff,
  Resonance; ENV goes Filter → Filter Envelope → Amp Envelope; FX Delay and Chorus ↔ Reverb; SEL changes no knob.
* Chapters 2, 3 and 5 start on Home, 6 and 8 on the Filter page (ENV 1/3), 13 on Reverb. Chapter 0's SEL step teaches
  SEL as the shift for buttons; its screen step teaches Home's chain and the buttons under it.
* On Home a lesson's target block gets a cyan frame; a target elsewhere is named on the status line
  (`FILTER: FILTER PAGE, ENV 1`). `app/lessons.h` holds the exact text.

**v3.1 (pages, Master Design v2.4):**
* Lessons run on the same **pages** as Free Synth (Filter, Oscillators, Amp and Filter Envelope, LFO, Effects,
  Voice), and the screen is the page itself: its curve with the target as a dotted cyan ghost, four cells with the
  targets in cyan, the step's instruction under them. A learner sees each control where they will find it later.
* A chapter (or step) opens the page it is about. A target on another page is named on the status line
  (`RESONANCE: ON FILTER PAGE`).
* Every step's wording follows the page map; `app/lessons.h` holds the exact text.
* Chapter 7's A/R and D/S shortcut steps (the macros are gone) become **Soft Start** (Attack ≈ 90 ms, Sustain full)
  and **Long Tail** (Release ≈ 2 s) on the Amp Envelope page.
* A/B compare is `SEL + FX`. The Ear Trainer's reveal opens the page of what differed; each round starts on Filter.

**v3.0 (after the first run on an FM-1):**
* **Nothing unaccounted for.** Every parameter, every value of every switch, every control and every view is taught by
  at least one step, and **Appendix A** says which. A new parameter or option is not finished until it has a row
  there.
* 15 chapters (0–14). New: **0 Getting Around** (the panel, the screen, the screen reader, saving), **2 The Second
  Oscillator** (all five OSC 2 waves, noise included), **6 Filter Character** (slope, keytrack, drive, patch level),
  **9 LFO Waves** (sine, triangle, square, sample & hold) apart from **10 LFO Destinations** (pitch, cutoff and shape,
  shape in every oscillator mode), **11 Playing Styles** (poly, mono, glide, retrigger, octave and transpose).
* The capstone moves to the end (14) and adds S&H STEPPER and WIND & SURF, so sample & hold and noise are also
  recreated by ear.
* A `DO` step type for actions that are not parameters (latch SEL, change octave, save). `allow_mask` is 64 bits
  (there are 36 parameters).
* No looper or arpeggiator (Master Design v2.3). `PLAY/STOP` plays a step's reference; Note Latch stays on `ARP`. (v3.3: the generator returns as a listening aid; latch is SEL + ARP.)
* Ear Trainer draws from every switch value too.

**v2.2:** Note Latch is ARP. Bass steps ask for headphones (the speaker has almost no output below ~250 Hz).
Optional key-LED hints.
**v2.1:** lessons use the direct knobs, the SEL layer and the ENV / FX / Detail Focus views.
**v2.0:** every target as a byte value, in units, matched to a factory patch; the lesson engine and Ear Trainer
scoring specified; chorus added.

---

### 1. Philosophy
An **optional, self-paced sound-design course** (`SEL + HOME`). It teaches on the **same knobs and pages you use
when playing**, so what you learn carries straight over to Free Synth mode and to other subtractive synths.

* 15 chapters of 3–5 steps, 2–4 minutes each; about 45 minutes in all.
* `SELECT` picks a chapter in the hub; `OCT+` starts it. Chapter 0 is suggested first; any chapter can be taken in
  any order.
* **HOME** exits at any moment. Progress up to the last completed step is kept.
* **Accessible by design:** every step's text is spoken by the screen reader when it starts, every target is
  reachable without seeing the screen (the header and the reader say the value, earcons mark a target reached), and
  every step honours High-Contrast Zoom and Low-Motion.

---

### 2. Lesson Engine Specification

#### 2.1 Controls inside a lesson
| Control | Does |
| :--- | :--- |
| Keys, MASTER, ARP (Note Latch) | Always work: you can always play and hear |
| The step's allowed controls | Edit as normal |
| Other knobs | **Soft-locked:** no change, a "Locked in this step" pop-up, and a boundary earcon (if earcons are on) |
| Page buttons (EDIT, ENV, LFO, FX, SEQ, HOME) | Open pages as in Free Synth; locked knobs stay locked |
| SAVE (where the step allows), SEL + GLO | The save screen and the settings show over the lesson, as in Free Synth; HOME goes back to the step |
| **OCT+** | Next step (observe steps) / skip step (target steps) |
| **OCT−** | Previous step |
| **SEL + FX** | A/B compare: the chapter's starting sound (A) ↔ your edit (B); in a challenge, Init (A) |
| **PLAY/STOP** | Plays the step's **reference**: a 2 s phrase on the target sound (lit while it plays) |
| **SEL + PLAY/STOP** | Says the step's text again (screen reader) |
| **HOME** | Releases latched SEL, closes the save screen or goes Home first (`EV_HOME`); on Home, back to the Hub. HOME in the Hub leaves it, and the patch from before comes back |

In Chapter 0 and Chapter 11, OCT− / OCT+ are the subject of a step: there the step's own `DO` event is checked first,
and OCT+ moves on only once it has happened.

#### 2.2 Step types
| Type | Completes when |
| :--- | :--- |
| `OBSERVE` | the user presses OCT+ (play, listen, look) |
| `TARGET` | 1 to 4 parameters are **all** within tolerance together, continuously for **1.5 s** |
| `FOCUS` | a given page is open (e.g. the Filter Envelope page) |
| `COMPARE` | the user has used SEL + FX compare at least once |
| `DO` | an action that is not a parameter has happened (the step's `event`, section 2.4) |
| `CHALLENGE` | Ear-Trainer scoring (section 4.3) against a patch is ≥ 85% when the user presses OCT+ |

**Tolerance:**
* **Continuous** parameters: ±6 steps of 0–127 (about ±5% of knob travel).
* **Discrete** parameters (waves, modes, semitones, filter type, LFO wave and destination, sub octave, voice, chorus):
  exact.
* A target may instead give a **range** (e.g. Attack ≤ 6).

**On completion:** check mark, rising-triad earcon (Earcons = Full), the reader says "Done", auto-advance after 0.8 s.

**Headphones flag:** a step or challenge marked 🎧 shows and says "Use headphones" when it starts, because the built-in
speaker can't reproduce its low end.

#### 2.3 Step data (`const`, in flash; about 48 bytes a step)
```c
typedef struct {
    uint8_t  param;      // parameter id (P_*, the same ids as the patch editor)
    uint8_t  kind;       // EXACT, NEAR (±tol), MAX, MIN
    int16_t  value;      // byte value
    uint8_t  tol;        // NEAR only (default 6)
} LessonTarget_t;

typedef struct {
    uint8_t  type;           // OBSERVE, TARGET, FOCUS, COMPARE, DO, CHALLENGE
    uint8_t  focus;          // page opened at step start (FILTER, ENV_AMP, ENV_FLT, FX, VOICE, OSC, LFO)
    uint64_t allow_mask;     // parameters that may change (1 << P_*; 36 parameters)
    uint8_t  n_targets;      // 0..4
    LessonTarget_t t[4];
    uint8_t  event;          // DO only: EV_* (section 2.4)
    uint8_t  ghost;          // GHOST_WAVE, GHOST_FILTER, GHOST_ENV, GHOST_LFO, GHOST_TAIL, GHOST_NONE
    uint8_t  start_patch;    // factory index, 0xFF = keep current
    uint8_t  text_id;        // two 28-character lines, also spoken
    uint8_t  flags;          // HEADPHONES, KEY_HINT (light the keys to play, if GLO > Key LEDs allows)
} LessonStep_t;
```
* **Start state** = `start_patch` + a short override list (param, value) applied at the chapter's start, or at a step's
  start when it needs one.
* **Ghost curves** are drawn analytically from the target values with the same code that draws the live curve (wave
  shape, filter response, ADSR contour, LFO shape, echo/reverb tail). Nothing is rendered offline.
* **Evaluation** runs in the main loop at UI rate (~30 Hz). It reads the edit buffer, never the audio path.
* **Progress:** two bytes per chapter (a bit per step + done flag) in the settings record. It is written when leaving
  the Learning Hub, never during a step, because a flash erase is an audible gap.

#### 2.4 `DO` events
| Event | Happens when |
| :--- | :--- |
| `EV_SEL_LATCHED` / `EV_SEL_RELEASED` | SEL is double-tapped into latch / a tap or HOME releases it |
| `EV_HOME` | HOME closed a page or released SEL |
| `EV_OCTAVE` / `EV_OCTAVE_RESET` | the octave changed / OCT− + OCT+ together put it back to 0 |
| `EV_TRANSPOSE` | SEL + OCT moved the transpose |
| `EV_LATCH_ON` / `EV_LATCH_OFF` | ARP turned Note Latch on / off |
| `EV_BROWSE` | SELECT moved to another patch |
| `EV_INIT` | SEL + SAVE loaded the Init patch |
| `EV_SAVED` | a patch was stored to a U slot |
| `EV_READER` | SEL + PLAY/STOP asked for the step's text again |
| `EV_VOICES_FULL` | a seventh note took over a voice (Chapter 11) |

---

### 3. The 15 Chapters (targets as `byte` (units))

| Ch. | Title | Controls | Checked against |
| :--- | :--- | :--- | :--- |
| 0 | Getting Around | SELECT, SEL + FX, SEL, HOME, the page buttons, OCT, ARP, SAVE, the screen | — |
| 1 | The Raw Wave | PRESETS (Oscillators page) | — |
| 2 | The Second Oscillator | ALGORITHM, Home KNOB 1 | `F07`, `F08`, `F16` |
| 3 | Tuning Two Oscillators | Home KNOB 2, Oscillators KNOB 3 | `F09`, `F06`, `F02` |
| 4 | Oscillator Modes | Oscillators KNOB 1, 2, 4; PRESETS, ALGORITHM | `F02`, `F05`, `F12` |
| 5 | The Filter | Home KNOB 3–4, Filter KNOB 1 | `F10`, `F13` |
| 6 | Filter Character | Filter KNOB 1, 3, 4; Voice KNOB 4 | `F03` |
| 7 | The Amp Envelope | Amp Envelope KNOB 1–4 | `F08` |
| 8 | The Filter Envelope | Filter Envelope KNOB 1–4; Filter KNOB 2; Home KNOB 4 | `F11`, `F03`, `F09` |
| 9 | LFO Waves | LFO KNOB 1–3 | `F14` |
| 10 | LFO Destinations | LFO KNOB 1, 2, 4; Home KNOB 3; Oscillators KNOB 1 | `F09`, `F08`, `F10` |
| 11 | Playing Styles | Voice KNOB 1–3, OCT | `F07` |
| 12 | Delay | Delay and Chorus KNOB 1–2 | `F15` |
| 13 | Chorus & Reverb | Reverb KNOB 1–2, Delay and Chorus KNOB 2–3 | `F09`, `F08` |
| 14 | Patch Design Challenge | everything | `F02`, `F09`, `F05`, `F14`, `F16` |

#### Chapter 0: Getting Around
*Start:* `F09`, FX on. *Allowed:* everything except the patch's knobs (no sound changes in this chapter).
1. `OBSERVE` **Your ears first:** turn MASTER to a comfortable level and play a chord. If the screen reader is
   connected, it has already said this step; SEL + PLAY/STOP says it again (`EV_READER` is shown, not required).
2. `DO` **Browse sounds:** turn SELECT to another patch (`EV_BROWSE`). The header and the reader name it (`F10 GLASS
   CHOIR`). F01–F16 are factory sounds, U01–U16 your own.
3. `DO` **The shift key:** SEL is a shift for buttons (SEL + FX compares, SEL + SAVE starts from Init). Double-tap
   SEL to latch it (`EV_SEL_LATCHED`); its light stays on and the badge turns white.
4. `DO` **The way home:** press HOME (`EV_HOME`): SEL lets go. Home shows the whole synth, sound flowing left to right.
5. `DO` **Hands free and range:** press SEL + ARP (`EV_LATCH_ON`) and play a chord: it keeps sounding. Press OCT+ twice
   (`EV_OCTAVE`), then OCT− and OCT+ together to come back (`EV_OCTAVE_RESET`). Press ARP to let go.
6. `COMPARE` **Before and after:** turn KNOB 3 (cutoff) a little (allowed in this step), then hold SEL and press FX: `A` is
   the sound before, `B` your edit. Again for B.
7. `DO` **Start clean, keep your work:** SEL + SAVE loads the Init patch (`EV_INIT`). SAVE, turn SELECT to a U slot,
   name it (KNOB 1 the place, KNOB 2 the letter), SAVE again stores it (`EV_SAVED`). The save screen shows over the
   lesson, as in Free Synth. The badge `B` goes; the SAVE light goes out.
8. `OBSERVE` **The pages:** each block on Home has its button under it. EDIT, ENV, LFO, FX and SEQ open pages; pressed
   again, a button goes to its next page (`ENV 2/3`). Each page draws its curve over four cells, KNOB 1–4.
9. `OBSERVE` **Playing by itself:** ARP has four pages: arpeggio, chords, euclid, turing. Outside lessons PLAY runs
   the one on screen, and SEL + PLAY taps the tempo. An overview only: chapters on rhythm may follow.
10. `OBSERVE` **Settings:** SEL + GLO opens them: SELECT picks, KNOB 1 changes, HOME keeps them. MIDI channel and Local
   Control (for playing with a computer), Master Tune (to match another instrument), Button Glow (how
   brightly the buttons in use glow), Page Auto-Exit, Tempo, Theme, Ear Comfort and the Rest Reminder. Zoom (large print; also GLO held 1.5 s) is there too. Accessibility switches join them as they arrive:
   Low-Motion, earcons, curve sonification (SEQ held 1 s), key-light hints.

#### Chapter 1: The Raw Wave (PRESETS)
*Start:* `F01`, OSC 1 Wave `0` (Sine), Mix `0`, cutoff `127`, FX off, the Oscillators page (its curve is the wave). *Allowed:* OSC 1 Wave.
1. `OBSERVE` **Pure fundamental:** press SEL + ARP (Note Latch) and a key. The scope shows one smooth curve; the spectrum
   shows one bar.
2. `TARGET` **Triangle:** OSC 1 Wave `42` (Tri) ±6. Odd harmonics appear, falling fast.
3. `TARGET` **Saw:** OSC 1 Wave `85` (Saw). Every harmonic appears.
4. `TARGET` **Square:** OSC 1 Wave `127` (Square). SEL + FX compares with the start: the even harmonics are gone.
5. `TARGET` **Between the waves:** OSC 1 Wave `64` (Tri→Saw, about half way). The waves morph: between two named
   waves the screen and the reader give the blend (`TRI>SAW 52%`), and every position in between is a sound of its
   own.

#### Chapter 2: The Second Oscillator
*Start:* `F01` (Saw, Mix `0`), Home. *Allowed:* Mix (KNOB 1), OSC 2 Wave (ALGORITHM).
1. `OBSERVE` **OSC 2 is silent at mix 0:** turn ALGORITHM: the header says `OSC2 SILENT: RAISE MIX`. Nothing
   changes in the sound until OSC 2 is mixed in.
2. `TARGET` **Blend OSC 2:** Mix `64` (50/50, detent).
3. `TARGET` **OSC 2 alone, triangle:** Mix `127` (OSC 2 only), OSC 2 Wave `Tri`. `F07`'s second oscillator.
4. `TARGET` **Sine, then square:** OSC 2 Wave `Sine`, then `Square` (two targets in turn; the step passes on
   Square). `F08` mixes a square into its pad. OSC 2 has its own sine, triangle, saw and square, but no blends between
   them.
5. `TARGET` **Noise:** OSC 2 Wave `Noise`. Noise has no pitch: the keys change nothing but the filter's keytrack.
   It is the start of wind, surf and breath (`F16`).

#### Chapter 3: Tuning Two Oscillators
*Start:* `F01`, Mix `64`, OSC 2 Saw, Home. *Allowed:* Detune (Home KNOB 2), Semitone (Oscillators KNOB 3; the step says EDIT).
1. `TARGET` **Unison detune:** Detune `+18` c (±5). The scope shows slow beating. This is `F09`'s detune.
2. `TARGET` **Wider beating:** Detune `-40` c (±5), then back to `0`. The further apart, the faster the beating:
   detune goes ±50 c either way.
3. `TARGET` **Fifth:** Semitone `+7`. `F06` stacks its saws a fifth apart.
4. `TARGET` **Fourth below, octave up:** Semitone `-7`, then `+12` (the step passes on +12).
5. `TARGET` 🎧 **Octave down:** Semitone `-12`. Hold F3 and listen on headphones: the speaker loses most of the low
   octave. `F02`'s OSC 2. The panel steps through −12, −7, 0, +7, +12.

#### Chapter 4: Oscillator Modes
*Start:* `F01`, Mix `64`, the Oscillators page. *Allowed:* Mode (KNOB 1), Mod Depth (KNOB 2), Sub Octave (KNOB 4),
OSC 1 Wave (`PRESETS`), OSC 2 Wave (`ALGORITHM`), Mix (Home KNOB 1).
1. `OBSERVE` **Mix mode:** what Chapters 1–3 used: the two oscillators side by side. Mod Depth does nothing here
   (the header says so).
2. `TARGET` **Hard sync:** Mode `Sync`, Mod Depth `90`. Sweep it and listen to the tearing overtones; `F05` sits at
   90. Only OSC 2 is restarted, so Mix must let OSC 2 through (at mix 0 the header says it is silent).
3. `TARGET` **Cross-FM bell:** Mode `X-FM`, OSC 1 Wave `0` (Sine), OSC 2 Wave `Sine`, Mod Depth `72`. This is
   `F12`'s bell. In X-FM, OSC 2 bends OSC 1 even at mix 0.
4. `TARGET` 🎧 **Sub weight:** Mode `Sub`, OSC 1 Wave `42` (Tri), Mod Depth (sub level) `105`. This is `F02`'s
   oscillator.
5. `TARGET` 🎧 **Deeper sub:** Sub Octave `-2` (KNOB 4). Two octaves down: felt more than heard.

#### Chapter 5: The Filter
*Start:* `F01`, Mix `64`, LPF 24, Cutoff `127`, Home. *Allowed:* Cutoff (KNOB 3), Resonance (KNOB 4), Filter type
(the Filter page, ENV 1/3, KNOB 1).
1. `TARGET` **Low-pass roll-off:** Cutoff `64` (650 Hz). The upper bars drop away.
2. `TARGET` **Resonance:** Resonance `89` (70%). A peak forms at the cutoff. Sweep the cutoff and hear it sing.
3. `TARGET` **Band-pass:** Filter `BPF`. Only a band around the cutoff is left: `F10`'s choir.
4. `TARGET` **High-pass:** Filter `HPF`. The lows go and the bite stays: `F13`'s clav.

#### Chapter 6: Filter Character
*Start:* `F01`, Mix `64`, LPF 24, Cutoff `64` (650 Hz), Resonance `40`, the Filter page (ENV 1/3). *Allowed:* Filter
type (KNOB 1), Keytrack (KNOB 3), Drive (KNOB 4), Cutoff (Home KNOB 3), Level (the Voice page, KNOB 4).
1. `TARGET` **Gentler slope:** Filter `LPF 12`. SEL + FX compares with LPF 24: 12 dB per octave lets more of the
   top through, 24 dB is darker and steeper. `F06`–`F09` use 12.
2. `TARGET` **Keytrack off:** Keytrack `0`. Play F3 then G5: the high notes go dull, because the cutoff stays put.
   `KEY_HINT` lights F3 and G5.
3. `TARGET` **Keytrack full:** Keytrack `127` (100%). The cutoff follows the keys an octave per octave: every note
   has the same brightness.
4. `TARGET` **Drive:** Drive `64` (50%). The sound thickens and saturates before the filter. `F03` drives at 31%.
5. `TARGET` **Patch level:** Level `88` (−6 dB). Drive adds loudness; Level puts the patch back in line with the
   others. Every factory patch is levelled this way. Level goes from −50 to +13.5 dB.

#### Chapter 7: The Amp Envelope (Amp Envelope page)
*Start:* `F01`, Mix `64`, Cutoff `85`, the Amp Envelope page. *Allowed:* A, D, S, R (KNOB 1–4).
1. `TARGET` **Pluck:** Attack ≤ `6` (≤ 2 ms), Decay `47` (305 ms), Sustain `0`, Release `21` (28 ms).
2. `TARGET` **Slow pad:** Attack `59` (600 ms), Sustain `127`, Release `67` (880 ms). These are `F08`'s times.
3. `TARGET` **Organ gate:** Attack ≤ `6`, Sustain `127`, Release ≤ `9`.
4. `TARGET` **Soft start:** Attack `31` (about 90 ms), Sustain ≥ `121`: the note fades in without a click.
   `F11` starts this way.
5. `TARGET` **Long tail:** Release `88` (about 2 s): let go and the note rings on. Pads and bells live here.

#### Chapter 8: The Filter Envelope (Filter Envelope page)
*Start:* `F01`, Mix `64`, LPF 24, Cutoff `52` (350 Hz), Resonance `32` (25%), the Filter page (ENV 1/3).
*Allowed:* Filter ADSR (Filter Envelope KNOB 1–4), Env Amount (Filter KNOB 2), Resonance (Home KNOB 4).
1. `FOCUS` **Select the Filter envelope:** press ENV again for the Filter Envelope page (2/3).
2. `TARGET` **Brass swell:** Env Amount `+42` (+65%, Filter page KNOB 2), Filter Attack `38` (162 ms), Filter Decay `45`
   (268 ms). This is `F11`'s filter envelope.
3. `TARGET` **Acid snap:** Resonance `96` (75%), Env Amount `+54` (+85%), Filter Decay `33` (106 ms), Filter Sustain
   `0`. This is `F03`'s filter.
4. `TARGET` **The filter's release:** Filter Sustain `90`, Filter Release `70` (1.0 s). Let go of a key: the
   brightness fades with the tail instead of stopping. `F09`'s filter release.
5. `TARGET` **Inverted dip:** Env Amount `-32` (−50%). The filter closes downward on each key.

#### Chapter 9: LFO Waves
*Start:* `F01`, Mix `0`, LFO Dest `Cutoff`, Cutoff `68` (810 Hz), Resonance `60`, LFO Depth `64`. *Allowed:* Wave
(KNOB 3), Rate (KNOB 1), Depth (KNOB 2), on the LFO page.
1. `OBSERVE` **Sine:** a smooth, even sweep up and down. The ghost shows the LFO's shape.
2. `TARGET` **Triangle:** Wave `Tri`. Straight lines and sharp turns: the sweep feels more even, less "round".
3. `TARGET` **Square:** Wave `Square`. The cutoff jumps between two values: a trill or a gate.
4. `TARGET` **Sample & hold:** Wave `S&H`, Rate `103` (7.3 Hz), Depth `68`. A new random value each cycle: the
   filter steps randomly. This is `F14`'s S&H STEPPER.
5. `TARGET` **Rate and depth:** Rate `30` (0.3 Hz), Depth `20`. Rate is how fast (0.1–20 Hz), depth how far: a
   slow, gentle drift.

#### Chapter 10: LFO Destinations
*Start:* `F09` dry, LFO Depth `0`, LFO Wave `Sine`, the LFO page. *Allowed:* Destination (KNOB 4), Rate (KNOB 1),
Depth (KNOB 2), Cutoff (Home KNOB 3), Mode (Oscillators page KNOB 1), OSC 1 Wave (`PRESETS`).
1. `TARGET` **Pitch: vibrato:** Dest `Pitch`, Rate `96` (5.5 Hz), Depth `15` (12%). Up to ±2 semitones at full
   depth.
2. `TARGET` **Cutoff: auto-wah:** Dest `Cutoff`, Cutoff `68` (810 Hz), Depth `64` (50%). Up to ±3 octaves. `F09`
   breathes this way, slowly.
3. `TARGET` **Shape: pulse width:** Dest `Shape`, OSC 1 Wave `127` (Square), Rate `66` (1.6 Hz), Depth `45`. In Mix
   and Sub mode, Shape moves the square's pulse width: `F08`'s PWM.
4. `TARGET` **Shape in Sync:** Mode `Sync`, Dest `Shape`. Shape now sweeps the sync: the tearing moves by itself.
5. `TARGET` **Shape in X-FM:** Mode `X-FM`, Dest `Shape`, Depth `20`. Shape now moves the FM depth: the bell's colour
   shimmers. `F10`'s choir.

#### Chapter 11: Playing Styles
*Start:* `F07` (mono, glide `79`, 120 ms) set to Poly, glide `0`, the Voice page. *Allowed:* Poly/Mono (KNOB 1),
Glide (KNOB 2), Retrigger (KNOB 3), OCT, SEL + OCT.
1. `DO` **Six voices:** hold six keys, then a seventh (`EV_VOICES_FULL`): it takes the voice let go longest ago, or
   else the oldest. The status line counts the voices.
2. `TARGET` **Mono:** Voice `Mono`. One note at a time; hold a key, play another, let it go: the held note comes back
   (last-note priority).
3. `TARGET` **Glide:** Glide `80` (126 ms). Overlapping notes slide in mono; in poly each new note slides from the last
   one played. Set Voice back to `Poly` and hear it there too.
4. `DO` **Retrigger:** in Mono, KNOB 3 turns Retrigger off: overlapping notes keep the envelope going (legato).
   On: each one restarts the attack. It is a setting, not part of the patch.
5. `DO` **Octave and transpose:** OCT+ (`EV_OCTAVE`) moves the keys an octave (−2 to +2); SEL + OCT+ (`EV_TRANSPOSE`)
   a semitone (±12). Both are kept with your settings.

#### Chapter 12: Delay (Delay and Chorus page)
*Start:* `F15` with Delay Mix `0` and Reverb Mix `0`. *Allowed:* Delay Time (KNOB 1), Delay Mix/FB (KNOB 2).
1. `FOCUS` **Open the Delay and Chorus page:** `FX`.
2. `TARGET` **Slapback:** Delay Time `29` (111 ms), Mix/FB `64` (30%).
3. `TARGET` **Rhythmic cascade:** Delay Time `72` (216 ms), Mix/FB `72` (34%). This is `F15`'s delay. Play short notes
   and hear the repeats bounce left–right, darker each time.
4. `COMPARE` **Dry vs wet:** SEL + FX for the dry pluck (A), again for the echo (B).

#### Chapter 13: Chorus & Reverb (Reverb, then Delay and Chorus)
*Start:* `F09` with Reverb Mix `0`, Delay Mix `0`, Chorus Off, the Reverb page (FX 2/2). *Allowed:* Reverb Size (KNOB 1), Reverb
Mix (KNOB 2), Chorus (Delay and Chorus KNOB 3), Delay Mix/FB (Delay and Chorus KNOB 2).
1. `TARGET` **Studio room:** Reverb Size `32` (25%), Reverb Mix `42` (20%).
2. `TARGET` **Warm hall:** Reverb Size `94` (74%), Reverb Mix `96` (45%). This is `F09`'s reverb. Hold a chord.
3. `TARGET` **Chorus I:** Chorus `I` (FX for Delay and Chorus, KNOB 3): slow and subtle, `F09`'s.
4. `TARGET` **Chorus II:** Chorus `II`: faster and deeper, `F08`'s string ensemble. Then `Off` to hear what it added.
5. `OBSERVE` **Your signature patch:** add some delay (try Mix/FB ~`53`, 25%), then SAVE it to a U slot from Free
   Synth mode.

#### Chapter 14: Patch Design Challenge (every control)
Each challenge starts from `F01` and is scored like the Ear Trainer (section 4.3) against a factory patch with FX
masked out. Pass at ≥ 85%, checked when you press OCT+. PLAY/STOP plays the target; SEL + FX compares it with yours.
1. `CHALLENGE` 🎧 **80s Sub Bass → `F02`:** Triangle + Sub (level 105), Mono with a short glide (45 ms), LPF 24 dB at 380 Hz, Filter Env +55%
   with a fast decay, short amp decay with low sustain.
2. `CHALLENGE` **Detuned String Pad → `F09`:** two saws +18 c at 50/50, LPF 12 dB at 1.1 kHz, slow attack (~730 ms)
   and release (~1.1 s), LFO on Cutoff at 1 Hz.
3. `CHALLENGE` **Sync Lead → `F05`:** Sync, Mod Depth 90, OSC 2 +7, Mono with glide, LPF 24 dB at 2.4 kHz with 40%
   resonance, Filter Env +60%.
4. `CHALLENGE` **Random Steps → `F14`:** Square + Sub, resonant LPF 24 dB at 725 Hz, LFO S&H on Cutoff at 7.3 Hz.
5. `CHALLENGE` **Wind & Surf → `F16`:** OSC 2 Noise alone, resonant BPF at 580 Hz, LFO Triangle on Cutoff at 0.3 Hz,
   slow attack and release, Chorus II.

---

### 4. Ear Trainer (Learning Hub > Ear Trainer)

**Built (v3.0, 2026-12-11):** the three tiers are the last items of the Hub's list. Each round starts from Init
(`F01`) and is dealt again until it scores under 80 % against its own start, so no round passes untouched. Tier 1
draws one of eight single changes, tier 2 one of four groups, tier 3 a random `F02`–`F16` with FX; the score covers
only what the round varied (tier 3: everything, FX included). Stars: 5 bits a tier in the progress word of chapter 15.

#### 4.1 Tiers
| Tier | Parameters scored | Target source |
| :--- | :--- | :--- |
| 1 Single module | one of: OSC 1 Wave, OSC 2 Wave (with Mix 127), Filter type, Cutoff, Resonance, Amp A+R, LFO Wave, LFO Destination | `F01` with that one parameter drawn from a musical set |
| 2 Two modules | Detune + Semitone + Resonance, Osc Mode + Mod Depth, Amp ADSR + Filter ADSR + Env Amount, LFO Wave + Dest + Rate | `F01`/`F09` with drawn values |
| 3 Full patch | every sound parameter, FX included | a random F-patch |

Drawn values come from **musical sets**, not uniform random bytes. Every switch draws from **all** its values:
* OSC 1 waves: the four named positions; OSC 2 waves: all five, noise included;
* filter types: LPF 24, LPF 12, BPF, HPF; osc modes: Mix, Sync, X-FM, Sub; sub octave −1 / −2;
* LFO waves: sine, triangle, square, S&H; LFO destinations: pitch, cutoff, shape;
* chorus: Off / I / II; voice: Poly / Mono;
* cutoff: 200 Hz – 5 kHz in third-octave steps; times: 5 ms / 30 ms / 150 ms / 600 ms / 2 s;
* detune: 0 / ±7 / ±15 c; semitones: −12, −7, 0, +7, +12; LFO rate: 0.3 / 1 / 3 / 6 Hz.

#### 4.2 Workflow
1. The scope and spectrum are hidden behind the **lock card**, which shows the attempt (`1/3`), the last score and the
   tier. The reader says the tier and the attempt.
2. **PLAY/STOP** plays a 2 s phrase on the **target**, then the same phrase on **your patch**. The two sounds are
   played one after the other, never at once, so voices are never shared.
3. Edit with the normal knobs and pages. **OCT+** checks the match (SELECT has no push switch).
4. **≥ 85%:** a star, and the side-by-side waveform comparison unlocks. After 3 attempts, the target's values are shown
   and spoken.

#### 4.3 Scoring (also used by Chapter 14)
score = 100 × (1 − Σ wᵢ·dᵢ / Σ wᵢ), over the tier's parameters:
* **Continuous:** dᵢ = |yours − target| / 127, capped at 1. Cutoff and times are measured on their byte (already
  log/cubic), so the distance follows what is heard.
* **Discrete:** dᵢ = 0 or 1.
* **Weights:** wave / mode / filter type 3; cutoff, resonance, env amount 2; times, detune, LFO, FX 1.
* Parameters a patch doesn't use (Mod Depth in Mix mode, Sub Octave outside Sub mode, OSC 2 at mix 0 outside X-FM,
  LFO with depth 0, delay with mix 0, glide in a patch played one note at a time) are left out of both sums.

---

### Appendix A. Coverage: everything, and where it is taught

A row with no chapter is a bug in this document. Steps are `chapter.step`; "EAR" = the Ear Trainer's sets (4.1).

#### A.1 Patch parameters (all 36, and every value of every switch)
| Parameter (id) | Values | Control | Taught in |
| :--- | :--- | :--- | :--- |
| OSC 1 Wave (`P_OSC1_WAVE`) | Sine 0, Tri 42, Saw 85, Square 127, blends between | PRESETS | 1.1–1.5; EAR |
| OSC Mix (`P_MIX`) | 0 (OSC 1) … 64 (50/50) … 127 (OSC 2) | Home KNOB 1 | 2.1–2.3, 4.2 |
| OSC 2 Wave (`P_OSC2_WAVE`) | Sine, Tri, Saw, Square, Noise | ALGORITHM | 2.3 (Tri), 2.4 (Sine, Square), 3.1 (Saw), 2.5 (Noise); EAR |
| Semitone (`P_SEMI`) | −12, −7, 0, +7, +12 on the panel (patches hold ±24) | Oscillators KNOB 3 | 3.3 (+7), 3.4 (−7, +12), 3.5 (−12), 3.2 (0); EAR |
| Detune (`P_DETUNE`) | −50 … +50 c | Home KNOB 2 | 3.1, 3.2; EAR |
| Osc Mode (`P_MODE`) | Mix, Sync, X-FM, Sub | Oscillators KNOB 1 | 4.1–4.4; 10.4–10.5; EAR |
| Mod Depth (`P_MOD_DEPTH`) | sync sweep / FM index / sub level; nothing in Mix | Oscillators KNOB 2 | 4.1–4.4 |
| Sub Octave (`P_SUB_OCT`) | −1, −2 | Oscillators KNOB 4 | 4.4 (−1), 4.5 (−2); EAR |
| Filter type (`P_FTYPE` = `P_FMODE` + `P_SLOPE`) | LPF 24, LPF 12, BPF, HPF | Filter (ENV 1/3) KNOB 1 | 5.1 (LPF 24), 6.1 (LPF 12), 5.3 (BPF), 5.4 (HPF); EAR |
| Cutoff (`P_CUTOFF`) | 20 Hz – 20 kHz | Home KNOB 3 | 5.1, 5.2; EAR |
| Resonance (`P_RES`) | 0–100% | Home KNOB 4 | 5.2, 8.3; EAR |
| Env Amount (`P_ENV_AMT`) | −100% … +100% | Filter KNOB 2 | 8.2, 8.3 (+), 8.5 (−) |
| Keytrack (`P_KEYTRACK`) | 0–100% | Filter KNOB 3 | 6.2, 6.3 |
| Drive (`P_DRIVE`) | 0–100% | Filter KNOB 4 | 6.4 |
| Amp Attack, Decay, Sustain, Release (`P_AMP_A`, `P_AMP_D`, `P_AMP_S`, `P_AMP_R`) | 1 ms – 6 s; sustain 0–100% | Amp Envelope KNOB 1–4 | 7.1–7.5; EAR |
| Filter Attack, Decay, Sustain, Release (`P_FLT_A`, `P_FLT_D`, `P_FLT_S`, `P_FLT_R`) | as Amp | Filter Envelope KNOB 1–4 | 8.2 (A, D), 8.3 (D, S), 8.4 (S, R) |
| LFO Wave (`P_LFO_WAVE`) | Sine, Tri, Square, S&H | LFO KNOB 3 | 9.1–9.4; 14.4; EAR |
| LFO Destination (`P_LFO_DEST`) | Pitch, Cutoff, Shape (PW in Mix/Sub, sync sweep in Sync, FM depth in X-FM) | LFO KNOB 4 | 10.1–10.5; EAR |
| LFO Rate (`P_LFO_RATE`) | 0.1–20 Hz | LFO KNOB 1 | 9.4, 9.5, 10.1; EAR |
| LFO Depth (`P_LFO_DEPTH`) | 0–100% | LFO KNOB 2 | 9.4, 9.5, 10.1–10.5 |
| Voice (`P_MONO`) | Poly (6), Mono (last-note priority) | Voice KNOB 1 | 11.1, 11.2; EAR |
| Glide (`P_GLIDE`) | 0–500 ms, in poly and mono | Voice KNOB 2 | 11.3 |
| Delay Time (`P_DLY_TIME`) | 40–350 ms | Delay and Chorus (FX 1/2) KNOB 1 | 12.2, 12.3 |
| Delay Mix/FB (`P_DLY_MIX`) | wet and feedback together | Delay and Chorus KNOB 2 | 12.2–12.4, 13.5 |
| Reverb Size (`P_REV_SIZE`) | 0–100% | Reverb (FX 2/2) KNOB 1 | 13.1, 13.2 |
| Reverb Mix (`P_REV_MIX`) | 0–100% | Reverb KNOB 2 | 13.1, 13.2 |
| Chorus (`P_CHORUS`) | Off, I, II | Delay and Chorus KNOB 3 | 13.3 (I), 13.4 (II, Off); EAR |
| Level (`P_GAIN`) | −50 … +13.5 dB (0 dB detent) | Voice KNOB 4 | 6.5 |

#### A.2 Controls (every turn and press, direct and with SEL)
| Control | Direct | SEL + | Taught in |
| :--- | :--- | :--- | :--- |
| MASTER | volume | — | 0.1 |
| SELECT | browse patches; save slot; Hub chapter | — (reserved) | 0.2, 0.7; 1 (Hub) |
| PRESETS | OSC 1 Wave | — | 1, 4 |
| ALGORITHM | OSC 2 Wave | — | 2, 4 |
| KNOB 1–4 | the open page's four (Master Design 3C) | the same (SEL changes no knob) | 2–13 (see A.1) |
| OCT− / OCT+ | octave; both: reset; lessons: back / next | transpose | 0.5, 11.5; §2.1 |
| FX | Delay and Chorus ↔ Reverb | A/B compare | 12.1, 13; 0.6, 12.4 |
| SEL | hold: a shift for buttons; double-tap: latch | — | 0.3, 0.4 |
| ENV | Filter → Filter Envelope → Amp Envelope | — | 5.3, 6, 7, 8.1 |
| LFO | LFO page | — | 9, 10 |
| EDIT | Oscillators page | — | 1–4, 10.4 |
| GLO | hold 1.5 s: Zoom | Global settings | 0.10 |
| HOME | Home (the chain); releases SEL | Learning Hub | 0.4, 0.8, 2, 3, 5; §1 |
| SAVE | save flow | Init patch | 0.7, 13.5 |
| ARP | the rhythm generator's four pages | Note Latch | 0.9 (generator); 0.5, 1.1 (latch) |
| SEQ | Voice page; hold 1 s: sonify | — (reserved) | 6.5, 11; 0.8 |
| PLAY/STOP | Free Synth: run the generator; lessons: reference phrase; Ear Trainer: listen | Free Synth: tap tempo; lessons: say the step again | 0.9; §2.1, §4.2; 0.1 |
| REC | — (reserved) | — | not used |
| Keys | notes, 27 (F3–G5), no velocity on a stock unit | — | 0.1, 11.1–11.3 |
| Pages and their SEL extras | as Master Design 3C | | 0.8; 2–13; 4.5, 6.2–6.4, 13.3 |

#### A.3 The screen, sound and access
| Item | Taught in |
| :--- | :--- |
| Header (what changed), badges A / B / SEL, the battery, Home's chain, the page's name and curve, cells, lit cell, the plain-language line, scope, status line (octave, voices, load) | 0.2, 0.3, 0.6, 0.8 |
| Spectrum (beside the scope), ghost curves, Home's chain | 1.1 (spectrum), every TARGET step (ghosts); 0.8 |
| `OSC2 SILENT` hint, `NOT IN THIS VIEW`, `Locked in this step` | 2.1; §2.1 |
| Screen reader (spoken changes, step text, SEL + PLAY/STOP) | 0.1; §1 |
| GLO settings: MIDI Channel, Local Control, Master Tune, Tempo, Theme, Button Glow, Page Auto-Exit, Ear Comfort, Rest Reminder | 0.10 |
| High-Contrast Zoom, Low-Motion, earcons, curve sonification, key-light hints | 0.9; 6.2 (key hint) |
| Speaker below ~250 Hz (headphones flag) | 3.5, 4.4, 4.5, 14.1 |
| MIDI in (USB, TRS) and out (USB) | not a lesson (needs other gear): the Guide's MIDI section |
| Saving, the U bank, Init, A/B | 0.6, 0.7, 13.5 |
