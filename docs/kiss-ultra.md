# KISS Ultra

Choose **Settings → Display → Flight Controller → KISS Ultra** in the goggles.
This virtual profile enables the KISS font and selects INAV transport internally.
Choosing ordinary Betaflight or INAV disables KISS mode. The choice is saved.

The manual alternative is **Flight Controller → INAV** together with
`kiss_ultra=on` in this mod. INAV is required for the second page: the goggles'
Betaflight transport carries only eight bits per cell and loses the page bit.
The font remains KISS Ultra; INAV here selects the transport, not the artwork.
The FC must send native KISS extended codes, such as its DJI WTF dialect;
a BF-remapped DJI dialect needs the existing Betaflight font choices instead.

## Ultra B69 Visor canvas

For the FC's **Visor** dialect, choose **B69 Visor · 60×22** in this mod's
**FC canvas dialect** setting (`kiss_canvas=visor`), together with KISS Ultra
and Canvas Mode HD in the goggles. For DJI WTF O3, keep the default
`kiss_canvas=dji`.

Visor uses all 1320 cells and a 32×48 version of the HD BIN artwork. On a
1920×1080 display the grid occupies 1920×1056 pixels, centred vertically.
The mod captures raw DisplayPort writes before DJI's 53×20 clipping, retains
page bits per cell, and publishes them only at DRAW_SCREEN. EW work stays on
the UI thread. A separate child-item table avoids growing DJI's fixed
1060-entry array. Clearing/reconfiguring removes its children, and destroying
the view invalidates the lookup cache.

Host tests cover the bottom-right cell (59,21), all 1320 cells, mixed pages,
page-bit-only updates, blanking and view lifetime under ASan/UBSan. New items
are temporarily locked against EW garbage collection until attached to their
parent. On Goggles 3 / firmware 01.00.1600 with Ultra B69 Visor, raw capture,
the resized second FONT TEST page and return to the normal HUD were observed.
The normal HUD included right/bottom elements beyond the old 53×20 canvas.
Exhaustive filling of every cell on hardware and persistence across a power
cycle remain review checks.

## Both pages in one frame

Each BIN file contains 256 consecutive straight-alpha RGBA glyphs. `_2.bin`
is the second page: codes 0x100–0x1FF, alongside 0x000–0x0FF from the first.
Both pages are resident in the same atlas. A single menu row can mix either
page, including adjacent normal and transparent variants of the same glyph.

The second page contains independent artwork, including inverse glyphs and
opaque decorations. Its colour and alpha are preserved rather than replaced
with a uniform dimming effect. Blank code zero stays transparent, and a clear
or blank immediately removes the previous glyph. No blink/history heuristic
is used to infer a missing or transparent state.

MSP-OSD forms the code from a character byte and the low attribute bits:
`code = byte | ((attributes & 3) * 256)`. The default canvas uses DJI's packed
INAV rows. The optional Visor canvas captures raw writes before that packing
and clipping. Neither can recover a page bit already discarded by the FC or
video transmitter. Extending a BF atlas alone cannot recover it either.

## Font sources and conversion

The unchanged BIN files are by **Alex Fedorov (fedorcomander)**, published by
**KISS Ultra / Ultra FCFC**. They match the author's
[MSP-OSD commit](https://github.com/fpv-wtf/msp-osd/commit/c29bf4450a2da4c1ee7a6467efbe35ef414347d3)
and the official `ULTRA_FONTS_B45.zip` archive byte for byte. Licence and
attribution: [FONTS.md](../FONTS.md),
[GPL-3.0](../LICENSE-KISS-ULTRA.txt),
[font notice](../fonts/kiss-ultra/NOTICE-KISS-ULTRA.txt).
No font pixels are extracted from screenshots or substituted from another set.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `font_ultra.bin` | 1990656 | `4f0097cc25a904919f8f926feb953cd291b9f0e0777f2667441b54e7dd05dc5d` |
| `font_ultra_2.bin` | 1990656 | `469e6b7954958b50135e71f48bc115a7ae41a4aa9aad7828776ccd5936994c8d` |
| `font_ultra_hd.bin` | 884736 | `5c1d860a5bc41f3641ddda1855c82c6b8be986c74a83e2bba9aa66f95068589b` |
| `font_ultra_hd_2.bin` | 884736 | `50563bdee5401fbed44a22d6d022938b80eaac3c24d9c1eceaf9453d1d0a17a3` |

SD cells are 36×54; HD cells are 24×36. `kiss-ultra.ts` uses SD art for Auto
and HD art for HD, scales with nearest-neighbour sampling to retain the
original palette/alpha, and writes two 16×32 sheets through the existing DPF
encoder. `node make-presets.ts` produces `assets/kiss-ultra.dpf` with the other
presets. Its two streams use INAV atlas names and are shared between all four
BF/INAV resource descriptors without duplicating artwork.

The source uses conventional alpha (0 transparent, 255 opaque). Legacy
MSP-OSD inverts it only for its DJI framebuffer; Embedded Wizard expects
straight alpha, so the converter must not invert it. The existing C validator
checks both full sheets and their compressed streams before serving them.
Normal BF/INAV uploads still have to match their original atlas geometry.

## Native selector and live reload

The selector exposes virtual index 3 as KISS Ultra, but sends native INAV
value 2 to DJI. Only the FC type property's EW reference callbacks are wrapped;
non-menu users still see the native value. The menu reports KISS when INAV
is selected and the font profile is on. Normal BF/INAV selections save it off.

A worker saves `kiss_ultra` through the host-provided config path, takes the
same config-directory `.lock` as the platform writer, preserves unrelated
settings, and atomically replaces the file. No file I/O runs in an EW callback.
No firmware or system file is patched.

BF's bitmap view normally clips to ten rows. Only while stock `setConfig`
has loaded a KISS resource, matching font bounds are expanded to 32 rows.
The scope is restored on return. INAV already has 32-row geometry.

Stock configuration changes queue removal of every existing character item.
For a mod-triggered atlas reload, the last received rows are replayed after
that queued clear, so a static FC menu needs no new input to reappear. A
pending redraw is discarded if its view is destroyed.

## Validation

Host tests cover every source glyph and both DPF sheets, colour/alpha round
trips, a mixed-page menu through the preview renderer, and per-cell transitions
to blank. C tests exercise native selector translation, unrelated property
bindings, config preservation and size rejection, resource selection, scoped
bounds, queued redraw and a destroyed view. They also run under ASan/UBSan.
The Android arm64 library and Svelte panel have been built locally.

On Goggles 3 / firmware 01.00.1600, selecting INAV made the second page visible
in FONT TEST alongside normal header/row labels. The revised build was installed
and passed the platform health check. On-device selection of KISS Ultra was
checked to retain native INAV value 2; persistence across a restart remains a
review check.

### FONT TEST overflow fix

On Goggles 3 / firmware 01.00.1600 with Ultra B69, a full second FONT TEST
page exceeded DJI's 1024-byte protobuf push-buffer slot. Before the fix, the
received row buffer retained the first-page contents, although smaller menus
could deliver and render 154 second-page cells together.

The row-message hook keeps DJI's descriptor, encoder, allocator and queue,
but gives oversized packets an exactly sized allocation. Accepted payloads
belong to the queue. Smaller packets and disabled KISS mode use the original
path. Independent protobuf round-trip tests cover full pages, page-bit-only
changes, the 1024-byte boundary and allocation/queue failures under ASan/UBSan.

The installed fix logged an accepted 1040-byte row message. A read-only capture
then contained 254 second-page codes in FONT TEST, and the tester confirmed
that both pages switched correctly. This validates the overflow fix on that
hardware. The separate Visor canvas checks are described above.

Protocol references:

* [KISS Ultra wiki](https://github.com/KissUltra/wiki/wiki)
* [KISS release notes](https://github.com/KissUltra/wiki/wiki/Release-Notes)
* [MSP-OSD parser](https://github.com/fpv-wtf/msp-osd/blob/main/jni/msp/msp_displayport.c)
* [Legacy BIN renderer](https://github.com/fpv-wtf/msp-osd/blob/main/jni/osd_dji_udp.c)
