// SPDX-License-Identifier: AGPL-3.0-or-later
// Synthetic fixture, not a captured KISS menu. Page is encoded in each cell.
const text = (s: string, page = 0) => [...s].map((c) => c.charCodeAt(0) + page * 256);
export const KISS_MENU_PREVIEW: readonly (readonly number[])[] = [
  text("  ULTRA SETUP  "),
  [...text("> "), ...text("FONT "), ...text("ON", 1)],
  [...text("  "), ...text("SENSOR", 1), 0, 0x41, 0x141, 0, 0x90, 0x190],
];
