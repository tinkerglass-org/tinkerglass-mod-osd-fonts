# Fonts and symbols in osd_fonts

The overlay presets (`assets/bf-*.dpf`, `assets/inav-*.dpf` in the bundle) are built from the
sources in `fonts/` by `make-presets.ts`: rescaled into the goggles' atlas cells
and code order, colour kept. The `.ofa` atlases of the goggles' own OSD text are built by
`gen_ofa.py` (rasterised or rescaled to the cap heights of the four stock OSD faces and stored as
8-bit coverage). The mod's own code is AGPL-3.0-or-later; the art keeps its licence.

| Files | Source | Licence |
|---|---|---|
| `fonts/betaflight/*.mcm` (`bf-*.dpf`) | `resources/osd/1/{betaflight,clarity,default,bold,digital,large,vision}.mcm` in [betaflight-configurator][bf], unchanged | GPL-3.0, `LICENSE-GPL3.txt` |
| `fonts/inav/36x54/` (`bf-inav.dpf`, `inav-*.dpf`) | `resources/osd/digital/default/36x54` in [inav-configurator][inav], unchanged | GPL-3.0, `LICENSE-GPL3.txt` |
| `goggles-inav.ofa` | INAV's digital OSD set, `resources/osd/digital/default/24x36` in [inav-configurator][inav] | GPL-3.0, `LICENSE-GPL3.txt` |
| `fonts/atkinson/*.png` (`*-atkinson.dpf`), `goggles-atkinson.ofa` | Atkinson Hyperlegible 1.006, Copyright 2020 Braille Institute of America, Inc.; the PNGs are its ASCII cells rasterised at the two cell sizes | SIL OFL 1.1, `OFL.txt` |

Neither configurator names an author for its individual fonts; the licence is the repository's.
The preferred form of the GPL art is in those two repositories at the linked commits, and the
files in `fonts/` are copied from them as they are.

Nothing of DJI's art is in these files: `dji` serves nothing (the overlay and the goggles' text
stay with the stock engine). A font you upload stays under its own licence.

[inav]: https://github.com/iNavFlight/inav-configurator/tree/95504dcea167685e2f9adb08f5f17d6ff1a7462f/resources/osd
[bf]: https://github.com/betaflight/betaflight-configurator/tree/6217355e08dec272de5c2fae43bae7427ca78377/resources/osd

## KISS Ultra extended / transparent OSD font

The four unchanged `fonts/kiss-ultra/font_ultra*.bin` files are by
**Alex Fedorov ([fedorcomander](https://github.com/fedorcomander))**, published
by **KISS Ultra / Ultra FCFC ([KissUltra](https://github.com/KissUltra))**.
They match the files added by the author's [upstream commit][ultra-source]
and the official `ULTRA_FONTS_B45.zip` archive byte for byte.

The upstream repository at that commit licenses these files under **GPL-3.0**;
no separate per-font licence or notice is present. The exact upstream licence
is included as [LICENSE-KISS-ULTRA.txt](LICENSE-KISS-ULTRA.txt), and author,
source and conversion details as
[NOTICE-KISS-ULTRA.txt](fonts/kiss-ultra/NOTICE-KISS-ULTRA.txt). Both notices
are included in the built mod. The generated `assets/kiss-ultra.dpf` keeps
the font's licence; the converter and mod code remain AGPL-3.0-or-later.

The sources are RGBA cells (256 per file): SD 36×54, HD 24×36, `_2` is the
second page. `kiss-ultra.ts` resizes and repacks them, preserving the authored
colour/alpha palette. Source hashes and the transport are documented in
[KISS Ultra](docs/kiss-ultra.md). No font pixels come from screenshots.

[ultra-source]: https://github.com/fpv-wtf/msp-osd/commit/c29bf4450a2da4c1ee7a6467efbe35ef414347d3
