// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { test } from "node:test";
import { kissGlyphs, generateKiss } from "../kiss-ultra.ts";
import { readSheets } from "../web/dpf.ts";
import { sheetGlyphs, ATLASES } from "../web/atlas.ts";

const root = new URL("../", import.meta.url);
const load = (hd: boolean, page: number) => readFileSync(new URL(`fonts/kiss-ultra/font_ultra${hd ? "_hd" : ""}${page ? "_2" : ""}.bin`, root));

test("WTF files retain RGBA and explicit page selection, including partially transparent ink", () => {
  for (const hd of [false, true]) {
    const cw = hd ? 24 : 36, ch = hd ? 36 : 54, size = cw * ch * 4;
    const pages = [load(hd, 0), load(hd, 1)];
    const glyphs = kissGlyphs(pages, cw, ch);
    for (let page = 0; page < 2; page++) for (let code = 0; code < 256; code++) {
      assert.deepEqual(glyphs.cell(page * 256 + code, cw, ch), pages[page].subarray(code * size, (code + 1) * size));
    }
    assert(pages[1].some((a, i) => i % 4 === 3 && a > 0 && a < 255));
    assert.equal(glyphs.cell(512, cw, ch), null);
  }
  assert.throws(() => kissGlyphs([new Uint8Array(4)], 24, 36));
});

test("both shared KISS atlases round-trip: both pages, real alpha, blank after normal/transparent", () => {
  const sheets = readSheets(generateKiss(fileURLToPath(root)));
  assert.equal(sheets.length, 2);
  for (const fc of ["bf", "inav"] as const) for (let i = 0; i < 2; i++) {
    const shape = ATLASES[fc][i], sheet = sheets.find((s) => s.name === ATLASES.inav[i].name)!;
    assert.equal(sheet.rows, 32);
    assert.equal(sheet.h, shape.ch * 32);
    const source = kissGlyphs([load(i === 0, 0), load(i === 0, 1)], i === 0 ? 24 : 36, i === 0 ? 36 : 54);
    const output = sheetGlyphs([sheet], false);
    for (let code = 0; code < 512; code++) {
      const want = code ? source.cell(code, shape.cw, shape.ch)!.slice() : new Uint8Array(shape.cw * shape.ch * 4);
      for (let p = 0; p < want.length; p += 4) if (!want[p + 3]) want[p] = want[p + 1] = want[p + 2] = 0;
      assert.deepEqual(output.cell(code, shape.cw, shape.ch), want, `${fc} ${i} ${code}`);
    }
    const normal = output.cell(0x41, shape.cw, shape.ch)!;
    const transparent = output.cell(0x141, shape.cw, shape.ch)!;
    assert.notDeepEqual(normal, transparent);
    assert(transparent.some((v, p) => p % 4 === 3 && v > 0 && v < 255));
    assert(output.cell(0, shape.cw, shape.ch)!.every((v) => v === 0));
  }
});
import { drawGrid } from "../web/canvas.ts";
import { KISS_MENU_PREVIEW } from "../web/kiss-menu.ts";

test("Visor atlases cover 60x22 with 32x48 cells and retain both HD BIN pages", () => {
  const source = kissGlyphs([load(true, 0), load(true, 1)], 24, 36);
  const sheets = readSheets(generateKiss(fileURLToPath(root), true));
  assert.equal(sheets.length, 2);
  for (const sheet of sheets) {
    assert.equal(sheet.cw, 32); assert.equal(sheet.ch, 48);
    assert.equal(sheet.w, 512); assert.equal(sheet.h, 1536);
    const output = sheetGlyphs([sheet], false);
    for (let code = 0; code < 512; code++) {
      const want = code ? source.cell(code, 32, 48)!.slice() : new Uint8Array(32 * 48 * 4);
      for (let p = 0; p < want.length; p += 4) if (!want[p + 3]) want[p] = want[p + 1] = want[p + 2] = 0;
      assert.deepEqual(output.cell(code, 32, 48), want, `Visor ${code}`);
    }
  }
});

test("one menu frame interleaves both pages per cell, including adjacent forms of the same glyph", (t) => {
  const previous = Object.getOwnPropertyDescriptor(globalThis, "document");
  let pixels = new Uint8ClampedArray();
  const flat = { width: 0, height: 0, getContext: () => ({
    createImageData: (w: number, h: number) => ({ data: new Uint8ClampedArray(w * h * 4) }),
    putImageData: (img: { data: Uint8ClampedArray }) => { pixels = img.data; },
  }) };
  Object.defineProperty(globalThis, "document", { configurable: true, value: { createElement: () => flat } });
  t.after(() => { if (previous) Object.defineProperty(globalThis, "document", previous); else Reflect.deleteProperty(globalThis, "document"); });
  const canvas = { width: 0, height: 0, getContext: () => ({ fillRect() {}, drawImage() {} }) } as unknown as HTMLCanvasElement;
  const sheets = readSheets(generateKiss(fileURLToPath(root)));
  for (const sheet of sheets) {
    const grid = KISS_MENU_PREVIEW.map((row) => [...row]);
    const cols = Math.max(...grid.map((r) => r.length));
    const hd = sheet.ch === 54, sw = hd ? 24 : 36, sh = hd ? 36 : 54;
    const pages = [load(hd, 0), load(hd, 1)];
    // Redraw after changes of individual cells, with neighbouring cells intact.
    for (const code of [0x41, 0x141, 0, 0x41]) {
      grid[0][0] = code;
      drawGrid(canvas, sheet, grid, 1);
      assert.equal(canvas.width, cols * sheet.cw);
      for (let row = 0; row < grid.length; row++) for (let col = 0; col < cols; col++) {
        const cell = grid[row][col] ?? 0;
        for (let y = 0; y < sheet.ch; y++) for (let x = 0; x < sheet.cw; x++) {
          const source = ((cell & 255) * sw * sh + Math.floor((y + 0.5) * sh / sheet.ch) * sw + Math.floor((x + 0.5) * sw / sheet.cw)) * 4;
          const target = ((row * sheet.ch + y) * canvas.width + col * sheet.cw + x) * 4;
          const rgba = pages[cell >>> 8].subarray(source, source + 4);
          const want = cell && rgba[3] ? [...rgba] : [0, 0, 0, 0];
          assert.deepEqual([...pixels.subarray(target, target + 4)], want, `cell ${row},${col} code ${cell}`);
        }
      }
    }
  }
});
