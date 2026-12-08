// Screenshot the unit console through the Chrome DevTools protocol, waiting in real time so
// WebGL animation runs (headless virtual time starves requestAnimationFrame).
//   node host/win/shot.mjs <url> <out.png> [wait_ms] [width] [height]
// SPDX-License-Identifier: MIT
import { spawn } from 'node:child_process';
import { writeFileSync, mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [url, out, waitMs = '6000', W = '1600', H = '1000'] = process.argv.slice(2);
const edge = 'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe';
const port = 9300 + Math.floor(Math.random() * 500);
const prof = mkdtempSync(join(tmpdir(), 'rs-cdp-'));
const p = spawn(edge, ['--headless=new', `--remote-debugging-port=${port}`, `--user-data-dir=${prof}`, '--no-first-run',
  '--use-angle=d3d11', '--ignore-gpu-blocklist', '--hide-scrollbars', `--window-size=${W},${H}`, 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let ws;
for (let i = 0; i < 50; i++) {
  try {
    const list = await (await fetch(`http://127.0.0.1:${port}/json`)).json();
    const page = list.find(t => t.type === 'page');
    if (page) { ws = new WebSocket(page.webSocketDebuggerUrl); break; }
  } catch { }
  await sleep(200);
}
if (!ws) { console.error('no devtools'); p.kill(); process.exit(1); }
await new Promise(r => ws.addEventListener('open', r));
let id = 0; const pend = new Map();
ws.addEventListener('message', e => { const m = JSON.parse(e.data); if (m.id && pend.has(m.id)) { pend.get(m.id)(m); pend.delete(m.id); }
  if (m.method === 'Runtime.exceptionThrown') console.log('EXCEPTION', JSON.stringify(m.params.exceptionDetails).slice(0, 600));
  if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') console.log('CONSOLE', JSON.stringify(m.params.args).slice(0, 400)); });
const send = (method, params = {}) => new Promise(r => { const i = ++id; pend.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
await send('Emulation.setDeviceMetricsOverride', { width: +W, height: +H, deviceScaleFactor: 1, mobile: false });
await send('Page.enable');
await send('Runtime.enable');
await send('Page.navigate', { url });
await sleep(+waitMs);
const ev = await send('Runtime.evaluate', { expression: 'JSON.stringify({frames: window.RS3D_FRAMES || 0, rs3d: !!window.RS3D, note: (document.getElementById(\'hud-note\')||{}).textContent})', returnByValue: true });
if (process.env.EVAL) { const x = await send('Runtime.evaluate', { expression: process.env.EVAL, returnByValue: true }); console.log('EVAL', JSON.stringify(x.result?.result?.value ?? x.result)); }
const shot = await send('Page.captureScreenshot', { format: 'png' });
writeFileSync(out, Buffer.from(shot.result.data, 'base64'));
console.log('saved', out, ev.result?.result?.value || '');
ws.close(); p.kill();
process.exit(0);
