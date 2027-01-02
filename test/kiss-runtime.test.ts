// SPDX-License-Identifier: AGPL-3.0-or-later
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { resolve, join } from "node:path";
import { ccSanitized, hostC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";
import { generateKiss } from "../kiss-ultra.ts";

const { test } = hostC;
test("KISS runtime: resources, scoped bounds, restore stock, missing/invalid atlas", () => {
  const root = resolve(import.meta.dirname, "..");
  const sdk = [process.env.TG_SDK_ROOT, resolve(root, "../..")]
    .find((p) => p && existsSync(join(p, "device/sdk/tg.h")));
  if (!sdk) throw new Error("set TG_SDK_ROOT to a tinkerglass checkout");
  const tmp = tmpDir("kiss-runtime-");
  try {
    mkdirSync(join(tmp, "assets"));
    writeFileSync(join(tmp, "assets/kiss-ultra.dpf"), generateKiss(root));
    writeFileSync(join(tmp, "assets/kiss-ultra-visor.dpf"), generateKiss(root, true));
    const bin = join(tmp, "kiss-runtime");
    ccSanitized(bin, join(root, "test/kiss-runtime.c"), ["-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", `-I${join(sdk, "device/sdk")}`, "-ldl"]);
    execFileSync(bin, { cwd: tmp, env: { ...process.env, ASAN_OPTIONS: "detect_leaks=0" }, stdio: "pipe" });
  } finally { rmSync(tmp, { recursive: true, force: true }); }
});


test("KISS native selector: virtual profile, native INAV, persistence and unrelated bindings", () => {
  const root = resolve(import.meta.dirname, "..");
  const sdk = [process.env.TG_SDK_ROOT, resolve(root, "../..")]
    .find((p) => p && existsSync(join(p, "device/sdk/tg.h")));
  if (!sdk) throw new Error("set TG_SDK_ROOT to a tinkerglass checkout");
  const tmp = tmpDir("kiss-menu-");
  try {
    const bin = join(tmp, "kiss-menu");
    ccSanitized(bin, join(root, "test/kiss-menu.c"), ["-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", `-I${join(sdk, "device/sdk")}`, "-ldl", "-pthread"]);
    execFileSync(bin, [tmp], { env: { ...process.env, ASAN_OPTIONS: "detect_leaks=0" }, stdio: "pipe" });
  } finally { rmSync(tmp, { recursive: true, force: true }); }
});

test("KISS row queue: oversized protobuf messages preserve every page bit", () => {
  const root = resolve(import.meta.dirname, "..");
  const sdk = [process.env.TG_SDK_ROOT, resolve(root, "../..")]
    .find((p) => p && existsSync(join(p, "device/sdk/tg.h")));
  if (!sdk) throw new Error("set TG_SDK_ROOT to a tinkerglass checkout");
  const tmp = tmpDir("kiss-rows-");
  try {
    const bin = join(tmp, "kiss-rows");
    ccSanitized(bin, join(root, "test/kiss-rows.c"), ["-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", `-I${join(sdk, "device/sdk")}`, "-ldl", "-pthread"]);
    execFileSync(bin, { env: { ...process.env, ASAN_OPTIONS: "detect_leaks=0" }, stdio: "pipe" });
  } finally { rmSync(tmp, { recursive: true, force: true }); }
});

test("KISS Visor: all 60x22 cells, page changes, blanking and EW lifetime", () => {
  const root = resolve(import.meta.dirname, "..");
  const sdk = [process.env.TG_SDK_ROOT, resolve(root, "../..")]
    .find((p) => p && existsSync(join(p, "device/sdk/tg.h")));
  if (!sdk) throw new Error("set TG_SDK_ROOT to a tinkerglass checkout");
  const tmp = tmpDir("kiss-grid-");
  try {
    const bin = join(tmp, "kiss-grid");
    ccSanitized(bin, join(root, "test/kiss-grid.c"), ["-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", `-I${join(sdk, "device/sdk")}`, "-ldl", "-pthread"]);
    execFileSync(bin, { env: { ...process.env, ASAN_OPTIONS: "detect_leaks=0" }, stdio: "pipe" });
  } finally { rmSync(tmp, { recursive: true, force: true }); }
});
