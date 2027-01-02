// SPDX-License-Identifier: AGPL-3.0-or-later
// Legacy DJI WTF files: 256 consecutive RGBA cells per file, _2 is page one.
// See docs/kiss-ultra.md for the protocol and source-file evidence.
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { ATLASES, buildAtlas, type Glyphs } from "./web/atlas.ts";
import { buildDpf } from "./web/dpf.ts";

export function kissGlyphs(pages: readonly Uint8Array[], sw: number, sh: number): Glyphs {
  if (pages.length !== 2 || pages.some((p) => p.length !== 256 * sw * sh * 4))
    throw new Error(`KISS Ultra needs two ${sw}x${sh} RGBA pages of 256 glyphs`);
  return { inav: false, cell(code, cw, ch) {
    if (!Number.isInteger(code) || code < 0 || code >= 512) return null;
    const size = sw * sh * 4, offset = (code & 255) * size;
    const cell = pages[code >>> 8].subarray(offset, offset + size);
    // These files already hold straight alpha. Inverting it turns the blank
    // background opaque; replacing page one with grey destroys transparency.
    if (sw === cw && sh === ch) return cell;
    // Preserve the authored palette and alpha levels across the pixel-art scale.
    const out = new Uint8Array(cw * ch * 4);
    for (let y = 0; y < ch; y++) for (let x = 0; x < cw; x++) {
      const offset = (Math.floor((y + 0.5) * sh / ch) * sw + Math.floor((x + 0.5) * sw / cw)) * 4;
      out.set(cell.subarray(offset, offset + 4), (y * cw + x) * 4);
    }
    return out;
  } };
}

export function generateKiss(dir: string, visor = false): Uint8Array {
  const load = (hd: boolean) => kissGlyphs(["", "_2"].map((page) =>
    readFileSync(join(dir, "fonts/kiss-ultra", `font_ultra${hd ? "_hd" : ""}${page}.bin`))), hd ? 24 : 36, hd ? 36 : 54);
  const hd = load(true), sd = load(false);
  // INAV's 512-cell geometry already fits KISS. The runtime shares these two
  // streams between BF and INAV resource descriptors, without duplicating art.
  return buildDpf(ATLASES.inav.map((shape, i) => buildAtlas("inav",
    visor ? { ...shape, cw: 32, ch: 48 } : shape, visor || i === 0 ? hd : sd)));
}
