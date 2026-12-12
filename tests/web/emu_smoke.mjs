// The browser emulator's app.wasm, driven headless the way web/emu/worklet.js drives it (same imports, same
// calls): boot, a note, a knob, the screen. Exit 0 = it starts, sounds, answers the panel and draws.
//   node tests/web/emu_smoke.mjs app/build/emu/app.wasm [screen.png]
import fs from "node:fs";
import zlib from "node:zlib";

const wasmPath = process.argv[2] || "app/build/emu/app.wasm";
const pngPath = process.argv[3];
let mem;
let t = 0n;
const wasi = {
  clock_time_get: (id, prec, out) => { new DataView(mem.buffer).setBigUint64(out, t, true); return 0; },
  fd_write: (fd, iov, n, out) => { new DataView(mem.buffer).setUint32(out, 0, true); return 0; },
  proc_exit: () => {},
};
const stub = new Proxy(wasi, { get: (o, k) => (k in o ? o[k] : () => 0) });
const env = new Proxy({}, { get: () => () => 0 });
const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasmPath), { wasi_snapshot_preview1: stub, env });
const ex = instance.exports;
mem = ex.memory;
if (ex._initialize) ex._initialize();
ex.web_master(2800);
ex.web_boot();

let fails = 0;
const check = (ok, what) => { console.log((ok ? "  ok   " : "  FAIL ") + what); if (!ok) fails++; };
const render = (ms) => {                        // ms of audio, in the worklet's 128-frame quanta; peak of it
  let peak = 0;
  for (let i = 0; i < Math.ceil(ms * 44.1 / 128); i++) {
    ex.web_render(128);
    t += 2902494n;
    const l = new Float32Array(mem.buffer, ex.web_out_l(), 128), r = new Float32Array(mem.buffer, ex.web_out_r(), 128);
    for (let k = 0; k < 128; k++) peak = Math.max(peak, Math.abs(l[k]), Math.abs(r[k]));
  }
  return peak;
};

check(ex.web_nobj() === 4, `four store objects (U01-U32, settings, panel, U33-U64) (got ${ex.web_nobj()})`);
const quiet = render(800);
check(quiet < 1e-4, `silent at boot (peak ${quiet.toExponential(2)})`);
const blits0 = ex.web_blits();
check(blits0 > 0, `the screen was drawn (${blits0} blits)`);
ex.web_keys(1 << 7);                             // C4
const loud = render(400);
check(loud > 0.01, `a key sounds (peak ${loud.toFixed(3)})`);
check((ex.web_lit_keys() >>> 7 & 1) === 1, "the key's light follows it");
ex.web_keys(0);
render(600);
ex.web_enc(5, -20);                              // K3 (Home: cutoff) down
render(100);
ex.web_keys(1 << 7);
const dark = render(400);
ex.web_keys(0);
render(300);
check(dark > 0.001, `still sounds with the filter closed (peak ${dark.toFixed(3)})`);
check((ex.web_lit_buttons() >>> 7 & 1) === 1, "SAVE lit: the patch is edited");
check(ex.web_blits() > blits0, "the screen redrew after the edit");

// the screen as a PNG (RGB565 from web_fb, as the page's canvas shows it)
if (pngPath) {
  const fb = new Uint16Array(mem.buffer, ex.web_fb(), 240 * 240);
  const raw = Buffer.alloc(240 * (1 + 240 * 3));
  for (let y = 0; y < 240; y++) {
    raw[y * 721] = 0;
    for (let x = 0; x < 240; x++) {
      const w = fb[y * 240 + x], v = ((w & 0xff) << 8) | (w >> 8), o = y * 721 + 1 + x * 3;   // the panel's byte order
      raw[o] = (v >> 11) << 3; raw[o + 1] = ((v >> 5) & 63) << 2; raw[o + 2] = (v & 31) << 3;
    }
  }
  const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; } return ~c >>> 0; };
  const chunk = (type, data) => { const l = Buffer.alloc(4); l.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(240, 0); ihdr.writeUInt32BE(240, 4); ihdr[8] = 8; ihdr[9] = 2;
  fs.writeFileSync(pngPath, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr), chunk("IDAT", zlib.deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]));
  console.log("  screen -> " + pngPath);
}
console.log(fails ? `${fails} failed` : "emulator: all checks passed");
process.exit(fails ? 1 : 0);
