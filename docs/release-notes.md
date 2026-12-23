<!-- The top of each release's notes (.github/workflows/release.yml). Fill it in before tagging: what was tested on
     a real FM-1, what was not, and what happens to saved patches and settings. GitHub's list of changes follows. -->

**Try it first in the browser, no FM-1 needed:** https://bestchickcorea.github.io/subtract-101/emu/ ·
**Install:** https://bestchickcorea.github.io/subtract-101/install/ (back up your FM-1 first) ·
**Guide:** https://bestchickcorea.github.io/subtract-101/manual/

### Files

- `subtract-101-VERSION.fwsc`: the firmware, for the installer page or M-Flasher.
- `subtract-101-VERSION-slowscreen.fwsc`: the same, with the newer FM-1s' screen (the FM-1 / M-VAVE logo under it)
  at M-VAVE's own slower clock. Only for a screen that shows noise or flickers with the usual package.
- `licences.zip`: the licences (Subtract 101, fm1-base and felucca-bsp: MPL-2.0; the three AC79 SDK files in the
  package: Apache-2.0). `compiler.txt`: the source commit and the compiler that built it. `SHA256SUMS`: each file's
  hash. Every package is built and attested on GitHub from this tag's source.

### Tested on an FM-1

- Unit: newer FM-1 (UC25HQ80 flash, `B36014`), newer screen.
- Installed from: stock V15 / the previous release / another firmware.
- Checked: cold start, restart, every key and knob, saving and a power cycle, the rescue key (REC at power-on), going
  back to stock.

### Not tested on an FM-1

- An FM-1 with the earlier flash (Puya, `856014`) or the earlier screen.
- (anything else not checked on the unit this time)

### Your saved patches and settings

- Kept: your patches (U01–U64), settings and lesson progress stay through an update.
- (say here if a release changes or resets anything saved)
