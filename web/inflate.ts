// zlib inflate (RFC 1950/1951) for the PNG decoder. A panel is built from this repository alone,
// so it cannot import the platform's fflate; fonts are small, speed does not matter.

const LEN_BASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258];
const LEN_EXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
const DIST_BASE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577];
const DIST_EXTRA = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13];
const CL_ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];

type Huffman = { count: Uint16Array; symbol: Uint16Array };

function huffman(lengths: ArrayLike<number>): Huffman {
  const count = new Uint16Array(16);
  for (let i = 0; i < lengths.length; i++) count[lengths[i]]++;
  count[0] = 0;
  const offs = new Uint16Array(16);
  for (let i = 1; i < 15; i++) offs[i + 1] = offs[i] + count[i];
  const symbol = new Uint16Array(lengths.length);
  for (let i = 0; i < lengths.length; i++) if (lengths[i]) symbol[offs[lengths[i]]++] = i;
  return { count, symbol };
}

const FIXED_LIT = huffman(Array.from({ length: 288 }, (_, i) => (i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8)));
const FIXED_DIST = huffman(new Array(30).fill(5));

/** Inflate a zlib stream; `size` is the expected output length, which bounds it. */
export function inflate(zlib: Uint8Array, size: number): Uint8Array {
  if (zlib.length < 6 || (zlib[0] & 15) !== 8 || ((zlib[0] << 8) | zlib[1]) % 31) throw new Error("not a zlib stream");
  if (zlib[1] & 32) throw new Error("zlib preset dictionaries are not supported");
  const out = new Uint8Array(size);
  let at = 2, bit = 0, bits = 0, o = 0;

  const need = (n: number): number => {
    while (bit < n) {
      if (at >= zlib.length) throw new Error("zlib data is truncated");
      bits |= zlib[at++] << bit;
      bit += 8;
    }
    const v = bits & ((1 << n) - 1);
    bits >>>= n;
    bit -= n;
    return v;
  };
  const decode = (h: Huffman): number => {
    let code = 0, first = 0, index = 0;
    for (let len = 1; len <= 15; len++) {
      code |= need(1);
      const c = h.count[len];
      if (code - c < first) return h.symbol[index + (code - first)];
      index += c;
      first = (first + c) << 1;
      code <<= 1;
    }
    throw new Error("zlib data is damaged (bad code)");
  };
  const block = (lit: Huffman, dist: Huffman) => {
    for (;;) {
      const s = decode(lit);
      if (s < 256) {
        if (o >= size) throw new Error("zlib data runs past the expected size");
        out[o++] = s;
      } else if (s === 256) {
        return;
      } else {
        const li = s - 257;
        if (li >= 29) throw new Error("zlib data is damaged (bad length)");
        const len = LEN_BASE[li] + need(LEN_EXTRA[li]);
        const di = decode(dist);
        if (di >= 30) throw new Error("zlib data is damaged (bad distance)");
        const d = DIST_BASE[di] + need(DIST_EXTRA[di]);
        if (d > o) throw new Error("zlib data is damaged (distance too far back)");
        if (o + len > size) throw new Error("zlib data runs past the expected size");
        for (let k = 0; k < len; k++, o++) out[o] = out[o - d];
      }
    }
  };

  let last = 0;
  while (!last) {
    last = need(1);
    const type = need(2);
    if (type === 0) {
      bits = 0;
      bit = 0;
      if (at + 4 > zlib.length) throw new Error("zlib data is truncated");
      const len = zlib[at] | (zlib[at + 1] << 8);
      if ((len ^ 0xffff) !== (zlib[at + 2] | (zlib[at + 3] << 8))) throw new Error("zlib data is damaged (stored block)");
      at += 4;
      if (at + len > zlib.length) throw new Error("zlib data is truncated");
      if (o + len > size) throw new Error("zlib data runs past the expected size");
      out.set(zlib.subarray(at, at + len), o);
      at += len;
      o += len;
    } else if (type === 1) {
      block(FIXED_LIT, FIXED_DIST);
    } else if (type === 2) {
      const nlen = need(5) + 257, ndist = need(5) + 1, ncode = need(4) + 4;
      const cl = new Uint8Array(19);
      for (let i = 0; i < ncode; i++) cl[CL_ORDER[i]] = need(3);
      const clh = huffman(cl);
      const lengths = new Uint8Array(nlen + ndist);
      for (let i = 0; i < nlen + ndist;) {
        const s = decode(clh);
        if (s < 16) {
          lengths[i++] = s;
          continue;
        }
        let prev = 0, rep: number;
        if (s === 16) {
          if (!i) throw new Error("zlib data is damaged (repeat with nothing before)");
          prev = lengths[i - 1];
          rep = 3 + need(2);
        } else rep = s === 17 ? 3 + need(3) : 11 + need(7);
        if (i + rep > nlen + ndist) throw new Error("zlib data is damaged (too many lengths)");
        while (rep--) lengths[i++] = prev;
      }
      block(huffman(lengths.subarray(0, nlen)), huffman(lengths.subarray(nlen)));
    } else {
      throw new Error("zlib data is damaged (bad block type)");
    }
  }
  if (o !== size) throw new Error(`zlib data is ${o} bytes, expected ${size}`);
  return out;
}
