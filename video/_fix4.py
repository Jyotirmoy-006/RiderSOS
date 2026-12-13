p='index.html'; s=open(p,encoding='utf-8').read()
a=s.index("const bk = (tag, a) =>"); b=s.index("PH.fArrow = ")
new='''const bk = (tag, a) => sv(tag, Object.assign({ fill: 'none', stroke: 'none' }, a), PH.bike);
// rear view of rider and bike, origin = tyre contact point
bk('rect', { x: -9, y: -66, width: 18, height: 66, rx: 8, fill: '#161a21', stroke: '#4a5160', 'stroke-width': 1.5 });
bk('path', { d: 'M-8 -2 H8 M-8 -14 H8 M-8 -26 H8 M-8 -38 H8 M-8 -50 H8', stroke: '#2c323c', 'stroke-width': 1.5 });
bk('path', { d: 'M-17 -64 Q0 -80 17 -64 L13 -50 H-13 Z', fill: '#ff6a13' });
bk('rect', { x: -22, y: -88, width: 44, height: 28, rx: 12, fill: '#242a33', stroke: '#444c5b', 'stroke-width': 1.5 });
bk('path', { d: 'M-20 -80 L-37 -52 L-37 -40', stroke: '#2b303a', 'stroke-width': 14, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' });
bk('path', { d: 'M20 -80 L37 -52 L37 -40', stroke: '#2b303a', 'stroke-width': 14, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' });
bk('path', { d: 'M-24 -84 L-30 -122 Q0 -134 30 -122 L24 -84 Z', fill: '#c9e600' });
bk('path', { d: 'M-26 -102 H26', stroke: '#e8ffe0', 'stroke-width': 3 });
bk('path', { d: 'M-29 -118 L-62 -100', stroke: '#b4cc00', 'stroke-width': 11, 'stroke-linecap': 'round' });
bk('path', { d: 'M29 -118 L62 -100', stroke: '#b4cc00', 'stroke-width': 11, 'stroke-linecap': 'round' });
bk('path', { d: 'M-76 -96 H76', stroke: '#9aa4b2', 'stroke-width': 5, 'stroke-linecap': 'round' });
bk('circle', { cx: -78, cy: -100, r: 7, fill: '#2b303a', stroke: '#9aa4b2', 'stroke-width': 2 }); bk('circle', { cx: 78, cy: -100, r: 7, fill: '#2b303a', stroke: '#9aa4b2', 'stroke-width': 2 });
bk('circle', { cx: 0, cy: -142, r: 18, fill: '#f4f6f8' }); bk('path', { d: 'M-6 -158 Q0 -160 6 -158 V-130 H-6Z', fill: '#ff6a13' });
'''
s=s[:a]+new+s[b:]
s=s.replace("const bx = cx - Math.sin(th * Math.PI / 180) * 60 * sc, by = cy - Math.cos(th * Math.PI / 180) * 60 * sc;","const bx = cx - Math.sin(th * Math.PI / 180) * 80 * sc, by = cy - Math.cos(th * Math.PI / 180) * 80 * sc;")
s=s.replace("const cx = 640, cy = 840, sc = 2.6;","const cx = 640, cy = 840, sc = 2.5;")
a=s.index("const CAR = `"); b=s.index("// ------------------------------------------------------------------ mood and background")
icons='''const CAR = `<svg viewBox="0 0 240 110" width="100%" height="100%"><defs><linearGradient id="cg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="currentColor" stop-opacity=".95"/><stop offset="1" stop-color="currentColor" stop-opacity=".55"/></linearGradient></defs><path d="M10 78 L16 58 Q20 48 34 46 L62 42 Q84 16 118 16 H148 Q170 18 186 42 L214 50 Q232 54 232 70 V82 H10Z" fill="url(#cg)"/><path d="M76 44 Q92 26 118 26 H132 V44Z M142 26 H150 Q166 28 176 44 H142Z" fill="#0b0d11" opacity=".85"/><circle cx="64" cy="84" r="19" fill="#0b0d11" stroke="currentColor" stroke-width="4"/><circle cx="64" cy="84" r="7" fill="currentColor"/><circle cx="186" cy="84" r="19" fill="#0b0d11" stroke="currentColor" stroke-width="4"/><circle cx="186" cy="84" r="7" fill="currentColor"/><rect x="214" y="58" width="16" height="7" rx="3" fill="#fff" opacity=".9"/></svg>`;
const BIKE = `<svg viewBox="0 0 240 110" width="100%" height="100%"><defs><linearGradient id="bg2" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="currentColor" stop-opacity=".95"/><stop offset="1" stop-color="currentColor" stop-opacity=".5"/></linearGradient></defs><circle cx="52" cy="76" r="26" fill="#0b0d11" stroke="currentColor" stroke-width="5"/><circle cx="52" cy="76" r="8" fill="currentColor"/><circle cx="192" cy="76" r="26" fill="#0b0d11" stroke="currentColor" stroke-width="5"/><circle cx="192" cy="76" r="8" fill="currentColor"/><path d="M52 76 L96 52 H122 L118 76 Z" fill="url(#bg2)"/><path d="M88 52 Q96 30 128 32 L150 36 Q158 40 150 50 L120 54Z" fill="url(#bg2)"/><path d="M84 46 Q60 44 40 50 L56 56 L90 54Z" fill="url(#bg2)"/><path d="M150 38 L186 62 L192 76" stroke="currentColor" stroke-width="6" fill="none" stroke-linecap="round"/><path d="M146 36 L158 20 H176" stroke="currentColor" stroke-width="5" fill="none" stroke-linecap="round"/><circle cx="178" cy="40" r="6" fill="#fff"/><path d="M96 76 H128 L140 66" stroke="currentColor" stroke-width="5" fill="none" stroke-linecap="round" opacity=".8"/></svg>`;

'''
s=s[:a]+icons+s[b:]
open(p,'w',encoding='utf-8').write(s); print('ok')
