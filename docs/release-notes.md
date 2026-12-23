<!-- The top of each release's notes (.github/workflows/release.yml). Update it before each tag: what changed, what
     was tested on a real FM-1, what was not, and what happens to saved patches and settings. GitHub's list of changes
     follows. Written for v0.1.8-beta. -->

**Try it first in the browser, no FM-1 needed:** https://bestchickcorea.github.io/subtract-101/emu/ ·
**Install:** https://bestchickcorea.github.io/subtract-101/install/ (back up your FM-1 first) ·
**Guide:** https://bestchickcorea.github.io/subtract-101/manual/

### What's new since v0.1-beta7

- **Built with the open compiler.** The firmware is now built with Julius Vitkauskas's open pi32v2 LLVM
  (23.1.8-5) instead of JieLi's compiler. The sound and features are the same.
- **Smoother saving.** Settings and lesson progress are written only once nothing is playing, so a save never
  interrupts the sound. SAVE still stores a patch straight away.
- **More readable themes.** Gruvbox, Nord and Solarized each have one text colour made lighter, so all text in all
  six themes reaches 4.5:1 contrast (the WCAG AA standard).
- **A screen fix.** A long OSC 1 wave value with a lesson target no longer runs into the OSC 2 label.
- **Newer installers see this as an update.** From this release on, versions have three numbers (0.1.8). Every
  earlier beta was numbered 0.1 inside the firmware, so installers could not tell them apart.

### Files

- `subtract-101-0.1.8-beta.fwsc`: the firmware, for the installer page or M-Flasher.
- `subtract-101-0.1.8-beta-slowscreen.fwsc`: the same firmware, with the newer FM-1s' screen (the FM-1 / M-VAVE logo
  under it) run at M-VAVE's own slower clock. Use it only if the screen shows noise or flickers with the usual package.
- `licences.zip`: the licences (Subtract 101, fm1-base and felucca-bsp: MPL-2.0; the three AC79 SDK files in the
  package: Apache-2.0). `compiler.txt`: the source commit and the compiler that built it. `SHA256SUMS`: each file's
  hash. Every package is built and attested on GitHub from this tag's source.

### Tested on an FM-1

<!-- Fill this in after trying this build on your unit, before tagging. A checklist: installed over v0.1-beta7; cold
     start and restart; every key and knob; playing with the rhythm generator on; a patch saved and settings changed,
     then a power cycle; a lesson chapter finished, then a power cycle; the rescue key (REC at power-on); going back
     to stock V15. Name the unit (newer FM-1, UC25HQ80 flash `B36014`, newer screen). -->
- Not yet: this build has passed every computer-side test and build check, and has not been tried on an FM-1. Earlier
  betas were tried on a newer FM-1 (UC25HQ80 flash, `B36014`) with the newer screen.

### Not tested on an FM-1

- This build on any FM-1 (until the section above is filled in).
- An FM-1 with the earlier flash (Puya, `856014`) or the earlier screen.
- The slow-screen package (no unit here shows screen noise).

### Your saved patches and settings

- Kept. Your patches (U01–U64), settings and lesson progress stay through the update; backups from earlier betas
  restore as before.
- The Gruvbox, Nord and Solarized themes look slightly different (one lighter text colour each).
