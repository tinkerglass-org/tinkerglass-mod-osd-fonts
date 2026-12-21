import { execFileSync } from "node:child_process";
import { rmSync } from "node:fs";
import { resolve } from "node:path";
import { linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

linuxC.test("local and global UI libraries preserve stock resources, glyphs and view lifetime", () => {
  const dir = tmpDir("osd-lookup-");
  const sdk = resolve(import.meta.dirname, "../../../device/sdk");
  const cc = (...args: string[]) => execFileSync("cc", ["-std=gnu11", "-Wall", "-Wextra", "-Werror", ...args],
    { cwd: import.meta.dirname });
  try {
    cc("-shared", "-fPIC", "ui_fixture.c", "-o", dir + "/fixture.so");
    for (const flags of [[], ["-DTG_FLAT=1"]]) {
      cc("-D_GNU_SOURCE", "-DTG_HOST", ...flags, "-I", sdk, "lookup_driver.c", "../goggles_font.c",
        "-o", dir + "/lookup", "-ldl", "-pthread", "-lm");
      execFileSync(dir + "/lookup", [dir + "/fixture.so"], { timeout: 5000 });
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
