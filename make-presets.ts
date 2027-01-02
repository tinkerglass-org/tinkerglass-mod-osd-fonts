// Writes the bundled presets to assets/, which git ignores: `node make-presets.ts` (Node 24), before
// a local build and in CI (.github/workflows/ci.yml).
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import generate from "./presets.ts";
import { generateKiss } from "./kiss-ultra.ts";

for (const [name, bytes] of Object.entries(generate(import.meta.dirname))) {
  writeFileSync(join(import.meta.dirname, "assets", name), bytes);
  console.log(`assets/${name}: ${bytes.length} bytes`);
}

const kiss = generateKiss(import.meta.dirname);
writeFileSync(join(import.meta.dirname, "assets/kiss-ultra.dpf"), kiss);
console.log(`assets/kiss-ultra.dpf: ${kiss.length} bytes`);
const visor = generateKiss(import.meta.dirname, true);
writeFileSync(join(import.meta.dirname, "assets/kiss-ultra-visor.dpf"), visor);
console.log(`assets/kiss-ultra-visor.dpf: ${visor.length} bytes`);
