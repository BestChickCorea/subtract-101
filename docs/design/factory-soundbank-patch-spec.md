# Subtract 101 — M-VAVE FM-1 Subtractive Synthesizer Firmware
## Factory Sound Bank & Patch Binary Format Specification (v2.4)

**v2.4:** 128 slots. 48 factory patches added (F17–F64: eight each of bass, lead, pad and keys, six plucks for the arpeggiator, ten drums and effects; table 4E), each levelled by measurement. Your slots grow to U01–U64, stored as two halves of 32 (two store objects, since one holds at most 60 patches). **SEL + SELECT** jumps to the other bank at the same number. Settings record version 4 renumbers a saved U slot (old 16–31 become 64–79). Backup version 2 carries both halves; a version 1 backup still restores U01–U16. F01–F16 and every lesson are unchanged.

**v2.3:** the cross-reference (section 5) follows Curriculum v3.0. The four glides are audible and musical. On the cubic glide curve the earlier bytes (15, 38, 28, 22) gave
1–13 ms, too short to hear; now F02 `57` (45 ms, a subtle slide), F03 `63` (61 ms, a 303's slide), F05 `70` (84 ms),
F07 `79` (120 ms, an expressive portamento). Glide sounds only between overlapping notes in these mono patches.

**v2.2:** `master_gain` is a level trim in dB, and the factory bank is levelled (section 4D). Modulation ranges and envelope shapes are defined (section 3), as implemented in `app/dsp/`.

**v2.1:** navigation follows the restored control layout (SELECT browses; SAVE flow; SEL + SAVE = Init).

**v2.0:**
* Envelope times use one curve (1 ms – 6 s); the factory bytes are recomputed so every patch keeps its original times.
* LFO bytes are recomputed on the documented log curve, so they give the Hz the table always intended.
* The delay macro is wet 0–60% (what the table already assumed).
* `chorus_enable` becomes `chorus_mode` (Off / I / II).
* Filter slope, keytrack and drive are now set for every patch.
* Storage follows the fm1-dev wiki's flash map.
* Struct comments are fixed. The size stays 64 bytes and `version` becomes 2.

---

### 1. Storage Architecture
* **128 patch slots (v2.4; 32 before):**
  * **`F01–F64`:** `const` rows in the app image (F17–F64 in table 4E).
  * **`U01–U64`:** two store objects of 32 patches (2,048 bytes each): `OBJ_USER` (U01–U32) and `OBJ_USER2` at `0xD4000` (U33–U64). Saving rewrites only the half that holds the slot. An older 1,024-byte `OBJ_USER` (U01–U16) still loads; slots it does not hold read as INIT SAW. Each object is one record in **A/B sectors** (`0xD0000` / `0xD1000`, `0xD4000` / `0xD5000`). A 32-byte header (magic, owner tag `FM1S`, sequence number, length, CRC-32) is written **last**. On load the valid copy with the higher sequence wins, so a save cut off by power loss leaves the previous bank in charge.
* **Validation:** every record and every patch is checked (magic, version, CRC16). Anything that fails is replaced by `F01`. Other firmwares may have left data in these sectors.
* **Navigation:** `SELECT` scrolls `F01–F64` then `U01–U64`; **`SEL + SELECT`** jumps to the other bank at the same number (F12 ↔ U12). **SAVE:** SELECT picks the U-slot, KNOB 1/2 edit the name, SAVE again stores, HOME cancels. **`SEL + SAVE`** puts `F01 (INIT SAW)` in the edit buffer without writing flash.

---

### 2. C Struct Layout (`Patch_t` — 64 Bytes)

```c
#include <stdint.h>

#define PATCH_MAGIC         0x464D3153UL  // "FM1S"
#define PATCH_FORMAT_VER    2
#define PATCH_NAME_LEN      12

typedef enum { OSC_MODE_MIX = 0, OSC_MODE_SYNC = 1, OSC_MODE_XFM = 2, OSC_MODE_SUB = 3 } OscInteractMode_t;
typedef enum { OSC2_WAVE_SINE = 0, OSC2_WAVE_TRI = 1, OSC2_WAVE_SAW = 2, OSC2_WAVE_SQR = 3, OSC2_WAVE_NOISE = 4 } Osc2Wave_t;
typedef enum { FILTER_LPF = 0, FILTER_BPF = 1, FILTER_HPF = 2 } FilterMode_t;           // slope: filter_slope
typedef enum { LFO_DEST_PITCH = 0, LFO_DEST_CUTOFF = 1, LFO_DEST_SHAPE = 2 } LfoDest_t; // SHAPE: OSC1 morph / sync / FM index
typedef enum { LFO_WAVE_SINE = 0, LFO_WAVE_TRI = 1, LFO_WAVE_SQR = 2, LFO_WAVE_SH = 3 } LfoWave_t;
typedef enum { CHORUS_OFF = 0, CHORUS_I = 1, CHORUS_II = 2 } ChorusMode_t;

typedef struct __attribute__((packed)) {
    // --- Header (18 bytes) ---
    uint32_t magic;               // "FM1S"
    uint8_t  version;             // 2
    uint8_t  category;            // 0 Util, 1 Bass, 2 Lead, 3 Pad, 4 Keys, 5 Arp, 6 FX
    char     name[PATCH_NAME_LEN];// null-padded ASCII, max 11 chars + '\0'

    // --- Oscillators (8 bytes) ---
    uint8_t  osc1_morph;          // 0..127 (0 Sine, 42 Tri, 85 Saw, 127 Square)
    uint8_t  osc_mix;             // 0..127 (0 = OSC1 only, 64 = 50/50 detent, 127 = OSC2 only)
    uint8_t  osc2_wave;           // Osc2Wave_t
    int8_t   osc2_semi;           // -24..+24 (detents at -12, -7, 0, +7, +12)
    int8_t   osc2_detune;         // -50..+50 cents
    uint8_t  osc_mode;            // OscInteractMode_t
    uint8_t  osc_mod_depth;       // 0..127: sync sweep / X-FM index / sub level
    uint8_t  sub_octave;          // 0 = -1 oct, 1 = -2 oct

    // --- Filter (6 bytes) ---
    uint8_t  filter_mode;         // FilterMode_t
    uint8_t  filter_cutoff;       // 0..127: 20 * 1000^(v/127) Hz
    uint8_t  filter_res;          // 0..127: 0..100 %
    int8_t   filter_env_amt;      // -64..+63: -100..+100 %
    uint8_t  filter_keytrack;     // 0..127: 0..100 % (100 % = cutoff follows pitch 1:1)
    uint8_t  filter_drive;        // 0..127: pre-filter soft saturation, gain 1..8x

    // --- Envelopes (8 bytes): A, D, R on the time curve; S 0..127 = 0..100 % ---
    uint8_t  amp_attack, amp_decay, amp_sustain, amp_release;
    uint8_t  flt_attack, flt_decay, flt_sustain, flt_release;

    // --- LFO (4 bytes) ---
    uint8_t  lfo_wave;            // LfoWave_t
    uint8_t  lfo_dest;            // LfoDest_t
    uint8_t  lfo_rate;            // 0..127: 0.1 * 200^(v/127) Hz (0.1..20 Hz)
    uint8_t  lfo_depth;           // 0..127: 0..100 %

    // --- Voice & Space FX (8 bytes) ---
    uint8_t  voice_mono;          // 0 = 6-voice poly, 1 = mono legato
    uint8_t  glide_time;          // 0..127: 0..500 ms (works in poly and mono)
    uint8_t  delay_time;          // 0..127: 40 + v*310/127 ms
    uint8_t  delay_mix_fb;        // 0..127: wet 0..60 %, feedback 0..65 %
    uint8_t  reverb_size;         // 0..127: Small Room .. Warm Hall
    uint8_t  reverb_mix;          // 0..127: wet 0..60 %
    uint8_t  chorus_mode;         // ChorusMode_t (v1 files: 0/1 read as Off/I)
    uint8_t  master_gain;         // level trim: (v - 100) / 2 dB; 100 = 0 dB (-50 .. +13.5 dB)

    // --- Extension & Integrity (12 bytes) ---
    uint8_t  filter_slope;        // 0 = 12 dB, 1 = 24 dB (LPF only; BPF/HPF always 12 dB)
    uint8_t  reserved[9];         // zero
    uint16_t crc16;               // CRC-16/CCITT-FALSE over bytes 0..61 (hardware CRC16 block)
} Patch_t;

_Static_assert(sizeof(Patch_t) == 64, "Patch_t must be exactly 64 bytes");
```

**Reading v1 patches:** `version == 1` → `filter_slope = 1` for LPF, and the envelope and LFO bytes are converted with the formulas in section 3.

---

### 3. Parameter Scaling Curves
* **OSC 1 morph:** `0` Sine, `42` Triangle, `85` Saw, `127` Square. Linear crossfade between neighbours.
* **Filter cutoff:** f = 20 × 1000^(v/127) Hz (`42` → 196 Hz, `64` → 650 Hz, `85` → 2.05 kHz, `127` → 20 kHz). With keytrack, cutoff is offset by (note − 60) × keytrack semitones.
* **Envelope times (A, D, R; one curve):** t = 1 + 5999 × (v/127)³ ms, which gives 1 ms – 6 s.
  * Fine steps in the 1–150 ms pluck zone: `21` → 28 ms, `47` → 305 ms, `59` → 602 ms, `67` → 882 ms, `88` → 2.0 s.
  * The FPU computes it once per control step (32 frames) and ramps across the step.
  * v1 → v2 conversion: v₂ = round(127 × ((t₁ − 1)/5999)^(1/3)), with t₁ = 1 + 3999 × (v₁/127)³.
* **LFO rate:** f = 0.1 × 200^(v/127) Hz. Each step is 4.3%, even across the range (`55` → 1.0 Hz, `76` → 2.4 Hz, `96` → 5.5 Hz, `127` → 20 Hz).
* **Delay time:** 40 + v × 310 / 127 ms (`29` → 111 ms, `72` → 216 ms).
* **Delay Mix/FB macro:** wet = 60% × v/127, feedback = 65% × v/127.
* **Reverb mix:** 60% × v/127.
* **Glide:** 0–500 ms, cubic like the envelopes; exponential in pitch (99 % of the way in the glide time).
* **Envelope shapes:** attack is linear from the current level (no click on a retrigger); decay and release are exponential, reaching 99 % of the way in the stated time. A voice ends at −80 dB.
* **Level trim (`master_gain`):** (v − 100) / 2 dB. After it, a soft limit: linear to 0.75 of full scale, then a tanh knee to 1.0.

**Modulation ranges (at 100 %):**

| Control | Range |
| :--- | :--- |
| Filter Env Amount | ±6 octaves of cutoff |
| Keytrack | (note − 60) × keytrack semitones of cutoff (100 % = 1:1) |
| LFO → Pitch | ±2 semitones |
| LFO → Cutoff | ±3 octaves |
| LFO → Shape | Mix/Sub: pulse width 50 % ± 45 %; Sync: ± half the sweep range; X-FM: ± half the index range |
| Mod Depth, Sync | OSC 2 up to +36 semitones above its own pitch |
| Mod Depth, X-FM | phase-modulation index up to 1 turn (2π rad) |
| Mod Depth, Sub | sub level 0–1 (square, −1 or −2 octaves) |
| Drive | gain 1–8× into tanh, normalized to unity peak |
| Resonance | SVF damping k = 2 − 1.97 × res (Q 0.5 → ~33); 24 dB = a plain stage, then the resonant stage |

---

### 4. Factory Sound Bank (`F01–F64`; tables A–D are F01–F16)

#### A. Oscillators & Voice (unchanged from v1.0)
| ID | Patch Name | Cat | OSC1 Morph | Mix | OSC2 Wave | Semi | Detune | Mode | Mod/Sub | Sub Oct | Voice | Glide |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **F01** | `INIT SAW` | Util | `85` Saw | `0` | Saw | `0` | `0` | Mix | `0` | −1 | Poly | `0` |
| **F02** | `SUB BASS 80` | Bass | `42` Tri | `20` | Saw | `-12` | `0` | Sub | `105` | −1 | Mono | `57` (45 ms) |
| **F03** | `ACID 303` | Bass | `127` Sqr | `0` | Saw | `0` | `0` | Mix | `0` | −1 | Mono | `63` (61 ms) |
| **F04** | `MOOG PLUCK` | Bass | `85` Saw | `64` | Saw | `0` | `+12` | Mix | `0` | −1 | Poly | `0` |
| **F05** | `SYNC LEAD` | Lead | `85` Saw | `80` | Saw | `+7` | `+5` | Sync | `90` | −1 | Mono | `70` (84 ms) |
| **F06** | `FIFTH STACK` | Lead | `85` Saw | `64` | Saw | `+7` | `+8` | Mix | `0` | −1 | Poly | `0` |
| **F07** | `SILK SINE` | Lead | `0` Sine | `45` | Tri | `0` | `+4` | Mix | `0` | −1 | Mono | `79` (120 ms) |
| **F08** | `PWM SOLINA` | Pad | `120` Pulse | `64` | Sqr | `0` | `+14` | Mix | `0` | −1 | Poly | `0` |
| **F09** | `WARM PAD` | Pad | `85` Saw | `64` | Saw | `0` | `+18` | Mix | `0` | −1 | Poly | `0` |
| **F10** | `GLASS CHOIR` | Pad | `0` Sine | `55` | Sine | `+12` | `+6` | X-FM | `48` | −1 | Poly | `0` |
| **F11** | `BRASS SWELL` | Keys | `85` Saw | `64` | Saw | `0` | `+10` | Mix | `0` | −1 | Poly | `0` |
| **F12** | `FM EP BELL` | Keys | `0` Sine | `50` | Sine | `+12` | `+3` | X-FM | `72` | −1 | Poly | `0` |
| **F13** | `POLY CLAV` | Keys | `118` Pulse | `58` | Saw | `0` | `0` | Mix | `0` | −1 | Poly | `0` |
| **F14** | `S&H STEPPER` | Arp | `127` Sqr | `35` | Saw | `-12` | `0` | Sub | `85` | −1 | Poly | `0` |
| **F15** | `ARP SPARKLE` | Arp | `42` Tri | `60` | Sine | `+12` | `+5` | Mix | `0` | −1 | Poly | `0` |
| **F16** | `WIND & SURF` | FX | `0` Sine | `127` | Noise | `0` | `0` | Mix | `0` | −1 | Poly | `0` |

#### B. Filter & Envelopes (v2 bytes; times identical to v1.0's intent)
| ID | Name | Filter | Slope | Cutoff | Res | Flt Env | Keytrack | Drive | Amp ADSR (A/D/S/R) | Filter ADSR (A/D/S/R) |
| :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- |
| **F01** | `INIT SAW` | `LPF` | 24 dB | `127` (20.0 kHz) | `0` (0%) | `+0` (+0%) | `64` (50%) | `0` | `2/17/127/13` (1 ms / 15 ms / 100% / 7 ms) | `2/17/127/13` (1 ms / 15 ms / 100% / 7 ms) |
| **F02** | `SUB BASS 80` | `LPF` | 24 dB | `54` (377 Hz) | `32` (25%) | `+35` (+55%) | `32` (25%) | `10` | `2/45/40/21` (1 ms / 268 ms / 31% / 28 ms) | `2/38/10/17` (1 ms / 162 ms / 8% / 15 ms) |
| **F03** | `ACID 303` | `LPF` | 24 dB | `48` (272 Hz) | `96` (76%) | `+54` (+84%) | `32` (25%) | `40` | `1/40/0/16` (1 ms / 188 ms / 0% / 13 ms) | `1/33/0/13` (1 ms / 106 ms / 0% / 7 ms) |
| **F04** | `MOOG PLUCK` | `LPF` | 24 dB | `56` (421 Hz) | `45` (35%) | `+42` (+66%) | `48` (38%) | `0` | `2/42/0/24` (1 ms / 218 ms / 0% / 41 ms) | `2/37/0/22` (1 ms / 149 ms / 0% / 32 ms) |
| **F05** | `SYNC LEAD` | `LPF` | 24 dB | `88` (2.4 kHz) | `50` (39%) | `+38` (+59%) | `96` (76%) | `30` | `7/26/115/28` (2 ms / 52 ms / 91% / 65 ms) | `16/48/40/31` (13 ms / 325 ms / 31% / 88 ms) |
| **F06** | `FIFTH STACK` | `LPF` | 12 dB | `86` (2.2 kHz) | `25` (20%) | `+20` (+31%) | `96` (76%) | `0` | `9/31/110/31` (3 ms / 88 ms / 87% / 88 ms) | `10/39/70/31` (4 ms / 175 ms / 55% / 88 ms) |
| **F07** | `SILK SINE` | `LPF` | 12 dB | `95` (3.5 kHz) | `10` (8%) | `+10` (+16%) | `96` (76%) | `0` | `22/35/115/39` (32 ms / 127 ms / 91% / 175 ms) | `26/44/80/39` (52 ms / 250 ms / 63% / 175 ms) |
| **F08** | `PWM SOLINA` | `LPF` | 12 dB | `78` (1.4 kHz) | `20` (16%) | `+15` (+23%) | `64` (50%) | `0` | `59/52/115/68` (602 ms / 413 ms / 91% / 922 ms) | `66/57/90/66` (843 ms / 543 ms / 71% / 843 ms) |
| **F09** | `WARM PAD` | `LPF` | 12 dB | `73` (1.1 kHz) | `28` (22%) | `+22` (+34%) | `64` (50%) | `0` | `63/57/118/72` (733 ms / 543 ms / 93% / 1.09 s) | `70/61/85/70` (1.01 s / 666 ms / 67% / 1.01 s) |
| **F10** | `GLASS CHOIR` | `BPF` | 12 dB | `76` (1.2 kHz) | `58` (46%) | `+18` (+28%) | `64` (50%) | `0` | `66/52/120/74` (843 ms / 413 ms / 94% / 1.19 s) | `72/66/95/74` (1.09 s / 843 ms / 75% / 1.19 s) |
| **F11** | `BRASS SWELL` | `LPF` | 24 dB | `58` (469 Hz) | `35` (28%) | `+46` (+72%) | `80` (63%) | `20` | `31/39/112/33` (88 ms / 175 ms / 88% / 106 ms) | `38/45/75/33` (162 ms / 268 ms / 59% / 106 ms) |
| **F12** | `FM EP BELL` | `LPF` | 12 dB | `92` (3.0 kHz) | `15` (12%) | `+28` (+44%) | `80` (63%) | `0` | `1/59/25/45` (1 ms / 602 ms / 20% / 268 ms) | `1/37/0/35` (1 ms / 149 ms / 0% / 127 ms) |
| **F13** | `POLY CLAV` | `HPF` | 12 dB | `44` (219 Hz) | `40` (31%) | `+36` (+56%) | `80` (63%) | `25` | `1/38/15/17` (1 ms / 162 ms / 12% / 15 ms) | `1/31/0/16` (1 ms / 88 ms / 0% / 13 ms) |
| **F14** | `S&H STEPPER` | `LPF` | 24 dB | `66` (725 Hz) | `78` (61%) | `+24` (+38%) | `48` (38%) | `0` | `3/33/95/23` (1 ms / 106 ms / 75% / 37 ms) | `3/30/30/21` (1 ms / 80 ms / 24% / 28 ms) |
| **F15** | `ARP SPARKLE` | `LPF` | 12 dB | `82` (1.7 kHz) | `30` (24%) | `+38` (+59%) | `80` (63%) | `0` | `1/37/0/28` (1 ms / 149 ms / 0% / 65 ms) | `1/31/0/26` (1 ms / 88 ms / 0% / 52 ms) |
| **F16** | `WIND & SURF` | `BPF` | 12 dB | `62` (583 Hz) | `88` (69%) | `+0` (+0%) | `0` (0%) | `0` | `74/70/120/83` (1.19 s / 1.01 s / 94% / 1.68 s) | `74/70/120/83` (1.19 s / 1.01 s / 94% / 1.68 s) |

#### C. LFO & Space FX (LFO bytes recomputed; Delay Mix % on the 0–60% macro)
| ID | Name | LFO Wave | Dest | LFO Rate | Depth | Delay Time | Delay Mix/FB | Rev Size | Rev Mix | Chorus |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **F01** | `INIT SAW` | Sine | Pitch | `94` (5.0 Hz) | `0` | `64` (196 ms) | `0` (0%) | `40` | `0` (0%) | Off |
| **F02** | `SUB BASS 80` | Sine | Pitch | `85` (3.5 Hz) | `0` | `40` (138 ms) | `0` (0%) | `28` | `20` (9%) | Off |
| **F03** | `ACID 303` | Tri | Cutoff | `80` (2.8 Hz) | `12` | `48` (157 ms) | `32` (15%) | `25` | `15` (7%) | Off |
| **F04** | `MOOG PLUCK` | Sine | Pitch | `91` (4.5 Hz) | `0` | `78` (230 ms) | `54` (26%) | `45` | `30` (14%) | Off |
| **F05** | `SYNC LEAD` | Sine | Pitch | `97` (5.7 Hz) | `16` | `86` (250 ms) | `64` (30%) | `55` | `40` (19%) | Off |
| **F06** | `FIFTH STACK` | Sine | Pitch | `96` (5.5 Hz) | `12` | `74` (221 ms) | `48` (23%) | `60` | `45` (21%) | I |
| **F07** | `SILK SINE` | Sine | Pitch | `95` (5.3 Hz) | `18` | `82` (240 ms) | `42` (20%) | `72` | `68` (32%) | Off |
| **F08** | `PWM SOLINA` | Tri | Shape | `66` (1.6 Hz) | `45` | `64` (196 ms) | `25` (12%) | `88` | `88` (42%) | II |
| **F09** | `WARM PAD` | Sine | Cutoff | `55` (1.0 Hz) | `24` | `92` (265 ms) | `38` (18%) | `94` | `96` (45%) | I |
| **F10** | `GLASS CHOIR` | Sine | Shape | `61` (1.3 Hz) | `20` | `98` (279 ms) | `46` (22%) | `105` | `108` (51%) | II |
| **F11** | `BRASS SWELL` | Sine | Pitch | `93` (4.8 Hz) | `10` | `52` (167 ms) | `20` (9%) | `48` | `48` (23%) | Off |
| **F12** | `FM EP BELL` | Tri | Pitch | `90` (4.3 Hz) | `8` | `76` (226 ms) | `52` (25%) | `64` | `58` (27%) | I |
| **F13** | `POLY CLAV` | Tri | Shape | `83` (3.2 Hz) | `15` | `28` (108 ms) | `36` (17%) | `30` | `28` (13%) | Off |
| **F14** | `S&H STEPPER` | S&H | Cutoff | `103` (7.4 Hz) | `68` | `84` (245 ms) | `76` (36%) | `50` | `42` (20%) | Off |
| **F15** | `ARP SPARKLE` | Sine | Cutoff | `76` (2.4 Hz) | `18` | `72` (216 ms) | `72` (34%) | `68` | `62` (29%) | Off |
| **F16** | `WIND & SURF` | Tri | Cutoff | `30` (0.35 Hz) | `75` | `110` (308 ms) | `58` (27%) | `118` | `118` (56%) | II |

#### D. Levels (`master_gain`)
Measured by the release-pass method (loudest 100 ms of the first 1.5 s, after a 100 Hz high-pass, on a C-major triad at C4; mono patches play a short line). Each trim brings its patch to −18 dB ± 0.2. The test suite holds it to ± 1 dB.

| F01 | F02 | F03 | F04 | F05 | F06 | F07 | F08 | F09 | F10 | F11 | F12 | F13 | F14 | F15 | F16 |
| :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- | :-- |
| 92 | 107 | 107 | 108 | 100 | 100 | 104 | 91 | 98 | 111 | 93 | 103 | 109 | 86 | 114 | 121 |

Re-check by ear on the unit (headphones and speaker) in the release pass.

#### E. F17–F64 (v2.4), every byte

Fields in the order of `factory_row_t`. Level is the loudness byte, set by measurement so each patch plays at −18 dB ±1 like F01–F16.

| ID | Name | Cat | Morph Mix W2 Semi Det Mode Mod Sub | Filt Cut Res Env KT Drv 24dB | Amp A D S R | Flt A D S R | LFO Wave Dest Rate Depth | Mono Glide | Dly T Mix · Rev Size Mix · Chorus | Level |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| F17 | REESE BASS | BASS | 85 64 SAW 0 25 MIX 0 0 | LPF 62 20 10 32 30 1 | 1 40 110 20 | 2 40 90 20 | SINE CUTOFF 40 10 | 1 40 | 40 0 · 30 10 · OFF | 102 |
| F18 | FM BASS | BASS | 0 0 SINE 0 0 XFM 60 0 | LPF 80 0 20 48 0 0 | 1 45 60 18 | 1 38 0 18 | SINE PITCH 90 0 | 1 30 | 40 0 · 30 0 · OFF | 103 |
| F19 | PICK BASS | BASS | 85 30 SQR -12 0 MIX 0 0 | LPF 50 35 40 48 10 1 | 1 42 30 20 | 1 32 0 18 | SINE PITCH 90 0 | 0 0 | 40 0 · 30 0 · OFF | 104 |
| F20 | DEEP SUB | BASS | 0 0 SAW 0 0 SUB 90 0 | LPF 40 0 0 32 0 1 | 4 40 120 22 | 2 40 100 20 | SINE PITCH 90 0 | 1 20 | 40 0 · 30 0 · OFF | 109 |
| F21 | GROWL BASS | BASS | 127 64 SAW -12 6 MIX 0 0 | LPF 52 70 20 32 80 1 | 1 40 115 18 | 1 40 80 18 | SINE CUTOFF 80 40 | 1 30 | 40 0 · 30 0 · OFF | 96 |
| F22 | ROUND BASS | BASS | 42 0 SAW 0 0 SUB 70 0 | LPF 60 15 25 40 0 1 | 1 48 70 24 | 1 40 20 20 | SINE PITCH 90 0 | 0 0 | 40 0 · 30 0 · OFF | 92 |
| F23 | ACID SQUARE | BASS | 127 0 SAW 0 0 MIX 0 0 | LPF 44 105 58 32 50 1 | 1 40 100 12 | 1 30 0 12 | TRI CUTOFF 80 0 | 1 60 | 60 30 · 30 0 · OFF | 88 |
| F24 | DUB BASS | BASS | 0 40 TRI -12 0 MIX 0 0 | LPF 46 30 15 32 20 1 | 6 50 100 40 | 4 50 80 40 | TRI CUTOFF 50 20 | 1 20 | 90 40 · 50 30 · OFF | 103 |
| F25 | SQUARE LEAD | LEAD | 127 30 SQR 12 4 MIX 0 0 | LPF 86 25 20 80 0 0 | 2 30 110 28 | 2 35 80 28 | SINE PITCH 95 14 | 1 70 | 70 40 · 50 30 · OFF | 100 |
| F26 | CHIP LEAD | LEAD | 127 0 SQR 0 0 MIX 0 0 | LPF 127 0 0 64 0 0 | 1 20 127 8 | 1 20 127 8 | SINE PITCH 110 18 | 1 0 | 40 0 · 30 0 · OFF | 94 |
| F27 | SAW LEAD | LEAD | 85 64 SAW 0 12 MIX 0 0 | LPF 92 35 25 80 30 1 | 2 30 110 30 | 2 40 70 30 | SINE PITCH 96 12 | 1 45 | 72 45 · 50 40 · I | 97 |
| F28 | WHISTLE | LEAD | 0 0 SINE 0 0 MIX 0 0 | LPF 110 0 0 64 0 0 | 18 30 120 34 | 2 30 120 30 | SINE PITCH 98 20 | 1 80 | 40 0 · 80 60 · OFF | 100 |
| F29 | HOLLOW LEAD | LEAD | 42 40 SQR 12 0 MIX 0 0 | LPF 92 25 0 96 0 0 | 6 30 110 32 | 6 30 110 32 | TRI PITCH 94 12 | 1 55 | 50 40 · 60 45 · OFF | 108 |
| F30 | SCREAMER | LEAD | 85 90 SAW 12 0 SYNC 100 0 | LPF 95 60 30 80 90 1 | 2 30 115 25 | 2 40 80 25 | SINE SHAPE 70 40 | 1 50 | 72 50 · 40 25 · OFF | 96 |
| F31 | BRASS LEAD | LEAD | 85 64 SAW 0 6 MIX 0 0 | LPF 60 20 45 80 10 1 | 18 35 115 30 | 30 40 70 30 | SINE PITCH 93 8 | 1 30 | 40 0 · 50 30 · OFF | 103 |
| F32 | FLUTE | LEAD | 42 18 NOISE 0 0 MIX 0 0 | LPF 88 10 10 96 0 0 | 22 30 110 30 | 22 30 90 30 | SINE PITCH 92 10 | 1 25 | 40 0 · 70 50 · OFF | 108 |
| F33 | STRING MACH | PAD | 85 64 SAW 0 14 MIX 0 0 | LPF 82 5 0 64 0 0 | 50 50 115 66 | 50 50 115 66 | TRI SHAPE 60 20 | 0 0 | 40 0 · 90 80 · II | 100 |
| F34 | SWEEP PAD | PAD | 85 64 SQR 0 10 MIX 0 0 | LPF 40 60 50 48 0 1 | 60 60 118 80 | 88 88 70 80 | SINE CUTOFF 40 20 | 0 0 | 40 0 · 100 90 · I | 95 |
| F35 | DARK DRONE | PAD | 85 64 SAW -12 8 MIX 0 0 | LPF 44 50 0 32 20 1 | 60 60 127 100 | 60 60 127 100 | SINE CUTOFF 25 40 | 0 0 | 110 60 · 120 110 · II | 96 |
| F36 | VOX PAD | PAD | 85 64 SAW 0 10 MIX 0 0 | BPF 70 70 0 64 0 0 | 50 60 118 70 | 50 60 118 70 | TRI CUTOFF 45 25 | 0 0 | 40 0 · 90 80 · II | 107 |
| F37 | AIR PAD | PAD | 0 40 NOISE 0 0 MIX 0 0 | HPF 90 30 0 64 0 0 | 58 60 118 90 | 58 60 118 90 | SINE CUTOFF 30 30 | 0 0 | 40 0 · 120 120 · II | 117 |
| F38 | SHIMMER PAD | PAD | 42 50 SINE 12 0 XFM 30 0 | LPF 95 0 0 64 0 0 | 60 60 118 90 | 60 60 118 90 | SINE SHAPE 60 30 | 0 0 | 100 70 · 115 110 · II | 94 |
| F39 | GLASS PAD | PAD | 0 50 SINE 12 0 XFM 40 0 | BPF 90 40 0 64 0 0 | 55 60 118 80 | 55 60 118 80 | SINE SHAPE 50 20 | 0 0 | 40 0 · 110 100 · II | 112 |
| F40 | CHOIR AAH | PAD | 85 64 SQR 0 8 MIX 0 0 | BPF 66 55 0 64 0 0 | 50 50 118 70 | 50 50 118 70 | SINE PITCH 90 6 | 0 0 | 40 0 · 100 90 · II | 102 |
| F41 | ORGAN | KEYS | 0 50 SINE 12 0 SUB 60 0 | LPF 110 0 0 64 0 0 | 1 20 127 9 | 1 20 127 9 | SINE PITCH 100 6 | 0 0 | 40 0 · 50 30 · II | 89 |
| F42 | PERC ORGAN | KEYS | 0 50 SINE 12 0 MIX 0 0 | LPF 70 10 40 80 0 0 | 1 30 110 10 | 1 35 0 10 | SINE PITCH 100 0 | 0 0 | 40 0 · 50 30 · I | 100 |
| F43 | MARIMBA | KEYS | 0 40 TRI 12 0 MIX 0 0 | LPF 90 0 20 80 0 0 | 1 44 0 40 | 1 30 0 30 | SINE PITCH 90 0 | 0 0 | 40 0 · 50 30 · OFF | 107 |
| F44 | HARP PLUCK | KEYS | 42 30 SAW 12 0 MIX 0 0 | LPF 70 20 40 90 0 0 | 1 60 0 60 | 1 45 0 45 | SINE PITCH 90 0 | 0 0 | 60 30 · 80 60 · OFF | 103 |
| F45 | KALIMBA | KEYS | 0 50 SINE 12 0 XFM 35 0 | LPF 95 0 10 80 0 0 | 1 48 0 48 | 1 40 0 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 60 40 · OFF | 103 |
| F46 | TOY PIANO | KEYS | 42 50 SINE 12 0 XFM 55 0 | LPF 100 0 0 80 0 0 | 1 42 0 40 | 1 40 0 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 40 30 · OFF | 113 |
| F47 | VIBES | KEYS | 0 30 SINE 12 0 MIX 0 0 | LPF 100 0 0 80 0 0 | 1 70 0 70 | 1 60 0 60 | SINE PITCH 85 4 | 0 0 | 40 0 · 80 60 · I | 97 |
| F48 | BELL TONES | KEYS | 0 50 SINE 12 7 XFM 90 0 | LPF 110 0 0 80 0 0 | 1 80 0 80 | 1 70 0 70 | SINE PITCH 90 0 | 0 0 | 40 0 · 100 80 · OFF | 97 |
| F49 | PLUCK SEQ | ARP | 85 0 SAW 0 0 MIX 0 0 | LPF 48 60 50 64 0 1 | 1 40 0 30 | 1 36 0 30 | SINE PITCH 90 0 | 0 0 | 72 60 · 50 30 · OFF | 108 |
| F50 | BLIP | ARP | 127 50 SQR 12 0 MIX 0 0 | LPF 90 0 0 64 0 0 | 1 22 0 20 | 1 22 0 20 | SINE PITCH 90 0 | 0 0 | 50 60 · 40 30 · OFF | 119 |
| F51 | FIFTH STAB | ARP | 85 64 SAW 7 6 MIX 0 0 | LPF 70 30 40 64 0 1 | 1 36 30 30 | 1 34 0 30 | SINE PITCH 90 0 | 0 0 | 40 0 · 70 50 · OFF | 111 |
| F52 | PIZZ | ARP | 85 40 TRI 12 0 MIX 0 0 | LPF 66 10 35 90 0 0 | 1 34 0 34 | 1 30 0 30 | SINE PITCH 90 0 | 0 0 | 40 0 · 70 60 · OFF | 120 |
| F53 | DIGI PLUCK | ARP | 127 60 SAW 12 0 SYNC 70 0 | LPF 80 30 30 64 0 0 | 1 38 0 36 | 1 32 0 30 | SINE PITCH 90 0 | 0 0 | 60 40 · 40 30 · OFF | 109 |
| F54 | BELL ARP | ARP | 0 50 SINE 12 0 XFM 70 0 | LPF 100 0 0 80 0 0 | 1 52 0 52 | 1 50 0 50 | SINE PITCH 90 0 | 0 0 | 72 60 · 80 60 · OFF | 105 |
| F55 | KICK BOOM | FX | 0 0 SINE 0 0 MIX 0 0 | LPF 50 0 0 0 10 1 | 1 38 0 30 | 1 30 0 30 | SINE PITCH 90 0 | 1 0 | 40 0 · 30 0 · OFF | 118 |
| F56 | SNARE | FX | 42 80 NOISE 0 0 MIX 0 0 | LPF 108 0 0 0 30 0 | 1 42 0 40 | 1 42 0 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 40 30 · OFF | 110 |
| F57 | HI-HAT | FX | 0 127 NOISE 0 0 MIX 0 0 | HPF 104 10 0 0 0 0 | 1 30 0 28 | 1 30 0 28 | SINE PITCH 90 0 | 0 0 | 40 0 · 30 0 · OFF | 117 |
| F58 | OPEN HAT | FX | 0 127 NOISE 0 0 MIX 0 0 | HPF 108 10 0 0 0 0 | 1 40 0 40 | 1 40 0 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 30 20 · OFF | 111 |
| F59 | CLAP | FX | 0 127 NOISE 0 0 MIX 0 0 | LPF 100 10 0 0 0 0 | 1 40 0 40 | 1 40 0 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 60 60 · OFF | 121 |
| F60 | RISER | FX | 0 127 NOISE 0 0 MIX 0 0 | BPF 50 70 63 0 0 0 | 55 60 127 40 | 80 60 127 40 | SINE PITCH 90 0 | 0 0 | 40 0 · 90 70 · OFF | 102 |
| F61 | LASER ZAP | FX | 127 50 SQR 12 0 XFM 120 0 | LPF 40 100 63 64 0 1 | 1 38 0 30 | 1 36 0 20 | SINE PITCH 90 0 | 1 0 | 40 60 · 40 30 · OFF | 113 |
| F62 | RAIN | FX | 0 127 NOISE 0 0 MIX 0 0 | BPF 100 30 0 0 0 0 | 60 60 127 80 | 60 60 127 80 | SH CUTOFF 115 80 | 0 0 | 40 0 · 110 100 · OFF | 99 |
| F63 | UFO | FX | 0 50 SINE 7 0 XFM 80 0 | LPF 100 0 0 64 0 0 | 30 60 127 80 | 30 60 127 80 | SINE SHAPE 85 120 | 0 0 | 90 70 · 110 90 · II | 94 |
| F64 | ALARM | FX | 127 0 SQR 0 0 MIX 0 0 | LPF 100 0 0 64 0 0 | 1 20 127 20 | 1 20 127 20 | SQR PITCH 90 127 | 1 0 | 40 0 · 30 0 · OFF | 94 |

---

### 5. Curriculum & Ear Trainer Cross-Reference
Lessons and the Ear Trainer reuse `factory_patches[16]`. They add no patch data of their own; each step stores only overrides.

| Where | Starts from / evaluates against |
| :--- | :--- |
| Ch. 0–8 | `F01` (Ch. 0: `F09`) with overrides; targets matched to `F02`, `F03`, `F05`–`F13`, `F16` (see the Curriculum) |
| Ch. 9 | `F01` with overrides; step 4 = `F14`'s S&H |
| Ch. 10 | `F09` dry; shape steps match `F08`, `F10` |
| Ch. 11 | `F07` set to Poly, glide 0 |
| Ch. 12 | starts `F15` dry; step 3 = `F15`'s delay |
| Ch. 13 | starts `F09` dry; `F09`'s reverb and chorus I, `F08`'s chorus II |
| Ch. 14 Challenges 1–5 | `F02`, `F09`, `F05`, `F14`, `F16`, FX masked |
| Ear Trainer Tier 3 | any F-patch, with FX |
