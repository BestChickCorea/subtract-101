Subtract 101 {{VERSION}} - TEST BUILD (not published)

Try the emulator: open "Subtract 101 Emulator.html" in Chrome or Edge and click its screen.
Read "Subtract 101 Guide.html" for every control.
Both open from disk with a double-click: no internet, nothing to install.

This build has run in the host simulator and in the browser, not yet on an FM-1.
No installer page yet: the firmware package is built with the JieLi toolchain from the
source (python3 base/tools/build.py app), then installed with
python3 base/tools/fm1_install.py app/build/subtract-101.fwsc. Back up the FM-1 with M-Flasher first.

Things to try in the emulator
1. SELECT through the 16 factory patches (arrow keys) and play them (A to ' on the keyboard).
2. Shape a sound: KNOB 1 cutoff (1/2), KNOB 3 the envelope (5/6). Hold Shift (SEL) for
   the second jobs: filter type, envelope amount, decay/sustain, LFO depth.
3. Open a Focus: ENV (envelopes), SEL + FX (delay, reverb, chorus), SEQ (details). HOME leaves.
4. Press FX to compare your edit with the stored patch; SAVE (Enter), pick a U slot,
   SAVE again. Reload the page: your patch is still there.
5. "Speak the screen" reads every change aloud; the line under the panel shows it as text.
6. Connect a MIDI keyboard.

Built {{BUILD}}.
