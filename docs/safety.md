# Goggles N3 bench build

The local alpha targets zv300 firmware 01.00.0900 only. The public release
manifest still targets Goggles 3. Run this from the SDK checkout with
OSD Fonts in mods-external/osd-fonts.

```sh
node mods-external/osd-fonts/make-presets.ts
node mods-external/osd-fonts/dev/n3-alpha.mjs
dir="$PWD/mods-external/osd-fonts/out/n3-alpha"
pnpm tg dev check --dir="$dir" --target=n3 --strict
pnpm tg dev panel --dir="$dir"
pnpm tg dev pack --dir="$dir" --panel="$PWD/out/panels/osd_fonts" --platform=zv300
pnpm tg dev check --release=out/tinkerglass-mod-zv300.zip --target=n3 --strict
```

All three selectors default to DJI on a fresh configuration. Existing
preferences may override them. The Linux fixture checks missing settings,
Atkinson on one canvas at a time with the other left stock, and returning
to DJI on both. The web panel is included.

No physical N3 display test has been performed for this alpha. Keep the
aircraft off. Check original digits, units and symbols before comparing
a single changed setting. Stop testing if a value changes, disappears or
becomes hard to read. Verify stock appearance after restoring DJI and
after a power cycle. Flight use is unverified.

On SDK dd24012, 46 host tests passed, including the lookup fixture, which
also passed under AArch64 QEMU. Both Android packages compiled. The N3
source and archive passed strict checks.
