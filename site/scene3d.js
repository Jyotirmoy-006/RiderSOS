// RiderSOS live ride scene (three.js r170, MIT).
// Assets: Poly Haven sky and textures (CC0); bike, rider, buildings, street furniture and trees
// by vinish.dev (CC BY 4.0) - see assets/CREDITS.txt.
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
THREE.DefaultLoadingManager.onProgress = (u, i, n) => { const p = n ? Math.round(100 * i / n) : 0; const b = document.getElementById('load3d-bar'), t = document.getElementById('load3d-pct'); if (b) b.style.width = p + '%'; if (t) t.textContent = p + '%'; };
import { RGBELoader } from './RGBELoader.js';
import { GLTFLoader } from './GLTFLoader.js';
import { EffectComposer } from './EffectComposer.js';
import { RenderPass } from './RenderPass.js';
import { UnrealBloomPass } from './UnrealBloomPass.js';
import { OutputPass } from './OutputPass.js';

const G = 9.81, D2R = Math.PI / 180, ROAD_HALF = 3.5, LANE = 1.75, WALK = 3.2;
let R, composer, scene, cam, canvas, clock, ready = false, root, leanPivot, pitchPivot, bike, wheelF, wheelR, wheelR0 = .3;
let rider, riderLying, headSpot, tailLamp, brakeMat, indMat, world = null, lampLights = [], sparks, sparkData = [];
let MOD = null, contacts = [[.38, 1.0], [.2, .33], [.22, .5], [.2, .8]];
const S = { x: 0, z: 0, psi: 0, v: 0, lean: 0, leanV: 0, pitch: 0, pitchV: 0, bounce: 0, bounceV: 0, prevV: 0, acc: 0,
  wheel: 0, shake: 0, riderOff: null, camPsi: 0, camPos: new THREE.Vector3(0, 2, 6), camLook: new THREE.Vector3(), downT: 0,
  free: [], tl: 0, mode: 'free', lastRebuild: 0, footDown: 0 };
let T = { kmh: 0, lean: 0, pitch: 0, down: false, sos: 6, det: 0, amax: 1, side: 1, link: false, st: 0, course: 0 };
let course = null, courseSeq = -1, courseUrl = 'course.json', pendingWorld = null;
const TEX = {}, M = {};
const UP = new THREE.Vector3(0, 1, 0);
const V = (x = 0, y = 0, z = 0) => new THREE.Vector3(x, y, z);

// ------------------------------------------------------------------ helpers
function rnd(seed) { let s = (seed >>> 0) % 2147483646 + 1; return () => (s = (s * 16807) % 2147483647) / 2147483647; }
function canvasTex(w, h, draw) {
  const c = document.createElement('canvas'); c.width = w; c.height = h; draw(c.getContext('2d'), w, h);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; return t;
}
function glowTex(r, g, b) {
  return canvasTex(128, 128, (x, w) => {
    const gr = x.createRadialGradient(w / 2, w / 2, 0, w / 2, w / 2, w / 2);
    gr.addColorStop(0, `rgba(${r},${g},${b},1)`); gr.addColorStop(.2, `rgba(${r},${g},${b},.45)`); gr.addColorStop(1, `rgba(${r},${g},${b},0)`);
    x.fillStyle = gr; x.fillRect(0, 0, w, w);
  });
}
function loadTex(url, rep, srgb = true) {
  const t = new THREE.TextureLoader().load(url); t.wrapS = t.wrapT = THREE.RepeatWrapping; t.anisotropy = 8;
  if (srgb) t.colorSpace = THREE.SRGBColorSpace; if (rep) t.repeat.set(rep, rep); return t;
}
function matByName(obj, name) { let m = null; obj.traverse(o => { if (o.isMesh && o.material && o.material.name === name) m = o.material; }); return m; }
// world-space box of the meshes of `obj` that use material `name` (optionally only vertices with x of one sign)
function matBox(obj, name, sign = 0) {
  const b = new THREE.Box3(), v = V();
  obj.updateMatrixWorld(true);
  obj.traverse(o => {
    if (!o.isMesh || !o.material || o.material.name !== name) return;
    const p = o.geometry.attributes.position;
    for (let i = 0; i < p.count; i++) { v.fromBufferAttribute(p, i).applyMatrix4(o.matrixWorld); if (!sign || Math.sign(v.x) === sign) b.expandByPoint(v); }
  });
  return b;
}
const wpos = o => o.getWorldPosition(V());

// ------------------------------------------------------------------ models
const FILES = { bike: 'bike_street', rider: 'rider_man', b1: 'bld_apart1', b2: 'bld_apart2', light: 'streetlight', signal: 'signal',
  hydrant: 'hydrant', bin: 'bin', stop: 'busstop', bollard: 'bollard', oak: 'tree_oak', young: 'tree_young', bush: 'bush' };
async function loadModels() {
  const L = new GLTFLoader(), out = {};
  await Promise.all(Object.entries(FILES).map(async ([k, f]) => { out[k] = (await L.loadAsync(`assets/${f}.glb`)).scene; }));
  out.rider2 = (await L.loadAsync(`assets/${FILES.rider}.glb`)).scene;      // second skinned copy (lying)
  // flattened parts of the static props, for instancing: geometry, material, matrix relative to the model root
  out.parts = {};
  for (const k of ['b1', 'b2', 'light', 'signal', 'hydrant', 'bin', 'stop', 'bollard', 'oak', 'young', 'bush']) {
    const sc = out[k]; sc.updateMatrixWorld(true); const parts = [];
    sc.traverse(o => { if (o.isMesh) parts.push({ geo: o.geometry, mat: o.material, m: o.matrixWorld.clone() }); });
    const box = new THREE.Box3().setFromObject(sc);
    out.parts[k] = { parts, box };
  }
  return out;
}
// one InstancedMesh per sub-mesh of a model: few draw calls for a whole street of buildings
// Instances are grouped in chunks of road (CHUNK m) so that each InstancedMesh has a tight
// bounding sphere and three.js can skip the chunks outside the camera and the shadow camera.
const CHUNK = 48;
function instanced(key, xf, grp, opts = {}) {
  const chunks = new Map();
  for (const x of xf) { const c = Math.floor(x.s / CHUNK); (chunks.get(c) || chunks.set(c, []).get(c)).push(x); }
  const m4 = new THREE.Matrix4();
  for (const list of chunks.values()) {
    for (const p of MOD.parts[key].parts) {
      const im = new THREE.InstancedMesh(p.geo, p.mat, list.length);
      list.forEach((x, i) => { im.setMatrixAt(i, m4.copy(x.m).multiply(p.m)); if (opts.tint && opts.tint.includes(p.mat.name)) im.setColorAt(i, x.tint); });
      im.castShadow = opts.shadow !== false; im.receiveShadow = true;
      im.computeBoundingSphere();
      grp.add(im);
    }
  }
}
function place(x, z, ang, s = 1, tint, along = 0) {
  const m = new THREE.Matrix4().compose(V(x, 0, z), new THREE.Quaternion().setFromAxisAngle(UP, ang), V(s, s, s));
  return { m, tint, s: along };
}

// ------------------------------------------------------------------ motorcycle (bike frame: x right, y up, -z forward)
function setupBike() {
  bike = new THREE.Group();
  const m = MOD.bike;
  m.rotation.y = Math.PI;                       // model faces +z
  bike.add(m); m.updateMatrixWorld(true);
  wheelF = m.getObjectByName('Wheel_Front'); wheelR = m.getObjectByName('Wheel_Rear');
  const wf = wpos(wheelF), wr = wpos(wheelR);
  m.position.z -= (wf.z + wr.z) / 2;            // origin between the tyre contact patches
  m.updateMatrixWorld(true);
  wheelR0 = new THREE.Box3().setFromObject(wheelR).getSize(V()).y / 2;
  wheelF.userData.r0 = wheelF.rotation.x; wheelR.userData.r0 = wheelR.rotation.x;
  m.traverse(o => {
    if (!o.isMesh) return;
    o.castShadow = true; o.receiveShadow = true;
    const mt = o.material;
    if (/^Paint_/.test(mt.name)) {                 // painted bodywork: clear coat
      const p = new THREE.MeshPhysicalMaterial({ color: mt.color, map: mt.map, roughness: Math.min(.3, mt.roughness), metalness: mt.metalness,
        clearcoat: 1, clearcoatRoughness: .04, normalMap: mt.normalMap, name: mt.name });
      o.material = p;
    }
  });
  brakeMat = matByName(m, 'Lamp_Red'); indMat = matByName(m, 'Lamp_Amber');
  const led = matByName(m, 'Lamp_LED');
  if (led) { led.emissive = new THREE.Color(0xf2f6ff); led.emissiveIntensity = 4; }
  if (brakeMat) { brakeMat.emissive = new THREE.Color(0xff1408); brakeMat.emissiveIntensity = 1.5; }
  if (indMat) { indMat.emissive = new THREE.Color(0xffa000); indMat.emissiveIntensity = 0; }
  // reference points from the model itself (grips, seat, headlamp), in bike coordinates
  const gl = matBox(m, 'Grip', -1), gr = matBox(m, 'Grip', 1), seat = matBox(m, 'Seat_Black');
  let lamp = matBox(m, 'Lamp_LED'); if (lamp.isEmpty()) lamp = matBox(m, 'Lens');
  const lampC = lamp.isEmpty() ? V(0, .95, -.95) : lamp.getCenter(V());
  const ref = {
    gripL: gl.isEmpty() ? V(-.36, 1.0, -.55) : gl.getCenter(V()), gripR: gr.isEmpty() ? V(.36, 1.0, -.55) : gr.getCenter(V()),
    seatTop: seat.isEmpty() ? .86 : seat.max.y, seatFront: seat.isEmpty() ? -.05 : seat.min.z, seatBack: seat.isEmpty() ? .5 : seat.max.z, lamp: lampC
  };
  bike.userData.ref = ref;
  contacts = [[Math.abs(ref.gripR.x) + .03, ref.gripR.y], [.2, .3], [.24, .5], [.2, .8]];
  // headlight: a real spot light from the lamp, aimed down the road
  headSpot = new THREE.SpotLight(0xf4f7ff, 60, 50, .38, .5, 1.6);
  headSpot.position.copy(lampC).add(V(0, 0, -.05));
  const tgt = new THREE.Object3D(); tgt.position.set(0, -1.4, -18); bike.add(tgt); headSpot.target = tgt; bike.add(headSpot);
  tailLamp = new THREE.PointLight(0xff2010, .4, 3, 2); tailLamp.position.set(0, .85, 1.0); bike.add(tailLamp);
  const glow = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex(255, 250, 235), blending: THREE.AdditiveBlending, depthWrite: false, transparent: true, opacity: .6 }));
  glow.position.copy(lampC).add(V(0, 0, -.08)); glow.scale.set(.45, .45, .45); bike.add(glow);
}

// ------------------------------------------------------------------ rider (rigged person, posed with two-bone IK)
function helmet() {
  const g = new THREE.Group();
  const shell = new THREE.Mesh(new THREE.SphereGeometry(.15, 40, 28, 0, Math.PI * 2, 0, 2.25), M.helmet);
  shell.scale.set(.96, 1, 1.12); g.add(shell);
  const visor = new THREE.Mesh(new THREE.SphereGeometry(.153, 40, 16, -Math.PI / 2 - .9, 1.8, 1.05, .78), M.visor);
  visor.scale.set(.96, 1, 1.12); g.add(visor);
  const chin = new THREE.Mesh(new THREE.TorusGeometry(.118, .034, 12, 32, Math.PI * .95), M.helmet);
  chin.rotation.set(Math.PI / 2, 0, Math.PI * 1.02); chin.position.set(0, -.085, .0); chin.scale.set(1, 1.3, 1); g.add(chin);
  const trim = new THREE.Mesh(new THREE.TorusGeometry(.142, .008, 6, 40), M.helmetDark);
  trim.rotation.x = Math.PI / 2 - .25; trim.position.y = -.06; trim.scale.set(.96, 1.12, 1); g.add(trim);
  g.traverse(o => { if (o.isMesh) { o.castShadow = true; o.receiveShadow = true; } });
  return g;
}
function dressRider(sc) {
  const colours = { Tee_Navy: [0x2a2e35, .72], Denim: [0x1a1b1f, .8], Skin_3: [0x16171a, .55], Sneaker_White: [0x121214, .5],
    Sole_White: [0x0c0c0c, .9], Hair_Black: [0x111111, .9] };
  sc.traverse(o => {
    if (!o.isMesh) return;
    o.castShadow = true; o.receiveShadow = true; o.frustumCulled = false;
    const c = colours[o.material.name];
    if (c) { o.material = o.material.clone(); o.material.color.setHex(c[0]); o.material.roughness = c[1]; o.material.map = null; }
  });
  const bones = {}; sc.traverse(o => { if (o.isBone) bones[o.name] = o; });
  // helmet on the head bone, centred on the head of the rest pose
  sc.updateMatrixWorld(true);
  const top = new THREE.Box3().setFromObject(sc).max.y, hb = wpos(bones.Head);
  const centre = V(hb.x, (hb.y + top) / 2 + .005, hb.z + .02);
  const h = helmet(); bones.Head.add(h); h.position.copy(bones.Head.worldToLocal(centre.clone()));
  // visor (-z of the helmet) to the character's front (+z of the model)
  const face = sc.getWorldQuaternion(new THREE.Quaternion()).multiply(new THREE.Quaternion().setFromAxisAngle(UP, Math.PI));
  h.quaternion.copy(bones.Head.getWorldQuaternion(new THREE.Quaternion()).invert().multiply(face));
  // which side of the body each limb is on (model x), so poses never cross the arms
  const side = n => Math.sign(sc.worldToLocal(wpos(bones[n])).x) || 1;
  bones.side = { L: side('UpperArm_L'), R: side('UpperArm_R') };
  return bones;
}
// turn `bone` so that its child lies in the direction of `target` (world)
function aim(bone, child, target) {
  const b = wpos(bone), c = wpos(child);
  const q = new THREE.Quaternion().setFromUnitVectors(c.sub(b).normalize(), target.clone().sub(b).normalize());
  const wq = bone.getWorldQuaternion(new THREE.Quaternion()), pq = bone.parent.getWorldQuaternion(new THREE.Quaternion());
  bone.quaternion.copy(pq.invert().multiply(q.multiply(wq)));
  bone.updateMatrixWorld(true);
}
function ik2(upper, lower, end, target, pole) {
  const A = wpos(upper), a = A.distanceTo(wpos(lower)), b = wpos(lower).distanceTo(wpos(end));
  const d = Math.min(A.distanceTo(target), (a + b) * .999), dir = target.clone().sub(A).normalize();
  const ca = Math.max(-1, Math.min(1, (a * a + d * d - b * b) / (2 * a * d))), sa = Math.sqrt(1 - ca * ca);
  const p = pole.clone().addScaledVector(dir, -pole.dot(dir)).normalize();
  aim(upper, lower, A.clone().addScaledVector(dir, a * ca).addScaledVector(p, a * sa));
  aim(lower, end, A.clone().addScaledVector(dir, d));
}
function setupRider() {
  const ref = bike.userData.ref;
  rider = new THREE.Group(); const sc = MOD.rider; sc.rotation.y = Math.PI; rider.add(sc); bike.add(rider);
  rider.userData.bones = dressRider(sc);
  poseRiding(0);
  riderLying = new THREE.Group(); const s2 = MOD.rider2; riderLying.add(s2);
  riderLying.userData.bones = dressRider(s2);
  scene.add(riderLying); riderLying.visible = false;
  poseLying();
}
// riding pose in bike coordinates; foot = 0..1 blends the left foot from the peg to the road
function poseRiding(foot) {
  const B = rider.userData.bones, ref = bike.userData.ref;
  const L = v => bike.localToWorld(v.clone());
  bike.updateMatrixWorld(true);
  // seat the hips just behind the tank
  const hipT = V(0, ref.seatTop + .07, ref.seatFront + .2);
  const hipNow = bike.worldToLocal(wpos(B.Hips));
  rider.position.add(hipT.clone().sub(hipNow)); rider.updateMatrixWorld(true);
  const lean = 28 * D2R, up = V(0, Math.cos(lean), -Math.sin(lean));
  const hip = wpos(B.Hips);
  aim(B.Spine, B.Chest, hip.clone().add(bike.localToWorld(up.clone().multiplyScalar(.3)).sub(bike.localToWorld(V()))));
  aim(B.Chest, B.Neck, wpos(B.Chest).add(bike.localToWorld(V(0, Math.cos(lean + .08), -Math.sin(lean + .08)).multiplyScalar(.3)).sub(bike.localToWorld(V()))));
  aim(B.Neck, B.Head, wpos(B.Neck).add(bike.localToWorld(V(0, .95, -.3)).sub(bike.localToWorld(V()))));
  for (const k of ['L', 'R']) {
    const s = -B.side[k];                         // model +x is the bike's -x (model turned 180 deg)
    const grip = s < 0 ? ref.gripL : ref.gripR;
    ik2(B['UpperArm_' + k], B['LowerArm_' + k], B['Hand_' + k], L(V(grip.x - s * .04, grip.y + .02, grip.z + .02)),
        L(V(s * .7, -.6, .3)).sub(L(V())));
    const peg = V(s * .2, .33, ref.seatFront + .28);
    let ft = peg;
    if (s < 0 && foot > 0) ft = peg.clone().lerp(V(-.36, .06, ref.seatFront + .05), foot);
    ik2(B['UpperLeg_' + k], B['LowerLeg_' + k], B['Foot_' + k], L(ft), L(V(s * .35, .3, -1)).sub(L(V())));
  }
}
// lying on the road after being thrown: on the back, one knee up, arms out
function poseLying() {
  const B = riderLying.userData.bones, sc = MOD.rider2;
  sc.rotation.set(-Math.PI / 2, 0, 0); sc.position.set(0, .15, 0); riderLying.updateMatrixWorld(true);
  const w = v => riderLying.localToWorld(v.clone());
  const hip = riderLying.worldToLocal(wpos(B.Hips)), a = B.side.L, b = B.side.R;     // lying on the back: model x unchanged
  ik2(B.UpperArm_L, B.LowerArm_L, B.Hand_L, w(V(hip.x + a * .62, .06, hip.z - .35)), w(V(0, 1, 0)).sub(w(V())));
  ik2(B.UpperArm_R, B.LowerArm_R, B.Hand_R, w(V(hip.x + b * .45, .05, hip.z - .05)), w(V(0, 1, .3)).sub(w(V())));
  ik2(B.UpperLeg_R, B.LowerLeg_R, B.Foot_R, w(V(hip.x + b * .32, .1, hip.z + .8)), w(V(b * .3, 1, 0)).sub(w(V())));
  ik2(B.UpperLeg_L, B.LowerLeg_L, B.Foot_L, w(V(hip.x + a * .14, .1, hip.z + .84)), w(V(a * .2, 1, 0)).sub(w(V())));
  aim(B.Neck, B.Head, w(V(hip.x + b * .1, .2, hip.z - .75)));
}

// ------------------------------------------------------------------ environment (sky, ground, materials)
function sunFromHdr(tex) {
  // brightest pixel of the equirectangular sky = the sun; three samples u = atan(z, x) / 2pi + .5, v = asin(y) / pi + .5
  const { data, width: w, height: h } = tex.image;
  let best = 0, bi = 0;
  for (let i = 0; i < w * h; i++) { const l = data[i * 4] + data[i * 4 + 1] + data[i * 4 + 2]; if (l > best) { best = l; bi = i; } }
  const px = bi % w, py = Math.floor(bi / w);
  const u = (px + .5) / w, v = tex.flipY ? 1 - (py + .5) / h : (py + .5) / h;
  const phi = (u - .5) * 2 * Math.PI, el = (v - .5) * Math.PI;
  return V(Math.cos(phi) * Math.cos(el), Math.sin(el), Math.sin(phi) * Math.cos(el)).normalize();
}
function buildEnv() {
  scene.background = new THREE.Color(0xa8b8cc);
  scene.fog = new THREE.Fog(0xb4c0cc, 120, 620);
  const sun = new THREE.DirectionalLight(0xfff1dc, 3.2);
  sun.castShadow = true; sun.shadow.mapSize.set(2048, 2048);
  Object.assign(sun.shadow.camera, { left: -14, right: 14, top: 14, bottom: -14, near: 1, far: 120 });
  sun.shadow.bias = -.0003; sun.shadow.normalBias = .03;
  scene.add(sun); scene.add(sun.target); scene.userData.sun = sun; scene.userData.sunDir = V(.5, .6, .4).normalize();
  // the sky must be in before the shaders are compiled: adding an environment map later
  // recompiles every material (seconds on ANGLE / Direct3D)
  scene.userData.sky = new RGBELoader().setDataType(THREE.FloatType).loadAsync('assets/sky_day_2k.hdr').then(hdr => {
    hdr.mapping = THREE.EquirectangularReflectionMapping;
    scene.userData.sunDir = sunFromHdr(hdr);
    if (scene.userData.sunDir.y < .15) scene.userData.sunDir.y = .15;
    const pm = new THREE.PMREMGenerator(R);
    scene.background = hdr; scene.environment = pm.fromEquirectangular(hdr).texture; pm.dispose();
    scene.backgroundIntensity = 1.0; scene.environmentIntensity = .9;
  }).catch(e => console.error('sky', e));
  scene.add(new THREE.HemisphereLight(0xc8d4e8, 0x5a5040, .35));
  TEX.asphalt = loadTex('assets/asphalt_diff.jpg'); TEX.asphaltN = loadTex('assets/asphalt_nor.jpg', 0, false); TEX.asphaltR = loadTex('assets/asphalt_rough.jpg', 0, false);
  TEX.grass = loadTex('assets/grass_diff.jpg', 160); TEX.pave = loadTex('assets/pave_diff.jpg');
  const ground = new THREE.Mesh(new THREE.PlaneGeometry(1800, 1800), new THREE.MeshStandardMaterial({ map: TEX.grass, color: 0x7d8466, roughness: 1 }));
  ground.rotation.x = -Math.PI / 2; ground.position.y = -.02; ground.receiveShadow = true; scene.add(ground); scene.userData.ground = ground;
  M.road = new THREE.MeshStandardMaterial({ map: TEX.asphalt, normalMap: TEX.asphaltN, roughnessMap: TEX.asphaltR, roughness: 1, color: 0x8a8a8a });
  M.road.normalScale.set(1.1, 1.1);
  const paint = c => new THREE.MeshStandardMaterial({ color: c, roughness: .6, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -2 });
  M.paint = paint(0xe8e8e0); M.paintY = paint(0xe8b80f);
  M.kerb = new THREE.MeshStandardMaterial({ map: TEX.pave, color: 0xc8c8c4, roughness: .9, side: THREE.DoubleSide });
  M.walk = new THREE.MeshStandardMaterial({ map: TEX.pave, color: 0xb0aea8, roughness: .95 });
  M.helmet = new THREE.MeshPhysicalMaterial({ color: 0xf2f3f5, roughness: .2, clearcoat: 1, clearcoatRoughness: .03 });
  M.helmetDark = new THREE.MeshStandardMaterial({ color: 0x15161a, roughness: .5 });
  M.visor = new THREE.MeshPhysicalMaterial({ color: 0x0a0c10, metalness: .9, roughness: .05 });
  for (let i = 0; i < 4; i++) {
    const L = new THREE.SpotLight(0xffd4a0, 0, 30, 1.0, .6, 1.8);
    L.position.set(0, -50, 0); scene.add(L); scene.add(L.target); lampLights.push(L);
  }
  const sg = new THREE.BufferGeometry(); sg.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(400 * 3), 3));
  sparks = new THREE.Points(sg, new THREE.PointsMaterial({ color: 0xffb050, size: .06, blending: THREE.AdditiveBlending, transparent: true, depthWrite: false }));
  sparks.frustumCulled = false; scene.add(sparks);
  for (let i = 0; i < 400; i++) sparkData.push({ l: 0, p: V(), v: V() });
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
  const m = new THREE.Mesh(g, mat); m.receiveShadow = true; m.userData.own = true; return m;
}
function kerbMesh(cl, off, sign) {            // raised kerb: top + face towards the road
  const pos = [], uv = [], idx = [], h = .14, w = .3 * sign;
  cl.forEach((p, i) => {
    const ax = p.x + p.rx * off, az = p.z + p.rz * off, bx = p.x + p.rx * (off + w), bz = p.z + p.rz * (off + w);
    pos.push(ax, 0, az, ax, h, az, bx, h, bz); uv.push(0, p.s / 2, .07, p.s / 2, .22, p.s / 2);
    if (i) { const k = i * 3; idx.push(k - 3, k, k - 2, k - 2, k, k + 1, k - 2, k + 1, k - 1, k - 1, k + 1, k + 2); }
  });
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2)); g.setIndex(idx);
  g.computeVertexNormals(); const m = new THREE.Mesh(g, M.kerb); m.receiveShadow = true; m.castShadow = true; m.userData.own = true; return m;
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
  const m = new THREE.Mesh(g, mat); m.receiveShadow = true; m.userData.own = true; return m;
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
  world.group.traverse(o => { if (o.userData.own && o.geometry) o.geometry.dispose(); if (o.isInstancedMesh) o.dispose(); });
  scene.remove(world.group); world = null;
}

// road, markings, kerbs, sidewalks, street lights, trees, furniture and buildings along a path (bike's lane centre)
function buildWorld(path, seed) {
  if (!MOD) { pendingWorld = [path, seed]; return; }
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
  grp.add(ribbon(road, ROAD_HALF + .3, ROAD_HALF + WALK, .14, 3, M.walk, 3));
  grp.add(ribbon(road, -ROAD_HALF - WALK, -ROAD_HALF - .3, .14, 3, M.walk, 3));
  // spatial hash of the road for clearance checks (curves: keep things off the road on the inside)
  const cell = 8, hash = new Map();
  road.forEach(p => { const k = `${Math.floor(p.x / cell)},${Math.floor(p.z / cell)}`; (hash.get(k) || hash.set(k, []).get(k)).push(p); });
  const clear = (x, z, r) => {
    const cx = Math.floor(x / cell), cz = Math.floor(z / cell), n = Math.ceil(r / cell) + 1;
    for (let i = -n; i <= n; i++) for (let j = -n; j <= n; j++) for (const p of hash.get(`${cx + i},${cz + j}`) || []) if (Math.hypot(p.x - x, p.z - z) < r) return false;
    return true;
  };
  const r = rnd(seed || 7), X = {};
  let lastAt = 0;                                     // road index (= metres) of the last at(): the object's chunk
  const add = (k, x) => { x.s = lastAt; (X[k] || (X[k] = [])).push(x); };
  // a point beside the road: offset `off` to the right of road point i, model +z turned to face the road
  const at = (i, off) => {
    lastAt = i;
    const p = road[i], side = Math.sign(off) || 1;
    return { x: p.x + p.rx * off, z: p.z + p.rz * off, face: Math.atan2(-p.rx * side, -p.rz * side), along: Math.atan2(p.rz, -p.rx) };
  };
  const used = [];                                    // sidewalk slots taken (lamps), per side
  // street lights every 30 m, alternating sides, at the kerb, arm over the road
  const lamps = [];
  for (let i = 8, k = 0; i < road.length - 2; i += 30, k++) {
    const side = k % 2 ? 1 : -1, q = at(i, side * (ROAD_HALF + .55));
    add('light', place(q.x, q.z, q.face));
    const p = road[i];
    lamps.push(V(q.x - p.rx * side * 2.7, 8.2, q.z - p.rz * side * 2.7)); used.push([i, side]);
  }
  const free = (i, side, d) => !used.some(([j, s]) => s === side && Math.abs(j - i) < d);
  // sidewalk trees, bins, hydrants, bollards
  for (let i = 4; i < road.length - 2; i += 2) {
    for (const side of [-1, 1]) {
      const u = r();
      if (i % 14 === 0 && free(i, side, 5) && u < .75) {
        const q = at(i, side * (ROAD_HALF + 1.5)); add('young', place(q.x, q.z, r() * 6.28, .9 + r() * .35)); used.push([i, side]);
      } else if (u < .035 && free(i, side, 3)) {
        const q = at(i, side * (ROAD_HALF + .75)); add('bin', place(q.x, q.z, q.face)); used.push([i, side]);
      } else if (u < .05 && free(i, side, 3)) {
        const q = at(i, side * (ROAD_HALF + .6)); add('hydrant', place(q.x, q.z, q.face)); used.push([i, side]);
      } else if (u < .07 && free(i, side, 3)) {
        for (const d of [-1.2, 0, 1.2]) { const j = Math.max(0, Math.min(road.length - 1, i + Math.round(d))); const q = at(j, side * (ROAD_HALF + .55)); add('bollard', place(q.x, q.z, 0)); }
        used.push([i, side]);
      }
    }
  }
  // a bus stop on the right every ~180 m
  for (let i = 60; i < road.length - 10; i += 180) {
    if (!free(i, 1, 6)) continue;
    const q = at(i, ROAD_HALF + 2.0); add('stop', place(q.x, q.z, q.face)); used.push([i, 1]);
  }
  // buildings shoulder to shoulder behind the sidewalk, front to the street; gaps get gardens
  const bTint = ['Brick'];
  for (const side of [-1, 1]) {
    for (let i = 2; i < road.length - 6;) {
      const key = r() < .55 ? 'b1' : 'b2', box = MOD.parts[key].box;
      const wdt = box.max.x - box.min.x, dep = box.max.z - box.min.z;
      const j = Math.min(road.length - 1, i + Math.round(wdt / 2));
      const setback = ROAD_HALF + WALK + .4 + r() * .8;
      const p = road[j], cx = p.x + p.rx * side * (setback + dep / 2), cz = p.z + p.rz * side * (setback + dep / 2);
      const gap = r() < .18;
      if (!gap && clear(cx, cz, Math.min(wdt, dep) / 2 + ROAD_HALF + WALK)) {
        const q = at(j, side * (setback + box.max.z));
        const t = .78 + r() * .3; add(key, place(q.x, q.z, q.face, 1, new THREE.Color(t, t * (.92 + r() * .1), t * (.86 + r() * .12))));
        i += Math.round(wdt + .6);
      } else {
        // garden between blocks: an oak and bushes, set back from the road
        const q = at(j, side * (ROAD_HALF + WALK + 4 + r() * 3));
        if (clear(q.x, q.z, ROAD_HALF + WALK + 2)) {
          add('oak', place(q.x, q.z, r() * 6.28, .5 + r() * .25));
          for (let b = 0; b < 3; b++) { const q2 = at(Math.min(road.length - 1, j + b * 3 - 3), side * (ROAD_HALF + WALK + 1.3 + r() * 2)); add('bush', place(q2.x, q2.z, r() * 6.28, .55 + r() * .4)); }
        }
        i += 9;
      }
    }
  }
  for (const [k, xf] of Object.entries(X)) instanced(k, xf, grp, { tint: k === 'b1' || k === 'b2' ? bTint : null, shadow: k !== 'bollard' });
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
    // road: the course while riding, plus 80 m before the start and 220 m on past the last riding point
    const ride = pts.filter(p => p.mode === 0);
    const a = ride[0] || pts[0], b = ride[ride.length - 1] || pts[pts.length - 1];
    const path = [];
    for (let s = 80; s > 0; s -= 4) path.push([a.x + Math.sin(a.psi) * s, a.z + Math.cos(a.psi) * s]);
    let last = null;
    for (const p of ride) { if (!last || Math.hypot(p.x - last[0], p.z - last[1]) > .5) { last = [p.x, p.z]; path.push(last); } }
    for (let s = 4; s <= 220; s += 4) path.push([b.x - Math.sin(b.psi) * s, b.z - Math.cos(b.psi) * s]);
    buildWorld(path, j.seed);
    S.mode = 'course'; S.riderOff = null; if (rider) { rider.visible = true; riderLying.visible = false; }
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
  R.outputColorSpace = THREE.SRGBColorSpace; R.toneMapping = THREE.ACESFilmicToneMapping; R.toneMappingExposure = 1.0;
  R.shadowMap.enabled = true; R.shadowMap.type = THREE.PCFSoftShadowMap;
  scene = new THREE.Scene();
  cam = new THREE.PerspectiveCamera(50, 2, .1, 650);
  buildEnv();
  composer = new EffectComposer(R);
  composer.addPass(new RenderPass(scene, cam));
  composer.addPass(new UnrealBloomPass(new THREE.Vector2(512, 256), .28, .5, 1.4));
  composer.addPass(new OutputPass());
  leanPivot = new THREE.Group(); pitchPivot = new THREE.Group(); root = new THREE.Group();
  root.add(leanPivot); leanPivot.add(pitchPivot); scene.add(root);
  clock = new THREE.Clock();
  buildWorld([[0, 200], [0, -400]], 3);             // straight road until a course or a ride arrives (built once models are in)
  Promise.all([loadModels(), scene.userData.sky]).then(([m]) => {
    (window.RS3D_T = window.RS3D_T || {}).models = Math.round(performance.now());
    MOD = m; setupBike(); pitchPivot.add(bike); root.updateMatrixWorld(true); setupRider();
    const pw = pendingWorld; pendingWorld = null; if (pw) buildWorld(pw[0], pw[1]);
    riderLying.visible = true;                      // compile its shaders too
    // compile every shader in the background first (parallel compile), so the page does not
    // freeze for seconds on the first frame
    return R.compileAsync(scene, cam).catch(() => {}).then(() => {
      const seen = new Set();                        // upload the textures now, not inside the first frames
      scene.traverse(o => {
        if (!o.material) return;
        for (const m of [].concat(o.material)) for (const k of ['map', 'normalMap', 'roughnessMap', 'metalnessMap', 'emissiveMap', 'aoMap'])
          if (m[k] && !seen.has(m[k])) { seen.add(m[k]); R.initTexture(m[k]); }
      });
      riderLying.visible = false; ready = true; window.RS3D_T.ready = Math.round(performance.now()); { const l = document.getElementById('load3d'); if (l) l.classList.add('done'); }
    });
  }).then(() => {
    window.RS3D_INFO = { ref: bike.userData.ref, wheelR0 };
  }).catch(e => { console.error('scene models', e); window.RS3D_ERR = String(e); });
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
  if (!visible) return;
  const dt = Math.min(.05, clock.getDelta());
  const w = canvas.clientWidth, h = canvas.clientHeight; if (!w || !h) return;
  if (canvas.width !== Math.round(w * R.getPixelRatio()) || canvas.height !== Math.round(h * R.getPixelRatio())) {
    R.setSize(w, h, false); composer.setSize(w, h); cam.aspect = w / h; cam.updateProjectionMatrix();
  }
  if (!ready) { R.setClearColor(0x1b2230); R.clear(); return; }  // models / shaders still loading
  step(dt);
  R.info.autoReset = false; R.info.reset();
  composer.render();
  window.RS3D_FRAMES = (window.RS3D_FRAMES || 0) + 1;
  const st = window.RS3D_STATS || (window.RS3D_STATS = { t0: performance.now(), f0: 0 });
  if (performance.now() - st.t0 > 1000) {
    st.fps = Math.round((window.RS3D_FRAMES - st.f0) * 1000 / (performance.now() - st.t0)); st.t0 = performance.now(); st.f0 = window.RS3D_FRAMES;
    st.calls = R.info.render.calls; st.tris = R.info.render.triangles;
  }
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
    if (now - S.lastRebuild > 2500 && S.free.length > 3) {
      S.lastRebuild = now;
      const path = S.free.slice();
      for (let s = 4; s <= 240; s += 4) path.push([S.x - Math.sin(S.psi) * s, S.z - Math.cos(S.psi) * s]);
      buildWorld(path, 5);
    }
  } else {
    S.v += (0 - S.v) * Math.min(1, dt * 2);
  }
  S.acc = (S.v - S.prevV) / Math.max(dt, 1e-3); S.prevV = S.v;
  // stopped and upright: the rider puts the left foot down and the bike leans onto it a little
  const stopped = !T.down && S.v < .7;
  S.footDown += ((stopped ? 1 : 0) - S.footDown) * Math.min(1, dt * 3);
  const leanT = Math.max(-100, Math.min(100, T.lean || 0)) * D2R + (T.down ? 0 : S.footDown * 4 * D2R);
  [S.lean, S.leanV] = spring(S.lean, S.leanV, leanT, T.down ? 5.5 : 8, dt);
  const pitchT = T.down ? (T.pitch || 0) * D2R * .5 : Math.max(-.05, Math.min(.03, -S.acc * .006));
  [S.pitch, S.pitchV] = spring(S.pitch, S.pitchV, pitchT, 6, dt);
  S.bounceV += (-S.bounce * 220 - S.bounceV * 18) * dt; S.bounce += S.bounceV * dt;
  if (!T.down) S.wheel += S.v / wheelR0 * dt;
  S.shake *= Math.pow(.03, dt);

  root.position.set(S.x, 0, S.z); root.rotation.y = S.psi;
  const phi = S.lean, sp = Math.abs(Math.sin(phi)), cp = Math.cos(phi);
  let lift = 0;
  for (const [px, py] of contacts) lift = Math.max(lift, px * sp - py * cp + .02);
  leanPivot.rotation.z = phi; leanPivot.position.y = lift * Math.min(1, sp * 1.4) + Math.max(-.05, Math.min(.05, S.bounce * .05));
  pitchPivot.rotation.x = S.pitch;
  wheelF.rotation.x = wheelF.userData.r0 + S.wheel; wheelR.rotation.x = wheelR.userData.r0 + S.wheel;
  if (rider.visible && (S.footDown > .01 || rider.userData.foot > .01)) { root.updateMatrixWorld(true); poseRiding(S.footDown); rider.userData.foot = S.footDown; }

  // rider separates when the bike goes down
  if (T.down && !S.riderOff) { S.riderOff = { side: T.side || Math.sign(phi) || 1, t: 0 }; rider.visible = false; riderLying.visible = true; }
  if (!T.down && S.riderOff && T.det === 1) { S.riderOff = null; rider.visible = true; riderLying.visible = false; }
  if (S.riderOff) {
    const r = S.riderOff; r.t += dt;
    const k = Math.min(1, r.t / 1.6), e = 1 - Math.pow(1 - k, 3);
    const f2 = V(-Math.sin(S.psi), 0, -Math.cos(S.psi)), r2 = V(Math.cos(S.psi), 0, -Math.sin(S.psi));
    riderLying.position.copy(V(S.x, 0, S.z).addScaledVector(f2, .6 + 1.4 * e).addScaledVector(r2, -r.side * (.7 + 1.3 * e)));
    riderLying.rotation.y = S.psi + r.side * (.5 + .9 * e);
  }
  // lights: brake lamp, hazard flashers while the unit is counting down / has called for help
  const brake = S.acc < -1.0 || T.sos === 2 || T.sos === 3;
  if (brakeMat) brakeMat.emissiveIntensity = brake ? 5 : 1.2; tailLamp.intensity = brake ? 1.2 : .3;
  const blink = (T.sos === 2 || T.sos === 3) && Math.floor(now / 380) % 2 === 0;
  if (indMat) indMat.emissiveIntensity = blink ? 6 : 0;
  // street lights glow only when it is dark (the scene sky is daytime: off)
  if (world && world.lamps.length) {
    const bp = V(S.x, 0, S.z);
    const near = world.lamps.map(l => [l.distanceToSquared(bp), l]).sort((a, b) => a[0] - b[0]).slice(0, lampLights.length);
    lampLights.forEach((L, i) => { const l = near[i]; if (!l) return; L.position.copy(l[1]); L.target.position.set(l[1].x, 0, l[1].z); });
  }
  // sparks while the bike slides on its side
  const pos = sparks.geometry.attributes.position;
  if (T.down && S.v > 1.2) {
    for (let k = 0; k < 8; k++) {
      const s = sparkData.find(p => p.l <= 0); if (!s) break;
      const side = T.side || 1, f = V(-Math.sin(S.psi), 0, -Math.cos(S.psi)), rg = V(Math.cos(S.psi), 0, -Math.sin(S.psi));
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
  const sun = scene.userData.sun, sd = scene.userData.sunDir;
  sun.position.set(S.x + sd.x * 60, sd.y * 60, S.z + sd.z * 60); sun.target.position.set(S.x, 0, S.z);
  scene.userData.ground.position.set(Math.round(S.x / 10) * 10, -.02, Math.round(S.z / 10) * 10);

  // ---- camera: chase behind (heading smoothed), swings round when the bike is down
  let dp = S.psi - S.camPsi; while (dp > Math.PI) dp -= 2 * Math.PI; while (dp < -Math.PI) dp += 2 * Math.PI;
  S.camPsi += dp * Math.min(1, dt * 3);
  const cf = V(-Math.sin(S.camPsi), 0, -Math.cos(S.camPsi)), cr = V(Math.cos(S.camPsi), 0, -Math.sin(S.camPsi));
  const fwd = V(-Math.sin(S.psi), 0, -Math.cos(S.psi)), right = V(Math.cos(S.psi), 0, -Math.sin(S.psi));
  const bp = V(S.x, 0, S.z);
  let want, look;
  if (T.down) {
    const side = T.side || 1;
    S.downT += dt; const k = Math.min(1, S.downT / 2.5), e = k * k * (3 - 2 * k);
    const chase = bp.clone().addScaledVector(cf, -4.8).add(V(0, 1.8, 0));
    const sideV = bp.clone().addScaledVector(fwd, -2.2).addScaledVector(right, -side * 6.0).add(V(0, 2.4, 0));
    want = chase.lerp(sideV, e);
    look = bp.clone().addScaledVector(right, -side * 1.0).addScaledVector(fwd, 1.0).add(V(0, .3, 0));
  } else {
    S.downT = 0;
    want = bp.clone().addScaledVector(cf, -4.6).add(V(0, 1.65, 0)).addScaledVector(cr, -Math.sin(S.lean) * .5);
    look = bp.clone().addScaledVector(cf, 4.0).add(V(0, .8, 0));
    if (S.mode === 'course' && course && S.v > 2) {
      // chase camera on the road itself: the course point ~5 m behind the bike
      const back = courseAt(S.tl - 5.0 / Math.max(S.v, 3)), ahead = courseAt(S.tl + 4.0 / Math.max(S.v, 3));
      if (back && ahead) {
        want = V(back.x, 1.7, back.z).addScaledVector(right, -Math.sin(S.lean) * .4);
        look = V((S.x + ahead.x) / 2, .85, (S.z + ahead.z) / 2);
      }
    }
  }
  const insp = new URLSearchParams(location.search).get('cam');
  if (insp) {
    const o = { side: [0, 1.0, 0, 3.4, .55], rear: [-3.2, 1.2, 0, .6, .7], front: [3.4, 1.2, .8, 0, .7], top: [-.01, 4.2, 0, 0, .3] }[insp] || [0, 1, 0, 3.4, .55];
    want = bp.clone().addScaledVector(fwd, o[0]).addScaledVector(right, o[3]).add(V(0, o[1], 0)).addScaledVector(right, o[2]);
    look = bp.clone().add(V(0, o[4], 0)); S.camLook.copy(look);
  }
  S.camPos.lerp(want, Math.min(1, dt * (T.down ? 2.5 : 8)));
  S.camLook.lerp(look, Math.min(1, dt * 10));
  cam.position.copy(S.camPos);
  if (S.shake > .01) cam.position.add(V((Math.random() - .5) * S.shake, (Math.random() - .5) * S.shake, 0));
  cam.lookAt(S.camLook);
  cam.fov = T.down ? 46 : 50 + Math.min(8, S.v * .25); cam.updateProjectionMatrix();
}
