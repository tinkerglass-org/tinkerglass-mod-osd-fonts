<script lang="ts">
  // osd_fonts: two parts. The flight controller's overlay, one font per flight controller: a preset,
  // or a font sheet (.png, .mcm) or a TTF turned here into that controller's two finished atlases
  // (.dpf). The goggles' own readouts: one typeface, and any font file turned into an atlas (.ofa).
  // The goggles convert nothing: both files hold the finished pixels.
  import type { PanelClient } from "#tg/panel";
  import { ATLASES, bfPage, buildAtlas, buildFcFile, gridGlyphs, rebuildFcFile, sheetGlyphs, type Fc } from "./atlas.ts";
  import { drawRow, loadFontFace, ttfGlyphs } from "./canvas.ts";
  import { readSheets } from "./dpf.ts";
  import { decodeMcm, decodeSheetPng, type CellGrid } from "./fontsheet.ts";
  import { buildOfa, drawSample, fontToFaces, ofaGlyphs } from "./ofa.ts";

  let { client }: { client: PanelClient } = $props();
  const manifest = client.manifest;

  const FC = {
    bf: { key: "bf_font", slot: "bf_pack", title: "Betaflight overlay", native: "betaflight", battery: 0x90 },
    inav: { key: "inav_font", slot: "inav_pack", title: "INAV overlay", native: "inav", battery: 0x63 },
  } as const;
  const FCS = ["bf", "inav"] as const;
  const gfonts = $derived(manifest.config?.goggles_font?.options ?? []);
  const maxKb = $derived(manifest.data?.goggles_pack?.max_kb ?? 512);
  let pick = $state<Record<Fc, string>>({ bf: "dji", inav: "dji" });
  let gfont = $state("dji");
  // counts uploads: a new file under the same choice redraws its preview
  let uploads = $state({ bf: 0, inav: 0, goggles: 0 });
  let working = $state("");
  let note = $state({ part: "", text: "" });
  let canvas = $state<Record<Fc, HTMLCanvasElement | undefined>>({ bf: undefined, inav: undefined });
  let previewNote = $state<Record<Fc, string>>({ bf: "", inav: "" });
  let gcanvas: HTMLCanvasElement | undefined = $state();
  let gpreviewNote = $state("");
  let error = $state("");
  const busy = $derived(!!working);
  let pending = $state.raw<{ name: string; grid: CellGrid }>();
  let page = $state(0);
  let pageCanvas: HTMLCanvasElement | undefined = $state();
  const sourcePage = $derived(pending && bfPage(pending.grid, page));
  const preview = $derived(sourcePage && buildAtlas("bf", { ...ATLASES.bf[0], rows: 16 }, sourcePage));
  const usable = $derived(preview?.rgba.subarray(0, preview.w * preview.ch * ATLASES.bf[0].rows * 4).some(Boolean));

  $effect(() => {
    if (!pageCanvas || !preview) return;
    const ctx = pageCanvas.getContext("2d")!;
    const img = ctx.createImageData(preview.w, preview.h);
    img.data.set(preview.rgba);
    ctx.putImageData(img, 0, 0);
  });

  const errText = (e: unknown) => (e instanceof Error ? e.message : String(e));
  const atlasBytes = (fc: Fc, name: string) => (name === "uploaded" ? client.readData(FC[fc].slot) : client.asset(`assets/${fc}-${name}.dpf`));
  const isPreset = (name: string) => name !== "dji" && name !== "uploaded";

  // what the overlay will look like: the chosen file's HD atlas, read from the goggles and drawn
  // with the codes a flight sends (text, then the battery ladder)
  const SAMPLE = "ALT 32M  LQ 99  0.0V ";
  for (const fc of FCS) {
    $effect(() => {
      const name = pick[fc];
      const el = canvas[fc];
      void uploads[fc];
      if (!el) return;
      let live = true;
      previewNote[fc] = "";
      if (name === "dji") {
        el.width = el.height = 0;
        previewNote[fc] = "DJI's own atlas: nothing is served.";
        return;
      }
      (async () => {
        const bytes = await atlasBytes(fc, name);
        if (!bytes?.length) throw new Error(name === "uploaded" ? "nothing uploaded yet" : "not on the goggles");
        const [sheet] = readSheets(bytes, ATLASES[fc][0].name);
        if (!sheet) throw new Error(`no ${ATLASES[fc][0].name} in the file`);
        const codes = [...SAMPLE].map((ch) => ch.charCodeAt(0));
        for (let k = 0; k < 7; k++) codes.push(FC[fc].battery + k);
        if (live) drawRow(el, sheet, codes);
      })().catch((e) => { if (live) { el.width = el.height = 0; previewNote[fc] = `no preview: ${errText(e)}`; } });
      return () => { live = false; };
    });
  }

  // the goggles' readouts: the chosen atlas, read back from the goggles and drawn with the 32 px face
  const GSAMPLE = "15.2V 99% 12:34 RC 9 Mbps";
  $effect(() => {
    const name = gfont;
    void uploads.goggles;
    if (!gcanvas) return;
    let live = true;
    gpreviewNote = "";
    if (name === "dji") {
      gcanvas.width = gcanvas.height = 0;
      gpreviewNote = "DJI's own typeface: nothing is served.";
      return;
    }
    (async () => {
      const bytes = name === "uploaded" ? await client.readData("goggles_pack") : await client.asset(`assets/goggles-${name}.ofa`);
      if (!bytes?.length) throw new Error(name === "uploaded" ? "nothing uploaded yet" : "not on the goggles");
      if (live) drawSample(gcanvas!, bytes, 2, GSAMPLE);
    })().catch((e) => { if (live) { gcanvas!.width = gcanvas!.height = 0; gpreviewNote = `no preview: ${errText(e)}`; } });
    return () => { live = false; };
  });

  $effect(() => {
    client.getConfig().then((c) => {
      for (const fc of FCS) pick[fc] = c[FC[fc].key] ?? String(manifest.config?.[FC[fc].key]?.default ?? "dji");
      gfont = c.goggles_font ?? String(manifest.config?.goggles_font?.default ?? "dji");
    }).catch((e) => { error = errText(e); });
  });

  async function set(key: string, value: string) {
    await client.setConfig({ [key]: value });
    const fc = FCS.find((f) => FC[f].key === key);
    if (fc) pick[fc] = value; else gfont = value;
  }

  /** A font sheet in this flight controller's code map: Betaflight's has 256 glyphs, INAV's 512. */
  function sheetFor(fc: Fc, grid: CellGrid, name: string): CellGrid {
    if (fc === "inav" && grid.count < 512) throw new Error(`${name} has ${grid.count} glyphs; an INAV font has 512 (is it a Betaflight font?)`);
    if (fc === "bf" && grid.count > 256 && grid.format === "mcm") throw new Error(`${name} has ${grid.count} glyphs, INAV's layout; use it for the INAV overlay`);
    return grid;
  }

  /** A file for `fc`'s two atlases from what was picked: a font sheet becomes all of it; a font
   *  file's ASCII cells go over the symbols of the preset chosen now (the canvas's own set when
   *  that is dji or uploaded); a .dpf is checked and written again. */
  async function atlasFile(fc: Fc, file: File): Promise<Uint8Array | undefined> {
    const bytes = new Uint8Array(await file.arrayBuffer());
    const inav = fc === "inav";
    if (/\.dpf$/i.test(file.name)) return rebuildFcFile(fc, bytes);
    if (/\.mcm$/i.test(file.name)) return buildFcFile(fc, gridGlyphs(sheetFor(fc, decodeMcm(bytes), file.name), inav));
    if (/\.png$/i.test(file.name)) {
      const grid = sheetFor(fc, decodeSheetPng(bytes), file.name);
      if (fc === "bf" && grid.count > 256) {
        page = 0;
        pending = { name: file.name, grid };
        return;
      }
      return buildFcFile(fc, gridGlyphs(grid, inav));
    }
    const from = isPreset(pick[fc]) ? pick[fc] : FC[fc].native;
    const preset = await atlasBytes(fc, from);
    if (!preset?.length) throw new Error(`the ${from} preset is not on the goggles`);
    return buildFcFile(fc, sheetGlyphs(readSheets(preset), inav), ttfGlyphs(await loadFontFace(file)));
  }

  /** The overlay of one flight controller: the file is converted, uploaded and chosen; live. */
  async function uploadOverlay(fc: Fc, name: string, out: Uint8Array) {
    const slot = manifest.data?.[FC[fc].slot];
    const limit = slot?.max_kb ?? 512;
    if (out.length > limit * 1024) throw new Error(`the converted font is ${(out.length / 1024).toFixed(0)} KB, more than the ${limit} KB this slot takes`);
    await client.writeData(FC[fc].slot, out);
    uploads[fc]++;
    await set(FC[fc].key, "uploaded");      // also when chosen already, as the re-upload fix (#60) was validated
    note = { part: fc, text: `${name}: ${(out.length / 1024).toFixed(0)} KB written to the goggles.` };
  }

  async function convertOverlay(fc: Fc, file: File) {
    if (fc === "bf") pending = undefined;
    const out = await atlasFile(fc, file);
    if (out) await uploadOverlay(fc, file.name, out);
  }

  async function uploadPage() {
    if (busy || !pending || !sourcePage || !usable) return;
    working = "bf";
    error = "";
    try {
      await uploadOverlay("bf", `${pending.name} (page ${page})`, buildFcFile("bf", sourcePage));
      pending = undefined;
    } catch (e) {
      error = errText(e);
    } finally {
      working = "";
    }
  }

  /** The readouts' typeface: a font file is converted, an .ofa is sent as it is. The mod reads the
   *  atlas when the UI starts: choosing `uploaded` reloads the UI, and so does a new file when it
   *  is already chosen. */
  async function convertGoggles(file: File) {
    let atlas: Uint8Array;
    if (/\.ofa$/i.test(file.name)) {
      atlas = new Uint8Array(await file.arrayBuffer());
      if (!ofaGlyphs(atlas)) throw new Error(`${file.name} is not an .ofa atlas`);
    } else {
      atlas = buildOfa(fontToFaces(await loadFontFace(file)));
    }
    if (atlas.length > maxKb * 1024) throw new Error(`the atlas is ${(atlas.length / 1024).toFixed(0)} KB, more than ${maxKb} KB`);
    await client.writeData("goggles_pack", atlas);
    uploads.goggles++;
    let restartNeeded = false;
    const current = (await client.getConfig()).goggles_font ?? gfont;
    if (current !== "uploaded") await set("goggles_font", "uploaded");
    else {
      gfont = current;
      if ((await client.status()).running) restartNeeded = !(await client.requestRestart());
    }
    note = { part: "goggles", text: `${file.name}: ${ofaGlyphs(atlas)![0]} glyphs, ${(atlas.length / 1024).toFixed(0)} KB on the goggles.${restartNeeded ? " Restart the goggles' UI to apply it." : ""}` };
  }

  async function picked(el: HTMLInputElement, part: Fc | "goggles") {
    const f = el.files?.[0];
    el.value = "";
    if (!f) return;
    working = part;
    error = "";
    note = { part: "", text: "" };
    try {
      await (part === "goggles" ? convertGoggles(f) : convertOverlay(part, f));
    } catch (e) {
      error = errText(e);
    } finally {
      working = "";
    }
  }
</script>

<div class="stack fields">
  {#each FCS as fc (fc)}
    <h4>{FC[fc].title}</h4>
    <div class="field">
      <span class="small">Preview</span>
      <canvas bind:this={canvas[fc]} class="preview" aria-label="Preview of the {FC[fc].title} font"></canvas>
      {#if previewNote[fc]}<span class="small muted">{previewNote[fc]}</span>{/if}
    </div>
    <div class="field">
      <label class="small">Font
        <select value={pick[fc]} onchange={(e) => void set(FC[fc].key, e.currentTarget.value).catch((e) => { error = errText(e); })} disabled={busy}>
          {#each manifest.config?.[FC[fc].key]?.options ?? [] as o (o)}<option value={o}>{o}</option>{/each}
        </select></label>
      <span class="small muted">{manifest.config?.[FC[fc].key]?.help}</span>
    </div>
    <div class="field">
      <label class="small">Your own font (.png sheet, .mcm, .ttf, .otf)
        <input type="file" accept=".png,.mcm,.ttf,.otf,.dpf,image/png,font/ttf,font/otf,application/octet-stream" onchange={(e) => picked(e.currentTarget, fc)} disabled={busy} /></label>
      <span class="small muted">
        Converted here into the goggles' own atlases and chosen as <code>uploaded</code>. A font sheet
        (msp-osd / Walksnail PNG, MAX7456 .mcm) brings its own symbols, in colour; a .mcm keeps its
        black outline. A .ttf/.otf gives the letters only: its symbols are those of the font chosen
        above ({FC[fc].native} while that is dji or uploaded).
      </span>
      {#if fc === "bf" && pending && preview}
        <label class="small">Source page of {pending.name}
          <select bind:value={page} disabled={busy}>
            {#each Array.from({ length: pending.grid.count / 256 }, (_, i) => i) as i (i)}
              <option value={i}>Page {i}</option>
            {/each}
          </select>
        </label>
        <span class="small">The goggles use one fixed page for Betaflight. Only the top ten rows
          (0x00–0x9F) are used. The lower six rows and automatic page changes are unavailable.</span>
        <canvas bind:this={pageCanvas} class="bank" width={preview.w} height={preview.h}
          aria-label="Page {page}, with unused rows shaded below the line"></canvas>
        {#if !usable}<span class="small" role="alert">This page has no visible glyphs in the first ten rows.</span>{/if}
        <button disabled={busy || !usable} onclick={uploadPage}>Upload page {page}</button>
        <button disabled={busy} onclick={() => { pending = undefined; }}>Cancel</button>
      {/if}
      {#if working === fc}<span class="small">Converting…</span>{/if}
      {#if note.part === fc}<span class="small muted">{note.text}</span>{/if}
    </div>
  {/each}

  <h4>Goggles' own readouts</h4>
  <div class="field">
    <span class="small">Preview</span>
    <canvas bind:this={gcanvas} class="preview" aria-label="Preview of the goggles' OSD typeface"></canvas>
    {#if gpreviewNote}<span class="small muted">{gpreviewNote}</span>{/if}
  </div>
  <div class="field">
    <label class="small">Typeface
      <select value={gfont} onchange={(e) => void set("goggles_font", e.currentTarget.value).catch((e) => { error = errText(e); })} disabled={busy}>
        {#each gfonts as o (o)}<option value={o}>{o}</option>{/each}
      </select></label>
    <span class="small muted">{manifest.config?.goggles_font?.help}</span>
  </div>
  <div class="field">
    <label class="small">Your own typeface (.ttf, .otf or .ofa)
      <input type="file" accept=".ttf,.otf,.ofa,font/ttf,font/otf,application/octet-stream" onchange={(e) => picked(e.currentTarget, "goggles")} disabled={busy} /></label>
    <span class="small muted">
      A font file is converted here into an atlas for the four OSD sizes and chosen as
      <code>uploaded</code>; the goggles' UI reloads to pick it up. Only the letters change: the
      spacing stays DJI's, and so do the OSD's icons.
    </span>
    {#if working === "goggles"}<span class="small">Converting…</span>{/if}
    {#if note.part === "goggles"}<span class="small muted">{note.text}</span>{/if}
  </div>
  {#if error}<p class="small" role="alert">{error}</p>{/if}
</div>

<style>
  .bank { width: 100%; max-width: 320px; background: linear-gradient(#101216 62.5%, #aaa 62.5% 62.8%, #45474a 62.8%); }
  .preview { max-width: 100%; border-radius: var(--r-sm); border: 1px solid var(--line); }
  .fields { gap: 14px; }
  .field { display: grid; gap: 4px; max-width: 460px; }
  h4 { margin: 4px 0 0; font-size: 0.95em; }
  label.small { display: grid; gap: 5px; font-weight: 560; }
</style>
