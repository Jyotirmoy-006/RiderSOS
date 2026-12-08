// RiderSOS live ride scene (three.js, MIT; Poly Haven CC0 sky and textures).
//
// Scenario rides: the road IS the simulator's course (course.json, written by webd when a
// scenario starts), so the bike rides a real road with real curves. The bike is placed on that
// course by the unit's own sensor clock; its lean, fall side, impacts and the alert state come
// from the unit's telemetry. After a crash the bike keeps the simulator's slide, which leaves
// the road on the tangent of the curve, as a real slide does.
// Phone rides (no course): the road is built from the path integrated from GNSS speed and the
// unit's lean (yaw rate = g * tan(lean) / v) and extended straight ahead.
// SPDX-License-Identifier: MIT
import * as THREE from 'three';
import { RGBELoader } from './RGBELoader.js';

const G = 9.81, D2R = Math.PI / 180, ROAD_HALF = 3.5, LANE = 1.75;
let R, scene, cam, canvas, clock, ready = false, root, leanPivot, pitchPivot, bike, wheelF, wheelR, rider, riderLying;
let headSpot, tailLamp, brakeMat, ind = [], world = null, lampLights = [], sparks, sparkData = [];
const S = { x: 0, z: 0, psi: 0, v: 0, lean: 0, leanV: 0, pitch: 0, pitchV: 0, bounce: 0, bounceV: 0, prevV: 0, acc: 0,
  wheel: 0, shake: 0, riderOff: null, camPsi: 0, camPos: new THREE.Vector3(0, 2, 6), camLook: new THREE.Vector3(), downT: 0,
  free: [], tl: 0, mode: 'free', lastRebuild: 0 };
let T = { kmh: 0, lean: 0, pitch: 0, down: false, sos: 6, det: 0, amax: 1, side: 1, link: false, st: 0, course: 0 };
let course = null, courseSeq = -1, courseUrl = 'course.json';
const TEX = {};

// ------------------------------------------------------------------ helpers
const UP = new THREE.Vector3(0, 1, 0);
function rnd(seed) { let s = (seed >>> 0) % 2147483646 + 1; return () => (s = (s * 16807) % 2147483647) / 2147483647; }
function canvasTex(w, h, draw, repeat) {
  const c = document.createElement('canvas'); c.width = w; c.height = h; draw(c.getContext('2d'), w, h);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8;
  if (repeat) t.wrapS = t.wrapT = THREE.RepeatWrapping; return t;
}
function glowTex(r, g, b) {
  return canvasTex(128, 128, (x, w) => {
    const gr = x.createRadialGradient(w / 2, w / 2, 0, w / 2, w / 2, w / 2);
    gr.addColorStop(0, `rgba(${r},${g},${b},1)`); gr.addColorStop(.2, `rgba(${r},${g},${b},.5)`); gr.addColorStop(1, `rgba(${r},${g},${b},0)`);
    x.fillStyle = gr; x.fillRect(0, 0, w, w);
  });
}
function loadTex(url, rep, srgb = true) {
  const t = new THREE.TextureLoader().load(url); t.wrapS = t.wrapT = THREE.RepeatWrapping; t.anisotropy = 8;
  if (srgb) t.colorSpace = THREE.SRGBColorSpace; if (rep) t.repeat.set(rep, rep); return t;
}
// facade: 20 px = one 2.5 m bay, 24 px = one 3 m floor; window ~1.3 x 1.6 m with a frame and sill
function facade(seed, emissive) {
  return canvasTex(256, 512, (x, w, h) => {
    const r = rnd(seed), rw = rnd(seed * 31 + 7), rc = rnd(seed * 17 + 3), base = [[92, 86, 80], [70, 74, 80], [110, 98, 84], [60, 62, 66]][seed % 4];
    x.fillStyle = emissive ? '#000' : `rgb(${base})`; x.fillRect(0, 0, w, h);
    if (!emissive) {                                    // weathering and floor slabs
      for (let i = 0; i < 1400; i++) { x.fillStyle = `rgba(0,0,0,${r() * .06})`; x.fillRect(rw() * w, rw() * h, 2 + rw() * 6, 2 + rw() * 10); }
      x.fillStyle = 'rgba(0,0,0,.18)'; for (let y = 0; y < h; y += 24) x.fillRect(0, y, w, 2);
    }
    for (let y = 6; y < h - 6; y += 24) for (let c = 4; c < w - 4; c += 20) {
      const lit = r() < .32, warm = r() < .7, blind = r();
      if (emissive) {
        if (lit) { x.fillStyle = warm ? `rgb(${200 + rc() * 55 | 0},${140 + rc() * 40 | 0},${70 + rc() * 40 | 0})` : 'rgb(140,175,220)'; x.fillRect(c + 2, y + 2, 9, 11); }
      } else {
        x.fillStyle = 'rgba(30,30,32,.9)'; x.fillRect(c, y, 13, 15);           // frame
        x.fillStyle = lit ? (warm ? '#e8c08a' : '#a9c4e8') : (blind < .5 ? '#1c2026' : '#262a30'); x.fillRect(c + 2, y + 2, 9, 11);
        x.fillStyle = 'rgba(200,200,200,.35)'; x.fillRect(c - 1, y + 15, 15, 2);  // sill
      }
    }
  }, true);
}
const windowsTex = seed => facade(seed, false), windowsEmissive = seed => facade(seed, true);function plateTex() {
  return canvasTex(256, 128, (x, w, h) => {
    x.fillStyle = '#f4f4ef'; x.fillRect(0, 0, w, h); x.strokeStyle = '#111'; x.lineWidth = 6; x.strokeRect(5, 5, w - 10, h - 10);
    x.fillStyle = '#111'; x.font = 'bold 56px "Barlow Condensed", Arial Narrow, sans-serif'; x.textAlign = 'center'; x.textBaseline = 'middle';
    x.fillText('KA 01 RS 8', w / 2, h / 2 + 3);
  });
}

// ------------------------------------------------------------------ materials
const M = {};
function mats() {
  const std = (c, m, r) => new THREE.MeshStandardMaterial({ color: c, metalness: m, roughness: r });
  M.body = new THREE.MeshPhysicalMaterial({ color: 0xe8540c, metalness: .15, roughness: .22, clearcoat: 1, clearcoatRoughness: .05 });
  M.gloss = new THREE.MeshPhysicalMaterial({ color: 0x0c0d10, metalness: .1, roughness: .3, clearcoat: 1, clearcoatRoughness: .1 });
  M.black = std(0x111215, .2, .6); M.frame = std(0x1d2025, .85, .32); M.metal = std(0xd2d7dd, 1, .14);
  M.chrome = std(0xffffff, 1, .05); M.gold = std(0xc89a1a, 1, .25); M.rubber = std(0x101011, 0, .92);
  M.rim = std(0x181a1e, .8, .3); M.disc = std(0x9aa1a9, 1, .35); M.engine = std(0x2c3036, .9, .4);
  M.seat = std(0x161618, 0, .8); M.caliper = std(0xc4190e, .4, .35);
  M.lens = new THREE.MeshStandardMaterial({ color: 0xffffff, emissive: 0xf0f4ff, emissiveIntensity: 6 });
  brakeMat = M.tail = new THREE.MeshStandardMaterial({ color: 0x300000, emissive: 0xff1a0a, emissiveIntensity: 2 });
  M.amberOff = new THREE.MeshStandardMaterial({ color: 0x5a3a05, roughness: .4 });
  M.amberOn = new THREE.MeshStandardMaterial({ color: 0xffb000, emissive: 0xffa000, emissiveIntensity: 6 });
  M.jacket = std(0xc9e600, 0, .75); M.leather = std(0x17181b, .05, .55); M.reflect = std(0xe6edf3, .7, .2);
  M.helmet = new THREE.MeshPhysicalMaterial({ color: 0xf4f6f8, roughness: .15, clearcoat: 1, clearcoatRoughness: .03 });
  M.visor = new THREE.MeshPhysicalMaterial({ color: 0x080a0d, metalness: .9, roughness: .04 });
  M.plate = new THREE.MeshStandardMaterial({ map: plateTex(), roughness: .5 });
}
function mesh(geo, mat, x = 0, y = 0, z = 0, parent) {
  const m = new THREE.Mesh(geo, mat); m.position.set(x, y, z); m.castShadow = true; m.receiveShadow = true;
  (parent || bike).add(m); return m;
}
function rod(a, b, r, mat, parent, capsule) {
  const A = new THREE.Vector3(...a), B = new THREE.Vector3(...b), d = B.clone().sub(A), L = d.length();
  const geo = capsule ? new THREE.CapsuleGeometry(r, Math.max(.001, L), 6, 12) : new THREE.CylinderGeometry(r, r, L, 14);
  const m = mesh(geo, mat, 0, 0, 0, parent); m.position.copy(A).add(B).multiplyScalar(.5);
  m.quaternion.setFromUnitVectors(UP, d.normalize()); return m;
}
function box(w, h, l, mat, x, y, z, parent, rx = 0) { const m = mesh(new THREE.BoxGeometry(w, h, l), mat, x, y, z, parent); m.rotation.x = rx; return m; }

// ------------------------------------------------------------------ motorcycle (x right, y up, -z forward)
function tyreGeo(R0, w) {
  // rounded motorcycle tyre profile revolved about the axle
  const pts = [];
  for (let i = 0; i <= 16; i++) { const a = -Math.PI / 2 + Math.PI * i / 16; pts.push(new THREE.Vector2(R0 - w * .55 + Math.cos(a) * w * .55, Math.sin(a) * w * .5)); }
  const g = new THREE.LatheGeometry(pts, 48); g.rotateZ(Math.PI / 2); return g;
}
function wheel(z, front) {
  const g = new THREE.Group(); g.position.set(0, .31, z); bike.add(g);
  const t = new THREE.Mesh(tyreGeo(.31, front ? .12 : .18), M.rubber); t.castShadow = true; g.add(t);
  const rim = new THREE.Mesh(new THREE.TorusGeometry(.218, .016, 10, 48), M.rim); rim.rotation.y = Math.PI / 2; g.add(rim);
  const lip = new THREE.Mesh(new THREE.TorusGeometry(.212, .005, 6, 48), M.body); lip.rotation.y = Math.PI / 2; lip.position.x = .035; g.add(lip);
  for (let i = 0; i < 3; i++) {
    const p = new THREE.Group(); p.rotation.x = i * Math.PI * 2 / 3; g.add(p);
    for (const off of [-.18, .18]) { const s = new THREE.Mesh(new THREE.BoxGeometry(.022, .2, .028), M.rim); s.position.y = .105; s.rotation.x = off; p.add(s); }
  }
  const hub = new THREE.Mesh(new THREE.CylinderGeometry(.05, .05, .17, 20), M.metal); hub.rotation.z = Math.PI / 2; g.add(hub);
  const dr = front ? .16 : .115;
  for (const sx of front ? [-.075, .075] : [-.07]) {
    const disc = new THREE.Mesh(new THREE.CylinderGeometry(dr, dr, .006, 40), M.disc); disc.rotation.z = Math.PI / 2; disc.position.x = sx; g.add(disc);
  }
  return g;
}
function buildBike() {
  bike = new THREE.Group();
  wheelR = wheel(.70, false); wheelF = wheel(-.70, true);
  const rake = 24 * D2R, cR = Math.cos(rake), sR = Math.sin(rake);
  const at = l => [0, .31 + l * cR, -.70 + l * sR];
  const top = at(.78), mid = at(.4);
  for (const sx of [-.085, .085]) {
    rod([sx, .31, -.70], [sx, mid[1], mid[2]], .03, M.gold);                       // USD fork lowers
    rod([sx, mid[1], mid[2]], [sx, top[1], top[2]], .024, M.metal);
    const cal = box(.03, .09, .06, M.caliper, sx * 1.05, .42, -.62); cal.rotation.x = -.3;
  }
  const cal2 = box(.03, .07, .05, M.caliper, -.075, .42, .6);
  box(.22, .04, .09, M.frame, 0, top[1] - .02, top[2]); box(.2, .035, .08, M.frame, 0, mid[1] + .1, mid[2] + .05);
  rod([-.36, top[1] + .06, top[2] + .07], [.36, top[1] + .06, top[2] + .07], .012, M.black);
  for (const sx of [-1, 1]) {
    rod([sx * .29, top[1] + .06, top[2] + .07], [sx * .37, top[1] + .06, top[2] + .07], .019, M.rubber);
    rod([sx * .22, top[1] + .07, top[2] + .07], [sx * .3, top[1] + .27, top[2] + .1], .006, M.black);
    const mir = mesh(new THREE.SphereGeometry(.055, 16, 8), M.gloss, sx * .31, top[1] + .3, top[2] + .1); mir.scale.set(1.3, .7, .35);
    rod([sx * .2, top[1] + .08, top[2] + .04], [sx * .3, top[1] + .06, top[2] + .02], .006, M.metal);      // levers
  }
  // headlight cowl + LED headlight + small screen
  const cowl = mesh(new THREE.SphereGeometry(.13, 24, 16, 0, Math.PI * 2, 0, Math.PI / 2), M.gloss, 0, top[1] - .12, top[2] - .09);
  cowl.rotation.x = -Math.PI / 2 - .3; cowl.scale.set(1.05, 1, .8);
  const lens = mesh(new THREE.CircleGeometry(.085, 32), M.lens, 0, top[1] - .12, top[2] - .2); lens.rotation.set(-.3, Math.PI, 0, 'YXZ');
  const scr = box(.12, .015, .08, M.gloss, 0, top[1] + .05, top[2] - .02, bike, -.6);
  const fg = mesh(new THREE.CylinderGeometry(.33, .33, .13, 28, 1, true, -.4, 1.9), M.gloss, 0, .31, -.70); fg.rotation.z = Math.PI / 2;
  // trellis frame
  const head = [0, top[1] - .05, top[2] + .04], piv = .46;
  for (const sx of [-.12, .12]) {
    rod([sx * .5, head[1], head[2]], [sx, .79, -.05], .016, M.frame); rod([sx, .79, -.05], [sx, piv + .05, .12], .016, M.frame);
    rod([sx * .5, head[1] - .1, head[2] + .02], [sx, .5, -.18], .016, M.frame); rod([sx, .5, -.18], [sx, piv, .12], .016, M.frame);
    rod([sx, .79, -.05], [sx, .5, -.18], .012, M.frame); rod([sx, .79, -.05], [sx * .9, .86, .5], .013, M.frame);
    rod([sx, piv + .05, .12], [sx * .9, .86, .5], .012, M.frame);
  }
  // engine
  box(.30, .24, .40, M.engine, 0, .36, -.10);
  const blk = box(.26, .22, .16, M.engine, 0, .56, -.20); blk.rotation.x = .35;
  for (let i = 0; i < 7; i++) { const f = box(.285, .01, .17, M.metal, 0, .49 + i * .028, -.2 - i * .009); f.rotation.x = .35; }
  for (const sx of [-1, 1]) { const c = mesh(new THREE.CylinderGeometry(.11, .11, .03, 28), M.metal, sx * .16, .36, -.04); c.rotation.z = Math.PI / 2; }
  box(.16, .06, .14, M.metal, 0, .2, -.06);
  rod([.06, .5, -.34], [.08, .2, -.28], .025, M.chrome); rod([-.06, .5, -.34], [.04, .2, -.30], .025, M.chrome);
  rod([.06, .2, -.28], [.17, .3, .25], .03, M.chrome);
  const muff = rod([.17, .3, .25], [.2, .48, .62], .065, M.metal);
  const tip = mesh(new THREE.CylinderGeometry(.045, .045, .02, 20), M.black, .2, .48, .62); tip.quaternion.copy(muff.quaternion);
  for (const sx of [-.11, .11]) rod([sx, piv, .12], [sx * .9, .31, .70], .032, M.frame);
  rod([0, .58, .05], [0, piv + .02, .34], .03, M.gold);
  // tank, seat, tail
  const tank = mesh(new THREE.SphereGeometry(.2, 40, 24), M.body, 0, .93, -.18); tank.scale.set(.98, .64, 1.38);
  for (const sx of [-1, 1]) { const sc = mesh(new THREE.SphereGeometry(.09, 16, 10), M.gloss, sx * .17, .86, -.26); sc.scale.set(.35, .8, 1.5); }
  mesh(new THREE.CylinderGeometry(.035, .035, .02, 16), M.metal, 0, 1.065, -.2);
  box(.25, .07, .5, M.seat, 0, .88, .22, bike, -.06);
  const sh = new THREE.Shape(); sh.moveTo(0, 0); sh.lineTo(.42, .12); sh.lineTo(.44, .2); sh.lineTo(0, .1); sh.closePath();
  const tm = mesh(new THREE.ExtrudeGeometry(sh, { depth: .2, bevelEnabled: true, bevelThickness: .02, bevelSize: .02, bevelSegments: 4 }), M.body, .1, .8, .36);
  tm.rotation.y = -Math.PI / 2;
  const tl = box(.14, .035, .03, M.tail, 0, .95, .79); tl.rotation.x = .2;
  for (const sx of [-1, 1]) { rod([sx * .05, .78, .78], [sx * .13, .76, .8], .006, M.black); ind.push(box(.04, .025, .03, M.amberOff, sx * .15, .76, .81)); }
  rod([0, .74, .74], [0, .6, .84], .008, M.black);
  mesh(new THREE.PlaneGeometry(.2, .1), M.plate, 0, .58, .865);
  const hug = mesh(new THREE.CylinderGeometry(.33, .33, .1, 28, 1, true, 3.5, 1.3), M.gloss, 0, .31, .70); hug.rotation.z = Math.PI / 2;
  for (const sx of [-1, 1]) rod([sx * .12, .38, .2], [sx * .2, .38, .2], .012, M.metal);
  // lights
  headSpot = new THREE.SpotLight(0xf4f7ff, 220, 60, .38, .5, 1.6);
  headSpot.position.set(0, top[1] - .12, top[2] - .22);
  const tgt = new THREE.Object3D(); tgt.position.set(0, -1.6, -18); bike.add(tgt); headSpot.target = tgt; bike.add(headSpot);
  tailLamp = new THREE.PointLight(0xff2010, .5, 3, 2); tailLamp.position.set(0, .9, 1.15); bike.add(tailLamp);
  const glow = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex(255, 250, 235), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true }));
  glow.position.set(0, top[1] - .12, top[2] - .24); glow.scale.set(.55, .55, .55); bike.add(glow);
}

// ------------------------------------------------------------------ rider
function buildRider(lying) {
  const g = new THREE.Group();
  const P = lying ? {
    hip: [0, .14, .25], sh: [0, .16, -.30], head: [0, .17, -.55], hand: [[-.45, .06, -.45], [.38, .05, -.62]], elb: [[-.3, .1, -.3], [.3, .1, -.42]],
    knee: [[-.15, .12, .7], [.2, .14, .62]], foot: [[-.2, .07, 1.08], [.36, .07, .95]] } : {
    hip: [0, .95, .22], sh: [0, 1.36, -.08], head: [0, 1.53, -.2], hand: [[-.33, 1.07, -.36], [.33, 1.07, -.36]], elb: [[-.27, 1.15, -.17], [.27, 1.15, -.17]],
    knee: [[-.21, .79, -.14], [.21, .79, -.14]], foot: [[-.19, .4, .19], [.19, .4, .19]] };
  rod(P.hip, P.sh, .16, M.jacket, g, true);
  const back = rod([0, P.hip[1] + .05, P.hip[2] + .05], [0, P.sh[1], P.sh[2] + .06], .1, M.leather, g, true); back.scale.set(1.15, 1, .6);
  for (const t of [.35, .62]) {
    const p = [0, P.hip[1] + (P.sh[1] - P.hip[1]) * t, P.hip[2] + (P.sh[2] - P.hip[2]) * t];
    const band = mesh(new THREE.TorusGeometry(.165, .012, 6, 24), M.reflect, ...p, g);
    band.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), new THREE.Vector3(0, P.sh[1] - P.hip[1], P.sh[2] - P.hip[2]).normalize());
  }
  for (const i of [0, 1]) {
    const sx = i ? 1 : -1;
    rod([sx * .19, P.sh[1] - .02, P.sh[2]], P.elb[i], .056, M.jacket, g, true); rod(P.elb[i], P.hand[i], .048, M.jacket, g, true);
    mesh(new THREE.SphereGeometry(.05, 12, 8), M.leather, ...P.hand[i], g);
    rod([sx * .11, P.hip[1], P.hip[2]], P.knee[i], .075, M.leather, g, true); rod(P.knee[i], P.foot[i], .06, M.leather, g, true);
    box(.09, .08, .2, M.rubber, P.foot[i][0], P.foot[i][1], P.foot[i][2] - .04, g);
    mesh(new THREE.SphereGeometry(.07, 12, 8), M.reflect, ...P.knee[i], g).scale.set(.7, .7, .5);
  }
  const hel = mesh(new THREE.SphereGeometry(.145, 32, 24), M.helmet, ...P.head, g); hel.scale.set(1, 1, 1.12);
  const vis = mesh(new THREE.SphereGeometry(.149, 32, 12, -Math.PI / 2 - .95, 1.9, 1.15, .75), M.visor, ...P.head, g); vis.scale.set(1.01, 1.01, 1.13);
  const str = mesh(new THREE.TorusGeometry(.146, .012, 6, 30, Math.PI), M.body, ...P.head, g); str.rotation.y = Math.PI / 2; str.scale.set(1, 1, 1.12);
  return g;
}

// ------------------------------------------------------------------ environment (sky, ground, road world)
function buildEnv() {
  new RGBELoader().load('assets/sky_2k.hdr', hdr => {
    hdr.mapping = THREE.EquirectangularReflectionMapping;
    scene.background = hdr; scene.environment = hdr;
    scene.backgroundIntensity = .8; scene.environmentIntensity = 1.0; scene.backgroundRotation.y = 1.2; scene.environmentRotation.y = 1.2;
  });
  scene.background = new THREE.Color(0x1a2030);
  scene.fog = new THREE.Fog(0x2a2b36, 70, 420);
  scene.add(new THREE.HemisphereLight(0x8a98c8, 0x3a3026, .8));
  const sun = new THREE.DirectionalLight(0xffc89a, 1.6);
  sun.castShadow = true; sun.shadow.mapSize.set(2048, 2048);
  Object.assign(sun.shadow.camera, { left: -9, right: 9, top: 9, bottom: -9, near: 1, far: 80 });
  sun.shadow.bias = -.0004; sun.shadow.normalBias = .02;
  scene.add(sun); scene.add(sun.target); scene.userData.sun = sun;
  TEX.asphalt = loadTex('assets/asphalt_diff.jpg'); TEX.asphaltN = loadTex('assets/asphalt_nor.jpg', 0, false); TEX.asphaltR = loadTex('assets/asphalt_rough.jpg', 0, false);
  TEX.grass = loadTex('assets/grass_diff.jpg', 160); TEX.pave = loadTex('assets/pave_diff.jpg');
  const ground = new THREE.Mesh(new THREE.PlaneGeometry(1600, 1600), new THREE.MeshStandardMaterial({ map: TEX.grass, color: 0x4a5640, roughness: 1 }));
  ground.rotation.x = -Math.PI / 2; ground.position.y = -.02; ground.receiveShadow = true; scene.add(ground); scene.userData.ground = ground;
  M.road = new THREE.MeshStandardMaterial({ map: TEX.asphalt, normalMap: TEX.asphaltN, roughnessMap: TEX.asphaltR, roughness: 1, color: 0x787878 });
  M.road.normalScale.set(1.2, 1.2);
  const dbg = new URLSearchParams(location.search).get('roaddbg');
  if (dbg === 'plain') M.road = new THREE.MeshStandardMaterial({ color: 0x808080, roughness: .9 });
  if (dbg === 'map') M.road = new THREE.MeshStandardMaterial({ map: TEX.asphalt, roughness: .9 });
  if (dbg === 'basic') M.road = new THREE.MeshBasicMaterial({ map: TEX.asphalt });
  M.paint = new THREE.MeshStandardMaterial({ color: 0xf2f2ea, roughness: .55, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 });
  M.paintY = new THREE.MeshStandardMaterial({ color: 0xf2c20f, roughness: .55, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 });
  M.kerb = new THREE.MeshStandardMaterial({ map: TEX.pave, color: 0xb8b8b8, roughness: .9, side: THREE.DoubleSide });
  M.walk = new THREE.MeshStandardMaterial({ map: TEX.pave, color: 0x8c8c8c, roughness: .95 });
  M.pole = new THREE.MeshStandardMaterial({ color: 0x5a5f66, metalness: .8, roughness: .4 });
  M.lampHead = new THREE.MeshStandardMaterial({ color: 0x222222, emissive: 0xffc88a, emissiveIntensity: 8 });
  M.trunk = new THREE.MeshStandardMaterial({ color: 0x3a2a1c, roughness: 1 });
  M.leaf = new THREE.MeshStandardMaterial({ color: 0x24361c, roughness: 1 });
  for (let i = 0; i < 8; i++) {
    const L = new THREE.SpotLight(0xffc07a, 1500, 40, 1.05, .6, 1.8);
    L.position.set(0, -50, 0); scene.add(L); scene.add(L.target); lampLights.push(L);
  }
  const sg = new THREE.BufferGeometry(); sg.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(400 * 3), 3));
  sparks = new THREE.Points(sg, new THREE.PointsMaterial({ color: 0xffa040, size: .08, blending: THREE.AdditiveBlending, transparent: true, depthWrite: false }));
  scene.add(sparks);
  for (let i = 0; i < 400; i++) sparkData.push({ l: 0, p: new THREE.Vector3(), v: new THREE.Vector3() });
}

// ribbon along a centreline: offsets a..b to the right (m), height y, u = across, v = along / vScale
function ribbon(cl, a, b, y, vScale, mat, uScale = 1) {
  const pos = [], uv = [], idx = [];
  cl.forEach((p, i) => {
    pos.push(p.x + p.rx * a, y, p.z + p.rz * a, p.x + p.rx * b, y, p.z + p.rz * b);
    uv.push(0, p.s / vScale, (b - a) / uScale, p.s / vScale);
    if (i) { const k = i * 2; idx.push(k - 2, k - 1, k, k - 1, k + 1, k); }   // faces up
  });
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
  g.setIndex(idx); g.computeVertexNormals();
  const m = new THREE.Mesh(g, mat); m.receiveShadow = true; return m;
}
function kerbMesh(cl, off, sign) {            // raised kerb: top + face towards the road
  const pos = [], idx = [], h = .14, w = .3 * sign;
  cl.forEach((p, i) => {
    const ax = p.x + p.rx * off, az = p.z + p.rz * off, bx = p.x + p.rx * (off + w), bz = p.z + p.rz * (off + w);
    pos.push(ax, 0, az, ax, h, az, bx, h, bz);
    if (i) { const k = i * 3; idx.push(k - 3, k, k - 2, k - 2, k, k + 1, k - 2, k + 1, k - 1, k - 1, k + 1, k + 2); }
  });
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setIndex(idx);
  g.computeVertexNormals(); const m = new THREE.Mesh(g, M.kerb); m.receiveShadow = true; m.castShadow = true; return m;
}
function dashes(cl, off, len, gap, w, mat) {
  const pos = [], idx = [];
  let n = 0;
  for (let i = 1; i < cl.length; i++) {
    const p = cl[i];
    if ((p.s % (len + gap)) > len) continue;
    const q = cl[i - 1];
    for (const P of [q, p]) for (const d of [-w / 2, w / 2]) pos.push(P.x + P.rx * (off + d), .012, P.z + P.rz * (off + d));
    idx.push(n, n + 1, n + 2, n + 1, n + 3, n + 2); n += 4;
  }
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setIndex(idx); g.computeVertexNormals();
  return new THREE.Mesh(g, mat);
}

// resample a polyline (x, z) every `step` m, with right-hand normals
function centreline(raw, step) {
  const out = [];
  if (raw.length < 2) return out;
  let s = 0, acc = 0, prev = raw[0];
  out.push({ x: prev[0], z: prev[1], s: 0 });
  for (let i = 1; i < raw.length; i++) {
    const p = raw[i], d = Math.hypot(p[0] - prev[0], p[1] - prev[1]);
    if (d < 1e-3) continue;
    let t = step - acc;
    while (t <= d) { const k = t / d; s += step; out.push({ x: prev[0] + (p[0] - prev[0]) * k, z: prev[1] + (p[1] - prev[1]) * k, s }); t += step; }
    acc = (acc + d) % step; prev = p;
  }
  for (let i = 0; i < out.length; i++) {
    const a = out[Math.max(0, i - 2)], b = out[Math.min(out.length - 1, i + 2)];
    let fx = b.x - a.x, fz = b.z - a.z; const L = Math.hypot(fx, fz) || 1; fx /= L; fz /= L;
    out[i].fx = fx; out[i].fz = fz; out[i].rx = -fz; out[i].rz = fx;
  }
  return out;
}

function disposeWorld() {
  if (!world) return;
  world.group.traverse(o => { if (o.geometry) o.geometry.dispose(); });
  scene.remove(world.group); world = null;
}

// road, markings, kerbs, sidewalks, lamps, trees and buildings along a path (bike's lane centre)
function buildWorld(path, seed) {
  disposeWorld();
  const lane = centreline(path, 1.0);
  if (lane.length < 4) return;
  const road = lane.map(p => ({ ...p, x: p.x + p.rx * LANE, z: p.z + p.rz * LANE }));      // road centre: bike rides the left lane
  const grp = new THREE.Group();
  grp.add(ribbon(road, -ROAD_HALF - .05, ROAD_HALF + .05, 0, 6, M.road, 6));
  grp.add(ribbon(road, -ROAD_HALF + .15, -ROAD_HALF + .27, .011, 50, M.paint));
  grp.add(ribbon(road, ROAD_HALF - .27, ROAD_HALF - .15, .011, 50, M.paint));
  grp.add(dashes(road, 0, 3, 6, .14, M.paint));
  grp.add(kerbMesh(road, ROAD_HALF, 1)); grp.add(kerbMesh(road, -ROAD_HALF, -1));
  grp.add(ribbon(road, ROAD_HALF + .3, ROAD_HALF + 3.0, .14, 3, M.walk, 3));
  grp.add(ribbon(road, -ROAD_HALF - 3.0, -ROAD_HALF - .3, .14, 3, M.walk, 3));
  // spatial hash of the road for clearance checks
  const cell = 8, hash = new Map();
  road.forEach(p => { const k = `${Math.floor(p.x / cell)},${Math.floor(p.z / cell)}`; (hash.get(k) || hash.set(k, []).get(k)).push(p); });
  const clear = (x, z, r) => {
    const cx = Math.floor(x / cell), cz = Math.floor(z / cell), n = Math.ceil(r / cell) + 1;
    for (let i = -n; i <= n; i++) for (let j = -n; j <= n; j++) for (const p of hash.get(`${cx + i},${cz + j}`) || []) if (Math.hypot(p.x - x, p.z - z) < r) return false;
    return true;
  };
  // street lamps every 32 m, alternating sides; their positions feed the spot-light pool
  const lamps = [], r = rnd(seed || 7);
  const poleG = new THREE.CylinderGeometry(.07, .11, 8, 10); poleG.translate(0, 4, 0);
  const armG = new THREE.CylinderGeometry(.045, .045, 1.8, 8); armG.rotateZ(Math.PI / 2);
  const headG = new THREE.BoxGeometry(.6, .12, .3);
  const lampGlow = new THREE.SpriteMaterial({ map: glowTex(255, 205, 140), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true });
  for (let i = 10, k = 0; i < road.length; i += 32, k++) {
    const p = road[i], side = k % 2 ? 1 : -1, off = side * (ROAD_HALF + .8);
    const x = p.x + p.rx * off, z = p.z + p.rz * off, ang = Math.atan2(-p.rz * side, p.rx * side);
    const pole = new THREE.Mesh(poleG, M.pole); pole.position.set(x, .14, z); pole.castShadow = true; grp.add(pole);
    const arm = new THREE.Mesh(armG, M.pole); arm.position.set(x - p.rx * side * .9, 8.0, z - p.rz * side * .9); arm.rotation.y = ang; grp.add(arm);
    const hx = x - p.rx * side * 1.7, hz = z - p.rz * side * 1.7;
    const head = new THREE.Mesh(headG, M.lampHead); head.position.set(hx, 7.95, hz); head.rotation.y = ang; grp.add(head);
    const sp = new THREE.Sprite(lampGlow); sp.position.set(hx, 7.85, hz); sp.scale.set(2.2, 2.2, 1); grp.add(sp);
    lamps.push(new THREE.Vector3(hx, 7.8, hz));
  }
  // trees on the verge
  const trunkG = new THREE.CylinderGeometry(.12, .18, 2.6, 7); trunkG.translate(0, 1.3, 0);
  const leafG = new THREE.IcosahedronGeometry(1.7, 1);
  for (let i = 6; i < road.length; i += 13) {
    for (const side of [-1, 1]) {
      if (r() < .35) continue;
      const p = road[i], off = side * (ROAD_HALF + 5 + r() * 3), x = p.x + p.rx * off, z = p.z + p.rz * off;
      if (!clear(x, z, ROAD_HALF + 4)) continue;
      const t = new THREE.Mesh(trunkG, M.trunk); t.position.set(x, 0, z); t.castShadow = true; grp.add(t);
      const l = new THREE.Mesh(leafG, M.leaf); l.position.set(x, 3.6 + r(), z); l.scale.set(1, 1.15 + r() * .4, 1); l.castShadow = true; grp.add(l);
    }
  }
  // buildings, set back from the road, facing it
  const bmats = [0, 1, 2, 3].map(k => new THREE.MeshStandardMaterial({ map: windowsTex(11 + k), emissiveMap: windowsEmissive(11 + k), emissive: 0xffffff, emissiveIntensity: .9, roughness: .85 }));
  const roofM = new THREE.MeshStandardMaterial({ color: 0x24262a, roughness: .9 });
  for (let i = 0; i < road.length; i += 16) {
    for (const side of [-1, 1]) {
      if (r() < .2) continue;
      const p = road[i], w = 10 + r() * 14, d = 10 + r() * 10, h = 8 + r() * (r() < .2 ? 50 : 22);
      const off = side * (ROAD_HALF + 10 + d / 2 + r() * 4), x = p.x + p.rx * off, z = p.z + p.rz * off;
      if (!clear(x, z, Math.hypot(w, d) / 2 + ROAD_HALF + 5)) continue;
      const mat = bmats[(r() * 4) | 0];
      const geo = new THREE.BoxGeometry(w, h, d);
      const uv = geo.attributes.uv;                     // windows at real scale: ~3 m floors, ~2.5 m bays
      for (let k = 0; k < uv.count; k++) {
        const face = Math.floor(k / 4), wide = face < 2 ? d : w;
        uv.setXY(k, uv.getX(k) * wide / 31, uv.getY(k) * (face === 2 || face === 3 ? w / 31 : h / 63));
      }
      const b = new THREE.Mesh(geo, [mat, mat, roofM, roofM, mat, mat]);
      b.position.set(x, h / 2, z); b.rotation.y = Math.atan2(p.fx, p.fz); b.castShadow = true; b.receiveShadow = true; grp.add(b);
    }
  }
  scene.add(grp);
  world = { group: grp, lamps, lane, road };
}

// ------------------------------------------------------------------ course (scenario) handling
async function fetchCourse(seq) {
  try {
    const r = await fetch(courseUrl + '?' + seq, { cache: 'no-store' });
    if (!r.ok) return;
    const j = await r.json();
    const pts = j.pts.map(p => ({ t: p[0], x: p[1], z: -p[2], psi: -p[3], lean: p[4], mode: p[5], v: p[6] }));
    course = { seq: j.seq, scn: j.scn, pts };
    // road: the course while riding, plus 80 m before the start and 200 m on past the last riding point
    const ride = pts.filter(p => p.mode === 0);
    const a = ride[0] || pts[0], b = ride[ride.length - 1] || pts[pts.length - 1];
    const path = [];
    for (let s = 80; s > 0; s -= 4) path.push([a.x + Math.sin(a.psi) * s, a.z + Math.cos(a.psi) * s]);
    let last = null;
    for (const p of ride) { if (!last || Math.hypot(p.x - last[0], p.z - last[1]) > .5) { last = [p.x, p.z]; path.push(last); } }
    for (let s = 4; s <= 220; s += 4) path.push([b.x - Math.sin(b.psi) * s, b.z - Math.cos(b.psi) * s]);
    buildWorld(path, j.seed);
    S.mode = 'course'; S.riderOff = null; rider.visible = true; riderLying.visible = false;
    S.tl = 0;
  } catch (e) { /* keep the previous world */ }
}
function courseAt(t) {
  const P = course.pts; if (!P.length) return null;
  if (t <= P[0].t) return P[0];
  if (t >= P[P.length - 1].t) return P[P.length - 1];
  let lo = 0, hi = P.length - 1;
  while (hi - lo > 1) { const m = (lo + hi) >> 1; if (P[m].t <= t) lo = m; else hi = m; }
  const a = P[lo], b = P[hi], k = (t - a.t) / (b.t - a.t);
  let dp = b.psi - a.psi; while (dp > Math.PI) dp -= 2 * Math.PI; while (dp < -Math.PI) dp += 2 * Math.PI;
  return { x: a.x + (b.x - a.x) * k, z: a.z + (b.z - a.z) * k, psi: a.psi + dp * k, v: a.v + (b.v - a.v) * k, mode: k < .5 ? a.mode : b.mode };
}

// ------------------------------------------------------------------ public API
export function init(c, opts = {}) {
  canvas = c; if (opts.courseUrl) courseUrl = opts.courseUrl;
  R = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance', preserveDrawingBuffer: true });
  R.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
  R.outputColorSpace = THREE.SRGBColorSpace; R.toneMapping = THREE.ACESFilmicToneMapping; R.toneMappingExposure = 1.1;
  R.shadowMap.enabled = true; R.shadowMap.type = THREE.PCFSoftShadowMap;
  scene = new THREE.Scene();
  cam = new THREE.PerspectiveCamera(50, 2, .1, 2000);
  mats(); buildEnv(); buildBike();
  leanPivot = new THREE.Group(); pitchPivot = new THREE.Group(); root = new THREE.Group();
  root.add(leanPivot); leanPivot.add(pitchPivot); pitchPivot.add(bike);
  rider = buildRider(false); bike.add(rider);
  riderLying = buildRider(true); riderLying.visible = false; scene.add(riderLying);
  scene.add(root);
  buildWorld([[0, 200], [0, -400]], 3);           // straight road until a course or a ride arrives
  clock = new THREE.Clock(); ready = true;
  requestAnimationFrame(loop);
}
export function setTarget(t) {
  const amax = t.amax || 1;
  if (amax > 1.6 && !t.down) { S.bounceV -= Math.min(2.5, (amax - 1) * .45); if (amax > 3.5) S.shake = Math.min(.35, amax * .03); }
  if (t.course !== undefined && t.course !== courseSeq && t.course > 0) { courseSeq = t.course; fetchCourse(t.course); }
  if (t.st !== undefined && Math.abs(t.st - S.tl) > .6) S.tl = t.st;          // resync the local clock
  S.tsync = t.st;
  T = t;
}
let visible = true;
export function setVisible(v) { if (v && !visible) clock.getDelta(); visible = v; }
export function worldInfo() { return world ? { road: world.road, lamps: world.lamps } : null; }
export function bikePose() { return { x: S.x, z: S.z, psi: S.psi }; }

function spring(x, v, target, w, dt) { const a = w * w * (target - x) - 2 * w * v; v += a * dt; return [x + v * dt, v]; }

function loop() {
  requestAnimationFrame(loop);
  if (!ready || !visible) return;
  const dt = Math.min(.05, clock.getDelta());
  const w = canvas.clientWidth, h = canvas.clientHeight; if (!w || !h) return;
  if (canvas.width !== Math.round(w * R.getPixelRatio()) || canvas.height !== Math.round(h * R.getPixelRatio())) { R.setSize(w, h, false); cam.aspect = w / h; cam.updateProjectionMatrix(); }
  step(dt);
  R.render(scene, cam);
  window.RS3D_FRAMES = (window.RS3D_FRAMES || 0) + 1;
}

function step(dt) {
  const now = performance.now();
  const streaming = T.link && T.st !== undefined;
  // ---- where the bike is
  if (S.mode === 'course' && course && streaming) {
    // the local clock runs on between 10 Hz telemetry frames and is pulled to the unit's clock
    S.tl += dt; if (S.tsync !== undefined) S.tl += (S.tsync + .05 - S.tl) * Math.min(1, dt * 2);
    const c = courseAt(S.tl);
    if (c) {
      const vC = Math.hypot(c.x - S.x, c.z - S.z) / Math.max(dt, 1e-3);
      S.x = c.x; S.z = c.z; S.v += (Math.min(vC, 60) - S.v) * Math.min(1, dt * 4);
      let dp = c.psi - S.psi; while (dp > Math.PI) dp -= 2 * Math.PI; while (dp < -Math.PI) dp += 2 * Math.PI;
      S.psi += dp * Math.min(1, dt * 10);
    }
  } else if (streaming || T.kmh > 0) {
    // free ride (phone): integrate the path from GNSS speed and the unit's lean
    if (S.mode !== 'free') { S.mode = 'free'; S.free = []; }
    const vT = Math.max(0, T.kmh / 3.6);
    S.v += (vT - S.v) * Math.min(1, dt * 2.2);
    if (!T.down && S.v > 1.5 && Math.abs(S.lean) < 1.1) S.psi += G * Math.tan(S.lean) / S.v * dt;
    S.x += -Math.sin(S.psi) * S.v * dt; S.z += -Math.cos(S.psi) * S.v * dt;
    const lf = S.free[S.free.length - 1];
    if (!lf || Math.hypot(S.x - lf[0], S.z - lf[1]) > 2) { S.free.push([S.x, S.z]); if (S.free.length > 800) S.free.shift(); }
    if (now - S.lastRebuild > 1500 && S.free.length > 3) {
      S.lastRebuild = now;
      const path = S.free.slice();
      for (let s = 4; s <= 240; s += 4) path.push([S.x - Math.sin(S.psi) * s, S.z - Math.cos(S.psi) * s]);
      buildWorld(path, 5);
    }
  } else {
    S.v += (0 - S.v) * Math.min(1, dt * 2);
  }
  S.acc = (S.v - S.prevV) / Math.max(dt, 1e-3); S.prevV = S.v;
  const leanT = Math.max(-100, Math.min(100, T.lean || 0)) * D2R;
  [S.lean, S.leanV] = spring(S.lean, S.leanV, leanT, T.down ? 5.5 : 8, dt);
  const pitchT = T.down ? (T.pitch || 0) * D2R * .5 : Math.max(-.05, Math.min(.03, -S.acc * .006));
  [S.pitch, S.pitchV] = spring(S.pitch, S.pitchV, pitchT, 6, dt);
  S.bounceV += (-S.bounce * 220 - S.bounceV * 18) * dt; S.bounce += S.bounceV * dt;
  if (!T.down) S.wheel += S.v / .31 * dt;
  S.shake *= Math.pow(.03, dt);

  root.position.set(S.x, 0, S.z); root.rotation.y = S.psi;
  const phi = S.lean, sp = Math.abs(Math.sin(phi)), cp = Math.cos(phi);
  let lift = 0;
  for (const [px, py] of [[.37, 1.06], [.2, .38], [.21, .48], [.2, .79]]) lift = Math.max(lift, px * sp - py * cp + .02);
  leanPivot.rotation.z = phi; leanPivot.position.y = lift * Math.min(1, sp * 1.4) + Math.max(-.05, Math.min(.05, S.bounce * .05));
  pitchPivot.rotation.x = S.pitch;
  wheelF.rotation.x = -S.wheel; wheelR.rotation.x = -S.wheel;

  // rider separates when the bike goes down
  if (T.down && !S.riderOff) { S.riderOff = { side: T.side || Math.sign(phi) || 1, t: 0 }; rider.visible = false; riderLying.visible = true; }
  if (!T.down && S.riderOff && T.det === 1) { S.riderOff = null; rider.visible = true; riderLying.visible = false; }
  if (S.riderOff) {
    const r = S.riderOff; r.t += dt;
    const k = Math.min(1, r.t / 1.6), e = 1 - Math.pow(1 - k, 3);
    const f2 = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), r2 = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
    riderLying.position.copy(new THREE.Vector3(S.x, 0, S.z).addScaledVector(f2, .3 + .7 * e).addScaledVector(r2, -r.side * (.5 + 1.1 * e)));
    riderLying.rotation.y = S.psi + r.side * (.6 + 1.0 * e);
  }
  // lights
  const brake = S.acc < -1.0 || T.sos === 2 || T.sos === 3;
  brakeMat.emissiveIntensity = brake ? 6 : 2; tailLamp.intensity = brake ? 1.5 : .5;
  const blink = (T.sos === 2 || T.sos === 3) && Math.floor(now / 380) % 2 === 0;
  for (const m of ind) m.material = blink ? M.amberOn : M.amberOff;
  // street lamp pool: real spot lights on the 8 lamps nearest the bike
  if (world && world.lamps.length) {
    const bp = new THREE.Vector3(S.x, 0, S.z);
    const near = world.lamps.map(l => [l.distanceToSquared(bp), l]).sort((a, b) => a[0] - b[0]).slice(0, lampLights.length);
    lampLights.forEach((L, i) => {
      const l = near[i]; if (!l) { L.intensity = 0; return; }
      L.intensity = 1500; L.position.copy(l[1]); L.target.position.set(l[1].x, 0, l[1].z);
    });
  }
  // sparks while the bike slides on its side
  const pos = sparks.geometry.attributes.position;
  if (T.down && S.v > 1.2) {
    for (let k = 0; k < 8; k++) {
      const s = sparkData.find(p => p.l <= 0); if (!s) break;
      const side = T.side || 1, f = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), rg = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
      s.p.set(S.x, .04, S.z).addScaledVector(rg, -side * (.4 + Math.random() * .5)).addScaledVector(f, (Math.random() - .5) * 1.2);
      s.v.copy(f).multiplyScalar(-S.v * (.2 + Math.random() * .4)).addScaledVector(rg, (Math.random() - .5) * 3); s.v.y = .8 + Math.random() * 2.5;
      s.l = .25 + Math.random() * .35;
    }
  }
  sparkData.forEach((s, i) => {
    if (s.l > 0) { s.l -= dt; s.v.y -= 9.8 * dt; s.p.addScaledVector(s.v, dt); if (s.p.y < 0) { s.p.y = 0; s.v.y *= -.3; } pos.setXYZ(i, s.p.x, s.p.y, s.p.z); }
    else pos.setXYZ(i, 0, -50, 0);
  });
  pos.needsUpdate = true;
  const sun = scene.userData.sun; sun.position.set(S.x + 30, 22, S.z + 18); sun.target.position.set(S.x, 0, S.z);
  scene.userData.ground.position.set(Math.round(S.x / 10) * 10, -.02, Math.round(S.z / 10) * 10);

  // ---- camera: chase behind (heading smoothed), swings round when the bike is down
  let dp = S.psi - S.camPsi; while (dp > Math.PI) dp -= 2 * Math.PI; while (dp < -Math.PI) dp += 2 * Math.PI;
  S.camPsi += dp * Math.min(1, dt * 3);
  const cf = new THREE.Vector3(-Math.sin(S.camPsi), 0, -Math.cos(S.camPsi)), cr = new THREE.Vector3(Math.cos(S.camPsi), 0, -Math.sin(S.camPsi));
  const fwd = new THREE.Vector3(-Math.sin(S.psi), 0, -Math.cos(S.psi)), right = new THREE.Vector3(Math.cos(S.psi), 0, -Math.sin(S.psi));
  const bp = new THREE.Vector3(S.x, 0, S.z);
  let want, look;
  if (T.down) {
    const side = T.side || 1;
    S.downT += dt; const k = Math.min(1, S.downT / 2.5), e = k * k * (3 - 2 * k);
    const chase = bp.clone().addScaledVector(cf, -4.8).add(new THREE.Vector3(0, 1.8, 0));
    const sideV = bp.clone().addScaledVector(fwd, -1.2).addScaledVector(right, -side * 5.2).add(new THREE.Vector3(0, 2.6, 0));
    want = chase.lerp(sideV, e);
    look = bp.clone().addScaledVector(right, -side * .9).addScaledVector(fwd, .6).add(new THREE.Vector3(0, .25, 0));
  } else {
    S.downT = 0;
    want = bp.clone().addScaledVector(cf, -4.8).add(new THREE.Vector3(0, 1.75, 0)).addScaledVector(cr, -Math.sin(S.lean) * .5);
    look = bp.clone().addScaledVector(cf, 4.0).add(new THREE.Vector3(0, .7, 0));
    if (S.mode === 'course' && course && S.v > 2) {
      // chase camera on the road itself: the course point ~5 m behind the bike
      const back = courseAt(S.tl - 5.2 / Math.max(S.v, 3)), ahead = courseAt(S.tl + 4.0 / Math.max(S.v, 3));
      if (back && ahead) {
        want = new THREE.Vector3(back.x, 1.8, back.z).addScaledVector(right, -Math.sin(S.lean) * .4);
        look = new THREE.Vector3((S.x + ahead.x) / 2, .75, (S.z + ahead.z) / 2);
      }
    }
  }
  const insp = new URLSearchParams(location.search).get('cam');
  if (insp) {
    const o = { side: [0, 1.0, 0, 3.4, .55], rear: [-3.2, 1.2, 0, .6, .7], front: [3.4, 1.2, .8, 0, .7], top: [-.01, 4.2, 0, 0, .3] }[insp] || [0, 1, 0, 3.4, .55];
    want = bp.clone().addScaledVector(fwd, o[0]).addScaledVector(right, o[3]).add(new THREE.Vector3(0, o[1], 0)).addScaledVector(right, o[2]);
    look = bp.clone().add(new THREE.Vector3(0, o[4], 0)); S.camLook.copy(look);
  }
  S.camPos.lerp(want, Math.min(1, dt * (T.down ? 2.5 : 8)));
  S.camLook.lerp(look, Math.min(1, dt * 10));
  cam.position.copy(S.camPos);
  if (S.shake > .01) cam.position.add(new THREE.Vector3((Math.random() - .5) * S.shake, (Math.random() - .5) * S.shake, 0));
  cam.lookAt(S.camLook);
  cam.fov = T.down ? 48 : 52 + Math.min(8, S.v * .25); cam.updateProjectionMatrix();
}
