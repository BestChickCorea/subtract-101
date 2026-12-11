# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Guided Curriculum, Lesson Engine & Ear Trainer (v2.2)

**v2.2:**
* Note Latch is ARP (not PLAY).
* Bass steps and challenges ask for headphones, because the speaker has almost no output below ~250 Hz.
* Optional key-LED hints.

**v2.1:**
* Lessons use the restored control layout: direct knobs, the SEL layer and the ENV / FX / Detail Focus views.

**v2.0:**
* Every target is given as a byte value, in units, and matched to the factory patch it is checked against.
* The lesson engine and Ear Trainer scoring are now fully specified.
* Chapter 10 adds the chorus.

---

### 1. Philosophy
An **optional, self-paced sound-design workbook** (`SEL + HOME`). It teaches on the **same knobs and Focus views you use when playing**, so what you learn carries straight over to Free Synth mode and to other subtractive synths.

* 10 chapters of 3–4 steps, 2–3 minutes each.
* `SELECT` picks a chapter in the hub; `OCT+` starts it.
* **HOME** exits at any moment. Progress up to the last completed step is kept.
* Every step honours High-Contrast Zoom and Low-Motion.

---

### 2. Lesson Engine Specification

#### 2.1 Controls inside a lesson
| Control | Does |
| :--- | :--- |
| Keys, MASTER, ARP (Note Latch) | Always work: you can always play and hear |
| The step's allowed controls | Edit as normal |
| Other knobs | **Soft-locked:** no change, a "Locked in this step" pop-up, and a boundary earcon (if earcons are on) |
| Focus buttons (ENV, SEQ, SEL + FX) | Open and close as in Free Synth; locked knobs stay locked |
| **OCT+** | Next step (observe steps) / skip step (target steps) |
| **OCT−** | Previous step |
| **FX** | A/B compare: the step's starting state (A) ↔ your edit (B) |
| **PLAY/STOP** | Plays the step's **reference**: a 2 s phrase on the target sound |
| **HOME** | Exit to Free Synth |

#### 2.2 Step types
| Type | Completes when |
| :--- | :--- |
| `OBSERVE` | the user presses OCT+ (play, listen, look) |
| `TARGET` | 1 to 4 parameters are **all** within tolerance together, continuously for **1.5 s** |
| `FOCUS` | a given Focus is open (e.g. ENV Focus on the Filter envelope) |
| `COMPARE` | the user has used FX compare at least once |
| `CHALLENGE` | Ear-Trainer scoring (section 4.3) against a patch is ≥ 85% when the user presses OCT+ |

**Tolerance:**
* **Continuous** parameters: ±6 steps of 0–127 (about ±5% of knob travel).
* **Discrete** parameters (waves, modes, semitones, filter type, slope, chorus): exact.
* A target may instead give a **range** (e.g. Attack ≤ 6).

**On completion:** check mark, rising-triad earcon (Earcons = Full), auto-advance after 0.8 s.

**Headphones flag:** a step or challenge marked 🎧 shows "Use headphones" when it starts, because the built-in speaker can't reproduce its low end.

#### 2.3 Step data (`const`, in flash; about 40 bytes a step)
```c
typedef struct {
    uint8_t  param;      // parameter id (same ids as the patch editor)
    uint8_t  kind;       // EXACT, NEAR (±tol), MAX, MIN
    int16_t  value;      // byte value
    uint8_t  tol;        // NEAR only (default 6)
} LessonTarget_t;

typedef struct {
    uint8_t  type;           // OBSERVE, TARGET, FOCUS, COMPARE, CHALLENGE
    uint8_t  focus;          // Focus opened at step start (NONE, ENV_AMP, ENV_FLT, FX, DETAIL)
    uint32_t allow_mask;     // parameters that may change
    uint8_t  n_targets;      // 0..4
    LessonTarget_t t[4];
    uint8_t  ghost;          // GHOST_WAVE, GHOST_FILTER, GHOST_ENV, GHOST_LFO, GHOST_TAIL, GHOST_NONE
    uint8_t  start_patch;    // factory index, 0xFF = keep current
    uint8_t  text_id;        // two 28-character lines
    uint8_t  flags;          // HEADPHONES, KEY_HINT (light the keys to play, if GLO > Key LEDs allows)
} LessonStep_t;
```
* **Start state** = `start_patch` + a short override list (param, value) applied at the chapter's start, or at a step's start when it needs one.
* **Ghost curves** are drawn analytically from the target values with the same code that draws the live curve (wave shape, filter response, ADSR contour, LFO shape, echo/reverb tail). Nothing is rendered offline.
* **Evaluation** runs in the main loop at UI rate (~30 Hz). It reads the edit buffer, never the audio path.
* **Progress:** one byte per chapter (bit per step + done flag) in the settings record. It is written when leaving the Learning Hub, never during a step, because a flash erase is an audible gap.

---

### 3. The 10 Chapters (targets as `byte` (units))

| Ch. | Title | Controls | Checked against |
| :--- | :--- | :--- | :--- |
| 1 | The Raw Wave | PRESETS | — |
| 2 | Two Oscillators | SEL + PRESETS, ALGORITHM, SEL + ALGORITHM | `F09` detune |
| 3 | Oscillator Modes | EDIT, PRESETS, Detail Focus | `F02`, `F05`, `F12` |
| 4 | The Filter | KNOB 1, KNOB 2, SEL + KNOB 1 | — |
| 5 | The Amp Envelope | ENV Focus (Amp), KNOB 3 | `F08` pad times |
| 6 | The Filter Envelope | ENV Focus (Filter), KNOB 2, SEL + KNOB 2 | `F11`, `F03` |
| 7 | The LFO | LFO, SEL + LFO, KNOB 4, SEL + KNOB 4, KNOB 1 | — |
| 8 | Patch Design Challenge | everything | `F02`, `F09`, `F05` (dry) |
| 9 | Delay | FX Focus | `F15` |
| 10 | Chorus & Reverb | FX Focus | `F09` |

#### Chapter 1: The Raw Wave (PRESETS)
*Start:* `F01`, OSC 1 Wave `0` (Sine), Mix `0`, cutoff `127`, FX off. *Allowed:* OSC 1 Wave.
1. `OBSERVE` **Pure fundamental:** press ARP (Note Latch) and a key. The scope shows one smooth curve; the spectrum shows one bar.
2. `TARGET` **Triangle:** OSC 1 Wave `42` (Tri) ±6. Odd harmonics appear, falling fast.
3. `TARGET` **Saw:** OSC 1 Wave `85` (Saw). Every harmonic appears.
4. `TARGET` **Square:** OSC 1 Wave `127` (Square). Press FX to compare with the start: the even harmonics are gone.

#### Chapter 2: Two Oscillators
*Start:* `F01` (Saw, Mix `0`). *Allowed:* Mix (`SEL + PRESETS`), Detune (`ALGORITHM`), Semitone (`SEL + ALGORITHM`).
1. `TARGET` **Blend OSC 2:** Mix `64` (50/50, detent).
2. `TARGET` **Unison detune:** Detune `+18` c (±5). The scope shows slow beating. This is `F09`'s detune.
3. `TARGET` **Fifth:** Semitone `+7`.
4. `TARGET` **Octave down:** Semitone `-12`. Hold F3 and listen on headphones: the speaker loses most of the low octave.

#### Chapter 3: Oscillator Modes
*Start:* `F01`, Mix `64`, Detail Focus open. *Allowed:* Mode (`EDIT`), OSC 1 Wave (`PRESETS`), OSC 2 Wave (Detail KNOB 1), Mod Depth (Detail KNOB 2).
1. `TARGET` 🎧 **Sub weight:** Mode `Sub`, OSC 1 Wave `42` (Tri), Mod Depth (sub level) `105`. This is `F02`'s oscillator.
2. `TARGET` **Hard sync:** Mode `Sync`, Mod Depth `90`. Sweep it and listen to the tearing overtones; `F05` sits at 90.
3. `TARGET` **Cross-FM bell:** Mode `X-FM`, OSC 1 Wave `0` (Sine), OSC 2 Wave `Sine`, Mod Depth `72`. This is `F12`'s bell.

#### Chapter 4: The Filter
*Start:* `F01`, Mix `64`, LPF 24, Cutoff `127`. *Allowed:* Cutoff (`KNOB 1`), Resonance (`KNOB 2`), Mode (`SEL + KNOB 1`).
1. `TARGET` **Low-pass roll-off:** Cutoff `64` (650 Hz). The upper bars drop away.
2. `TARGET` **Resonance:** Resonance `89` (70%). A peak forms at the cutoff.
3. `TARGET` **Band-pass:** Mode `BPF`.
4. `TARGET` **High-pass:** Mode `HPF`.

#### Chapter 5: The Amp Envelope (ENV Focus, Amp)
*Start:* `F01`, Mix `64`, Cutoff `85`, ENV Focus on Amp. *Allowed:* A, D, S, R (KNOB 1–4).
1. `TARGET` **Pluck:** Attack ≤ `6` (≤ 2 ms), Decay `47` (305 ms), Sustain `0`, Release `21` (28 ms).
2. `TARGET` **Slow pad:** Attack `59` (600 ms), Sustain `127`, Release `67` (880 ms). These are `F08`'s times.
3. `TARGET` **Organ gate:** Attack ≤ `6`, Sustain `127`, Release ≤ `9`.
4. `OBSERVE` **The shortcut:** press ENV until the Focus closes. KNOB 3 (A/R) and SEL + KNOB 3 (D/S) reach these three shapes in one turn each.

#### Chapter 6: The Filter Envelope (ENV Focus, Filter)
*Start:* `F01`, Mix `64`, LPF 24, Cutoff `52` (350 Hz), Resonance `32` (25%), ENV Focus on Amp. *Allowed:* Filter ADSR (KNOB 1–4 in Focus), Env Amount (`SEL + KNOB 2`), Resonance (`KNOB 2` with the Focus closed).
1. `FOCUS` **Select the Filter envelope:** press ENV once more so the Focus shows *Filter*.
2. `TARGET` **Brass swell:** Env Amount `+42` (+65%, `SEL + KNOB 2`), Filter Attack `38` (162 ms), Filter Decay `45` (268 ms). This is `F11`'s filter envelope.
3. `TARGET` **Acid snap:** Resonance `96` (75%), Env Amount `+54` (+85%), Filter Decay `33` (106 ms), Filter Sustain `0`. This is `F03`'s filter.
4. `TARGET` **Inverted dip:** Env Amount `-32` (−50%). The filter closes downward on each key.

#### Chapter 7: The LFO
*Start:* `F09` dry, LFO Depth `0`. *Allowed:* Destination (`LFO`), Wave (`SEL + LFO`), Rate (`KNOB 4`), Depth (`SEL + KNOB 4`), Cutoff (`KNOB 1`).
1. `TARGET` **Vibrato:** Dest `Pitch`, Rate `96` (5.5 Hz), Depth `15` (12%).
2. `TARGET` **Auto-wah:** Dest `Cutoff`, Cutoff `68` (810 Hz), Depth `64` (50%).
3. `TARGET` **Sample & hold:** Wave `S&H`. The filter steps randomly.

#### Chapter 8: Patch Design Challenge (every control)
Each challenge starts from `F01` and is scored like the Ear Trainer (section 4.3) against a factory patch with FX masked out. Pass at ≥ 85%, checked when you press OCT+. PLAY/STOP plays the target.
1. `CHALLENGE` 🎧 **80s Sub Bass → `F02`:** Triangle + Sub (level 105), Mono with a touch of glide, LPF 24 dB at 380 Hz, Filter Env +55% with a fast decay, short amp decay with low sustain.
2. `CHALLENGE` **Detuned String Pad → `F09`:** two saws +18 c at 50/50, LPF 12 dB at 1.1 kHz, slow attack (~730 ms) and release (~1.1 s), LFO on Cutoff at 1 Hz.
3. `CHALLENGE` **Sync Lead → `F05`:** Sync, Mod Depth 90, OSC 2 +7, Mono with glide, LPF 24 dB at 2.4 kHz with 40% resonance, Filter Env +60%.

#### Chapter 9: Delay (FX Focus)
*Start:* `F15` with Delay Mix `0` and Reverb Mix `0`. *Allowed:* Delay Time (Focus KNOB 1), Delay Mix/FB (Focus KNOB 2).
1. `FOCUS` **Open FX Focus:** `SEL + FX`.
2. `TARGET` **Slapback:** Delay Time `29` (111 ms), Mix/FB `64` (30%).
3. `TARGET` **Rhythmic cascade:** Delay Time `72` (216 ms), Mix/FB `72` (34%). This is `F15`'s delay. Play short notes and hear the repeats bounce left–right.
4. `COMPARE` **Dry vs wet:** press FX to hear the dry pluck (A), again for the echo (B).

#### Chapter 10: Chorus & Reverb (FX Focus)
*Start:* `F09` with Reverb Mix `0`, Delay Mix `0`, Chorus Off, FX Focus open. *Allowed:* Reverb Size (KNOB 3), Reverb Mix (KNOB 4), Chorus (`SEL + KNOB 1`), Delay Mix/FB (KNOB 2).
1. `TARGET` **Studio room:** Reverb Size `32` (25%), Reverb Mix `42` (20%).
2. `TARGET` **Warm hall:** Reverb Size `94` (74%), Reverb Mix `96` (45%). This is `F09`'s reverb. Hold a chord.
3. `TARGET` **Chorus width:** Chorus `I` (`SEL + KNOB 1`). Try `II` too; `F09` uses I.
4. `OBSERVE` **Your signature patch:** add some delay (try Mix/FB ~`53`, 25%), then SAVE it to a U-slot from Free Synth mode.

---

### 4. Ear Trainer (Learning Hub > Ear Trainer)

#### 4.1 Tiers
| Tier | Parameters scored | Target source |
| :--- | :--- | :--- |
| 1 Single module | one of: OSC 1 Wave, Cutoff, or Amp A+R | `F01` with that one parameter drawn from a musical set |
| 2 Two modules | Detune + Semitone + Resonance, or Amp ADSR + Filter ADSR + Env Amount | `F01`/`F09` with drawn values |
| 3 Full patch | every sound parameter, FX included | a random F-patch |

Drawn values come from **musical sets**, not uniform random bytes:
* waves: the four named positions;
* cutoff: 200 Hz – 5 kHz in third-octave steps;
* times: 5 ms / 30 ms / 150 ms / 600 ms / 2 s;
* detune: 0 / ±7 / ±15 c;
* semitones: the detents.

#### 4.2 Workflow
1. The scope and spectrum are hidden behind the **lock card**, which shows the attempt (`1/3`), the last score and the tier.
2. **PLAY/STOP** plays a 2 s phrase on the **target**, then the same phrase on **your patch**. The two sounds are played one after the other, never at once, so voices are never shared.
3. Edit with the normal knobs and Focus views. **OCT+** checks the match (SELECT has no push switch).
4. **≥ 85%:** a star, and the side-by-side waveform comparison unlocks. After 3 attempts, the target's values are shown.

#### 4.3 Scoring (also used by Chapter 8)
score = 100 × (1 − Σ wᵢ·dᵢ / Σ wᵢ), over the tier's parameters:
* **Continuous:** dᵢ = |yours − target| / 127, capped at 1. Cutoff and times are measured on their byte (already log/cubic), so the distance follows what is heard.
* **Discrete:** dᵢ = 0 or 1.
* **Weights:** wave / mode / filter type 3; cutoff, resonance, env amount 2; times, detune, LFO, FX 1.
* Parameters a patch doesn't use (Mod Depth in Mix mode, LFO with depth 0, delay with mix 0) are left out of both sums.
