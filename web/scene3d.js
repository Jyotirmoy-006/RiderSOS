// RiderSOS live ride scene (three.js, MIT). Everything that moves is driven by the unit's
// telemetry: speed (GNSS), lean (unit estimate), pitch, impacts, fall side, alert state.
// The bike's path is integrated from that telemetry with the coordinated-turn relation
// yaw rate = g * tan(lean) / v, so the picture obeys the same physics the unit assumes.
// The world is a night-time proving ground (grid-painted asphalt, floodlight towers), so the
// path the bike really takes never has to be squeezed onto a scripted road.
// SPDX-License-Identifier: MIT
import * as THREE from './three.module.min.js';

const G = 9.81, D2R = Math.PI / 180;
let R, scene, cam, canvas, clock, ready = false;
const S = { x: 0, z: 0, psi: 0, v: 0, lean: 0, leanV: 0, pitch: 0, pitchV: 0, bounce: 0, bounceV: 0,
  prevV: 0, acc: 0, wheel: 0, shake: 0, down: false, riderOff: null, camPos: new THREE.Vector3(0, 2.4, 7),
  camLook: new THREE.Vector3(), trail: [], hazardT: 0 };
let T = { kmh: 0, lean: 0, pitch: 0, down: false, sos: 6, det: 0, amax: 1, side: 1, link: false };
let bike, leanPivot, pitchPivot, wheelF, wheelR, rider, riderLying, tail, ind = [], headSpot, tailLamp, brakeMat;
let ground, groundTex, towers, lampPts, pools, skyline, stars, trailLine, sparks, sparkData = [];

// ------------------------------------------------------------------ textures
function canvasTex(w, h, draw, repeat) {
  const c = document.createElement('canvas'); c.width = w; c.height = h;
  draw(c.getContext('2d'), w, h);
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  if (repeat) { t.wrapS = t.wrapT = THREE.RepeatWrapping; }
  t.anisotropy = 8;
  return t;
}
function rnd(seed) { let s = seed; return () => (s = (s * 16807) % 2147483647) / 2147483647; }

function asphaltTex() {
  return canvasTex(1024, 1024, (x, w, h) => {
    const r = rnd(11);
    x.fillStyle = '#3a3c41'; x.fillRect(0, 0, w, h);
    const img = x.getImageData(0, 0, w, h), d = img.data;
    for (let i = 0; i < d.length; i += 4) {
      const n = (r() - .5) * 38 + (r() < .02 ? 34 : 0) - (r() < .02 ? 26 : 0);
      d[i] += n; d[i + 1] += n; d[i + 2] += n + 1;
    }
    x.putImageData(img, 0, 0);
    for (let i = 0; i < 10; i++) {                                   // repairs / tar patches
      x.fillStyle = `rgba(20,20,24,${.15 + r() * .2})`;
      x.fillRect(r() * w, r() * h, 60 + r() * 200, 40 + r() * 120);
    }
    x.strokeStyle = 'rgba(12,12,14,.6)'; x.lineWidth = 2;            // cracks
    for (let i = 0; i < 14; i++) {
      x.beginPath(); let px = r() * w, py = r() * h; x.moveTo(px, py);
      for (let j = 0; j < 8; j++) { px += (r() - .5) * 60; py += (r() - .5) * 60; x.lineTo(px, py); }
      x.stroke();
    }
    // painted proving-ground grid: one tile = 10 m, line at the edge, worn
    x.fillStyle = 'rgba(235,235,220,.55)';
    for (let k = 0; k < 4000; k++) { const t = r() * w; if (r() > .12) { x.fillRect(t, 0, 3, 7); x.fillRect(0, t, 7, 3); } }
    x.fillStyle = 'rgba(255,140,40,.55)';                             // orange 5 m ticks
    for (let k = 0; k < 9; k++) { x.fillRect(w / 2 - 1, k * h / 9, 4, 30); x.fillRect(k * w / 9, h / 2 - 1, 30, 4); }
  }, true);
}
function glowTex(inner, outer) {
  return canvasTex(256, 256, (x, w) => {
    const g = x.createRadialGradient(w / 2, w / 2, 0, w / 2, w / 2, w / 2);
    g.addColorStop(0, inner); g.addColorStop(.25, inner.replace(/[\d.]+\)$/, '0.55)')); g.addColorStop(1, outer);
    x.fillStyle = g; x.fillRect(0, 0, w, w);
  });
}
function plateTex() {
  return canvasTex(256, 128, (x, w, h) => {
    x.fillStyle = '#f4f4ef'; x.fillRect(0, 0, w, h);
    x.strokeStyle = '#111'; x.lineWidth = 6; x.strokeRect(5, 5, w - 10, h - 10);
    x.fillStyle = '#111'; x.font = 'bold 54px "Barlow Condensed", Arial Narrow, sans-serif'; x.textAlign = 'center'; x.textBaseline = 'middle';
    x.fillText('KA 01 RS 8', w / 2, h / 2 + 3);
  });
}
function windowsTex() {
  return canvasTex(256, 512, (x, w, h) => {
    const r = rnd(5);
    x.fillStyle = '#0a0d16'; x.fillRect(0, 0, w, h);
    for (let y = 8; y < h; y += 14) for (let c = 6; c < w; c += 12) {
      if (r() < .3) { x.fillStyle = r() < .8 ? `rgba(255,${180 + r() * 50},${100 + r() * 60},${.5 + r() * .5})` : 'rgba(140,190,255,.7)'; x.fillRect(c, y, 6, 8); }
    }
  }, true);
}
function skyTex() {
  return canvasTex(16, 512, (x, w, h) => {
    const g = x.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#04050b'); g.addColorStop(.42, '#0b1024'); g.addColorStop(.49, '#2a1f3a');
    g.addColorStop(.505, '#5a3141'); g.addColorStop(.52, '#1a1420'); g.addColorStop(1, '#0d0b12');
    x.fillStyle = g; x.fillRect(0, 0, w, h);
  });
}

// ------------------------------------------------------------------ geometry helpers
const M = {};
function mats() {
  const std = (c, m, r, e) => new THREE.MeshStandardMaterial({ color: c, metalness: m, roughness: r, emissive: e || 0x000000 });
  M.body = new THREE.MeshPhysicalMaterial({ color: 0xff5a0a, metalness: .3, roughness: .28, clearcoat: 1, clearcoatRoughness: .08 });
  M.black = std(0x101114, .3, .55);
  M.gloss = new THREE.MeshPhysicalMaterial({ color: 0x0b0c0f, metalness: .2, roughness: .25, clearcoat: .8 });
  M.frame = std(0x25282e, .8, .35);
  M.metal = std(0xb9c0c8, 1, .22);
  M.gold = std(0xd4a017, 1, .3);
  M.rubber = std(0x0b0b0c, 0, .9);
  M.rim = std(0x16181c, .7, .35);
  M.disc = std(0x8f969e, 1, .4);
  M.engine = std(0x30343b, .85, .45);
  M.seat = std(0x141416, 0, .85);
  M.lens = new THREE.MeshStandardMaterial({ color: 0xffffff, emissive: 0xeaf2ff, emissiveIntensity: 2.2 });
  brakeMat = M.tail = new THREE.MeshStandardMaterial({ color: 0x400000, emissive: 0xff1a0a, emissiveIntensity: 1.2 });
  M.amberOff = new THREE.MeshStandardMaterial({ color: 0x5a3a05, emissive: 0x000000 });
  M.amberOn = new THREE.MeshStandardMaterial({ color: 0xffb000, emissive: 0xffa000, emissiveIntensity: 3 });
  M.jacket = std(0xd8f20f, 0, .7);
  M.leather = std(0x16171a, .1, .6);
  M.reflect = std(0xdde6ee, .6, .25, 0x222831);
  M.helmet = new THREE.MeshPhysicalMaterial({ color: 0xf2f4f7, roughness: .2, clearcoat: 1 });
  M.visor = new THREE.MeshPhysicalMaterial({ color: 0x0a0d12, metalness: .9, roughness: .05 });
  M.plate = new THREE.MeshStandardMaterial({ map: plateTex(), roughness: .6 });
}
function mesh(geo, mat, x = 0, y = 0, z = 0, parent) {
  const m = new THREE.Mesh(geo, mat); m.position.set(x, y, z); m.castShadow = true; m.receiveShadow = true;
  (parent || bike).add(m); return m;
}
const UP = new THREE.Vector3(0, 1, 0);
function rod(a, b, r, mat, parent, capsule) {
  const A = new THREE.Vector3(...a), B = new THREE.Vector3(...b), d = B.clone().sub(A), L = d.length();
  const geo = capsule ? new THREE.CapsuleGeometry(r, Math.max(.001, L), 6, 12) : new THREE.CylinderGeometry(r, r, L, 12);
  const m = mesh(geo, mat, 0, 0, 0, parent);
  m.position.copy(A).add(B).multiplyScalar(.5);
  m.quaternion.setFromUnitVectors(UP, d.normalize());
  return m;
}
function box(w, h, l, mat, x, y, z, parent, rx = 0) { const m = mesh(new THREE.BoxGeometry(w, h, l), mat, x, y, z, parent); m.rotation.x = rx; return m; }

// ------------------------------------------------------------------ motorcycle
// bike frame: x right, y up, -z forward. Rear axle z=+0.70, front z=-0.70, wheel radius 0.31 m
function wheel(z, front) {
  const g = new THREE.Group(); g.position.set(0, .31, z); bike.add(g);
  const tyre = new THREE.Mesh(new THREE.TorusGeometry(.252, .062, 16, 48), M.rubber); tyre.rotation.y = Math.PI / 2; tyre.castShadow = true; g.add(tyre);
  const rim = new THREE.Mesh(new THREE.TorusGeometry(.215, .014, 8, 40), M.rim); rim.rotation.y = Math.PI / 2; g.add(rim);
  const stripe = new THREE.Mesh(new THREE.TorusGeometry(.205, .006, 6, 40), M.body); stripe.rotation.y = Math.PI / 2; stripe.position.x = .03; g.add(stripe);
  for (let i = 0; i < 5; i++) {
    const s = new THREE.Mesh(new THREE.BoxGeometry(.02, .2, .03), M.rim); s.position.y = .1;
    const p = new THREE.Group(); p.rotation.x = i * Math.PI * 2 / 5; p.add(s); g.add(p);
  }
  const hub = new THREE.Mesh(new THREE.CylinderGeometry(.045, .045, .16, 16), M.metal); hub.rotation.z = Math.PI / 2; g.add(hub);
  const disc = new THREE.Mesh(new THREE.CylinderGeometry(front ? .155 : .11, front ? .155 : .11, .006, 32), M.disc); disc.rotation.z = Math.PI / 2; disc.position.x = front ? .075 : -.07; g.add(disc);
  if (front) { const d2 = disc.clone(); d2.position.x = -.075; g.add(d2); }
  return g;
}
function buildBike() {
  bike = new THREE.Group();
  wheelR = wheel(.70, false); wheelF = wheel(-.70, true);
  // front fork (rake 24 deg), USD gold lower legs, triple clamps, bars, mirrors, headlight
  const rake = 24 * D2R, ax = [0, .31, -.70], top = [0, .31 + .76 * Math.cos(rake), -.70 + .76 * Math.sin(rake)];
  const mid = [0, .31 + .38 * Math.cos(rake), -.70 + .38 * Math.sin(rake)];
  for (const sx of [-.085, .085]) {
    rod([sx, ax[1], ax[2]], [sx, mid[1], mid[2]], .028, M.gold);
    rod([sx, mid[1], mid[2]], [sx, top[1], top[2]], .022, M.black);
  }
  box(.22, .04, .08, M.frame, 0, top[1] - .02, top[2]);
  box(.2, .035, .07, M.frame, 0, mid[1] + .08, mid[2] + .04);
  rod([-.37, top[1] + .05, top[2] + .07], [.37, top[1] + .05, top[2] + .07], .012, M.black);
  for (const sx of [-1, 1]) {
    rod([sx * .3, top[1] + .05, top[2] + .07], [sx * .37, top[1] + .05, top[2] + .07], .018, M.rubber);
    rod([sx * .22, top[1] + .06, top[2] + .07], [sx * .3, top[1] + .26, top[2] + .1], .006, M.black);
    const mir = mesh(new THREE.SphereGeometry(.055, 16, 8), M.gloss, sx * .31, top[1] + .29, top[2] + .1); mir.scale.set(1.3, .7, .35);
  }
  const hl = mesh(new THREE.CylinderGeometry(.085, .095, .09, 24), M.black, 0, top[1] - .12, top[2] - .1); hl.rotation.x = Math.PI / 2 - .25;
  const lens = mesh(new THREE.CircleGeometry(.075, 24), M.lens, 0, top[1] - .12, top[2] - .153); lens.rotation.set(-.25, Math.PI, 0, 'YXZ');
  box(.03, .02, .02, M.gloss, 0, top[1] + .02, top[2] - .05);
  // front mudguard
  const fg = mesh(new THREE.CylinderGeometry(.29, .29, .12, 24, 1, true, -.3, 1.9), M.gloss, 0, .31, -.70); fg.rotation.z = Math.PI / 2; fg.rotation.y = 0;
  // trellis frame: steering head -> swingarm pivot, both sides, with braces
  const head = [0, top[1] - .05, top[2] + .04], piv = .46;
  for (const sx of [-.12, .12]) {
    rod([sx * .5, head[1], head[2]], [sx, .78, -.05], .016, M.frame);
    rod([sx, .78, -.05], [sx, piv + .05, .12], .016, M.frame);
    rod([sx * .5, head[1] - .1, head[2] + .02], [sx, .5, -.18], .016, M.frame);
    rod([sx, .5, -.18], [sx, piv, .12], .016, M.frame);
    rod([sx, .78, -.05], [sx, .5, -.18], .012, M.frame);
    rod([sx, .78, -.05], [sx * .9, .86, .5], .013, M.frame);            // subframe
    rod([sx, piv + .05, .12], [sx * .9, .86, .5], .012, M.frame);
  }
  // engine: crankcase, cylinder block, head, side covers
  box(.30, .24, .40, M.engine, 0, .36, -.10);
  const blk = box(.26, .22, .16, M.engine, 0, .56, -.20); blk.rotation.x = .35;
  for (let i = 0; i < 6; i++) { const f = box(.28, .012, .17, M.metal, 0, .5 + i * .03, -.2 - i * .01); f.rotation.x = .35; }
  for (const sx of [-1, 1]) { const c = mesh(new THREE.CylinderGeometry(.11, .11, .03, 24), M.frame, sx * .16, .36, -.04); c.rotation.z = Math.PI / 2; }
  box(.16, .06, .14, M.metal, 0, .2, -.06);                                // sump
  // exhaust: headers under the engine to a right-side muffler, angled up
  rod([.06, .5, -.34], [.08, .2, -.28], .025, M.metal);
  rod([-.06, .5, -.34], [.04, .2, -.30], .025, M.metal);
  rod([.06, .2, -.28], [.17, .3, .25], .03, M.metal);
  const muff = rod([.17, .3, .25], [.2, .48, .62], .065, M.metal);
  const tip = mesh(new THREE.CylinderGeometry(.045, .045, .02, 20), M.black, .2, .48, .62); tip.quaternion.copy(muff.quaternion);
  // swingarm and shock
  for (const sx of [-.11, .11]) { const a = rod([sx, piv, .12], [sx * .9, .31, .70], .03, M.frame); a.scale.set(1, 1, 1.6); }
  rod([0, .58, .05], [0, piv + .02, .34], .03, M.gold);
  // tank (sculpted), knee scoops, air box cover
  const tank = mesh(new THREE.SphereGeometry(.2, 32, 20), M.body, 0, .93, -.18); tank.scale.set(.95, .62, 1.35);
  for (const sx of [-1, 1]) { const sc = mesh(new THREE.SphereGeometry(.09, 16, 10), M.gloss, sx * .17, .86, -.26); sc.scale.set(.35, .8, 1.5); }
  const cap = mesh(new THREE.CylinderGeometry(.035, .035, .02, 16), M.metal, 0, 1.055, -.2);
  // seat, tail unit, tail light, indicators, hugger, plate
  const seat = box(.25, .07, .5, M.seat, 0, .88, .22, bike, -.06);
  tail = new THREE.Group(); bike.add(tail);
  const tg = new THREE.Shape(); tg.moveTo(0, 0); tg.lineTo(.42, .12); tg.lineTo(.44, .2); tg.lineTo(0, .1); tg.closePath();
  const tgeo = new THREE.ExtrudeGeometry(tg, { depth: .2, bevelEnabled: true, bevelThickness: .02, bevelSize: .02, bevelSegments: 3 });
  const tm = mesh(tgeo, M.body, .1, .8, .36, tail); tm.rotation.y = -Math.PI / 2; tm.position.x = .1;
  const tl = box(.14, .035, .03, M.tail, 0, .95, .79, tail); tl.rotation.x = .2;
  for (const sx of [-1, 1]) {
    rod([sx * .05, .78, .78], [sx * .13, .76, .8], .006, M.black, tail);
    const im = box(.04, .025, .03, M.amberOff, sx * .15, .76, .81, tail); ind.push(im);
  }
  rod([0, .74, .74], [0, .6, .84], .008, M.black, tail);
  const pl = mesh(new THREE.PlaneGeometry(.2, .1), M.plate, 0, .58, .865, tail);
  const hug = mesh(new THREE.CylinderGeometry(.29, .29, .1, 24, 1, true, 3.5, 1.3), M.gloss, 0, .31, .70); hug.rotation.z = Math.PI / 2;
  // footpegs, levers, side stand (up)
  for (const sx of [-1, 1]) { rod([sx * .12, .38, .2], [sx * .2, .38, .2], .012, M.metal); }
  // lights
  headSpot = new THREE.SpotLight(0xf2f6ff, 60, 70, .42, .45, 1.4);
  headSpot.position.set(0, top[1] - .12, top[2] - .2); headSpot.castShadow = false;
  const tgt = new THREE.Object3D(); tgt.position.set(0, -2, -20); bike.add(tgt); headSpot.target = tgt; bike.add(headSpot);
  tailLamp = new THREE.PointLight(0xff2010, .4, 3, 2); tailLamp.position.set(0, .9, 1.15); bike.add(tailLamp);
  const glow = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex('rgba(255,250,235,1)', 'rgba(255,240,220,0)'), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
  glow.position.set(0, top[1] - .12, top[2] - .2); glow.scale.set(.7, .7, .7); bike.add(glow);
  bike.userData.tailGlow = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex('rgba(255,40,20,1)', 'rgba(255,20,0,0)'), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
  bike.userData.tailGlow.position.set(0, .95, .82); bike.userData.tailGlow.scale.set(.28, .18, .28); tail.add(bike.userData.tailGlow);
}

// ------------------------------------------------------------------ rider (sport riding pose and a lying pose)
function limb(par, a, b, r, mat) { return rod(a, b, r, mat, par, true); }
function buildRider(lying) {
  const g = new THREE.Group();
  const P = lying ? {
    hip: [0, .14, .25], sh: [0, .16, -.30], head: [0, .17, -.55], hand: [[-.45, .06, -.45], [.38, .05, -.62]], elb: [[-.3, .1, -.3], [.3, .1, -.42]],
    knee: [[-.15, .12, .7], [.2, .14, .62]], foot: [[-.2, .07, 1.08], [.36, .07, .95]] } : {
    hip: [0, .95, .22], sh: [0, 1.36, -.08], head: [0, 1.53, -.2], hand: [[-.33, 1.06, -.36], [.33, 1.06, -.36]], elb: [[-.27, 1.15, -.17], [.27, 1.15, -.17]],
    knee: [[-.21, .79, -.14], [.21, .79, -.14]], foot: [[-.19, .4, .19], [.19, .4, .19]] };
  const w = lying ? [0, .0, 0] : [0, 0, 0];
  // torso (jacket) + reflective bands + back protector
  limb(g, P.hip, P.sh, .16, M.jacket);
  const back = rod([0, P.hip[1] + .05, P.hip[2] + .05], [0, P.sh[1], P.sh[2] + .06], .1, M.leather, g, true); back.scale.set(1.15, 1, .6);
  for (const t of [.35, .62]) {
    const p = [0, P.hip[1] + (P.sh[1] - P.hip[1]) * t, P.hip[2] + (P.sh[2] - P.hip[2]) * t];
    const band = mesh(new THREE.TorusGeometry(.165, .012, 6, 24), M.reflect, ...p, g);
    band.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), new THREE.Vector3(0, P.sh[1] - P.hip[1], P.sh[2] - P.hip[2]).normalize());
  }
  // arms (jacket) and gloves
  for (const i of [0, 1]) {
    const sx = i ? 1 : -1, shp = [sx * .19, P.sh[1] - .02, P.sh[2]];
    limb(g, shp, P.elb[i], .055, M.jacket); limb(g, P.elb[i], P.hand[i], .048, M.jacket);
    mesh(new THREE.SphereGeometry(.05, 12, 8), M.leather, ...P.hand[i], g);
    const hp = [sx * .11, P.hip[1], P.hip[2]];
    limb(g, hp, P.knee[i], .075, M.leather); limb(g, P.knee[i], P.foot[i], .06, M.leather);
    const boot = box(.09, .08, .2, M.rubber, P.foot[i][0], P.foot[i][1], P.foot[i][2] - .04, g);
    mesh(new THREE.SphereGeometry(.07, 12, 8), M.reflect, ...P.knee[i], g).scale.set(.7, .7, .5);   // knee slider
  }
  // helmet with visor and stripe
  const hel = mesh(new THREE.SphereGeometry(.145, 28, 20), M.helmet, ...P.head, g); hel.scale.set(1, 1, 1.12);
  const vis = mesh(new THREE.SphereGeometry(.149, 28, 12, -Math.PI / 2 - .95, 1.9, 1.15, .75), M.visor, ...P.head, g); vis.scale.set(1.01, 1.01, 1.13);
  const str = mesh(new THREE.TorusGeometry(.146, .012, 6, 30, Math.PI), M.body, ...P.head, g); str.rotation.y = Math.PI / 2; str.scale.set(1, 1, 1.12);
  if (lying) g.rotation.y = .4;
  return g;
}

// ------------------------------------------------------------------ world
function buildWorld() {
  scene.fog = new THREE.FogExp2(0x1a1524, .011);
  const sky = new THREE.Mesh(new THREE.SphereGeometry(600, 32, 16), new THREE.MeshBasicMaterial({ map: skyTex(), side: THREE.BackSide, fog: false, depthWrite: false }));
  sky.renderOrder = -2; scene.add(sky); scene.userData.sky = sky;
  const sp = [], r = rnd(3);
  for (let i = 0; i < 900; i++) { const a = r() * Math.PI * 2, e = .08 + r() * 1.3; sp.push(Math.cos(a) * Math.cos(e) * 550, Math.sin(e) * 550, Math.sin(a) * Math.cos(e) * 550); }
  const sg = new THREE.BufferGeometry(); sg.setAttribute('position', new THREE.Float32BufferAttribute(sp, 3));
  stars = new THREE.Points(sg, new THREE.PointsMaterial({ color: 0xffffff, size: 1.6, sizeAttenuation: false, fog: false, transparent: true, opacity: .8 }));
  scene.add(stars);
  const moon = new THREE.Mesh(new THREE.SphereGeometry(9, 24, 16), new THREE.MeshBasicMaterial({ color: 0xffe6c8, fog: false }));
  moon.position.set(-260, 150, -380); stars.add(moon);
  const mg = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex('rgba(255,220,190,.7)', 'rgba(255,200,160,0)'), fog: false, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
  mg.scale.set(90, 90, 1); moon.add(mg);
  // lights
  scene.add(new THREE.HemisphereLight(0x6a7cb0, 0x3a2a20, 1.6));
  const moonL = new THREE.DirectionalLight(0xc0ccff, 2.2);
  moonL.castShadow = true; moonL.shadow.mapSize.set(2048, 2048);
  Object.assign(moonL.shadow.camera, { left: -10, right: 10, top: 10, bottom: -10, near: 1, far: 80 });
  moonL.shadow.bias = -.0005; moonL.shadow.normalBias = .02;
  scene.add(moonL); scene.add(moonL.target); scene.userData.moonL = moonL;
  // ground
  groundTex = asphaltTex(); groundTex.repeat.set(60, 60);
  const bump = groundTex.clone(); bump.colorSpace = THREE.NoColorSpace;
  ground = new THREE.Mesh(new THREE.PlaneGeometry(600, 600), new THREE.MeshStandardMaterial({ map: groundTex, roughness: .93, metalness: 0, bumpMap: bump, bumpScale: 1.2 }));
  ground.rotation.x = -Math.PI / 2; ground.receiveShadow = true; scene.add(ground);
  // floodlight towers on a 60 m grid (world fixed): poles, lamp glows, light pools
  const poleGeo = new THREE.CylinderGeometry(.12, .2, 14, 8); poleGeo.translate(0, 7, 0);
  towers = new THREE.InstancedMesh(poleGeo, new THREE.MeshStandardMaterial({ color: 0x2b2f36, metalness: .7, roughness: .5 }), 64);
  towers.castShadow = true; scene.add(towers);
  const lg = new THREE.BufferGeometry(); lg.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(64 * 3), 3));
  lampPts = new THREE.Points(lg, new THREE.PointsMaterial({ map: glowTex('rgba(255,214,150,1)', 'rgba(255,190,120,0)'), size: 7, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
  scene.add(lampPts);
  const poolGeo = new THREE.PlaneGeometry(30, 30); poolGeo.rotateX(-Math.PI / 2);
  pools = new THREE.InstancedMesh(poolGeo, new THREE.MeshBasicMaterial({ map: glowTex('rgba(255,175,95,.6)', 'rgba(255,150,70,0)'), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }), 64);
  pools.renderOrder = 1; scene.add(pools);
  // distant city ring (fog-free so it reads as a skyline)
  const wt = windowsTex();
  const bm = new THREE.MeshBasicMaterial({ map: wt, fog: false, color: 0xaab0c8 });
  skyline = new THREE.InstancedMesh(new THREE.BoxGeometry(1, 1, 1), bm, 160);
  const rr = rnd(9), m4 = new THREE.Matrix4(), q = new THREE.Quaternion();
  for (let i = 0; i < 160; i++) {
    const a = i / 160 * Math.PI * 2 + rr() * .02, d = 300 + rr() * 60, w = 12 + rr() * 22, h = 18 + rr() * (rr() < .15 ? 110 : 55);
    q.setFromAxisAngle(UP, -a);
    m4.compose(new THREE.Vector3(Math.cos(a) * d, h / 2 - 2, Math.sin(a) * d), q, new THREE.Vector3(w, h, w));
    skyline.setMatrixAt(i, m4);
  }
  scene.add(skyline);
  // telemetry trail (path the unit says the bike took)
  const tgeo = new THREE.BufferGeometry(); tgeo.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(600 * 3), 3));
  trailLine = new THREE.Line(tgeo, new THREE.LineBasicMaterial({ color: 0x22d3ee, transparent: true, opacity: .55 }));
  scene.add(trailLine);
  // sparks
  const sg2 = new THREE.BufferGeometry(); sg2.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(400 * 3), 3));
  sparks = new THREE.Points(sg2, new THREE.PointsMaterial({ color: 0xffa040, size: .09, blending: THREE.AdditiveBlending, transparent: true, depthWrite: false }));
  scene.add(sparks);
  for (let i = 0; i < 400; i++) sparkData.push({ l: 0, p: new THREE.Vector3(), v: new THREE.Vector3() });
}

function placeTowers() {
  const m4 = new THREE.Matrix4(), q = new THREE.Quaternion(), one = new THREE.Vector3(1, 1, 1);
  const pos = lampPts.geometry.attributes.position;
  const gx = Math.round(S.x / 60), gz = Math.round(S.z / 60);
  let n = 0;
  for (let i = -4; i <= 4; i++) for (let j = -4; j <= 4; j++) {
    if (n >= 64) break;
    const x = (gx + i) * 60 + 30, z = (gz + j) * 60 + 30;
    if (Math.hypot(x - S.x, z - S.z) > 230) continue;
    m4.compose(new THREE.Vector3(x, 0, z), q, one); towers.setMatrixAt(n, m4);
    m4.compose(new THREE.Vector3(x, .03, z), q, one); pools.setMatrixAt(n, m4);
    pos.setXYZ(n, x, 14.2, z); n++;
  }
  towers.count = pools.count = n; towers.instanceMatrix.needsUpdate = pools.instanceMatrix.needsUpdate = true;
  pos.needsUpdate = true; lampPts.geometry.setDrawRange(0, n);
}

// ------------------------------------------------------------------ public API
export function init(c) {
  canvas = c;
  R = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance', preserveDrawingBuffer: true });
  R.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
  R.outputColorSpace = THREE.SRGBColorSpace; R.toneMapping = THREE.ACESFilmicToneMapping; R.toneMappingExposure = 1.55;
  R.shadowMap.enabled = true; R.shadowMap.type = THREE.PCFSoftShadowMap;
  scene = new THREE.Scene();
  cam = new THREE.PerspectiveCamera(52, 2, .1, 1500);
  mats(); buildWorld(); buildBike();
  leanPivot = new THREE.Group(); pitchPivot = new THREE.Group();
  const root = new THREE.Group(); root.add(leanPivot); leanPivot.add(pitchPivot); pitchPivot.add(bike);
  rider = buildRider(false); bike.add(rider);
  riderLying = buildRider(true); riderLying.visible = false; scene.add(riderLying);
  scene.add(root); scene.userData.root = root;
  clock = new THREE.Clock();
  ready = true;
  requestAnimationFrame(loop);
}

export function setTarget(t) {
  const amax = t.amax || 1;
  if (amax > 1.6) { S.bounceV -= Math.min(2.5, (amax - 1) * .45); if (amax > 3.5) S.shake = Math.min(.5, amax * .04); }
  T = t;
}

let visible = true;
export function setVisible(v) { if (v && !visible) clock.getDelta(); visible = v; }

function spring(x, v, target, w, dt) {          // critically damped second-order follower
  const a = w * w * (target - x) - 2 * w * v;
  v += a * dt; x += v * dt; return [x, v];
}

function loop() {
  requestAnimationFrame(loop);
  if (!ready || !visible) return;
  const dt = Math.min(.05, clock.getDelta());
  const w = canvas.clientWidth, h = canvas.clientHeight;
  if (!w || !h) return;
  if (canvas.width !== Math.round(w * R.getPixelRatio()) || canvas.height !== Math.round(h * R.getPixelRatio())) { R.setSize(w, h, false); cam.aspect = w / h; cam.updateProjectionMatrix(); }
  step(dt);
  R.render(scene, cam);
  window.RS3D_FRAMES = (window.RS3D_FRAMES || 0) + 1;
  if (window.RS3D_DEBUG) document.getElementById('hud-note').textContent = 'frames ' + window.RS3D_FRAMES + ' ' + w + 'x' + h + ' v ' + S.v.toFixed(1) + ' cam ' + cam.position.toArray().map(v => v.toFixed(1)).join(',');
}

function step(dt) {
  const now = performance.now();
  // ---- motion from telemetry
  const vT = Math.max(0, T.kmh / 3.6);
  [S.v] = [S.v + (vT - S.v) * Math.min(1, dt * 2.2)];
  if (vT < .2 && S.v < .15) S.v = 0;
  S.acc = (S.v - S.prevV) / Math.max(dt, 1e-3); S.prevV = S.v;
  const leanT = Math.max(-95, Math.min(95, T.lean || 0)) * D2R;
  [S.lean, S.leanV] = spring(S.lean, S.leanV, leanT, T.down ? 5.5 : 7, dt);
  // yaw from the coordinated-turn relation while riding; a fallen bike slides straight
  if (!T.down && S.v > 1.5 && Math.abs(S.lean) < 1.1) S.psi += G * Math.tan(S.lean) / S.v * dt;
  S.x += -Math.sin(S.psi) * S.v * dt; S.z += -Math.cos(S.psi) * S.v * dt;
  // pitch: brake dive / squat (~1 deg per 0.25 g), plus the unit's pitch when the bike is down
  const pitchT = T.down ? (T.pitch || 0) * D2R * .5 : Math.max(-.06, Math.min(.04, -S.acc * .0075));
  [S.pitch, S.pitchV] = spring(S.pitch, S.pitchV, pitchT, 6, dt);
  // suspension: damped spring kicked by impacts
  S.bounceV += (-S.bounce * 220 - S.bounceV * 18) * dt; S.bounce += S.bounceV * dt;
  S.wheel += S.v / .31 * dt;
  S.shake *= Math.pow(.03, dt);

  const root = scene.userData.root;
  root.position.set(S.x, 0, S.z); root.rotation.y = S.psi;
  // roll about the tyre contact line; lift so the bike rests on bar end / peg instead of sinking
  const phi = S.lean, sp = Math.abs(Math.sin(phi)), cp = Math.cos(phi);
  let lift = 0;
  for (const [px, py] of [[.37, 1.05], [.2, .38], [.21, .48], [.2, .79]]) lift = Math.max(lift, px * sp - py * cp + .02);
  leanPivot.rotation.z = phi; leanPivot.position.y = lift * Math.min(1, sp * 1.4) + Math.max(-.06, Math.min(.06, S.bounce * .05));
  pitchPivot.rotation.x = S.pitch; pitchPivot.position.z = 0;
  wheelF.rotation.x = -S.wheel; wheelR.rotation.x = -S.wheel;

  // rider separates when the bike goes down; slides and comes to rest beside it
  if (T.down && !S.riderOff) {
    const side = T.side || Math.sign(phi) || 1;
    S.riderOff = { x: S.x, z: S.z, vx: -Math.sin(S.psi) * S.v * .85, vz: -Math.cos(S.psi) * S.v * .85, side, rot: 0, t: 0 };
    rider.visible = false; riderLying.visible = true;
  }
  if (!T.down && S.riderOff && T.det === 1) { S.riderOff = null; rider.visible = true; riderLying.visible = false; }
  if (S.riderOff) {
    // the rider separates and slides to a stop a little ahead and to the side of the bike
    const r = S.riderOff; r.t += dt;
    const k = Math.min(1, r.t / 1.6), e = 1 - Math.pow(1 - k, 3);
    const f2 = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), r2 = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
    const p = new THREE.Vector3(S.x, 0, S.z).addScaledVector(f2, .3 + .7 * e).addScaledVector(r2, -r.side * (.5 + 1.1 * e));
    riderLying.position.copy(p);
    riderLying.rotation.y = S.psi + r.side * (.6 + 1.0 * e);
  }
  // lights
  const brake = S.acc < -1.0 || T.sos === 2 || T.sos === 3;
  brakeMat.emissiveIntensity = brake ? 3 : 1; tailLamp.intensity = brake ? 1.2 : .4;
  const blink = (T.sos === 2 || T.sos === 3) && Math.floor(now / 380) % 2 === 0;
  for (const m of ind) m.material = blink ? M.amberOn : M.amberOff;
  headSpot.intensity = T.down ? 25 : 60;

  // sparks while sliding on its side
  const pos = sparks.geometry.attributes.position;
  if (T.down && S.v > 1.2) {
    for (let k = 0; k < 8; k++) {
      const s = sparkData.find(p => p.l <= 0); if (!s) break;
      const side = T.side || 1, f = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), rgt = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
      s.p.set(S.x, .05, S.z).addScaledVector(rgt, -side * (.4 + Math.random() * .5)).addScaledVector(f, (Math.random() - .5) * 1.2);
      s.v.copy(f).multiplyScalar(S.v * (.3 + Math.random() * .5)).addScaledVector(rgt, (Math.random() - .5) * 3); s.v.y = 1 + Math.random() * 3;
      s.l = .3 + Math.random() * .4;
    }
  }
  sparkData.forEach((s, i) => {
    if (s.l > 0) { s.l -= dt; s.v.y -= 9.8 * dt; s.p.addScaledVector(s.v, dt); if (s.p.y < 0) { s.p.y = 0; s.v.y *= -.3; } pos.setXYZ(i, s.p.x, s.p.y, s.p.z); }
    else pos.setXYZ(i, 0, -50, 0);
  });
  pos.needsUpdate = true;

  // trail
  const last = S.trail[S.trail.length - 1];
  if (!last || Math.hypot(S.x - last[0], S.z - last[1]) > .6) { S.trail.push([S.x, S.z]); if (S.trail.length > 600) S.trail.shift(); }
  const tp = trailLine.geometry.attributes.position;
  S.trail.forEach((p, i) => tp.setXYZ(i, p[0], .03, p[1]));
  tp.needsUpdate = true; trailLine.geometry.setDrawRange(0, S.trail.length);

  // world follows (texture-aligned) and towers stay world-fixed
  const tile = 10;
  ground.position.set(Math.round(S.x / tile) * tile, 0, Math.round(S.z / tile) * tile);
  placeTowers();
  const ml = scene.userData.moonL;
  ml.position.set(S.x - 8, 18, S.z - 6); ml.target.position.set(S.x, 0, S.z);

  // camera: rigid chase behind the bike (heading smoothed, no positional lag), swings to a
  // side view when the bike is down
  S.camPsi = S.camPsi === undefined ? S.psi : S.camPsi + (S.psi - S.camPsi) * Math.min(1, dt * 4);
  const cf = new THREE.Vector3(-Math.sin(S.camPsi), 0, -Math.cos(S.camPsi)), cr = new THREE.Vector3(Math.cos(S.camPsi), 0, -Math.sin(S.camPsi));
  const fwd = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), right = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
  const bp = new THREE.Vector3(S.x, 0, S.z);
  let want, look;
  if (T.down) {
    const side = T.side || 1;
    S.downT = (S.downT || 0) + dt;
    const k = Math.min(1, S.downT / 2.5);
    const chase = bp.clone().addScaledVector(cf, -4.6).add(new THREE.Vector3(0, 1.9, 0));
    const sideV = bp.clone().addScaledVector(fwd, -1.2).addScaledVector(right, -side * 5.2).add(new THREE.Vector3(0, 2.6, 0));
    want = chase.lerp(sideV, k * k * (3 - 2 * k));
    look = bp.clone().addScaledVector(right, -side * .9).addScaledVector(fwd, .6).add(new THREE.Vector3(0, .2, 0));
  } else {
    S.downT = 0;
    want = bp.clone().addScaledVector(cf, -4.6).add(new THREE.Vector3(0, 1.85, 0)).addScaledVector(cr, -Math.sin(S.lean) * .6);
    look = bp.clone().addScaledVector(cf, 3.0).add(new THREE.Vector3(0, .55, 0));
  }
  const insp = new URLSearchParams(location.search).get('cam');
  if (insp) {                                     // inspection views for checking the model
    const o = { side: [0, 1.0, 0, 3.4, .55], rear: [-3.2, 1.2, 0, .6, .7], front: [3.4, 1.2, .8, 0, .7], top: [-.01, 4.2, 0, 0, .3] }[insp] || [0, 1, 0, 3.4, .55];
    want = bp.clone().addScaledVector(fwd, o[0]).addScaledVector(right, o[3]).add(new THREE.Vector3(0, o[1], 0)).addScaledVector(right, o[2]);
    look = bp.clone().add(new THREE.Vector3(0, o[4], 0));
    S.camLook.copy(look);
  }
  S.camPos.copy(want);
  S.camLook.lerp(look, Math.min(1, dt * 8));  cam.position.copy(S.camPos);
  if (S.shake > .01) cam.position.add(new THREE.Vector3((Math.random() - .5) * S.shake, (Math.random() - .5) * S.shake, 0));
  cam.lookAt(S.camLook);
  cam.fov = T.down ? 50 : 54 + Math.min(10, S.v * .3); cam.updateProjectionMatrix();
  scene.userData.sky.position.copy(cam.position); stars.position.copy(cam.position);
  skyline.position.set(cam.position.x, 0, cam.position.z);
}
