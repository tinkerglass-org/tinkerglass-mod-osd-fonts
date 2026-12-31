import { execFileSync } from "node:child_process";
import { rmSync } from "node:fs";
import { resolve } from "node:path";
import { linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

linuxC.test("local and global UI libraries preserve stock resources, glyphs and view lifetime", () => {
  const dir = tmpDir("osd-lookup-");
  const sdk = resolve(import.meta.dirname, "../../../device/sdk");
  const root = process.env.OSD_ARM_SYSROOT;
  const target = root ? ["--sysroot=" + root, "-static-libgcc"] : [];
  const cc = (...args: string[]) => execFileSync(root ? "aarch64-linux-gnu-gcc" : "cc", [...target, "-std=gnu11", "-Wall", "-Wextra", "-Werror", ...args],
    { cwd: import.meta.dirname });
  try {
    cc("-shared", "-fPIC", "ui_fixture.c", "-o", dir + "/fixture.so");
    cc("-D_GNU_SOURCE", "-DTG_HOST", "-DOSD_N3=1", "-I", sdk, "-shared", "-fPIC", "../src/mod.c",
      "../src/goggles_font.c", "-o", dir + "/mod.so", "-ldl", "-pthread", "-lm");
    cc("-rdynamic", "chain_driver.c", "-o", dir + "/chain", "-ldl");
    const chain = dir + "/chain";
    const args = root ? ["-L", resolve(root, "usr/aarch64-linux-gnu"), chain] : [];
    execFileSync(root ? "qemu-aarch64" : chain, [...args, dir + "/mod.so", dir + "/fixture.so"], { timeout: 5000 });
    for (const flags of [[], ["-DOSD_N3=1"]]) {
      cc("-D_GNU_SOURCE", "-DTG_HOST", ...flags, "-I", sdk, "lookup_driver.c", "../src/goggles_font.c",
        "-o", dir + "/lookup", "-ldl", "-pthread", "-lm");
      const driver = dir + "/lookup";
      const prefix = root ? ["-L", resolve(root, "usr/aarch64-linux-gnu"), driver] : [];
      execFileSync(root ? "qemu-aarch64" : driver, [...prefix, dir + "/fixture.so"], { timeout: 5000, cwd: import.meta.dirname });
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
