// Frame-exact renderer: drives video/index.html in headless Edge on a virtual clock and pipes the frames to ffmpeg.
//   node video/render.mjs --out build/part1.mp4 --from 0 --to 1650 [--pre 90]
//   node video/render.mjs --stills 12,50,70 --out build/stills     (PNG stills at those seconds)
// SPDX-License-Identifier: MIT
import { spawn } from 'node:child_process';
import { readFileSync, mkdtempSync, writeFileSync, mkdirSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
const here = dirname(fileURLToPath(import.meta.url));
const arg = (k, d) => { const i = process.argv.indexOf('--' + k); return i > 0 ? process.argv[i + 1] : d; };
const FPS = +arg('fps', 30), FROM = +arg('from', 0), TO = +arg('to', 0), PRE = +arg('pre', 90);
const OUT = arg('out', join(here, 'build', 'part.mp4')), STILLS = arg('stills', ''), PORT = +arg('port', 8097);
const URL = `http://localhost:${PORT}/video/index.html`;
const edge = 'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe';
const dbg = 9600 + Math.floor(Math.random() * 300);
const prof = mkdtempSync(join(tmpdir(), 'rs-film-'));
const proc = spawn(edge, ['--headless=new', `--remote-debugging-port=${dbg}`, `--user-data-dir=${prof}`, '--no-first-run',
  '--use-angle=d3d11', '--ignore-gpu-blocklist', '--hide-scrollbars', '--force-device-scale-factor=1', '--window-size=1920,1080',
  '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--autoplay-policy=no-user-gesture-required', 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let ws;
for (let i = 0; i < 80 && !ws; i++) {
  try { const l = await (await fetch(`http://127.0.0.1:${dbg}/json`)).json(); const p = l.find(t => t.type === 'page'); if (p) ws = new WebSocket(p.webSocketDebuggerUrl); } catch { }
  if (!ws) await sleep(250);
}
if (!ws) { console.error('no devtools'); proc.kill(); process.exit(1); }
await new Promise(r => ws.addEventListener('open', r));
let id = 0; const pend = new Map();
ws.addEventListener('message', ev => {
  const m = JSON.parse(ev.data);
  if (m.id && pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); }
  if (m.method === 'Runtime.exceptionThrown') console.log('EXC', JSON.stringify(m.params.exceptionDetails).slice(0, 400));
  if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') console.log('ERR', JSON.stringify(m.params.args).slice(0, 300));
});
const send = (method, params = {}) => new Promise(res => { const i = ++id; pend.set(i, res); ws.send(JSON.stringify({ id: i, method, params })); });
const ev = async expr => { const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }); if (r.result?.exceptionDetails) console.log('EVALERR', JSON.stringify(r.result.exceptionDetails).slice(0, 300)); return r.result?.result?.value; };

await send('Page.enable'); await send('Runtime.enable');
await send('Page.addScriptToEvaluateOnNewDocument', { source: readFileSync(join(here, 'shim.js'), 'utf8') });
await send('Emulation.setDeviceMetricsOverride', { width: 1920, height: 1080, deviceScaleFactor: 1, mobile: false });
await send('Page.navigate', { url: URL });
for (let i = 0; i < 400 && !(await ev('window.__ready === true')); i++) await sleep(250);
if (!(await ev('window.__ready === true'))) { console.error('film page did not become ready'); proc.kill(); process.exit(1); }
// let the embedded console load its 3D scene (models, shaders) while its virtual clock ticks along
for (let i = 0; i < 900; i++) { if (await ev('window.__warm()')) break; await sleep(60); }
console.log('warm', await ev('window.__warmInfo()'));

const frame = k => ev(`window.__frame(${(k / FPS).toFixed(5)})`);
const shot = (fmt, q) => send('Page.captureScreenshot', { format: fmt, quality: q, optimizeForSpeed: true, fromSurface: true });

if (arg('check', '')) {
  const CHK = `(() => { const out = [], vis = e => { for (let n = e; n && n.id !== 'stage'; n = n.parentElement) { const cs = getComputedStyle(n); if (cs.visibility === 'hidden' || cs.display === 'none' || parseFloat(cs.opacity) < .5) return false; } return true; };
    document.querySelectorAll('#stage *').forEach(e => {
      if (e.childElementCount || !(e.textContent || '').trim() || e.closest('iframe') || e.tagName === 'SCRIPT' || e.tagName === 'STYLE') return;
      if (!vis(e)) return; const r = e.getBoundingClientRect(); if (r.width < 2) return;
      const txt = e.textContent.trim().slice(0, 40);
      if (r.right > 1925 || r.left < -5 || r.bottom > 1085 || r.top < -5) out.push('OFFSCREEN ' + txt);
      const c = e.closest('.card'); if (c) { const q = c.getBoundingClientRect(); if (r.right > q.right + 3 || r.left < q.left - 3 || r.bottom > q.bottom + 3 || r.top < q.top - 3) out.push('OUTSIDE-CARD ' + txt); }
    }); return out.join(' | '); })()`;
  const times = arg('check', '').split(',').map(Number);
  let last = 0;
  for (const s of times) { const k1 = Math.round(s * FPS); for (let k = Math.max(last, k1 - 3); k <= k1; k++) await frame(k); last = k1 + 1; const r = await ev(CHK); if (r) console.log(s + ': ' + r); }
  console.log('check done'); ws.close(); proc.kill(); process.exit(0);
}
if (STILLS) {
  mkdirSync(OUT, { recursive: true });
  for (const s of STILLS.split(',').map(Number)) {
    const k1 = Math.round(s * FPS);
    for (let k = Math.max(0, k1 - PRE); k < k1; k++) await frame(k);
    await frame(k1);
    const r = await shot('png');
    writeFileSync(join(OUT, `still_${String(s).replace('.', '_')}.png`), Buffer.from(r.result.data, 'base64'));
    console.log('still', s);
  }
} else {
  mkdirSync(dirname(OUT), { recursive: true });
  const ff = spawn('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'image2pipe', '-framerate', String(FPS), '-c:v', 'mjpeg', '-i', '-',
    '-c:v', 'libx264', '-preset', 'medium', '-crf', '15', '-pix_fmt', 'yuv420p', '-r', String(FPS), OUT], { stdio: ['pipe', 'inherit', 'inherit'] });
  const done = new Promise(r => ff.on('close', r));
  const t0 = Date.now();
  for (let k = Math.max(0, FROM - PRE); k < TO; k++) {
    await frame(k);
    if (k < FROM) continue;
    const r = await shot('jpeg', 95);
    if (!ff.stdin.write(Buffer.from(r.result.data, 'base64'))) await new Promise(res => ff.stdin.once('drain', res));
    if ((k - FROM) % 100 === 0) console.log(`frame ${k}/${TO}  ${((Date.now() - t0) / 1000).toFixed(0)} s`);
  }
  ff.stdin.end(); await done;
  console.log('done', OUT);
}
ws.close(); proc.kill();
