# Subtract 101 — M-VAVE FM-1 Subtractive Firmware
## Engineering Notes (v1.3)

The engineering rules for building this firmware on the FM-1: where code runs, how DSP is written, and what to measure.

**Sources and tags:**
* **[wiki: Page]** is a fact from the fm1-dev wiki. The project keeps a snapshot under `fm1-wiki/`; see `knowledge-base.md`.
* **[M]** is a figure measured on an FM-1 in the author's earlier firmware work. These are reference numbers, to be re-measured on this engine.
* Untagged lines are this project's own rules.

---

### 1. What the chip costs [M]
| Operation | Cycles |
| :--- | :--- |
| Float multiply-add (in a chain / four independent) | 5.1–5.3 / 4.9 (no overlap) |
| Integer multiply-add | 4.9 |
| 16-bit load from RAM | 7.0 (6.8 with the other core reading RAM: no contention) |
| Byte from flash, in cache / cache miss | 7.1 / over 255 |
| int16 → float → int16 | 17–19 |

**The FM-1 is limited by loads and stores, not arithmetic.** So:
* **Keep state in registers across a run of samples:** load filter and oscillator state once per run, loop, store once.
* **Mark buffers `restrict`,** so the compiler knows the output can't alias the settings.
* **Avoid per-sample int16↔float conversions** (~18 cycles a pair). A float delay line (about 123 KB for 350 ms stereo) fits in RAM and removes them. Phase 2 decides between float and 16-bit by measurement.
* **Single-precision float throughout** (C11, no library calls, no allocation). Never 32×32→64 integer multiplies on the audio path: at 360 MHz they hit the chip's erratum [wiki: Performance].

---

### 2. Cores: one core by default
**Budget estimate (to be replaced by measurement):**
* Per voice and sample: two PolyBLEP oscillators, a 24 dB ZDF filter, drive and VCA come to about 90 operations.
* FX per sample: chorus, ping-pong delay, and reverb at half rate come to about 200 operations, including the delay's conversions.
* At ~5 cycles an operation (§1), 6 voices + FX ≈ 3,700 cycles a sample, against ~8,160 available at 360 MHz / 44,117.6 Hz.
* **Worst case ≈ 45% of one core,** realistically 25–50%. The key scan adds 4–7.5% [wiki: Performance, Controls].

**First measurement (0.1-dev, x86 instructions under valgrind, `tests/engine/bench.c`):**

| Load | Instructions per frame |
| :--- | :--- |
| Idle | ~73 |
| 1 voice (SYNC LEAD: sync, 24 dB, drive) | ~250 |
| 6 voices | ~1,150 |
| 6 voices + chorus II, delay, reverb | ~1,750 |

At ~2 cycles an instruction on the FM-1 that is ~3,500 of ~8,160 cycles a frame: about 43 % of core 0, inside the estimate. The FX are ~600 instructions a frame, mostly the reverb's int16 conversions: the first thing to move to half rate or float if the device measures high. These are x86 counts; the device's load meter decides.

**On the FM-1 (0.1-dev, 2026-12-11):** F09 WARM PAD, six voices, chorus I, delay and reverb: **45%** on the load
meter. Under the 60% line, so **one core stays** (step 2 below is not needed).

**Plan:**
1. **Everything runs on core 0.** The firmware must sound complete on one core, because some units' core 1 misreads RAM [wiki: Second Core].
2. **Core 1 is used only if the Phase 1–2 load test shows the busiest case over ~60% of a half.** Then core 1 takes the **space FX of the previous half** as a checked job:
   * A self-contained stage with no per-voice state.
   * The cost is 2.9 ms of latency.
   * A half then costs the longer of the two cores' work, not their sum.
   * If it fails, the FX simply move back to core 0.

**Options weighed:**

| Option | Verdict |
| :--- | :--- |
| One core | **Default.** Simplest, works on every unit, no added latency |
| Core 1 runs the FX (previous half) | **First choice if needed:** one clean stage, harmless fallback |
| Core 1 renders half the voices (same half) | No added latency, but core 0 waits on core 1 every half, and a failure drops voices audibly. Only if FX offload isn't enough |
| Core 1 runs the UI (v1.5's plan) | **No.** The UI touches shared state, flash writes and display DMA. It would put every shared variable across cores and give the audio core no DSP headroom |

**If core 1 is used, these rules apply:**
* **Raise the supplies first:** VDC14 to 5 (1.50 V) and SYSVDD to 15 (1.38 V), a step at a time [wiki: Second Core, Clocks and Power].
* **Checked jobs** [wiki: Second Core]:
  * Each job has a descriptor and a check word.
  * The output is checked: finite, in range, on time.
  * Any failure retires core 1 until power-off, and the screen says so.
* **Idle loop:** 32 NOPs between mailbox polls. Re-read a word that looks wrong up to 3 times before calling it a misread [wiki: Second Core].
* **Stack sizing [M]:** an earlier build lost core 1 to a stack overflow. Inlining made one function's frame larger than core 1's whole stack.
  * Keep DSP loops as separate functions.
  * Measure the deepest path, and give core 1's stack at least 2× that.

---

### 3. Assembly or C
**Default: C.** The chip's zero-overhead hardware loop (`rep`) is the only assembly feature worth considering. What it does [M]:
* It holds at most **16 instruction words (32 bytes)**, with the count in a register.
* **Runs longer than 16 summed wrong,** so it only works in runs of ≤ 16.
* **It counts its register down.** Inline asm must declare the count as modified (`"+r"`). Declaring it unchanged made a second pass run with a zero count.

| Loop type | Result [M] |
| :--- | :--- |
| Short integer loop (load, load, add, store) | Faster: 14.5 → 10 cycles a sample |
| Float chain (pan, gain) | **Slower** under `rep` (33 vs 30 cycles). The FPU waits on each result, and C hides that by interleaving channels, which 32 bytes can't hold |
| Recursive filter | Doesn't fit, and each sample needs the one before |
| Unrolling two samples per pass, in C | Slower: the compiler spilled registers to the stack |

**Rule:** write assembly only when **all** of these hold:
1. The loop fits 16 words, its iterations are independent, and the data is integer or simple (copy, sum, clamp).
2. It is measured hot, and C is measured slower **on the FM-1.**
3. It is checked at boot against the C version, bit for bit, also with the key-scan interrupt nesting into it, and falls back to C if the check fails.

**Candidates here:** the 16-bit delay line's clamp/copy (if Phase 2 keeps it 16-bit), and the voice sum. **Not candidates:** SVF, envelopes, PolyBLEP. **Expect to ship pure C.**

---

### 4. Where code and data live
* **Hot DSP in RAM** (`.ram_text`): oscillators, filter, envelopes, LFO, voice sum, FX inner loops.
  * A wiki A/B test: 6–35% lower peaks and no dropouts with the DSP in SRAM, with the same arithmetic [wiki: Performance].
* **Cold code in flash,** called through a pointer: per-note setup, patch load, UI, lessons.
  * Code in the flash cache runs as fast as RAM, but **a miss costs over 255 cycles** [M]. Nothing per-sample may risk one.
* **Calls between flash and RAM** exceed a direct call's 23-bit reach. Inline small helpers into RAM code; cross with `FL_FAR` [wiki: Memory Map].
* **Tables read every sample go in RAM** (e.g. a sine table for OSC 1/2 and the LFO).

---

### 5. Doing less per sample
* **Control rate:** envelopes, LFO and smoothing once per 32-frame control step, with gains ramped across the step [wiki: Programming Guide].
* **Once per note, not per block:** the note-dependent part of the filter coefficients, the PolyBLEP increments, the mode switch. Re-run only when the patch is edited under a held note.
* **FX sleep:** when the FX input and output are silent for 4 blocks, skip them [M: idle load fell ~9×].
* **Key scan at 5 kHz:** the 10 kHz scan costs ~7.5% of core 0, and 5 kHz frees ~4%, at a small cost in latency and LED refresh [wiki: Controls, Performance].

---

### 6. Event timing: never split the block
MIDI notes and the lessons' reference phrases start on **control-step boundaries** (32 frames, ≤ 0.73 ms of jitter). The render always processes whole blocks.

Splitting a block at every event re-runs the setup for each piece. That made an earlier arpeggiator and sequencer stumble on a busy FM-1 [M].

---

### 7. Overload: handle it in the audio interrupt
* **Shed load inside the audio interrupt.** An overloaded interrupt starves the main loop, so voice-cutting that lives there never runs: notes stick and the watchdog fires [M].
  * Over 85% of a half: fade one voice [wiki: Performance].
  * 4 halves in a row over: hard silence, so keys, main loop and watchdog get through.
* **Recover slowly from the main loop:** one voice every 2 quiet seconds; FX back emptied after a quiet moment.
* **Shedding order:** voices first, FX last. A dry sound is more noticeable than one missing voice.
* **Measure with TIMER4** (24 MHz crystal): load = block time / block period [wiki: Performance]. The CPU cycle counter didn't run on the FM-1 [M].
* **Show the load:** an on-screen meter and a debug view with peak load, voices, cuts and core state.

---

### 8. Testing
* **Same C on the computer:**
  * Build the engine natively (and to WebAssembly for a browser preview).
  * Golden WAV renders must match **bit for bit** after every optimization.
  * valgrind instruction counts compare loop variants before trying them on the device.
* **On the FM-1:** a load test (idle, one note low and high, 6 voices in each oscillator mode, all FX) with the busiest screen showing [wiki: Performance].
* **Factory loudness:** loudest 100 ms of the first 1.5 s, after a 100 Hz high-pass, on a C-major triad at C4. Level every F-patch to one target.
* **Soak tests:** an hour per patch on both flash parts and both screen types, counting dropouts (and core-1 errors if it's used) [wiki: Second Core].
* **Emulator:** check the wiki's Simulators and Emulators page before Phase 0 for a host to run the firmware in.

---

### 9. Bugs to design out from day one
| Trap | Rule |
| :--- | :--- |
| A boot counter in reset-surviving RAM optimized by the compiler into a 1-byte flag, so power-on garbage read as "failed twice" [M] | `volatile` record, magic checked whole, anything else starts fresh |
| A flash ID check that accepts only one chip, so saving fails on other units [M; wiki: Flash Storage] | Accept any standard 1 MiB+ SPI NOR |
| New settings placed in "spare bytes" that moved between builds [M] | A layout number per settings version, plus an explicit migration |
| A message written past its buffer [M] | Size buffers from the longest message; assert in debug builds |
| A flash erase with interrupts off lets the audio DMA loop its last buffer, which buzzes [wiki: Flash Storage, Audio Output] | Zero the audio buffer before erasing; write only on user action |
| Wrong colours on newer panels at the fast SPI clock [wiki: Display] | The full M-VAVE panel set-up, plus the `Safe 12 MHz` setting |
| A power-on key combination stolen from a bootloader [wiki: Recovery] | Claim none |

---

### 10. First measurements (Phase 0–2)
1. Clock read-back (360 MHz) and supply levels.
2. One voice at C4 and C6: oscillators, filter 12 vs 24 dB, drive.
3. Six voices in each oscillator mode (Sync and X-FM are the expensive ones).
4. FX: delay with 16-bit vs float lines; reverb at half rate; chorus.
5. Peak load with View A (scope + spectrum) on screen.
6. **Decision:** if the busiest case is ≤ 60% of a half, ship on one core. If it's higher, add the core-1 FX job.
   First result: 45% (F09, six voices, FX; §2). Still to measure: six voices in Sync and X-FM, which cost more.
