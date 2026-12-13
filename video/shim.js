// Virtual clock for frame-exact rendering. Injected into every frame before the page's own scripts.
// Time only moves when the renderer calls __vt.advance(ms): timers, requestAnimationFrame,
// performance.now() and Date.now() all follow it, so a page renders the same frames at any speed.
(() => {
  if (window.__vt) return;
  let vnow = 0;
  const base = performance.now(), dbase = Date.now();
  const timers = new Map(), rafs = new Map();
  let nid = 1e6, rid = 5e6;
  const nowFn = () => base + vnow;
  try { Object.defineProperty(performance, 'now', { value: nowFn, configurable: true }); } catch (e) { performance.now = nowFn; }
  const RD = Date;
  class VD extends RD {
    constructor(...a) { if (a.length === 0) super(dbase + vnow); else super(...a); }
    static now() { return dbase + vnow; }
  }
  window.Date = VD;
  window.setTimeout = (fn, ms, ...a) => { const id = nid++; timers.set(id, { at: vnow + Math.max(0, +ms || 0), fn, a, iv: 0 }); return id; };
  window.setInterval = (fn, ms, ...a) => { const id = nid++; const iv = Math.max(1, +ms || 1); timers.set(id, { at: vnow + iv, fn, a, iv }); return id; };
  window.clearTimeout = window.clearInterval = id => { timers.delete(id); };
  window.requestAnimationFrame = cb => { const id = rid++; rafs.set(id, cb); return id; };
  window.cancelAnimationFrame = id => { rafs.delete(id); };
  window.__vt = {
    now: () => vnow,
    advance(dt) {
      const end = vnow + dt;
      for (;;) {
        let best = null, bid = 0;
        for (const [id, t] of timers) if (t.at <= end && (!best || t.at < best.at)) { best = t; bid = id; }
        if (!best) break;
        vnow = Math.max(vnow, best.at);
        if (best.iv) best.at += best.iv; else timers.delete(bid);
        try { best.fn(...best.a); } catch (e) { console.error('timer', e); }
      }
      vnow = end;
      const cbs = [...rafs.values()]; rafs.clear();
      for (const cb of cbs) { try { cb(nowFn()); } catch (e) { console.error('raf', e); } }
    }
  };
})();
