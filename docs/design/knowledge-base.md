# FM-1 Subtractive Firmware: Knowledge Base

This project's hardware and platform knowledge comes from the **fm1-dev wiki**. The design docs (`subtract-101tractive/`) cite it as **[wiki: Page]**.

## Sources
| Source | Where |
| :--- | :--- |
| fm1-dev wiki, repository | https://github.com/fm1-dev/wiki |
| fm1-dev wiki, site | https://fm1-dev.github.io/wiki/ |
| Teardown page | https://fm1-dev.github.io/wiki/Teardown.html (snapshot: `fm1-wiki/Teardown.md`) |
| Snapshot in this project | `fm1-wiki/` — all 33 pages at commit **`ee33d55` (2026-12-09)**, text only (photos and diagrams on the live site) |

* **Licence:** wiki text is CC BY-SA 4.0 (© the fm1-dev wiki contributors); its code sketches are CC0. Each snapshot page names its source.
* **Refreshing:** the wiki changes often. Before each build phase, compare the live wiki with the snapshot commit and refresh any changed pages. Then re-check the facts table below.

## Fact tags (the wiki's own)
| Tag | Meaning |
| :--- | :--- |
| **[HW]** | Measured or seen on a real unit |
| **[SDK]** | From JieLi's AC79 SDK; true for the chip family, not always checked on an FM-1 |
| **[RE]** | From reverse engineering of M-VAVE's stock firmware or tools |
| **[CODE]** | Used by working community firmware; works in practice, not formally measured |
| **[?]** | Reported, guessed or disputed; listed in Open Questions |

## Pages by build phase
| Phase | Pages |
| :--- | :--- |
| 0 Bring-up | Getting Started, Choosing a Base, FM1 Base, Boot Chain and Bootloaders, Clocks and Power, Recovery, Tools, Simulators and Emulators, Debugging |
| 1–2 Engine & FX | Programming Guide, Performance, Audio Output, Memory Map, Second Core |
| 3 Controls & patches | Controls, Pinout, Flash Storage, MIDI and USB |
| 4 Display | Display |
| 8 Release | Firmware Package Format, Update Protocol and Installers, Recovery |
| Hardware reference | Hardware Overview, **Teardown**, Pinout, Glossary, Open Questions |
| Not used by this design | Bluetooth and WiFi, SMK-25 mini, SMK-37, AI Skills |

## Facts this design depends on
If any of these change in the wiki, the named design doc needs a look.

| Fact | Value | Wiki page | Used in |
| :--- | :--- | :--- | :--- |
| Controls | MASTER pot + 7 relative encoders (no push), 14 buttons, 27 keys F3–G5 | Controls, Teardown | Master §3 |
| LEDs | One in every key and button, through the scan matrix | Controls, Teardown | Master §3F |
| Velocity | None on stock hardware; optional Velo mod | Controls | Master §2 |
| CPU | AC791N, 360 MHz under V15/m-bootloader (320 under V16), single-precision FPU; 64-bit multiply erratum at 360 MHz | Hardware Overview, Clocks and Power, Performance | Master §0, Eng. Notes §1 |
| Audio | 44,117.6 Hz, I2S halves of 128 frames, CS4344 DAC (U9) | Audio Output, Teardown | Master §0, §4 |
| Speaker | ~28 mm, almost no output below ~250 Hz; SL5316D amplifier (U4) | Teardown | Master §0, §6; Curriculum |
| Headphone path | U5 (unidentified, likely the headphone amplifier) | Teardown [?] | — |
| MIDI | USB in/out; TRS in only (Open Question 14) | MIDI and USB, Teardown | Master §2 |
| RAM | 512 KB window used by firmware; `.ram_text` for hot code | Memory Map | Master §7, Eng. Notes §4 |
| Flash | In the SoC package (no separate chip); Puya `856014` or UC25HQ80 `B36014`; an erase stops audio ~17 ms | Flash Storage, Teardown | Master §7, Patch Spec §1 |
| Flash map | Avoid `0xE0000–0xE4FFF`, `0xE6000`, `0xFA000–0xFBFFF`, `0xFF000+` | Flash Storage, Memory Map | Master §7 |
| Display | ST7789 240×240 SPI, no tearing line; newer panels need M-VAVE's set-up / 12 MHz | Display | Master §5 |
| Second core | Some units misread RAM; checked jobs with fallback; supplies raised first | Second Core, Clocks and Power | Eng. Notes §2 |
| Key scan | ~7.5% of core 0 at 10 kHz; 5 kHz frees ~4% | Controls, Performance | Eng. Notes §5 |
| Power-on keys | REC, PLAY, OCT−, OCT− + OCT+ belong to bootloaders/rescue | Recovery | Master §3G |
| SoC package | Most likely QFN-48 [?] | Teardown | — |
