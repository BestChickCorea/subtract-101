// The emulator page in a real browser (headless Chrome via puppeteer-core): open it from disk, turn it on, play
// it with the computer keyboard and the mouse, and check the screen, the lights, the caption, the sound and saving.
//   node tests/web/emu_page.mjs "site/Subtract 101 Emulator.html" [OUT.png]
// Needs puppeteer-core (npm) and Chrome (CHROME=/path, default /usr/bin/google-chrome).
import path from "node:path";
import puppeteer from "puppeteer-core";

const page_ = path.resolve(process.argv[2] || "site/Subtract 101 Emulator.html");
const shot = process.argv[3];
const browser = await puppeteer.launch({
  executablePath: process.env.CHROME || "/usr/bin/google-chrome",
  args: ["--autoplay-policy=no-user-gesture-required", "--no-sandbox", "--allow-file-access-from-files"],
});
let fails = 0;
const check = (ok, what) => { console.log((ok ? "  ok   " : "  FAIL ") + what); if (!ok) fails++; };
try {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (e) => errors.push(String(e)));
  page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
  await page.setViewport({ width: 1100, height: 1000, deviceScaleFactor: 1 });
  await page.goto("file://" + page_);
  // a tap on the output, to read the sound the page makes
  await page.evaluate(() => {
    const AC = window.AudioContext;
    window.__peak = 0;
    window.AudioContext = function (opts) {
      const ac = new AC(opts);
      const an = ac.createAnalyser(); an.fftSize = 2048;
      const buf = new Float32Array(2048);
      const realDest = ac.destination;
      const origConnect = AudioNode.prototype.connect;
      AudioNode.prototype.connect = function (dst, ...r) {
        if (dst === realDest && this !== an) { origConnect.call(this, an); origConnect.call(an, realDest); return dst; }
        return origConnect.call(this, dst, ...r);
      };
      setInterval(() => { an.getFloatTimeDomainData(buf); for (const v of buf) window.__peak = Math.max(window.__peak, Math.abs(v)); }, 20);
      return ac;
    };
  });
  await page.click(".off");
  await page.waitForFunction(() => !document.querySelector(".off"), { timeout: 10000 });
  check(true, "the firmware booted (the power cover is gone)");
  await new Promise((r) => setTimeout(r, 1200));
  const lit = await page.evaluate(() => { const d = document.getElementById("screen").getContext("2d").getImageData(0, 0, 240, 240).data; let n = 0; for (let i = 0; i < d.length; i += 4) if (d[i] + d[i + 1] + d[i + 2] > 60) n++; return n; });
  check(lit > 2000, `the screen shows the firmware (${lit} lit pixels)`);
  await page.evaluate(() => { window.__peak = 0; });
  await page.keyboard.down("g");                       // G = C4
  await new Promise((r) => setTimeout(r, 500));
  const keyLit = await page.evaluate(() => document.querySelectorAll(".key")[7].classList.contains("lit"));
  const peak = await page.evaluate(() => window.__peak);
  await page.keyboard.up("g");
  check(peak > 0.005, `a key sounds (peak ${peak.toFixed(3)})`);
  check(keyLit, "the key's light follows it");
  await page.keyboard.press("1"); await page.keyboard.press("1"); await page.keyboard.press("1");   // KNOB 1 down
  await new Promise((r) => setTimeout(r, 400));
  const said = await page.$eval("#saidText", (e) => e.textContent);
  check(/CUTOFF/.test(said), `the caption reads the screen ("${said}")`);
  const saveLit = await page.evaluate(() => document.querySelectorAll(".btn")[7].classList.contains("lit"));
  check(saveLit, "SAVE lights: the patch is edited");
  // SEL held (Shift) and KNOB 1: keytrack, its SEL extra on the Filter page
  await page.keyboard.down("Shift"); await page.keyboard.press("2"); await page.keyboard.up("Shift");
  await new Promise((r) => setTimeout(r, 300));
  const said2 = await page.$eval("#saidText", (e) => e.textContent);
  check(/KEYTRACK/.test(said2), `SEL + KNOB 1 is keytrack ("${said2}")`);
  // save to U01: Enter (SAVE), Enter again
  await page.keyboard.press("Enter"); await new Promise((r) => setTimeout(r, 200));
  await page.keyboard.press("Enter"); await new Promise((r) => setTimeout(r, 600));
  const kept = await page.evaluate(() => !!localStorage.getItem("subtract101.emu.obj0"));
  check(kept, "the saved patches are kept in the browser");
  // a mouse drag on KNOB 2 (resonance)
  const k = await page.$$(".knob"); const box = await k[5].boundingBox();   // master, SELECT, PRESETS, ALGO, K1, K2
  await page.mouse.move(box.x + 25, box.y + 25); await page.mouse.down(); await page.mouse.move(box.x + 25, box.y - 30, { steps: 8 }); await page.mouse.up();
  await new Promise((r) => setTimeout(r, 300));
  const said3 = await page.$eval("#saidText", (e) => e.textContent);
  check(/RESONANCE/.test(said3), `dragging KNOB 2 sets resonance ("${said3}")`);
  // reload: the saved patch is still there
  await page.reload();
  await page.click(".off");
  await page.waitForFunction(() => !document.querySelector(".off"), { timeout: 10000 });
  await new Promise((r) => setTimeout(r, 1500));
  await page.keyboard.press("ArrowRight"); await new Promise((r) => setTimeout(r, 400));
  const said4 = await page.$eval("#saidText", (e) => e.textContent);
  check(/U0[12]/.test(said4) || /F0/.test(said4), `after a reload SELECT browses ("${said4}")`);
  if (shot) {
    await page.keyboard.press("ArrowLeft");
    await page.keyboard.down("j"); await page.keyboard.down("g"); await page.keyboard.down("d");
    await new Promise((r) => setTimeout(r, 800));
    await page.screenshot({ path: shot });
    await page.keyboard.up("j"); await page.keyboard.up("g"); await page.keyboard.up("d");
    console.log("  page -> " + shot);
  }
  check(errors.length === 0, "no errors in the page" + (errors.length ? ": " + errors.join(" | ") : ""));
} finally {
  await browser.close();
}
console.log(fails ? `${fails} failed` : "emulator page: all checks passed");
process.exit(fails ? 1 : 0);
