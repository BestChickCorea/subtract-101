# Subtract 101

Subtract 101 turns the M-VAVE FM-1 into a classic two-oscillator subtractive synthesizer. It has a morphing
oscillator and a second one with sync, cross-FM and a sub, a resonant filter (24 and 12 dB low-pass, band-pass,
high-pass), two envelopes and an LFO, six voices or mono with glide, and chorus, ping-pong delay and reverb. Every
main control is one knob away, 64 factory patches show what it can do, and it talks to a screen reader.

![Subtract 101 on the FM-1's screen: F09 WARM PAD, its oscillator and filter settings on six cards, the scope below](img/screen-home.png "Subtract 101 on the FM-1's screen")

This is version {{VERSION}}. It is unofficial firmware, not made or endorsed by M-VAVE, and you install it at your
own risk. Back up your FM-1 with [M-Flasher](https://github.com/jvitkauskas/m-flasher) first. The install page can
put M-VAVE's own firmware back.

- [Try it in the browser](emu/). Play it right here, with sound. It runs the same code as the FM-1, so you don't
  need one.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB. It takes about a minute.
- In your DAW: Subtract 101 is also a VST3 and AU plugin, the same firmware with the FM-1 as its window. Download
  for [macOS]({{PLUGIN_MAC}}) (VST3, AU), [Windows]({{PLUGIN_WIN}}) (VST3) or [Linux]({{PLUGIN_LINUX}}) (VST3), and
  see the [Guide](manual/#plugin) to install it.
- [Back up](backup/) your U patches and settings to a file, and put them back.
- The [Guide](manual/) explains every knob and button, the screen, saving and MIDI.
- [Download {{PKG}}](firmware/{{PKG}}) to use the command-line installer: `python3 tools/fm1_install.py {{PKG}}`
  in fm1-base.
- The [Source](https://github.com/BestChickCorea/subtract-101) is under MPL-2.0. It's built on fm1-base and
  felucca-bsp, which come from Felucca by Leo Kuroshita, Hügelton Instruments.

M-VAVE and FM-1 are trademarks of their owners. Subtract 101 is not affiliated with M-VAVE.
