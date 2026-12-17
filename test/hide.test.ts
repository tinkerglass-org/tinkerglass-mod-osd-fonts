// osd_fonts' hiding of DJI's OSD elements (osd_hide.h) as the mod runs it, built for this machine
// (hide_driver.c): only a listed element is touched and only through its opacity, the UI's own
// opacity comes back when the setting is turned off, and off the OSD is not even walked.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { validateManifest } from "../../../host/core/src/mod/manifest.ts";
import { hostC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = hostC;

const HERE = dirname(fileURLToPath(import.meta.url));
const TMP = tmpDir("osd_fonts-hide-");
const BIN = join(TMP, "hide");
before(() => {
  execFileSync("cc", ["-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-I", resolve(HERE, "../../../device/sdk"),
    "-o", BIN, resolve(HERE, "hide_driver.c")]);
});
after(() => rmSync(TMP, { recursive: true, force: true }));

const run = (...lines: string[]) =>
  execFileSync(BIN, { input: lines.join("\n") + "\n" }).toString().trim().split("\n");

test("off, the OSD is not walked and nothing is touched", () => {
  assert.deepEqual(run("tick 0", "ui elem 90", "tick 0", "show"), ["elem=90 other=255 plain=255 sets=0 walks=0"]);
});

test("on hides only the listed element, by its opacity, and off restores it", () => {
  assert.deepEqual(run("tick 1", "show", "tick 1", "show", "tick 0", "show", "tick 0", "show"), [
    "elem=0 other=255 plain=255 sets=1 walks=1",
    "elem=0 other=255 plain=255 sets=1 walks=2",
    "elem=255 other=255 plain=255 sets=2 walks=3",
    "elem=255 other=255 plain=255 sets=2 walks=3",
  ]);
});

test("an opacity the UI sets while hidden is kept for later, and the element stays hidden", () => {
  assert.deepEqual(run("ui elem 128", "tick 1", "ui elem 200", "tick 1", "show", "tick 0", "show"), [
    "elem=0 other=255 plain=255 sets=2 walks=2",
    "elem=200 other=255 plain=255 sets=3 walks=3",
  ]);
});

test("an element the UI took out is not touched until it is back, then restored", () => {
  assert.deepEqual(run("tick 1", "out elem", "tick 0", "show", "in elem", "tick 0", "show"), [
    "elem=0 other=255 plain=255 sets=1 walks=2",
    "elem=255 other=255 plain=255 sets=2 walks=3",
  ]);
});

test("a class that was not found, or no OSD view, leaves everything alone", () => {
  assert.deepEqual(run("noclass", "tick 1", "tick 1", "tick 0", "show"), ["elem=255 other=255 plain=255 sets=0 walks=2"]);
  assert.deepEqual(run("noosd", "tick 1", "show"), ["elem=255 other=255 plain=255 sets=0 walks=0"]);
});

test("every element has a live bool setting, off by default, and every hide_ setting an element", () => {
  const manifest = validateManifest(JSON.parse(readFileSync(resolve(HERE, "../mod.json"), "utf8")));
  const keys = run("keys");
  assert.ok(keys.length > 0);
  for (const key of keys) {
    const f = manifest.config?.[key];
    assert.ok(f, `${key} is in mod.json`);
    assert.equal(f.type, "bool");
    assert.equal(f.default, false);
    assert.equal(f.live, true);
  }
  assert.deepEqual(Object.keys(manifest.config ?? {}).filter((k) => k.startsWith("hide_")).sort(), [...keys].sort());
});
