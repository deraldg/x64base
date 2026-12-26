// Draws the shop and one boat, with WebGL 2 and nothing else. Knows shapes and light, not the company's data.
// Units are metres: x runs down the river, y across it, z up. Status: review-needed.
"use strict";
window.Scene = (() => {
  const { sin, cos, PI, min, max, hypot, abs, random } = Math;
  const MODELS = window.ORF_MODELS, GROUP = Object.fromEntries(MODELS.groups.map((g, i) => [g, i]));

  // -- small matrix kit, column by column ---------------------------------------------------------------------------
  const mul = (a, b) => { const o = new Float32Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3]; return o; };
  const place = (x, y, z, turn = 0, s = 1) => { const c = cos(turn) * s, n = sin(turn) * s; return new Float32Array([c, n, 0, 0, -n, c, 0, 0, 0, 0, s, 0, x, y, z, 1]); };
  const unit = v => { const l = hypot(...v) || 1; return v.map(x => x / l); };
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  function look(eye, to) {
    const f = unit([to[0] - eye[0], to[1] - eye[1], to[2] - eye[2]]), s = unit(cross(f, [0, 0, 1])), u = cross(s, f);
    return new Float32Array([s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1]);
  }
  function lens(fov, aspect, near, far, shiftX, shiftY) {
    const f = 1 / Math.tan(fov / 2);
    return new Float32Array([f / aspect, 0, 0, 0, 0, f, 0, 0, shiftX, shiftY, (far + near) / (near - far), -1, 0, 0, 2 * far * near / (near - far), 0]);
  }
  const flatLens = (w, h, near, far) => new Float32Array([1 / w, 0, 0, 0, 0, 1 / h, 0, 0, 0, 0, -2 / (far - near), 0, 0, 0, -(far + near) / (far - near), 1]);

  // -- materials: the catalog's, and a few for the shop ---------------------------------------------------------------
  const MATS = MODELS.materials.slice();
  const mat = (r, g, b, metal = 0, rough = .8) => MATS.push([r, g, b, metal, rough]) - 1;
  const DECK = mat(.47, .41, .33), PILE = mat(.25, .22, .19), PAD = mat(.40, .45, .44), STEEL = mat(.30, .36, .37, .3, .5), FLAG = mat(.76, .27, .07, 0, .5),
    TREE = mat(.105, .20, .17), TREE2 = mat(.15, .265, .22), GROUND = mat(.235, .33, .25), LAMP = mat(1, .86, .60), R1 = mat(.24, .33, .31), R2 = mat(.49, .60, .59), R3 = mat(.70, .77, .79),
    COAT1 = mat(.14, .30, .36), COAT2 = mat(.70, .33, .12), SKIN = mat(.66, .46, .34), DENIM = mat(.16, .21, .28), HAT = mat(.80, .77, .68), GREEN = mat(.12, .30, .25), PLATE = mat(.80, .82, .83, .85, .38), ARC = mat(.75, .92, 1);
  const N = MATS.length;

  const HEAD = `#version 300 es
precision highp float; precision highp int;
`;
  const VERT = HEAD + `
layout(location=0) in vec3 at; layout(location=1) in vec3 facing; layout(location=2) in vec3 look; layout(location=3) in vec3 lay;
uniform mat4 uModel, uView, uSun; uniform float uScale, uFlat; uniform int uMask;
out vec3 vAt; out vec3 vN; flat out ivec3 vLook; out vec4 vSun; out vec3 vOwn;
void main() {
  int g = int(look.z + .5);
  vec3 p = at * uScale, n = facing;
  if (g == 0 && uFlat > 0.) { float k = uFlat; vec3 q = lay * uScale; p = mix(p, q, k); p.z += .7 * k * (1. - k); n = normalize(mix(n, vec3(0,0,1), k)); }
  vec4 w = uModel * vec4(p, 1.);
  vAt = w.xyz; vOwn = p; vN = mat3(uModel) * n; vLook = ivec3(look + .5); vSun = uSun * w;
  gl_Position = (uMask >> g & 1) == 1 ? uView * w : vec4(2., 2., 2., 1.);
}`;
  const SKY = `
uniform vec3 uHigh, uLow, uSunDir, uSunCol, uFill; uniform float uNight;
vec3 sky(vec3 d) {
  float h = max(d.z, 0.);
  vec3 c = mix(uLow, uHigh, pow(h, .55));
  c += uSunCol * (.10 * pow(max(dot(d, uSunDir), 0.), 8.) + 1.6 * smoothstep(.9985, .9995, dot(d, uSunDir)));
  return c;
}
vec3 around(vec3 d, float rough) {                       // what a shiny thing sees: sky, a line of firs, the ground
  vec3 firs = mix(vec3(.13,.21,.19), vec3(.02,.04,.05), uNight), low = mix(vec3(.33,.38,.36), vec3(.03,.05,.06), uNight);
  float s = .05 + rough * .5;
  return mix(mix(low, firs, smoothstep(-.35 - s, -.02, d.z)), sky(d), smoothstep(.10 - s, .10 + s, d.z));
}
float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f*f*(3.-2.*f); return mix(mix(hash(i), hash(i+vec2(1,0)), f.x), mix(hash(i+vec2(0,1)), hash(i+vec2(1,1)), f.x), f.y); }
vec3 tone(vec3 c) { c = max(c, 0.); c = c * (1. + c * .12) / (1. + c * .42) * 1.13; c = pow(c, vec3(1. / 2.2)); return mix(c, c * c * (3. - 2. * c), .55); }
`;
  const FRAG = HEAD + SKY + `
in vec3 vAt; in vec3 vN; flat in ivec3 vLook; in vec4 vSun; in vec3 vOwn;
uniform vec3 uEye; uniform vec4 uCol[${N}]; uniform float uRough[${N}];
uniform highp sampler2DShadow uShadow; uniform float uCoat, uClip, uHi, uFog; uniform vec3 uFogCol;
out vec4 color;
float lit() {
  vec3 p = vSun.xyz * .5 + .5; if (p.x < 0. || p.x > 1. || p.y < 0. || p.y > 1.) return 1.;
  float s = 0., e = 1. / float(textureSize(uShadow, 0).x);
  for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) s += texture(uShadow, vec3(p.xy + vec2(i, j) * e, p.z - .0011));
  return s / 9.;
}
void main() {
  if (uClip > .5 && vAt.z < .0) discard;
  vec3 v = normalize(uEye - vAt), n = normalize(vN);
  int m = vLook.x; bool back = dot(n, v) < 0.; if (back) { n = -n; m = vLook.y; }
  vec4 c = uCol[m]; float rough = uRough[m];
  vec3 base = c.rgb;
  if (vLook.z == 0 && vLook.x != vLook.y && back) { base = mix(uCol[${MODELS.bare}].rgb, base, uCoat); c.a = mix(.55, c.a, uCoat); }
  if (m >= ${R1} && m <= ${R3}) { float mist = smoothstep(26., 0., vAt.z); vec3 far = mix(base, uFogCol, .10 + .32 * mist); color = vec4(tone(mix(far, far * vec3(.13,.17,.22), uNight)), 1.); return; }
  if (m == ${LAMP}) { color = vec4(mix(vec3(.93,.90,.82), vec3(1.,.86,.60), uNight), 1.); return; }
  if (m == ${ARC}) { color = vec4(.92, .98, 1., 1.); return; }
  if (m == ${DECK}) { float r = floor(vAt.x / .24); base *= .86 + .24 * hash(vec2(r, floor(vAt.y / 5. + hash(vec2(r, 3.)) * 3.))); base *= .94 + .10 * noise(vAt.xy * vec2(9., 1.2)); base *= .72 + .28 * smoothstep(.0, .07, abs(fract(vAt.x / .24) - .0) * .5) ; }
  if (m == ${GROUND}) base *= .8 + .4 * noise(vAt.xy * .35);
  if (c.a > .6 && vLook.z != 7) base *= .95 + .08 * noise(vec2(vOwn.x * 3., vOwn.z * 60. + vOwn.y * 60.));
  float sh = lit(), nl = max(dot(n, uSunDir), 0.) * sh;
  vec3 amb = mix(mix(vec3(.34,.36,.35), vec3(.05,.07,.08), uNight), uFill, n.z * .5 + .5);
  vec3 diff = base * (amb + uSunCol * nl) * (1. - c.a * .82);
  vec3 h = normalize(v + uSunDir); float gloss = mix(160., 6., sqrt(rough));
  float spec = pow(max(dot(n, h), 0.), gloss) * (gloss + 8.) / 30. * nl;
  float fres = pow(1. - max(dot(n, v), 0.), 5.);
  vec3 F = mix(vec3(.04), base, c.a); F += (1. - F) * fres * (1. - rough) * .8;
  vec3 col = diff + F * (around(reflect(-v, n), rough) * (1. - rough * .35) * (.42 + .38 * sh) + uSunCol * spec);
  if (uNight > 0.) {                                     // lamps along both decks
    float x = vAt.x / 12.; vec2 d = vec2((fract(x) - .5) * 12., abs(vAt.y) - 12.4); float r2 = dot(d, d) + pow(vAt.z - 4.6, 2.);
    if (abs(vAt.x) < 50.) col += uNight * base * vec3(1., .72, .42) * 11. / (r2 + 5.) * (.45 + .55 * max(n.z, .25));
  }
  col += uHi * (vec3(.80, .27, .06) * (.10 + .9 * pow(1. - max(dot(n, v), 0.), 2.)));
  float f = 1. - exp(-pow(max(length(uEye - vAt) - uFog, 0.) / 150., 1.4)); col = mix(col, uFogCol, f * .85);
  color = vec4(tone(col), 1.);
}`;
  const WATER = HEAD + SKY + `
in vec3 vAt; in vec4 vSun;
uniform vec3 uEye, uFogCol; uniform sampler2D uMirror; uniform vec2 uSize; uniform float uTime, uFog, uRipple; out vec4 color;
uniform highp sampler2DShadow uShadow;
void main() {
  vec3 v = normalize(uEye - vAt); vec2 p = vAt.xy; float t = uTime, d = length(uEye - vAt);
  vec2 q = p * vec2(.55, 1.5);
  vec2 s = vec2(noise(q * 1.1 + vec2(t * .5, 0)) - .5, noise(q * 1.3 + vec2(-t * .4, 9.)) - .5) + .6 * vec2(noise(q * 3.1 + t * .6) - .5, noise(q * 3.4 - t * .5) - .5);
  s *= uRipple;
  float k = 24. / (d + 8.);
  vec2 uv = gl_FragCoord.xy / uSize + s * vec2(.018, .075) * (.35 + k * .5);
  vec3 mir = pow(texture(uMirror, clamp(uv, .001, .999)).rgb, vec3(2.2));
  vec3 n = normalize(vec3(s * .10, 1.));
  float fres = .10 + .90 * pow(1. - max(dot(n, v), 0.), 3.2);
  vec3 deep = mix(vec3(.055, .165, .165), vec3(.008, .03, .042), uNight) * (.85 + .3 * noise(p * .12));
  vec3 p3 = vSun.xyz * .5 + .5; float e = 1. / 2048., sh = 0.;
  for (int i = 0; i < 4; i++) sh += texture(uShadow, vec3(p3.xy + s * .003 + vec2(i & 1, i >> 1) * e * 1.5, p3.z - .0012));
  deep *= .62 + .38 * sh * .25;
  vec3 c = mix(deep, mir, clamp(fres, 0., .88));
  c += uSunCol * pow(max(dot(reflect(-v, normalize(vec3(s * .32, 1.))), uSunDir), 0.), 240.) * .9;
  float f = 1. - exp(-pow(max(d - uFog, 0.) / 150., 1.4)); c = mix(c, uFogCol, f * .6);
  color = vec4(tone(c), 1.);
}`;
  const BACK_V = HEAD + `out vec2 vP; void main() { vP = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4. - 1.; gl_Position = vec4(vP, .99999, 1.); }`;
  const BACK_F = HEAD + SKY + `in vec2 vP; uniform mat4 uBack; uniform vec3 uEye; out vec4 color;
void main() { vec4 a = uBack * vec4(vP, 1., 1.); vec3 d = normalize(a.xyz / a.w - uEye);
  float band = noise(vec2(d.x * 3., d.z * 34.)) * .6 + noise(vec2(d.x * 7. + 4., d.z * 80.)) * .4;
  vec3 c = sky(d) * (1. + .10 * (band - .5) * smoothstep(.0, .12, d.z));
  if (uNight > 0.) { vec2 g = d.xz / max(d.y, .2) * 90.; vec2 id = floor(g); float s = hash(id); c += uNight * step(.972, s) * smoothstep(.10, .0, length(fract(g) - .5)) * (s - .95) * 14. * smoothstep(.02, .2, d.z); }
  color = vec4(tone(c), 1.); }`;
  const NONE = HEAD + `void main() {}`;

  // -- shapes made here: the river, the decks, the firs ----------------------------------------------------------------
  class Shape {
    constructor() { this.v = []; this.i = []; }
    tri(a, b, c, m) { const n = unit(cross([b[0] - a[0], b[1] - a[1], b[2] - a[2]], [c[0] - a[0], c[1] - a[1], c[2] - a[2]])), k = this.v.length / 9; for (const p of [a, b, c]) this.v.push(...p, ...n, m, m, 1); this.i.push(k, k + 1, k + 2); return this; }
    quad(a, b, c, d, m) { return this.tri(a, b, c, m).tri(a, c, d, m); }
    box(x, y, z, w, d, h, m, turn = 0) {
      const c = cos(turn), s = sin(turn), P = (i, j, k) => { const a = i * w / 2, b = j * d / 2; return [x + a * c - b * s, y + a * s + b * c, z + k * h]; };
      this.quad(P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1), m).quad(P(-1, 1, 0), P(1, 1, 0), P(1, -1, 0), P(-1, -1, 0), m);
      for (const [a, b] of [[[-1, -1], [1, -1]], [[1, -1], [1, 1]], [[1, 1], [-1, 1]], [[-1, 1], [-1, -1]]]) this.quad(P(...a, 0), P(...b, 0), P(...b, 1), P(...a, 1), m);
      return this;
    }
    cone(x, y, z, r, h, m, n = 7, top = 0) {
      for (let k = 0; k < n; k++) { const a = k * 2 * PI / n, b = (k + 1) * 2 * PI / n;
        if (top) this.quad([x + r * cos(a), y + r * sin(a), z], [x + r * cos(b), y + r * sin(b), z], [x + top * cos(b), y + top * sin(b), z + h], [x + top * cos(a), y + top * sin(a), z + h], m);
        else this.tri([x + r * cos(a), y + r * sin(a), z], [x + r * cos(b), y + r * sin(b), z], [x, y, z + h], m); }
      return this;
    }
  }
  let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  function firs(s, x, y, z, h) { const m = rnd() < .5 ? TREE : TREE2; s.cone(x, y, z, h * .035, h * .2, PILE, 5, h * .03); for (const [a, r, t] of [[.12, .21, .46], [.34, .165, .42], [.57, .115, .43]]) s.cone(x, y, z + h * a, h * r, h * t, m, 7); }
  function ridge(s, y, base, wave, tall, step, m, wide) {
    let px = -wide, pz = base;
    for (let x = -wide; x < wide; x += step) { const g = base + wave * (sin(x * .021 + y) + .5 * sin(x * .047 + y * 2)), top = g + tall * (.35 + .65 * rnd()), w = step * (.9 + rnd() * .5);
      s.quad([px, y, -90], [x + step, y, -90], [x + step, y, g], [px, y, pz], m); s.tri([x - w * .1, y - .2, g - tall * .4], [x + w, y - .2, g - tall * .4], [x + w * .45, y - .2, top], m); px = x + step; pz = g; }
  }
  function person(jacket, hat) {
    const s = new Shape();
    s.box(-.1, 0, 0, .15, .17, .82, DENIM).box(.1, 0, 0, .15, .17, .82, DENIM).box(0, 0, .8, .42, .25, .62, jacket).box(-.27, .06, .86, .12, .17, .55, jacket).box(.27, .06, .86, .12, .17, .55, jacket);
    s.cone(0, 0, 1.44, .11, .24, SKIN, 8, .10).cone(0, 0, 1.64, .145, .05, hat, 10, .14).cone(0, 0, 1.69, .14, .10, hat, 10, .07);
    return s;
  }

  // -- the shop: where each Erg is ------------------------------------------------------------------------------------
  const LAYOUT = {
    1000: { side: -1, stops: [["CUT", 9.5], ["WELD", 12.5], ["CHECK", 8.5, "hull"], ["RACK", 11.5], ["SEAT", 7.5], ["WOOD", 10], ["COAT", 10], ["FIT", 17], ["CHECK", 9, "boat"]] },
    1100: { side: 1, stops: [["CUT", 10], ["WELD", 14], ["CHECK", 9, "hull"], ["RACK", 13], ["COAT", 11], ["FIT", 17], ["CHECK", 9, "boat"], ["TEST", 10]] },
  };
  const STOPS = [];
  for (const [plant, l] of Object.entries(LAYOUT)) {
    const wide = l.stops.reduce((a, s) => a + s[1], 0); let x = -wide / 2; l.wide = wide;
    for (const [kind, w, what] of l.stops) { STOPS.push({ plant, kind, what, x: x + w / 2, w, side: l.side, y: l.side * (kind === "TEST" ? 8 : 19.6), z: kind === "TEST" ? -.16 : 1, id: `${plant}-${kind}${what ? "-" + what : ""}` }); x += w; }
  }
  const DECK_Z = 1;
  function shop() {
    const s = new Shape();
    for (const l of Object.values(LAYOUT)) {
      const w = l.wide + 3, y = l.side * 19.8, end = l === LAYOUT[1100] ? -10 : 0;
      s.box(end / 2, y, .72, w + end, 17, .28, DECK);
      for (let x = -w / 2 + 1; x < w / 2 + end; x += 4) for (const o of [-7.8, 7.8]) s.cone(x, y + o, -1.5, .22, 2.4, PILE, 8, .22);
      for (let x = -42; x <= 42 + end; x += 12) { const e = l.side * 12.4; s.box(x, e, DECK_Z, .11, .11, 3.7, STEEL).box(x, e + l.side * .35, 4.62, .1, .8, .08, STEEL).box(x, e + l.side * .68, 4.42, .42, .28, .2, LAMP); }
    }
    for (const p of STOPS) {
      const { x, y, w, side } = p; if (p.kind === "TEST") { for (const o of [-1, 1]) s.cone(x + o * (w / 2 - 1), y + 1, -1.5, .16, 3, PILE, 8, .16).cone(x + o * (w / 2 - 1), y + 1, 1.5, .17, .22, FLAG, 8, .17); continue; }
      s.box(x, y, DECK_Z, w - .7, 14.4, .025, PAD);
      const back = side > 0 ? y + 6.4 : y + 6.4;
      if (p.kind === "CUT") { s.box(x + 1.7, back, DECK_Z, 4.4, 1.3, 1.1, STEEL).box(x + 1.7, back, DECK_Z + 1.1, 4.6, .5, .9, GREEN); for (let k = 0; k < 7; k++) s.box(x - 2.9, back - .1, DECK_Z + .15 + k * .07, 2.6, 1.6, .035, PLATE, .02 * (k % 3)); }
      if (p.kind === "WELD") for (const yy of [y - 6.6, y + 6.6]) { for (const o of [-1, 1]) s.box(x + o * (w / 2 - .9), yy, DECK_Z, .24, .24, 4.3, STEEL); s.box(x, yy, DECK_Z + 4.3, w - 1.2, .28, .34, FLAG); }
      if (p.kind === "WELD") s.box(x - 1.5, y, DECK_Z + 4.58, .34, 13.4, .3, STEEL).box(x - 1.5, y + 1, DECK_Z + 4.0, .7, .7, .55, FLAG);
      if (p.kind === "SEAT") { s.box(x, back, DECK_Z, 5, 1.3, .95, PILE).box(x - 1.2, back, DECK_Z + .95, 1.1, .8, .3, GREEN).box(x + 1.1, back, DECK_Z + .95, .9, .8, .5, GREEN); }
      if (p.kind === "WOOD") { for (let k = 0; k < 6; k++) s.box(x - 2.4, back - .1, DECK_Z + .1 + k * .13, 3.8, 1.3, .1, k % 2 ? HAT : PILE, .015 * (k % 3)); s.box(x + 2.2, back, DECK_Z, 1.1, 1.1, .95, STEEL).box(x + 2.2, back + .3, DECK_Z + .95, .25, .25, 1.3, GREEN).box(x + 2.0, back + .1, DECK_Z + 2.0, .8, .3, .5, GREEN); }
      if (p.kind === "COAT") { for (const o of [-1, 1]) for (const v of [-1, 1]) s.box(x + o * (w / 2 - .8), y + v * 6.4, DECK_Z, .14, .14, 3.6, STEEL); for (const v of [-1, 1]) s.box(x, y + v * 6.4, DECK_Z + 3.6, w - 1.4, .16, .16, STEEL); s.box(x, y + 6.45, DECK_Z + .02, w - 1.5, .06, 3.55, GREEN); }
      if (p.kind === "FIT") for (let k = 0; k < w / 4.6 - 1; k++) { const a = x - w / 2 + 2.6 + k * 4.6; s.box(a, back, DECK_Z, 2.2, .9, .95, k % 2 ? FLAG : GREEN).box(a, back + .3, DECK_Z + .95, 2.2, .1, .8, STEEL); }
      if (p.kind === "CHECK") s.box(x + 1.6, back, DECK_Z, 1.5, .8, 1.05, PILE).box(x - 1.4, back, DECK_Z, .1, .1, 2.3, STEEL).box(x - 1.4, back, DECK_Z + 1.7, 1.5, .08, .7, p.what === "hull" ? GREEN : FLAG);
    }
    return s;
  }
  function land() {
    const s = new Shape(); seed = 11;
    s.quad([-260, 27, .9], [260, 27, .9], [260, 78, 5], [-260, 78, 5], GROUND).quad([-260, 25.5, -.4], [260, 25.5, -.4], [260, 27, .9], [-260, 27, .9], GROUND);
    s.quad([-260, -75, 1.2], [260, -75, 1.2], [260, -29.5, .8], [-260, -29.5, .8], GROUND).quad([-260, -29.5, .8], [260, -29.5, .8], [260, -28, -.4], [-260, -28, -.4], GROUND);
    for (let k = 0; k < 330; k++) { const x = (rnd() - .5) * 270, y = 31 + rnd() ** 1.6 * 36; firs(s, x, y, 1 + (y - 27) * .08, 6 + rnd() * 7 + (y - 30) * .12); }
    for (let k = 0; k < 26; k++) { const x = (k % 2 ? 1 : -1) * (54 + rnd() * 60); firs(s, x, -34 - rnd() * 14, .8, 6 + rnd() * 5); }
    return s;
  }
  function far() { const s = new Shape(); seed = 5; ridge(s, 260, 74, 14, 7, 2.0, R3, 460); ridge(s, 170, 38, 9, 8, 2.2, R2, 340); ridge(s, 88, 13, 3, 9, 2.4, R1, 270); return s; }
  function dock() { const s = new Shape(); s.box(0, 0, .22, 10.4, 5.6, .2, DECK); for (const x of [-4.8, 0, 4.8]) for (const y of [-2.6, 2.6]) s.cone(x, y, -1.5, .13, 2.5, PILE, 10, .13).cone(x, y, 1, .135, .12, HAT, 10, .135); return s; }
  function cradle() { const s = new Shape(); for (const x of [-1.15, 1.15]) s.box(x, 0, 0, .16, 1.3, .16, PILE).box(x, -.55, .16, .16, .12, .2, GREEN).box(x, .55, .16, .16, .12, .2, GREEN); return s; }

  // -- one drawing surface --------------------------------------------------------------------------------------------
  const LIGHT = {
    day: { high: [.30, .47, .62], low: [.80, .85, .86], sun: [-.52, -.55, .66], col: [1.85, 1.66, 1.34], fill: [.52, .60, .66], fog: [.70, .78, .80], night: 0 },
    night: { high: [.010, .022, .045], low: [.085, .135, .165], sun: [.45, -.35, .82], col: [.27, .35, .45], fill: [.055, .085, .115], fog: [.055, .095, .115], night: 1 },
  };

  function create(canvas) {
    const gl = canvas.getContext("webgl2", { antialias: true, alpha: false, powerPreference: "high-performance" });
    if (!gl) return null;
    function program(v, f) {
      const p = gl.createProgram();
      for (const [type, text] of [[gl.VERTEX_SHADER, v], [gl.FRAGMENT_SHADER, f]]) { const s = gl.createShader(type); gl.shaderSource(s, text); gl.compileShader(s); if (!gl.getShaderParameter(s, gl.COMPILE_STATUS) && !gl.isContextLost()) throw Error(gl.getShaderInfoLog(s)); gl.attachShader(p, s); }
      gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS) && !gl.isContextLost()) throw Error(gl.getProgramInfoLog(p));
      const u = {}; for (let k = 0, n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); k < n; k++) { const name = gl.getActiveUniform(p, k).name.replace("[0]", ""); u[name] = gl.getUniformLocation(p, name); }
      return { p, u };
    }
    const solid = program(VERT, FRAG), shade = program(VERT, NONE), water = program(VERT, WATER), back = program(BACK_V, BACK_F), blank = gl.createVertexArray();
    const buffer = (data, kind = gl.ARRAY_BUFFER) => { const b = gl.createBuffer(); gl.bindBuffer(kind, b); gl.bufferData(kind, data, gl.STATIC_DRAW); return b; };
    const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0));
    function packed(m) {
      const vao = gl.createVertexArray(); gl.bindVertexArray(vao);
      buffer(bytes(m.at)); gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.SHORT, false, 6, 0);
      buffer(bytes(m.facing)); gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.BYTE, true, 3, 0);
      buffer(bytes(m.look)); gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 3, gl.UNSIGNED_BYTE, false, 3, 0);
      const lay = new Uint8Array(m.points * 6); if (m.shell) lay.set(bytes(m.flat));
      buffer(lay); gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 3, gl.SHORT, false, 6, 0);
      const i = bytes(m.corners); buffer(i, gl.ELEMENT_ARRAY_BUFFER); gl.bindVertexArray(null);
      return { vao, n: i.length / 2, type: gl.UNSIGNED_SHORT, scale: .001 };
    }
    function built(s) {
      const vao = gl.createVertexArray(); gl.bindVertexArray(vao); buffer(new Float32Array(s.v));
      gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 36, 0); gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 36, 12); gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 3, gl.FLOAT, false, 36, 24);
      buffer(new Uint32Array(s.i), gl.ELEMENT_ARRAY_BUFFER); gl.bindVertexArray(null); return { vao, n: s.i.length, type: gl.UNSIGNED_INT, scale: 1 };
    }
    const mesh = {}; for (const [k, m] of Object.entries(MODELS.meshes)) mesh[k] = packed(m);
    const sheet = new Shape().quad([-420, -120, 0], [420, -120, 0], [420, 48, 0], [-420, 48, 0], DECK);
    Object.assign(mesh, { shop: built(shop()), land: built(land()), far: built(far()), dock: built(dock()), cradle: built(cradle()), sheet: built(sheet),
      worker0: built(person(COAT1, HAT)), worker1: built(person(COAT2, HAT)), worker2: built(person(GREEN, FLAG)), arc: built(new Shape().box(0, 0, 0, .12, .12, .12, ARC)), crate: built(new Shape().box(0, 0, 0, .9, .7, .45, HAT)) });

    const SHADOW = 2048, shadowTex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, shadowTex); gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT24, SHADOW, SHADOW);
    for (const [k, v] of [[gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE], [gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
    const shadowBuf = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, shadowBuf); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, shadowTex, 0); gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE);
    let mirror = null;
    function mirrorOf(w, h) {
      if (mirror && mirror.w === w && mirror.h === h) return mirror;
      if (mirror) { gl.deleteTexture(mirror.tex); gl.deleteRenderbuffer(mirror.depth); gl.deleteFramebuffer(mirror.buf); }
      const tex = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, tex); gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, w, h);
      for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
      const depth = gl.createRenderbuffer(); gl.bindRenderbuffer(gl.RENDERBUFFER, depth); gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, w, h);
      const buf = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, buf); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0); gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, depth);
      return mirror = { tex, depth, buf, w, h };
    }
    const same = place(0, 0, 0), colors = new Float32Array(MATS.flatMap(m => m.slice(0, 4).map((v, i) => i < 3 ? v ** 1.6 : v))), roughs = new Float32Array(MATS.map(m => m[4]));
    function draw(prog, items, view) {
      const { u } = prog; gl.uniformMatrix4fv(u.uView, false, view);
      for (const t of items) {
        const m = mesh[t.mesh]; gl.bindVertexArray(m.vao);
        gl.uniformMatrix4fv(u.uModel, false, t.at || same); gl.uniform1f(u.uScale, m.scale); gl.uniform1f(u.uFlat, t.flat || 0); gl.uniform1i(u.uMask, t.mask ?? -1);
        if (u.uCoat) gl.uniform1f(u.uCoat, t.coat ?? 1); if (u.uHi) gl.uniform1f(u.uHi, t.hi || 0);
        gl.drawElements(gl.TRIANGLES, m.n, m.type, 0);
      }
    }
    // cam: {to, turn, tilt, away, fov, shiftX, shiftY}. frame: {items, cam, night, reach, fog, ripple, time}
    let view = null, eye = null;
    function render(frame) {
      const { cam } = frame, W = gl.drawingBufferWidth, H = gl.drawingBufferHeight, L = LIGHT[frame.night ? "night" : "day"];
      eye = [cam.to[0] + cam.away * cos(cam.tilt) * sin(cam.turn), cam.to[1] - cam.away * cos(cam.tilt) * cos(cam.turn), cam.to[2] + cam.away * sin(cam.tilt)];
      const P = lens(cam.fov, W / H, cam.away * .05, 900, cam.shiftX || 0, cam.shiftY || 0), V = look(eye, cam.to); view = mul(P, V);
      const sun = unit(L.sun), r = frame.reach, S = mul(flatLens(r, r * .8, 1, r * 4), look([frame.mid[0] + sun[0] * r * 2, frame.mid[1] + sun[1] * r * 2, sun[2] * r * 2], [frame.mid[0], frame.mid[1], 0]));
      gl.enable(gl.DEPTH_TEST);
      const casts = frame.items.filter(t => t.mesh !== "far" && t.mesh !== "sheet" && t.mesh !== "arc");
      gl.bindFramebuffer(gl.FRAMEBUFFER, shadowBuf); gl.viewport(0, 0, SHADOW, SHADOW); gl.clear(gl.DEPTH_BUFFER_BIT); gl.useProgram(shade.p); gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(1.5, 2); draw(shade, casts, S); gl.disable(gl.POLYGON_OFFSET_FILL);
      const setSky = u => { gl.uniform3fv(u.uHigh, L.high); gl.uniform3fv(u.uLow, L.low); gl.uniform3fv(u.uSunDir, sun); gl.uniform3fv(u.uSunCol, L.col); gl.uniform1f(u.uNight, L.night); if (u.uFill) gl.uniform3fv(u.uFill, L.fill); };
      function world(mat4, from, clip) {
        gl.clear(gl.DEPTH_BUFFER_BIT); gl.depthMask(false); gl.useProgram(back.p); gl.bindVertexArray(blank); setSky(back.u); gl.uniform3fv(back.u.uEye, from); gl.uniformMatrix4fv(back.u.uBack, false, inverse(mat4)); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.depthMask(true);
        const { u } = solid; gl.useProgram(solid.p); setSky(u); gl.uniform3fv(u.uEye, from); gl.uniform4fv(u.uCol, colors); gl.uniform1fv(u.uRough, roughs); gl.uniformMatrix4fv(u.uSun, false, S); gl.uniform1f(u.uClip, clip ? 1 : 0); gl.uniform1f(u.uFog, frame.fog); gl.uniform3fv(u.uFogCol, L.fog);
        gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, shadowTex); gl.uniform1i(u.uShadow, 0); draw(solid, frame.items, mat4);
      }
      const m = mirrorOf(max(2, W >> 1), max(2, H >> 1)), flip = new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1]);
      gl.bindFramebuffer(gl.FRAMEBUFFER, m.buf); gl.viewport(0, 0, m.w, m.h); world(mul(view, flip), [eye[0], eye[1], -eye[2]], true);
      gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, W, H); world(view, eye, false);
      const { u } = water; gl.useProgram(water.p); setSky(u); gl.uniform3fv(u.uEye, eye); gl.uniform2f(u.uSize, W, H); gl.uniform1f(u.uTime, frame.time || 0); gl.uniform1f(u.uFog, frame.fog); gl.uniform1f(u.uRipple, frame.ripple ?? 1); gl.uniform3fv(u.uFogCol, L.fog); gl.uniformMatrix4fv(u.uSun, false, S);
      gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, m.tex); gl.uniform1i(u.uMirror, 1); gl.uniform1i(u.uShadow, 0); draw(water, [{ mesh: "sheet" }], view);
      gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, null); gl.bindVertexArray(null);
    }
    // where a place in the scene is on the canvas, in CSS pixels
    function spot(x, y, z) { if (!view) return null; const w = view[3] * x + view[7] * y + view[11] * z + view[15]; if (w <= 0) return null; return [((view[0] * x + view[4] * y + view[8] * z + view[12]) / w * .5 + .5) * canvas.clientWidth, (.5 - (view[1] * x + view[5] * y + view[9] * z + view[13]) / w * .5) * canvas.clientHeight, w]; }
    function fit(most = 2) { const r = min(window.devicePixelRatio || 1, most), w = max(2, canvas.clientWidth * r | 0), h = max(2, canvas.clientHeight * r | 0); if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; } }
    return { render, spot, fit, canvas, gl };
  }
  function inverse(m) {
    const a = Array.from({ length: 4 }, (_, r) => [m[r], m[4 + r], m[8 + r], m[12 + r], +(r === 0), +(r === 1), +(r === 2), +(r === 3)]);
    for (let c = 0; c < 4; c++) { let p = c; for (let r = c + 1; r < 4; r++) if (abs(a[r][c]) > abs(a[p][c])) p = r; [a[c], a[p]] = [a[p], a[c]]; const d = a[c][c]; for (let k = 0; k < 8; k++) a[c][k] /= d; for (let r = 0; r < 4; r++) if (r !== c) { const f = a[r][c]; for (let k = 0; k < 8; k++) a[r][k] -= f * a[c][k]; } }
    const o = new Float32Array(16); for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) o[c * 4 + r] = a[r][4 + c]; return o;
  }
  const mask = (...names) => names.reduce((m, n) => m | 1 << GROUP[n], 0);
  return { create, place, mask, STOPS, DECK_Z, GROUP };
})();
