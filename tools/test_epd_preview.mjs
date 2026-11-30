// Tests the frame codec embedded in tools/epd-preview.html.
// Usage: node tools/test_epd_preview.mjs <test_pattern.bin from prototype/host_test>
// The .bin is rendered by the C graphics library; matching it proves the
// preview and the firmware agree on every byte.
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';

const html = readFileSync(join(dirname(fileURLToPath(import.meta.url)), 'epd-preview.html'), 'utf8');
const match = html.match(/<script id="epd-codec">([\s\S]*?)<\/script>/);
assert.ok(match, 'codec script block not found');
const EPD = new Function(`${match[1]}\nreturn EPD;`)();

let passed = 0;
function test(name, fn) {
  fn();
  passed++;
}

test('packs the stock upload test vectors', () => {
  const idx = new Uint8Array(120000);
  idx.set([0, 1, 2, 3]);
  assert.equal(EPD.pack(idx)[0], 0x1b);
  for (const [c, byte] of [[0, 0x00], [1, 0x55], [2, 0xaa], [3, 0xff]]) {
    const bytes = EPD.pack(new Uint8Array(120000).fill(c));
    assert.equal(bytes.length, 30000);
    assert.ok(bytes.every(b => b === byte));
  }
});

test('stock formula byteIndex = y*100 + (x>>2), shift = 6 - ((x&3)<<1)', () => {
  const idx = new Uint8Array(120000).fill(1);
  idx[299 * 400 + 399] = 3;
  idx[1 * 400 + 6] = 2;
  const bytes = EPD.pack(idx);
  assert.equal(bytes[299 * 100 + 99], 0x57);
  assert.equal(bytes[100 + 1], 0x59);  // 01 01 10 01
});

test('unpack inverts pack', () => {
  const idx = new Uint8Array(120000);
  let s = 7;
  for (let i = 0; i < idx.length; i++) { s = (s * 1103515245 + 12345) >>> 0; idx[i] = (s >>> 16) & 3; }
  assert.deepEqual(EPD.unpack(EPD.pack(idx)), idx);
});

test('rejects wrong sizes and indices', () => {
  assert.throws(() => EPD.unpack(new Uint8Array(29999)));
  assert.throws(() => EPD.pack(new Uint8Array(10)));
  const bad = new Uint8Array(120000); bad[5] = 4;
  assert.throws(() => EPD.pack(bad));
});

test('preview test pattern equals the C-rendered frame byte for byte', () => {
  const path = process.argv[2];
  assert.ok(path, 'pass the C-rendered test_pattern.bin');
  const cFrame = new Uint8Array(readFileSync(path));
  assert.equal(cFrame.length, 30000);
  assert.deepEqual(EPD.pack(EPD.testPattern()), cFrame);
});

test('nearest colour maps exact palette pixels exactly, with any dither', () => {
  for (const name of ['ideal', 'panel']) {
    const pal = EPD.PALETTES[name];
    for (const dither of Object.keys(EPD.KERNELS)) {
      const rgb = new Float32Array(8 * 2 * 3);
      for (let i = 0; i < 16; i++) rgb.set(pal[i % 4], i * 3);
      const out = EPD.quantize(rgb, 8, 2, pal, dither, true);
      assert.deepEqual(Array.from(out), Array.from({ length: 16 }, (_, i) => i % 4));
    }
  }
});

test('error diffusion of mid grey mixes black and white near 50%', () => {
  for (const dither of ['floyd', 'atkinson']) {
    const rgb = new Float32Array(64 * 64 * 3).fill(127.5);
    const out = EPD.quantize(rgb, 64, 64, EPD.PALETTES.ideal, dither, false);
    const c = EPD.counts(out);
    assert.equal(c[2] + c[3], 0, `${dither} must not use colours for grey`);
    const white = c[1] / out.length;
    assert.ok(white > 0.4 && white < 0.6, `${dither} white ratio ${white}`);
  }
});

test('panel range mapping sends source white to paper white', () => {
  const pal = EPD.PALETTES.panel;
  const rgb = EPD.mapToRange(new Float32Array([255, 255, 255, 0, 0, 0]), pal);
  assert.deepEqual(Array.from(rgb), [...pal[1], ...pal[0]]);
});

test('C header contains the same bytes and a safe identifier', () => {
  const bytes = EPD.pack(EPD.testPattern());
  const text = EPD.cHeader(bytes, '9 bad-name');
  assert.match(text, /static const uint8_t frame_9_bad_name\[30000\]/);
  const values = [...text.matchAll(/0x([0-9a-f]{2}),/g)].map(m => parseInt(m[1], 16));
  assert.deepEqual(Uint8Array.from(values), bytes);
});

console.log(`test_epd_preview: ${passed} tests passed`);
