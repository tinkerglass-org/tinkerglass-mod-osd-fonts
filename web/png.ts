// A minimal PNG decoder (8-bit, non-interlaced) for font sheets, which need exact straight-alpha
// colour: a canvas premultiplies and loses it. Works in Node and browsers.
import { inflate } from "./inflate.ts";

/** Font sheets have up to about 2 million pixels; the size is only what the file claims, so it is
 *  checked before anything is allocated for it. */
const MAX_PIXELS = 8_000_000;

const SIGNATURE = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];

/** Decode a PNG to straight-alpha RGBA. Supports bit depth 8 in every colour type (grey, RGB,
 *  palette, grey+alpha, RGBA; tRNS honoured) and palette at 1/2/4 bits, non-interlaced; anything
 *  else is rejected by name rather than guessed at. CRCs are not checked. */
export function decodePng(png: Uint8Array): { w: number; h: number; rgba: Uint8Array } {
  if (png.length < 8 || SIGNATURE.some((b, i) => png[i] !== b)) throw new Error("png: not a PNG file (bad signature)");
  const dv = new DataView(png.buffer, png.byteOffset, png.byteLength);
  let w = 0, h = 0, depth = 0, type = -1, interlace = 0;
  let palette: Uint8Array | null = null, trns: Uint8Array | null = null;
  const idat: Uint8Array[] = [];
  let at = 8, ended = false;
  while (at + 12 <= png.length) {
    const len = dv.getUint32(at);
    const kind = String.fromCharCode(png[at + 4], png[at + 5], png[at + 6], png[at + 7]);
    if (at + 12 + len > png.length) throw new Error(`png: ${kind} chunk runs past the end of the file (truncated?)`);
    const data = png.subarray(at + 8, at + 8 + len);
    if (kind === "IHDR") {
      if (len < 13) throw new Error("png: short IHDR");
      w = dv.getUint32(at + 8); h = dv.getUint32(at + 12);
      depth = data[8]; type = data[9]; interlace = data[12];
    } else if (kind === "PLTE") palette = data;
    else if (kind === "tRNS") trns = data;
    else if (kind === "IDAT") idat.push(data);
    else if (kind === "IEND") { ended = true; break; }
    at += 12 + len;
  }
  if (type < 0) throw new Error("png: no IHDR");
  if (!ended) throw new Error("png: no IEND (truncated?)");
  if (!w || !h) throw new Error(`png: empty image ${w}x${h}`);
  if (w * h > MAX_PIXELS) throw new Error(`png: ${w}x${h} is too large for a font sheet`);
  if (interlace) throw new Error("png: interlaced (Adam7) images are not supported; re-save without interlacing");
  const channels = ({ 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 } as Record<number, number>)[type];
  if (!channels) throw new Error(`png: unknown colour type ${type}`);
  if (depth !== 8 && !(type === 3 && (depth === 1 || depth === 2 || depth === 4)))
    throw new Error(`png: bit depth ${depth} with colour type ${type} is not supported (8-bit only, or a 1/2/4-bit palette)`);
  if (type === 3 && !palette) throw new Error("png: palette image without PLTE");

  let size = 0;
  for (const c of idat) size += c.length;
  const z = new Uint8Array(size);
  size = 0;
  for (const c of idat) { z.set(c, size); size += c.length; }
  const bpp = Math.max(1, (channels * depth) >> 3);          // filter unit, bytes
  const stride = Math.ceil((w * channels * depth) / 8);
  let raw: Uint8Array;
  try { raw = inflate(z, h * (stride + 1)); } catch (e) { throw new Error(`png: image data does not inflate (${(e as Error).message})`); }

  // undo the row filters in place (None, Sub, Up, Average, Paeth)
  const px = new Uint8Array(h * stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)];
    const src = y * (stride + 1) + 1, row = y * stride, up = row - stride;
    for (let i = 0; i < stride; i++) {
      const a = i >= bpp ? px[row + i - bpp] : 0;
      const b = y > 0 ? px[up + i] : 0;
      const c = i >= bpp && y > 0 ? px[up + i - bpp] : 0;
      let v = raw[src + i];
      if (f === 1) v += a;
      else if (f === 2) v += b;
      else if (f === 3) v += (a + b) >> 1;
      else if (f === 4) {
        const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
        v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      } else if (f !== 0) throw new Error(`png: bad filter ${f} on row ${y}`);
      px[row + i] = v;
    }
  }

  if (type === 6) return { w, h, rgba: px };              // already RGBA, rows packed
  const rgba = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const o = (y * w + x) * 4, s = y * stride + x * channels;
      if (type === 2) {
        rgba[o] = px[s]; rgba[o + 1] = px[s + 1]; rgba[o + 2] = px[s + 2];
        rgba[o + 3] = trns && trns.length >= 6 && px[s] === trns[1] && px[s + 1] === trns[3] && px[s + 2] === trns[5] ? 0 : 255;
      } else if (type === 4) {
        rgba[o] = rgba[o + 1] = rgba[o + 2] = px[s]; rgba[o + 3] = px[s + 1];
      } else if (type === 0) {
        rgba[o] = rgba[o + 1] = rgba[o + 2] = px[s];
        rgba[o + 3] = trns && trns.length >= 2 && px[s] === trns[1] ? 0 : 255;
      } else {
        const bit = x * depth;
        const idx = (px[y * stride + (bit >> 3)] >> (8 - depth - (bit & 7))) & ((1 << depth) - 1);
        if (idx * 3 + 2 >= palette!.length) throw new Error(`png: palette index ${idx} out of range`);
        rgba[o] = palette![idx * 3]; rgba[o + 1] = palette![idx * 3 + 1]; rgba[o + 2] = palette![idx * 3 + 2];
        rgba[o + 3] = trns && idx < trns.length ? trns[idx] : 255;
      }
    }
  }
  return { w, h, rgba };
}
