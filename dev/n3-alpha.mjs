// SPDX-License-Identifier: AGPL-3.0-or-later
import { cpSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";

const root = resolve(import.meta.dirname, "..");
const dir = resolve(root, "out/n3-alpha");
const manifest = JSON.parse(readFileSync(resolve(root, "mod.json"), "utf8"));
manifest.platforms = { zv300: "1.0.1500" };
manifest.version += "-n3.alpha.2";
manifest.maturity = "alpha";
manifest.default = false;
// The N3 build includes tg_sym.h, which the SDK has since 1.6.
manifest.sdk = "^1.6.0";
manifest.build.preload.cflags = [...(manifest.build.preload.cflags ?? []), "-DOSD_N3=1"];
delete manifest.images;
manifest.name = "OSD Fonts (N3 alpha)";
manifest.summary = "Bench test for Goggles N3 firmware 01.00.1500. Starts with DJI text and symbols on a fresh configuration.";
manifest.description = "Experimental. Physical display, symbols and unit accuracy are unverified. Keep the aircraft off. Existing font settings may override the stock defaults.";
for (const key of ["bf_font", "inav_font", "goggles_font"]) manifest.config[key].default = "dji";
mkdirSync(dir, { recursive: true });
for (const file of ["src", "assets", "web",
                    ...manifest.assets.filter(name => !name.includes("*"))])
  cpSync(resolve(root, file), resolve(dir, file), { recursive: true });
writeFileSync(resolve(dir, "mod.json"), JSON.stringify(manifest, null, 2) + "\n");
console.log(dir);
