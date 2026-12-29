// What the graveyard looks like: ships, sand, sea, what runs out of the wrecks, birds and sky (GLSL). Every program is made twice: for one eye, and for both
// at once (GL_OVR_multiview2); V is which eye it is.
#pragma once

namespace graveyard::glsl {

inline constexpr const char* kCommon = R"(
// Where things are: never a large number and a small one in one float. uAnchor is the camera, uHead an eye's few metres from it; uMid lies between the eyes, and
// what may not differ between them (how fine a thing is drawn, which way a puff faces) goes by it.
uniform mat4 uTurn[2], uShadowProj, uFromSun[3], uOwnSun;
uniform vec3 uAnchor, uHead[2], uMid, uOwnAt, uSun, uSunColour, uHigh, uLow;
uniform sampler2DShadow uOwnShadow;   // the biplane's own, on itself and on whatever lies under it
uniform float uOwn;
#define uEye (uAnchor + uHead[V])
vec3 fromEye(vec3 at) { return (at - uAnchor) - uHead[V]; }
vec4 place(vec3 at) { return uTurn[V] * vec4(fromEye(at), 1.0); }
uniform float uMist;          // how far off all is gone in the mist, metres; 0: there is none
uniform float uTime, uWaves, uNight;
uniform vec4 uField;        // the square: x, z, 1 / its side, metres of a cell
uniform sampler2D uGround;  // height, stain, sand on it, metres from a hull at the sea's level
uniform sampler2DArrayShadow uShadow;
uniform vec4 uLook[3];      // the middle of what each of the sun's looks is for, and how far from it that is so
uniform vec3 uTexel;        // metres one of the shadow's takes, near to far
float flatNoise(vec2 p) { return wNoise(vec3(p, 0.5)); }
// The same cut across its lattice aslant, so that no squares show in it.
const mat3 kAslant = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float slant(vec2 p, float w) { return wNoise(kAslant * vec3(p, w)); }
float slantFbm(vec2 p, float w) {
    const mat2 turn = mat2(0.788, 0.616, -0.616, 0.788);
    float s = 0.5 * slant(p, w);
    p = turn * p * 2.1, s += 0.28 * slant(p, w + 9.0);
    p = turn * p * 2.05, s += 0.15 * slant(p, w + 31.0);
    p = turn * p * 2.07;
    return s + 0.07 * slant(p, w + 70.0);
}
// Round the square lie desert and mountains (world/farland.hpp): seven sheets round the camera, each with cells twice as wide as the finer one's.
uniform sampler2DArray uFar;   // height, how much of it is rock
uniform vec4 uFarIs;           // whether there is any; the finest sheet that is there; metres of its cell, and as far as it is good
float farLevel(vec2 q) { return clamp(log2(max(length(q - uMid.xz), 1.0) / uFarIs.w) + 1.0, uFarIs.y, 6.0); }
vec2 farAt(vec2 q, float x) {
    float k = floor(x), f = smoothstep(0.55, 1.0, x - k);
    vec2 at = q / (uFarIs.z * exp2(k)), a = textureLod(uFar, vec3((at + 0.5) / 1024.0, k), 0.0).xy;
    return f > 0.0 ? mix(a, textureLod(uFar, vec3((at * 0.5 + 0.5) / 1024.0, k + 1.0), 0.0).xy, f) : a;
}
float within(vec2 q) { return 20480.0 - max(abs(q.x), abs(q.y)); }
vec4 field(vec2 xz) {
    float in_ = uFarIs.x > 0.5 ? within(xz) : 1e6;
    if (in_ <= 0.0) return vec4(farAt(xz, farLevel(xz)).x, 0.0, 0.0, 4000.0);
    vec4 g = textureLod(uGround, (xz - uField.xy) * uField.z, 0.0);
    return in_ < 700.0 ? mix(vec4(farAt(xz, farLevel(xz)).x, 0.0, 0.0, 4000.0), g, smoothstep(0.0, 700.0, in_)) : g;
}
float farSun(vec3 p, float level) {   // what stands between it and the sun: hills far beyond the shadows' own pictures
    vec2 way = uSun.xz / max(length(uSun.xz), 1e-3);
    float rise = uSun.y / max(length(uSun.xz), 1e-3), t = uFarIs.z * exp2(level) * 1.6, s = 1.0;
    for (int k = 0; k < 10 && s > 0.0 && p.y + t * rise < 3600.0; ++k, t *= 1.55) { vec2 q = p.xz + way * t; s = min(s, 1.0 + (p.y + t * rise - farAt(q, farLevel(q)).x) / (0.035 * t + 2.0)); }
    return clamp(s, 0.0, 1.0);
}
// The sea: eight long waves none of which keeps step with another, steeper at the head than in the hollow. (No grid and no noise in it: those show as squares.)
float swellAt(vec2 q, float t) {
    float h = 0.0, len = 690.0, tall = 1.55, turn = -1.33;
    vec2 p = q + 60.0 * vec2(sin(q.y / 1130.0 + 1.0), sin(q.x / 970.0)) + 21.0 * vec2(sin(q.y / 390.0), sin(q.x / 450.0 + 2.0));
    for (int i = 0; i < 8; ++i) {
        float k = 6.2831853 / len, f = k * dot(p, vec2(cos(turn), sin(turn))) - sqrt(9.81 * k) * t + float(i) * 1.7;
        h += tall * (exp(sin(f) - 1.0) * 2.0 - 0.93);
        len *= 0.713, tall *= 0.76, turn += (i % 2 == 0 ? 1.0 : -1.0) * (0.55 + 0.23 * float(i));
    }
    return h;
}
const vec2 kRun = vec2(0.24, -0.971);
float greatAt(vec2 q, float t, out float past) {   // past: metres its head is gone by
      // the great waves, in toward the shore: each a hill some way across, and lower toward its ends
    float across = dot(q, vec2(-kRun.y, kRun.x)), x = dot(q, kRun) - 24.0 * t + 95.0 * sin(across / 610.0) + 38.0 * sin(across / 233.0 + 1.3);
    float n = floor(x / 900.0), u = x - (n + 0.5) * 900.0, a = n * 2.399963, pick = 0.5 + 0.5 * sin(n * 1.7 + 2.0 * sin(n * 0.61));
    float tall = mix(7.0, 34.0, pick * pick) * (0.16 + 0.84 * smoothstep(-0.55, 0.9, sin(across / 1270.0 + a * 3.0) * 0.6 + sin(across / 530.0 + a * 7.0) * 0.4));
    u += 0.9 * tall * sin(across / 97.0 + a) * exp(-abs(u) / 60.0) * 0.35;
    past = -u;
    float g = u / (u > 0.0 ? 0.75 * tall + 32.0 : 2.0 * tall + 62.0);
    return tall * exp(-g * g);
}
float greatAt(vec2 q, float t) { float past; return greatAt(q, t, past); }
float seaAt(vec2 q, float t) {
    float deep = clamp(-field(q).x / 34.0, 0.0, 1.0);
    return uWaves * (swellAt(q, t) + greatAt(q, t)) * mix(0.10, 1.0, deep);
}
uniform float uFlat;          // how much there is of the thin high cloud
vec3 skyAt(vec3 d) {
    float h = max(d.y, 0.0), s = max(dot(d, uSun), 0.0);
    vec3 c = mix(uLow, uHigh, 1.0 - exp(-h * 3.2));
    float cloud = smoothstep(0.42, 0.78, wFbm(vec3(d.xz / (h + 0.16) * 1.3 + uTime * 0.004, 3.0)));
    c = mix(c, mix(uLow * 0.62, uSunColour * 0.20 + uLow * 0.75, cloud * 0.7 + 0.3 * s * s), smoothstep(0.02, 0.22, h) * uFlat * 0.62 * smoothstep(0.30, 0.62, wFbm(vec3(d.xz / (h + 0.16) * 0.6, 8.0 + uTime * 0.002))));
    return c + uSunColour * (pow(s, 6.0) * 0.07 + pow(s, 60.0) * 0.16);
}
// The towers of cloud, or by night the aurora: a picture of the whole sky, made a strip at a time. The one before goes over into the next, so none is seen to change.
uniform sampler2D uSkyA, uSkyB;
uniform vec3 uSkyMix;         // how far from the first to the second; how high up each of them goes
vec4 skyPicture(sampler2D of, vec2 q, float span) {
    float v = q.y / span;
    return mix(textureLod(of, vec2(q.x / 6.2831853, clamp(v, 0.0007, 0.9993)), 0.0), vec4(0.0, 0.0, 0.0, 1.0), smoothstep(0.95, 1.0, v));
}
vec3 overSky(vec3 c, vec3 d) {
    vec2 q = vec2(atan(d.z, d.x), asin(clamp(d.y, 0.0, 1.0)));
    vec4 m = mix(skyPicture(uSkyA, q, uSkyMix.y), skyPicture(uSkyB, q, uSkyMix.z), uSkyMix.x);
    return c * m.a + m.rgb;
}
vec3 fogged(vec3 c, vec3 p) {
    vec3 d = p - uEye;
    float l = length(d);
    d /= l;
    float low = exp(-max(min(p.y, uEye.y), 0.0) / 520.0), thick = l < 10000.0 ? l : 10000.0 + 8000.0 * log(1.0 + (l - 10000.0) / 8000.0);   // (thinner far off: mountains are to be seen from 120 km)
    float a = max(1.0 - exp(-thick * (0.000016 + 0.000050 * low)), smoothstep(125000.0, 178000.0, l));
    float s = max(dot(d, uSun), 0.0);
    if (uMist > 0.0) a = max(a, smoothstep(uMist * 0.45, uMist * 0.95, l));
    return mix(c, uLow * 0.92 + uSunColour * pow(s, 6.0) * 0.10 + vec3(0.004, 0.03, 0.09) * uNight * smoothstep(0.0, 3000.0, p.z), a);
}
float ownShade(vec3 from) {   // from the biplane, metres
    if (uOwn < 0.5) return 1.0;
    vec3 s = (uOwnSun * vec4(from, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(s.xy, vec2(0.01))) || any(greaterThan(s.xy, vec2(0.99))) || s.z < 0.0) return 1.0;
    float r = 0.0, o = 0.8 / 1024.0;
    s.z = min(s.z, 0.9999);
    r += texture(uOwnShadow, vec3(s.xy + vec2(-o, -o), s.z)) + texture(uOwnShadow, vec3(s.xy + vec2(o, -o), s.z)) + texture(uOwnShadow, vec3(s.xy + vec2(-o, o), s.z)) + texture(uOwnShadow, vec3(s.xy + vec2(o, o), s.z));
    return r * 0.25;
}
float sunAt(vec3 p, vec3 n) {
    float cloud = mix(0.22, 1.0, smoothstep(0.36, 0.60, wNoise(vec3(p.xz / 2300.0 + vec2(uTime * 0.012, 0.0), 4.0)) * 0.7 + 0.3 * wNoise(vec3(p.xz / 900.0 + vec2(uTime * 0.03, 0.0), 7.0))));
    cloud = mix(cloud, 1.0, 0.35) * ownShade(p - uOwnAt);
    float light = 0.0, left = 1.0;
    for (int k = 0; k < 3; ++k) {
        vec3 s = (uFromSun[k] * vec4(p + n * uTexel[k] * 2.2, 1.0)).xyz * 0.5 + 0.5;
        if (any(lessThan(s.xy, vec2(0.004))) || any(greaterThan(s.xy, vec2(0.996)))) continue;
        float z = s.z - 0.00005 * (1.0 + uTexel[k]), o = 0.7 / float(textureSize(uShadow, 0).x), r = 0.0;
        r += texture(uShadow, vec4(s.xy + vec2(-o, -o), float(k), z)) + texture(uShadow, vec4(s.xy + vec2(o, -o), float(k), z));
        r += texture(uShadow, vec4(s.xy + vec2(-o, o), float(k), z)) + texture(uShadow, vec4(s.xy + vec2(o, o), float(k), z));
        // (each look gives over to the next by how far off a place is, not by where the look happens to end)
        float here = k == 2 ? 1.0 : 1.0 - smoothstep(uLook[k].w * 0.82, uLook[k].w, length(p - uLook[k].xyz));
        light += left * here * r * 0.25, left *= 1.0 - here;
        if (left < 0.01) break;
    }
    return (light + left) * cloud;
}
vec3 lightOn(vec3 n, float sun, float open_) {
    vec3 amb = mix(uLow * vec3(0.42, 0.36, 0.30), mix(uLow, uHigh, 0.55), n.y * 0.5 + 0.5) * 0.62;
    return amb * (0.10 + 0.90 * open_) + uSunColour * max(dot(n, uSun), 0.0) * sun;
}
uniform float uHawk, uEmber;   // with a hawk's eye the world has lost its colours; and what is alive in it and an enemy glows like a filament
vec3 film(vec3 c) {
    c = max(c, 0.0); c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    if (uHawk <= 0.0) return c;
    float l = dot(c, vec3(0.30, 0.59, 0.11));
    return mix(mix(c, vec3(l) * vec3(0.95, 0.99, 1.02), uHawk * 0.62), vec3(1.0, 0.60, 0.20) * (0.52 + 0.62 * l), uEmber * uHawk * 0.78);
}
)";

inline constexpr const char* kShipVert = R"(
layout(location = 0) in vec4 aAt;      // sixteenths of a metre; w: metres to where it tore, the same
layout(location = 1) in vec4 aNormal;  // w: of what
layout(location = 2) in vec4 aOwn;     // w: a number of the part's own
layout(location = 3) in vec2 aUv;
layout(location = 4) in vec4 aX;
layout(location = 5) in vec4 aY;
layout(location = 6) in vec4 aZ;
layout(location = 7) in vec4 aCut;
layout(location = 8) in vec4 aHow;     // half of what is left, how far gone, which paint, how big
out vec3 vAt, vRel, vNormal, vOwn, vIn, vInNormal;
out vec2 vUv;
out float vTorn, vEdge;
invariant gl_Position;
flat out float vSkin, vPaint, vRuin, vBig;
uniform float uShade, uStrewn;
void main() {
    vec4 p = vec4(aAt.xyz / 16.0, 1.0);
    vec3 own = aOwn.xyz / 16.0;
    vAt = vec3(dot(aX, p), dot(aY, p), dot(aZ, p));
    if (uStrewn > 0.5) vAt.y = field(vAt.xz).x + p.y * aHow.w - 2.0;
    vNormal = vec3(dot(aX.xyz, aNormal.xyz), dot(aY.xyz, aNormal.xyz), dot(aZ.xyz, aNormal.xyz)) / aHow.w;
    vIn = p.xyz, vInNormal = aNormal.xyz;
    vBig = aHow.w, vOwn = own * vBig, vUv = aUv * vBig;
    float torn = aAt.w / 16.0;
    vTorn = torn > 500.0 ? torn : torn * vBig;
    vEdge = dot(own, aCut.xyz) - aCut.w;
    gl_ClipDistance[0] = aHow.x - vEdge, gl_ClipDistance[1] = aHow.x + vEdge;
    vSkin = floor(aNormal.w * 127.0 + 0.5), vPaint = aHow.z + aOwn.w / 32768.0, vRuin = aHow.y;
    vEdge = vEdge / aHow.x;
    vRel = fromEye(vAt); gl_Position = uShade > 0.5 ? uShadowProj * vec4(vAt, 1.0) : uTurn[V] * vec4(vRel, 1.0);
}
)";
inline constexpr const char* kShadeFrag = R"(
in vec3 vAt, vOwn; in vec2 vUv; in float vTorn, vEdge;
flat in float vSkin, vPaint, vRuin, vBig;
uniform float uOnlySure, uSee;
void main() {
    wBig = vBig, wSee = uSee < 0.0 ? -uSee : uSee * length(uMid - vAt);
    int skin = int(vSkin + 0.5);
    if (uOnlySure > 0.5) {   // what is there beyond any doubt; the rest waits for its look
        float g = field(vAt.xz).x;
        if (skin == 3 || skin == 4 || skin == 9 || skin == 13 || skin == 14 || vTorn < 18.0 || vAt.y < (g < -5.0 ? -44.0 : g - 13.0)) discard;
        if (skin != 2 && skin != 11 && skin != 8 && skin != 6 && wEaten(vOwn, vTorn, vRuin) > -0.012) discard;
        return;
    }
    if (wreckOpen(int(vSkin + 0.5), vOwn, vUv, vTorn, vPaint, vRuin)) discard; }
)";
inline constexpr const char* kShipFrag = R"(
in vec3 vAt, vRel, vNormal, vOwn, vIn, vInNormal; in vec2 vUv; in float vTorn, vEdge;
flat in float vSkin, vPaint, vRuin, vBig;
uniform vec4 uEmbers[8];
uniform int uEmberCount;
uniform float uSee;
out vec4 fragColour;
void main() {
    wBig = vBig;
    WreckIn i;
    vec3 toEye = -vRel;
    float dist = length(toEye);
    wSee = uSee * length(uMid - vAt);
    i.skin = int(vSkin + 0.5), i.own = vOwn, i.uv = vUv, i.torn = vTorn, i.paint = vPaint, i.ruin = vRuin;
    i.normal = normalize(vNormal), i.eye = toEye / dist, i.at = vAt;
    vec3 px = dFdx(vRel), py = dFdy(vRel), ox = dFdx(vOwn), oy = dFdy(vOwn);
    vec2 ux = dFdx(vUv), uy = dFdy(vUv);
    float det = ux.x * uy.y - uy.x * ux.y;
    det = abs(det) < 1e-9 ? 1e-9 : det;
    i.t = (px * uy.y - py * ux.y) / det, i.b = (py * ux.x - px * uy.x) / det;
    i.ownT = (ox * uy.y - oy * ux.y) / det, i.ownB = (oy * ux.x - ox * uy.x) / det;
    float lt = length(i.t), lb = length(i.b);
    i.t /= max(lt, 1e-5), i.b /= max(lb, 1e-5), i.ownT /= max(lt, 1e-5), i.ownB /= max(lb, 1e-5);
    i.px = max(length(px), length(py)) * 0.7;
    vec4 f = field(vAt.xz);
    i.shore = f.x < -5.0;
    i.foot = vAt.y - (i.shore ? 0.0 : f.x);
    if (i.foot < (i.shore ? -45.0 : -14.0)) discard;
    Wreck w = wreckSkin(i);
    if (w.gone) discard;
    // Out of the sea: wet as high as the last waves came, and running off.
    float wet = 0.0, film_ = 0.0;
    if (i.shore && vAt.y < 48.0 && uWaves > 0.0 && dist < 5000.0) {
        float still = 0.0;
        for (int k = 0; k < 4; ++k) {
            float ago = 4.0 * float(k), s = smoothstep(-0.5, 3.0, seaAt(vAt.xz, uTime - ago) * 1.35 - vAt.y + 3.0 * (wNoise(vec3(vAt.xz / 9.0, 1.0)) - 0.5));
            wet = max(wet, s * exp(-ago / 30.0)), still = max(still, s * exp(-ago / 9.0));
        }
        float run = wNoise(vec3(vAt.xz * 0.55, vAt.y * 0.055 + uTime * 0.55)) * 0.65 + wNoise(vec3(vAt.xz * 1.7, vAt.y * 0.16 + uTime * 1.3)) * 0.35;
        film_ = still * smoothstep(0.42, 0.66, run) * (1.0 - 0.6 * abs(w.normal.y)) * wFade(i.px, 6.0);
        w.albedo *= 1.0 - 0.5 * wet, w.shine = max(w.shine, 0.10 * wet), w.rough = mix(w.rough, 0.2, wet * 0.8);
        w.albedo = mix(w.albedo, vec3(0.34, 0.42, 0.46), film_ * 0.55), w.glow += vec3(0.02, 0.16, 0.42) * film_ * (0.10 + 0.9 * uNight);
    }
    vec3 n = w.normal, nx = dFdx(n), ny = dFdy(n);
    float vary = min(0.5 * (dot(nx, nx) + dot(ny, ny)), 1.0);   // where it turns within a pixel (a far rivet), one pixel must not catch the whole sun, and the next none
    w.rough = min(w.rough + 1.6 * vary, 1.0), n = normalize(mix(n, i.normal * sign(dot(i.normal, n) + 1e-6), 0.65 * smoothstep(0.10, 0.70, vary)));
    float sun = dot(n, uSun) > -0.05 || w.through.x > 0.0 ? sunAt(vAt, i.normal * sign(dot(i.normal, i.eye))) : 0.0;
    vec3 c = w.albedo * lightOn(n, sun * w.shut, w.shut);
    c += w.through * uSunColour * max(-dot(n, uSun), 0.0) * 0.8;
    vec3 r = reflect(-i.eye, n), half_ = normalize(i.eye + uSun);
    if (w.shine * w.shut > 0.012) c += skyAt(vec3(r.x, abs(r.y), r.z)) * (w.shine * w.shut - 0.012);   // (rust shows no sky)
    c += uSunColour * sun * w.shut * pow(max(dot(n, half_), 0.0), mix(500.0, 8.0, sqrt(w.rough))) * mix(4.0, 0.06, sqrt(w.rough)) * (0.15 + w.shine) * step(0.0, dot(n, uSun));
    if (i.shore) c += w.albedo * vec3(0.03, 0.30, 0.95) * (0.16 + 1.7 * uNight) * exp(-max(vAt.y, 0.0) / 55.0) * (0.6 - 0.4 * n.y);     // the sea's own light
    for (int k = 0; k < uEmberCount; ++k) {
        vec3 d = uEmbers[k].xyz - vIn;
        float l = length(d) / uEmbers[k].w;
        c += w.albedo * vec3(0.10, 0.75, 1.0) * (0.35 + 0.65 * uNight) * (1.0 - vRuin) * max(1.0 - l, 0.0) * max(1.0 - l, 0.0) * (0.35 + max(dot(vInNormal * sign(dot(i.normal, i.eye)), d) / max(length(d), 1.0), 0.0)) * 3.2 * (1.0 - smoothstep(6000.0, 9000.0, dist));
    }
    c += w.glow * (0.6 + 0.8 * uNight);
    fragColour = vec4(film(fogged(c, vAt)), 1.0);
}
)";

inline constexpr const char* kLandVert = R"(
layout(location = 0) in vec2 aAt;     // 0..32, both ways
layout(location = 1) in vec4 aPatch;  // its corner, metres of a cell, how far off its own fineness goes
uniform float uOver;
vec2 spread() {   // toward the edge of its own reach a patch grows into the next coarser one, so none of the seams show
    vec2 at = aPatch.xy + aAt * aPatch.z;
    float k = clamp((length(vec3(at - uMid.xz, uOver)) / aPatch.w - 0.78) / 0.20, 0.0, 1.0);
    return aPatch.xy + (aAt - fract(aAt * 0.5) * 2.0 * k) * aPatch.z;
}
uniform float uShade;
out vec3 vAt, vRel;
void main() { vec2 q = spread(); vAt = vec3(q.x, field(q).x, q.y); vRel = fromEye(vAt); gl_Position = uShade > 0.5 ? uShadowProj * vec4(vAt, 1.0) : uTurn[V] * vec4(vRel, 1.0); }
)";
inline constexpr const char* kLandFrag = R"(
in vec3 vAt, vRel;
out vec4 fragColour;
void main() {
    vec4 f = field(vAt.xz);
    if (f.x < -48.0) discard;
    float in_ = uFarIs.x > 0.5 ? within(vAt.xz) : 1e6, out_ = 1.0 - smoothstep(0.0, 700.0, in_), level = out_ > 0.0 ? farLevel(vAt.xz) : 0.0, rock = 0.0;
    float c_ = mix(uField.w, uFarIs.z * exp2(level), out_), dist = length(vRel), px = max(length(dFdx(vRel)), length(dFdy(vRel)));
    vec3 n;
    if (in_ <= 0.0) n = normalize(vec3(farAt(vAt.xz - vec2(c_, 0.0), level).x - farAt(vAt.xz + vec2(c_, 0.0), level).x, 2.0 * c_, farAt(vAt.xz - vec2(0.0, c_), level).x - farAt(vAt.xz + vec2(0.0, c_), level).x));
    else n = normalize(vec3(field(vAt.xz - vec2(c_, 0.0)).x - field(vAt.xz + vec2(c_, 0.0)).x, 2.0 * c_, field(vAt.xz - vec2(0.0, c_)).x - field(vAt.xz + vec2(0.0, c_)).x));
    float steep = n.y;
    if (out_ > 0.0) {
        rock = farAt(vAt.xz, level).y;
        rock = out_ * max(rock * (1.0 - 0.75 * smoothstep(0.93, 0.985, steep)), smoothstep(0.80, 0.68, steep));
    }
    // wind's ripples, over two scales
    vec2 w = vec2(0.42, -0.907), q = vAt.xz;
    float bend = 7.0 * flatNoise(q / 55.0) + 2.2 * flatNoise(q / 14.0);
    float a = dot(q, w), r1 = cos(a / 3.4 + bend), r2 = cos(a / 0.8 + bend * 3.0);
    n = normalize(n - vec3(w.x, 0.0, w.y) * (r1 * 0.13 * wFade(px, 7.0) + r2 * 0.10 * wFade(px, 1.8)) * (1.0 - rock));
    float broad = wFbm(vec3(q / 420.0, 2.0)), fine = flatNoise(q / 2.3), mid = wFbm(vec3(q / 38.0, 5.0));
    vec3 sand = mix(vec3(0.30, 0.215, 0.13), vec3(0.45, 0.345, 0.225), smoothstep(0.3, 0.7, broad)) * (0.86 + 0.24 * fine * wFade(px, 3.0));
    // stony ground shows where the wind has swept it
    float swept = out_ >= 1.0 ? 0.0 : smoothstep(0.50, 0.62, wFbm(vec3(q / 160.0, 11.0))) * (1.0 - smoothstep(0.5, 4.0, f.z)) * step(4.0, f.x);
    sand = mix(sand, vec3(0.20, 0.155, 0.115) * (0.7 + 0.6 * flatNoise(q / 1.1)), swept * 0.45);
    if (out_ > 0.0) {   // the far desert: paler here and redder there; its rock in beds
        float red = smoothstep(0.35, 0.68, wFbm(vec3(q / 5200.0, 21.0))), dark = smoothstep(0.45, 0.72, wFbm(vec3(q / 1500.0, 27.0)));
        vec3 dune = sand * mix(vec3(1.10, 1.08, 1.05), vec3(1.10, 0.84, 0.66), red) * (1.0 - 0.22 * dark);
        if (rock > 0.004) {
            float y = vAt.y + 34.0 * (wFbm(vec3(q / 900.0, 31.0)) - 0.5) + 620.0 * (wFbm(vec3(q / 9500.0, 33.0)) - 0.5) + dot(q, vec2(0.035, -0.022));   // (the beds lie aslant, and folded)
            float wide_ = wNoise(vec3(q / 9000.0, y / 105.0)), thin = wNoise(vec3(q / 2600.0, y / 19.0)), fine_ = wNoise(vec3(q / 400.0, y / 4.2));
            float bed = 0.5 + 0.75 * (wide_ - 0.5) + 0.40 * (thin - 0.5) * wFade(px, 17.0) + 0.45 * (fine_ - 0.5) * wFade(px, 3.8);
            vec3 stone = mix(vec3(0.115, 0.070, 0.048), vec3(0.300, 0.185, 0.120), smoothstep(0.22, 0.78, bed));
            stone = mix(stone, stone * vec3(0.62, 0.66, 0.74), smoothstep(0.42, 0.66, wFbm(vec3(q / 12000.0, 41.0))));
            stone *= 0.80 + 0.40 * wFbm(vec3(q / 60.0, vAt.y / 60.0)) * wFade(px, 40.0);
            float big = 61.0;
            for (int k = 0; k < 4; ++k, big *= 0.29) {   // its face is broken, over four sizes
                float show = wFade(px, big * 0.3) * (k == 0 ? 0.55 : 0.8);
                if (show <= 0.0) continue;
                vec3 u = vec3(vAt.x, vAt.y * 1.7, vAt.z) / big + float(k) * 7.3;
                float h = wNoise(u);
                n -= rock * show * 0.85 * (vec3(wNoise(u + vec3(0.2, 0.0, 0.0)), wNoise(u + vec3(0.0, 0.2, 0.0)), wNoise(u + vec3(0.0, 0.0, 0.2))) - h) / 0.2 * 0.55;
            }
            n = normalize(n);
            dune = mix(dune, stone, smoothstep(0.15, 0.75, rock + 0.35 * (mid - 0.5)));
        }
        sand = mix(sand, dune, out_);
    }
    // the skirt: rust washed out in tongues, dirt, flakes
    if (f.y > 0.002) {
    float st = f.y * (0.45 + 0.7 * mid + 0.35 * flatNoise(q / 9.0) + 0.25 * fine);
    vec3 rust = mix(vec3(0.085, 0.045, 0.026), vec3(0.185, 0.088, 0.042), smoothstep(0.35, 0.65, mid + 0.3 * (fine - 0.5)));
    sand = mix(sand, rust, smoothstep(0.02, 0.85, st) * 0.88);
    sand = mix(sand, vec3(0.05, 0.028, 0.018), smoothstep(0.50, 0.95, flatNoise(q / 0.6) * 0.5 + flatNoise(q / 2.1) * 0.3 + flatNoise(q / 11.0) * 0.2 + 0.30 * f.y) * smoothstep(0.12, 0.6, f.y) * 0.7 * wFade(px, 5.0));
    }
    // the shore: dark, wet, with a glowing line of what the sea leaves
    float sea = vAt.y < 45.0 ? seaAt(q, uTime) : 0.0, wet = 1.0 - smoothstep(0.5, 9.0, vAt.y + 3.0 * (mid - 0.5));
    sand *= 1.0 - 0.55 * wet;
    float sun = sunAt(vAt, n);
    if (out_ > 0.0) sun *= mix(1.0, farSun(vAt, level), out_);
    vec3 c = sand * lightOn(n, sun, 1.0 - 0.45 * smoothstep(0.25, 0.9, f.y));
    vec3 v = normalize(-vRel), r = reflect(-v, n);
    c += skyAt(vec3(r.x, abs(r.y), r.z)) * wet * 0.10 + sand * uSunColour * sun * pow(max(dot(normalize(v + uSun), n), 0.0), 24.0) * 0.12;
    float grains = step(0.985, wRand(ivec3(floor(q * 3.0), 1)));
    c += vec3(0.05, 0.45, 1.3) * wet * (0.10 + 0.5 * grains) * smoothstep(6.0, 0.5, vAt.y - sea) * (0.3 + 0.7 * uNight);
    fragColour = vec4(film(fogged(c, vAt)), 1.0);
}
)";

inline constexpr const char* kSeaVert = R"(
layout(location = 0) in vec2 aAt;     // 0..32, both ways
layout(location = 1) in vec4 aPatch;  // its corner, metres of a cell, how far off its own fineness goes
uniform float uOver;
vec2 spread() {   // toward the edge of its own reach a patch grows into the next coarser one, so none of the seams show
    vec2 at = aPatch.xy + aAt * aPatch.z;
    float k = clamp((length(vec3(at - uMid.xz, uOver)) / aPatch.w - 0.78) / 0.20, 0.0, 1.0);
    return aPatch.xy + (aAt - fract(aAt * 0.5) * 2.0 * k) * aPatch.z;
}
out vec3 vAt, vRel, vNormal;
out float vGreat, vRise, vPast;
float heaped(vec2 q, vec4 f, float h, float rise) {   // it heaps up against what stands in it, and slops about there
    return h + uWaves * exp(-f.w / 26.0) * (1.5 * clamp(rise, 0.0, 2.2) + 0.8 * sin(uTime * 1.7 + q.x * 0.05 + q.y * 0.04) + 0.7 * sin(uTime * 2.3 - q.x * 0.11 + q.y * 0.09));
}
void main() {
    vec2 q = spread();
    vec4 f = field(q);
    float h = seaAt(q, uTime), e = max(aPatch.z * 0.5, 3.0);
    vRise = h - seaAt(q, uTime - 1.0);
    float x = seaAt(q + vec2(e, 0.0), uTime), z = seaAt(q + vec2(0.0, e), uTime);
    vNormal = vec3(h - x, e, h - z) / e;
    vAt = vec3(q.x, heaped(q, f, h, vRise), q.y), vGreat = greatAt(q, uTime, vPast) * uWaves * smoothstep(-6.0, -30.0, f.x);
    vRel = fromEye(vAt), gl_Position = uTurn[V] * vec4(vRel, 1.0);
}
)";
inline constexpr const char* kSeaFrag = R"(
in vec3 vAt, vRel, vNormal;
in float vGreat, vRise, vPast;
out vec4 fragColour;
void main() {
    vec2 q = vAt.xz;
    vec4 f = field(q);
    float deep = vAt.y - f.x, dist = length(vRel), px = sqrt(length(dFdx(vRel)) * length(dFdy(vRel)));
    if (deep < 0.0) discard;
    vec3 base = normalize(vNormal);
    // Wind on it: five sizes, every one turned from the last.
    vec2 g = vec2(0.0), w = q;
    float s = 41.0, a = 0.26, lost = 0.0;
    mat2 turn = mat2(0.788, 0.616, -0.616, 0.788), back = mat2(1.0);
    for (int k = 0; k < 5; ++k) {
        vec2 u = w / s + vec2(0.8, 0.45) * uTime * 0.5 / sqrt(s) + float(k) * 7.0;
        float h = slant(u, 0.5), show = wFade(px, s * 0.6);
        g += back * (a * show * vec2(slant(u + vec2(0.14, 0.0), 0.5) - h, slant(u + vec2(0.0, 0.14), 0.5) - h) / 0.14);
        lost += a * a * (1.0 - show);
        w = turn * w, back = back * transpose(turn);
        s *= 0.43, a *= 0.93;
    }
    vec3 n = normalize(base - vec3(g.x, 0.0, g.y) * 0.55), v = -vRel / dist;
    float dull = clamp(0.004 + lost * 0.10, 0.0, 0.05);
    float fr = 0.02 + 0.98 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    vec3 c = mix(vec3(0.008, 0.022, 0.032), vec3(0.03, 0.06, 0.06), exp(-deep / 14.0)) * (uHigh + uLow) * 0.8;
    // what glows in it: veins and clouds of it, brighter where the water is thrown about
    vec2 bent = q + 55.0 * vec2(slant(q / 170.0, uTime * 0.02), slant(q / 170.0 + 40.0, uTime * 0.02));
    float vein = slantFbm(bent / 210.0, uTime * 0.02), thread = pow(1.0 - abs(slantFbm(bent / 64.0, uTime * 0.04) * 2.0 - 1.0), 9.0) * wFade(px, 14.0);
    float near = exp(-f.w / 30.0);
    vec3 blue = mix(vec3(0.01, 0.12, 0.55), vec3(0.05, 0.50, 1.0), smoothstep(0.45, 0.70, vein));
    c += blue * (smoothstep(0.34, 0.95, vein) * 0.42 + 0.42 * thread * smoothstep(0.36, 0.62, vein) + 0.25 * near + 0.012 * vGreat) * (0.35 + 0.55 * uNight);
    c = mix(c, overSky(skyAt(r), r), fr * 0.9);
    float lit = sunAt(vAt, vec3(0.0, 1.0, 0.0));
    c += uSunColour * pow(max(dot(normalize(v + uSun), n), 0.0), 1.0 / dull) * min(0.012 / dull, 2.2) * lit;
    // foam: on the great ones' heads, at the shore, and round every hull, streaming off down the waves
    vec2 run = vec2(0.24, -0.971);
    float lace = slantFbm((q - run * uTime * 3.0) / 17.0, uTime * 0.13), lace2 = slantFbm((q + run * uTime * 1.2) / 5.5, uTime * 0.25), patch_ = slantFbm(q / 95.0 + run * uTime * 0.02, uTime * 0.03);
    float down = field(q - run * 45.0).w, band = max(near * 1.15, 0.65 * exp(-down / 24.0));
    float want = band * (0.75 + 0.5 * clamp(vRise, 0.0, 2.0)) + smoothstep(5.0, 25.0, vGreat) * smoothstep(-26.0, -3.0, vPast + 9.0 * (lace - 0.5)) * (vPast > 0.0 ? exp(-vPast / 75.0) : 1.0) * smoothstep(0.34, 0.60, patch_) * 1.05 + (1.0 - smoothstep(0.4, 7.0, deep)) * 0.7;
    float foam = smoothstep(0.62, 0.92, lace * 0.75 + lace2 * 0.35 * wFade(px, 8.0) + 0.17 + 0.42 * want - 0.10) * clamp(want * 1.6, 0.0, 1.0);
    vec3 white = vec3(0.62, 0.68, 0.70) * lightOn(vec3(0.0, 1.0, 0.0), lit, 1.0) + vec3(0.03, 0.22, 0.65) * (0.25 + 0.75 * uNight);
    c = mix(c, white * (0.55 + 0.55 * smoothstep(0.35, 0.7, lace2)), foam * 0.88);
    float alpha = max(clamp(deep / 5.0, 0.0, 1.0) * mix(0.90, 1.0, clamp(deep / 30.0, 0.0, 1.0)), foam);
    fragColour = vec4(film(fogged(c, vAt)), alpha);
}
)";

// What runs out of them, and what the waves throw up their sides. Each from one place, by the same sea at this moment and a while before.
inline constexpr const char* kPourVert = R"(
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec4 aWhat;   // the way out x z, how wide, seed
uniform float uKind;                  // 0 falls, 1 what is thrown up
out vec3 vAt;
out vec2 vUv;
out float vPower, vWide, vSeed, vFall;
flat out float vShow;
uniform float uRest, uAll;             // how much is to be seen of two in every three of them; of all
void main() {
    vShow = uAll * (uRest >= 0.0 && gl_InstanceID % 3 != 0 ? uRest : 1.0);
    int cell = gl_VertexID / 6, c = gl_VertexID % 6;
    vec2 k = vec2(c == 1 || c == 2 || c == 4 ? 1.0 : 0.0, c >= 2 && c != 3 ? 1.0 : 0.0);
    vec3 out_ = vec3(aWhat.x, 0.0, aWhat.y), along = vec3(-aWhat.y, 0.0, aWhat.x), p = aAt;
    float now = seaAt(aAt.xz, uTime), power = 0.0;
    vSeed = aWhat.w, vWide = aWhat.z, vFall = 1.0;
    bool gone = false;
    if (uKind < 0.5) {
        // How much of the last waves is still in there: what stood over the lip, running down.
        for (int j = 0; j < 9; ++j) {   // (it is thrown a good deal higher than it stands)
            float ago = 2.4 * float(j);
            power = max(power, smoothstep(-0.8, 2.5, seaAt(aAt.xz, uTime - ago) * 1.45 - aAt.y) * exp(-ago / 14.0));
        }
        float fall = aAt.y - now;
        gone = power < 0.05 || fall < 0.6;
        float d = (float(cell) + k.y) / 12.0, y = d * d * (fall + 1.0), push = 1.2 + 5.5 * power, t = sqrt(2.0 * y / 9.8);
        float narrow = (0.45 + 0.55 * power) * (1.0 - 0.25 * d) + 0.10 * sin(d * 9.0 + aWhat.w * 40.0);
        p = aAt + along * (k.x - 0.5) * aWhat.z * narrow + out_ * (0.3 + push * t * (0.85 + 0.3 * sin((k.x + aWhat.w) * 5.0))) - vec3(0.0, y, 0.0);
        p += along * sin(uTime * 2.1 + d * 6.0 + aWhat.w * 30.0) * 0.5 * d;
        vUv = vec2(k.x * aWhat.z, y), vFall = y / max(fall, 1.0);
        vShow *= smoothstep(0.05, 0.14, power) * smoothstep(0.6, 2.0, fall);
    } else {
        // A burst: up the side and off it, where the sea has just climbed.
        float life = 5.0, age = mod(uTime + aWhat.w * life + float(cell) * 0.37, life), born = uTime - age, was = seaAt(aAt.xz, born), rise = was - seaAt(aAt.xz, born - 1.0);
        float facing = max(dot(-aWhat.xy, vec2(0.24, -0.971)), 0.0), r1 = fract(aWhat.w * 71.3 + float(cell) * 0.618), r2 = fract(aWhat.w * 37.7 + float(cell) * 0.383);
        power = smoothstep(0.35, 2.6, rise) * (0.42 + 0.58 * facing);
        gone = power < 0.06, vShow *= smoothstep(0.06, 0.16, power);
        float up = (7.0 + 21.0 * power) * (0.45 + 0.75 * r1), side = (r2 - 0.5) * 11.0 * power;
        vec3 m = vec3(aAt.x, was, aAt.z) + along * (r2 - 0.5) * aWhat.z * 1.6 + out_ * (1.0 + (2.5 + 7.0 * r2) * age * power) + along * side * age + vec3(kRun.x, 0.0, kRun.y) * 3.0 * age + vec3(0.0, up * age - 4.9 * age * age, 0.0);
        float size = (2.2 + 4.2 * age) * (0.6 + 0.9 * r1) * (0.6 + 1.3 * power);
        vec3 look = normalize(uMid - m), right = normalize(cross(vec3(0.0, 1.0, 0.0), look)), over = cross(look, right);
        p = m + (right * (k.x * 2.0 - 1.0) + over * (k.y * 2.0 - 1.0) * 1.25) * size;
        gone = gone || m.y < now - 3.0;
        vUv = k * 2.0 - 1.0, power *= 1.0 - age / life, vSeed = r1;
        vShow *= smoothstep(-3.0, 4.0, m.y - now) * smoothstep(0.0, 0.3, age);   // (it comes and goes, and is never just gone)
    }
    vAt = p, vPower = power;
    gl_Position = gone ? vec4(2.0, 2.0, 2.0, 1.0) : place(p);
}
)";
inline constexpr const char* kPourFrag = R"(
in vec3 vAt; in vec2 vUv; in float vPower, vWide, vSeed, vFall;
flat in float vShow;
uniform float uKind;
out vec4 fragColour;
void main() {
    float alpha, white;
    if (uKind < 0.5) {
        float t = sqrt(vUv.y + 1.0) * 2.2 - uTime * 4.5;
        float run = wNoise(vec3(vUv.x * 0.55 + vSeed * 40.0, t * 0.55, vSeed)), fine = wNoise(vec3(vUv.x * 2.1, t * 1.6, vSeed * 9.0));
        float side = smoothstep(0.0, 0.22, vUv.x / vWide) * smoothstep(1.0, 0.78, vUv.x / vWide);
        float body = smoothstep(0.60 - 0.45 * vPower + 0.18 * vFall, 0.85 - 0.3 * vPower + 0.18 * vFall, run * 0.65 + fine * 0.35 + 0.25 * side - 0.08);
        alpha = body * side * clamp(0.35 + vPower * 1.2, 0.0, 0.93);
        white = 0.30 + 0.45 * smoothstep(0.35, 0.8, fine) + 0.35 * vFall;
    } else {
        float r = length(vUv), torn = wFbm(vec3(vUv * 1.9 + vSeed * 50.0, vSeed * 7.0 + uTime * 0.3));
        alpha = (1.0 - smoothstep(0.25, 1.0, r + (torn - 0.5) * 1.1)) * smoothstep(0.32, 0.62, torn) * clamp(vPower * 1.5, 0.0, 0.8);
        white = 0.8;
    }
    alpha *= vShow;
    if (alpha < 0.01) discard;
    vec3 c = vec3(0.50, 0.58, 0.62) * white * lightOn(vec3(0.0, 1.0, 0.0), 0.8, 1.0) + mix(vec3(0.01, 0.12, 0.45), vec3(0.08, 0.42, 0.85), white) * (0.18 + 0.75 * uNight);
    fragColour = vec4(film(fogged(c, vAt)), alpha);
}
)";

// What the biplane leaves behind it: smoke, flares, tracers, sparks, and the marks one aims by. Each a square turned to the eye.
inline constexpr const char* kPuffVert = R"(
layout(location = 0) in vec4 aWhere;   // from uAnchor; how big
layout(location = 1) in vec4 aLong;    // drawn out along this, metres (a tracer, a spark); what it is: 0 smoke, 1 a glow, 2 a streak, 3 a mark, 4 a finer one, 5 an arrow head, 6 .. 8 what is to be picked up, 9 a shield, 10 a drop, 11 a stain (which way it faces), 12 a sheet of what splashes, 13 a splinter of glass, 14 a heavy cloud, 15 the "?"
layout(location = 2) in vec4 aColour;
layout(location = 3) in vec2 aWho;     // a number of its own; how old, 0 .. 1
uniform float uPixel;
out vec2 vUv;
out vec3 vAt;
flat out vec3 vX, vY, vZ;
flat out vec4 vColour;
flat out vec3 vWhat;
flat out vec4 vBall;
flat out vec3 vEye;
void main() {
    int c = gl_VertexID;
    vec2 k = vec2(c == 1 || c == 2 || c == 4 ? 1.0 : -1.0, c == 2 || c == 4 || c == 5 ? 1.0 : -1.0);
    vec3 at = aWhere.xyz, to = (uMid - uAnchor) - at;
    float d = length(to), size = aWhere.w, alpha = aColour.a;
    if (aLong.w > 4.5 && aLong.w < 5.5) { vZ = to / max(d, 0.001), vX = normalize(cross(aLong.xyz, vZ)), vY = cross(vZ, vX); }   // (a mark that points somewhere)
    else vZ = to / max(d, 0.001), vX = normalize(cross(vec3(0.0, 1.0, 0.0), vZ)), vY = cross(vZ, vX);
    vec3 p;
    if (aLong.w == 2.0) {
        vY = normalize(aLong.xyz + vec3(0.0, 1e-5, 0.0)), vX = normalize(cross(vY, vZ) + 1e-6);
        float wide = max(size, d * uPixel * 0.9);   // never thinner than a pixel, and then dimmer instead
        alpha *= mix(1.0, size / wide, 0.6);
        p = at + vX * (k.x * wide) + aLong.xyz * (0.5 * k.y);
    } else if (aLong.w > 9.5 && aLong.w < 10.5) {   // a drop, drawn out the way it goes, as far as that is seen
        vec3 a = aLong.xyz - vZ * dot(aLong.xyz, vZ);
        float l = length(a), wide = max(size, d * uPixel * 0.7);
        if (l > 1e-4) vY = a / l, vX = cross(vY, vZ);
        alpha *= mix(1.0, size / wide, 0.7), size = l * 0.5 / wide;
        p = at + vX * (k.x * wide) + vY * (k.y * (wide + 0.5 * l));
    } else if (aLong.w > 10.5 && aLong.w < 11.5) {
        vZ = aLong.xyz, vX = normalize(cross(abs(vZ.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), vZ)), vY = cross(vZ, vX);
        p = at + (vX * k.x + vY * k.y) * size + to / max(d, 0.001) * min(0.25 + 0.004 * d, d * 0.3);   // (a little nearer than what it lies on)
    } else p = at + (vX * k.x + vY * k.y) * (aLong.w > 5.5 && (aLong.w < 13.5 || aLong.w > 14.5) ? size / sqrt(max(1.0 - size * size / max(d * d, 0.01), 0.06)) : aLong.w > 2.5 && aLong.w < 13.5 ? size * d : size);   // (a ball seen from near by stands out over its own middle)
    vBall = vec4(uAnchor + at, size), vEye = uAnchor + uHead[V];
    if (aLong.w < 0.5) alpha *= smoothstep(1.5, 9.0, d - size * 0.4);   // (no wall of it before the eye)
    if (aLong.w > 13.5 && aLong.w < 14.5) alpha *= smoothstep(0.55, 1.25, d / max(size, 0.01));   // (in the middle of it the last pass has it)
    vUv = k, vColour = vec4(aColour.rgb, alpha), vWhat = vec3(aLong.w, aWho), vAt = uAnchor + p;
    gl_Position = uTurn[V] * vec4(p - uHead[V], 1.0);
}
)";
inline constexpr const char* kPuffFrag = R"(
in vec2 vUv;
in vec3 vAt;
flat in vec3 vX, vY, vZ, vWhat;
flat in vec4 vColour;
flat in vec4 vBall;
flat in vec3 vEye;
out vec4 fragColour;   // what it gives, and how much of what is behind it it takes away
// A heart, a box of tools, a knight's shield: each about one across.
float slab(float d, float z, float half_, float round_) { vec2 w = vec2(d, abs(z) - half_) + round_; return min(max(w.x, w.y), 0.0) + length(max(w, 0.0)) - round_; }
float boxed(vec3 p, vec3 b, float r) { vec3 q = abs(p) - b + r; return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - r; }
float thing(vec3 p, float which) {
    if (which < 5.0) {   // a question mark: most of a ring, a stem, and a ball under it
        vec2 q = p.xy - vec2(0.0, 0.30), e = vec2(cos(1.92), sin(1.92)) * 0.30;
        q = vec2(q.x * 0.5 + q.y * 0.866, abs(q.y * 0.5 - q.x * 0.866));      // (the ring's middle is up and to the right)
        float ring = q.y * e.x < q.x * e.y || q.x > 0.0 ? abs(length(q) - 0.30) : length(q - e);
        vec2 a = vec2(0.193, 0.070), b = vec2(0.0, -0.11);
        vec2 s = p.xy - a, l = b - a, t = p.xy - b;
        float stem = min(length(s - l * clamp(dot(s, l) / dot(l, l), 0.0, 1.0)), length(t - vec2(0.0, clamp(t.y, -0.16, 0.0))));
        return min(slab(min(ring, stem) - 0.105, p.z, 0.13, 0.06), length(p - vec3(0.0, -0.58, 0.0)) - 0.145) * 0.85;
    }
    if (which < 6.5) {
        vec2 q = vec2(abs(p.x), p.y + 0.56) / 1.02;
        float d = q.x + q.y > 1.0 ? length(q - vec2(0.25, 0.75)) - 0.35355 : sqrt(min(dot(q - vec2(0.0, 1.0), q - vec2(0.0, 1.0)), dot(q - 0.5 * max(q.x + q.y, 0.0), q - 0.5 * max(q.x + q.y, 0.0)))) * sign(q.x - q.y);
        return slab(d * 1.02, p.z, 0.20, 0.13) * 0.9;
    }
    if (which < 7.5) {
        float d = boxed(p - vec3(0.0, -0.17, 0.0), vec3(0.56, 0.20, 0.25), 0.03);
        vec3 l = p - vec3(0.0, 0.10, 0.0);
        d = min(d, max(boxed(l, vec3(0.58, 0.13, 0.27), 0.03), (abs(l.z) * 0.62 + l.y - 0.17) * 0.85));                 // the lid, sloped to both sides
        vec3 h = vec3(p.x, p.y - 0.20, p.z);
        float bow = length(vec2(length(vec2(max(abs(h.x) - 0.10, 0.0), max(h.y, 0.0))) - 0.17, h.z)) - 0.035;            // the handle
        d = min(d, max(bow, -h.y));
        vec3 c = vec3(abs(p.x) - 0.33, p.y - 0.0, abs(p.z) - 0.27);
        return min(d, boxed(c, vec3(0.055, 0.10, 0.03), 0.015));                                                          // the catches
    }
    float x = abs(p.x), y = p.y + 0.05, bent = p.z + 0.32 * p.x * p.x;
    float d = max(max(x - 0.50, y - 0.58 + 0.10 * cos(p.x * 6.283)), y < 0.10 ? length(vec2(x + 0.3125, y - 0.10)) - 0.8125 : -1.0);
    float body = slab(d, bent, 0.055, 0.03), rim = slab(abs(d + 0.05) - 0.05, bent, 0.10, 0.04), boss = max(length(vec3(p.x, y - 0.10, (bent - 0.03) * 1.6)) - 0.17, d);
    return min(min(body, rim), boss) * 0.75;
}
void hung(float which) {
    vec3 way = normalize(vAt - vEye), from = (vEye - vBall.xyz) / (vBall.w * 0.93);   // (a ball of one across: the thing in the middle of it)
    float b = dot(from, way), h = b * b - dot(from, from) + 1.0, px = max(fwidth(h), 1e-4);
    float edge = smoothstep(0.0, px * 1.5, h);
    if (h <= 0.0) discard;
    float t = -b - sqrt(h), end_ = -b + sqrt(h);
    vec3 n = normalize(from + way * t), low = normalize(from + way * end_);
    float rim = pow(1.0 - max(dot(n, -way), 0.0), 2.6);
    vec3 glow = vColour.rgb * (0.05 + 1.05 * rim);
    float take = 0.05 + 0.30 * rim;
    float shine = pow(max(dot(reflect(way, n), uSun), 0.0), 90.0) + 0.35 * pow(max(dot(reflect(way, -low), uSun), 0.0), 50.0);
    if (which > 8.5) {                                                    // round an aeroplane: only its skin, with a net of light in it that wanders
        float net = 0.0;
        for (int k = 0; k < 2; ++k) { vec3 s = (k == 0 ? n : low) * 5.0; float w = wFbm(s + vec3(0.0, vWhat.z * 0.7, float(k) * 9.0)); net += exp(-abs(w - 0.45) * 38.0); }
        glow = vColour.rgb * (1.15 * rim + 0.45 * net * (0.35 + rim)), take = 0.20 * rim;
        fragColour = vec4((glow + vec3(0.9, 0.95, 1.0) * shine * 0.5) * edge * vColour.a, take * edge * vColour.a);
        return;
    }
    float c = cos(vWhat.z), s = sin(vWhat.z);
    mat3 spin = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    vec3 o = spin * from * 1.25, w = spin * way, sun = spin * uSun;
    float far_ = t * 1.25, stop_ = end_ * 1.25, near_ = 1.0, d = 1.0;
    for (int k = 0; k < 40 && far_ < stop_; ++k) { d = thing(o + w * far_, which); near_ = min(near_, d); if (d < 0.004) break; far_ += max(d, 0.004); }
    glow += vColour.rgb * 0.55 * exp(-max(near_, 0.0) * 9.0);            // its own light in the ball
    if (d < 0.006) {
        vec3 p = o + w * far_;
        vec2 e = vec2(0.006, 0.0);
        vec3 m = normalize(vec3(thing(p + e.xyy, which) - thing(p - e.xyy, which), thing(p + e.yxy, which) - thing(p - e.yxy, which), thing(p + e.yyx, which) - thing(p - e.yyx, which)));
        float lit = 0.45 + 0.55 * max(dot(m, sun), 0.0) + 0.25 * m.y, side = pow(1.0 - max(dot(m, -w), 0.0), 2.0);
        vec3 skin = vColour.rgb;
        if (which > 6.5 && which < 7.5) skin = abs(p.x) > 0.27 && abs(p.x) < 0.39 && abs(p.z) > 0.255 && p.y < 0.11 && p.y > -0.11 || p.y > 0.29 ? vec3(0.95, 0.90, 0.78) : skin * vec3(1.0, 0.72, 0.60);
        if (which > 7.5) { float y = p.y + 0.05; skin = length(vec2(p.x, y - 0.10)) < 0.18 ? vec3(0.95, 0.80, 0.42) : abs(p.x) < 0.045 || abs(y - 0.10) < 0.045 ? vec3(0.85, 0.93, 1.0) : skin; }
        float gleam = pow(max(dot(reflect(w, m), sun), 0.0), 40.0);
        glow = glow * 0.35 + skin * (lit * 0.85 + 0.30) + vColour.rgb * side * 0.8 + vec3(1.0, 0.96, 0.88) * gleam * 0.7;
        take = 0.80;
    }
    glow += vec3(1.0, 0.97, 0.9) * shine * 0.7;
    float a = edge * vColour.a;
    fragColour = vec4(glow * a, take * a);
}
// What a living one was full of: thick, wet, and light comes through it a little.
void wet(vec3 n, vec3 way, vec3 c, float thick, float a) {
    float lit = 0.5 + 0.5 * dot(n, uSun), f = 0.03 + 0.55 * pow(1.0 - max(dot(n, -way), 0.0), 4.0);
    vec3 back = reflect(way, n), deep = pow(c + 0.02, vec3(mix(0.80, 1.45, thick)));            // (the thicker, the darker and the purer)
    vec3 light = deep * (mix(uLow, uHigh, 0.5 + 0.5 * n.y) * 1.05 + uSunColour * lit * lit * 0.85 + uSunColour * pow(max(dot(way, uSun), 0.0), 3.0) * (1.0 - thick) * 0.6) + deep * 0.14;
    light += mix(uLow, uHigh, smoothstep(-0.15, 0.35, back.y)) * f + uSunColour * (2.2 * pow(max(dot(back, uSun), 0.0), 110.0) + 0.16 * pow(max(dot(back, uSun), 0.0), 9.0));
    fragColour = vec4(film(fogged(light, vAt)) * a, a);
}
void main() {
    if (vWhat.x > 14.5) { hung(4.0); return; }
    if (vWhat.x > 13.5) {                                                       // of a heavy cloud: billows, dark below, and the sun at its edges
        float r = length(vUv);
        if (r > 1.0) discard;
        float own = vWhat.y * 37.0, bulge = sqrt(max(1.0 - r * r, 0.0));
        vec3 from = vX * vUv.x + vY * vUv.y + vZ * bulge, q = from * 1.55 + own + vec3(0.0, -vWhat.z * 0.9, 0.0);
        float big = wNoise(q * 1.3), torn = big * 0.55 + wNoise(q * 2.9 + 5.0) * 0.30 + wNoise(q * 6.1 + 9.0) * 0.15;
        float a = smoothstep(0.0, 0.55, bulge + (torn - 0.5) * 1.15 - 0.16) * vColour.a;
        if (a < 0.004) discard;
        vec3 n = normalize(from + (torn - 0.5) * 1.5 * vec3(0.4, 1.0, 0.4) + (vec3(wNoise(q * 2.3 + 20.0), wNoise(q * 2.3 + 40.0), wNoise(q * 2.3 + 60.0)) - 0.5) * 1.1);
        float lit = smoothstep(-0.55, 1.0, dot(n, uSun)), deep = 0.55 + 0.45 * smoothstep(0.30, 0.66, torn);
        vec3 light = vColour.rgb * deep * (mix(uLow, uHigh, 0.5 + 0.4 * n.y) * (0.52 + 0.24 * n.y) + uSunColour * lit * 0.44 + uSunColour * pow(max(dot(-vZ, uSun), 0.0), 5.0) * (1.0 - bulge) * 0.5);
        fragColour = vec4(film(fogged(light, vAt)) * a, a);
        return;
    }
    if (vWhat.x > 12.5) {                                                       // it turns over and over, and flashes when it lies right
        float a = vWhat.y * 50.0 + vWhat.z * (18.0 + 30.0 * fract(vWhat.y * 7.0)), b = vWhat.y * 91.0 + vWhat.z * 23.0;
        vec2 q = mat2(cos(a), sin(a), -sin(a), cos(a)) * vUv;
        q.x /= max(abs(cos(b)), 0.12);
        float s = 1.0;
        for (int k = 0; k < 3; ++k) { float g = 2.0944 * float(k) + 0.9 * fract(vWhat.y * (13.0 + 7.0 * float(k))); s = min(s, 0.42 + 0.25 * fract(vWhat.y * (31.0 + 11.0 * float(k))) - dot(q, vec2(cos(g), sin(g)))); }
        float px = max(fwidth(s), 1e-4), in_ = smoothstep(0.0, px * 1.5, s) * vColour.a;
        if (in_ < 0.004) discard;
        vec3 n = normalize(vX * sin(b) * cos(a) + vY * sin(b) * sin(a) + vZ * cos(b));
        float edge = 1.0 - smoothstep(0.0, 0.10 + px * 1.5, s), flash_ = pow(max(dot(reflect(-vZ, n), uSun), 0.0), 40.0);
        vec3 light = vColour.rgb * mix(uLow, uHigh, 0.5 + 0.5 * n.y) * (0.5 + edge) + uSunColour * flash_ * 3.0;
        float take = 0.22 + 0.45 * edge + 0.4 * flash_;
        fragColour = vec4(film(fogged(light, vAt)) * take * in_, take * in_);
        return;
    }
    if (vWhat.x > 11.5) {                                                       // it tears into a net, and the net into threads
        float r = length(vUv), own = vWhat.y * 60.0;
        if (r > 1.0) discard;
        vec3 q = vec3(vUv * 2.6 + own, own + vWhat.z * 0.7);
        q.xy += 0.55 * (vec2(wNoise(q * 1.3), wNoise(q * 1.3 + 9.0)) - 0.5);
        float web = 1.0 - abs(wNoise(q * 1.7) * 2.0 - 1.0), film_ = wNoise(q * 0.9 + 3.0);
        float s = mix(film_ + 0.30, web * 0.96, smoothstep(0.0, 0.45, vWhat.z)) - (0.38 + 0.62 * vWhat.z) - 0.75 * smoothstep(0.35, 1.0, r);
        float px = max(fwidth(s), 1e-4), a = smoothstep(0.0, px * 1.5, s) * 0.97;
        if (a < 0.004) discard;
        vec2 e = vec2(dFdx(s), dFdy(s)) / px;
        vec3 n = normalize(vX * vUv.x * 0.6 + vY * vUv.y * 0.6 - (vX * e.x + vY * e.y) * 0.7 * (1.0 - smoothstep(0.0, 0.22, s)) + vZ);
        wet(n, -vZ, vColour.rgb, smoothstep(0.0, 0.4, s), a);
        return;
    }
    if (vWhat.x > 10.5) {
        float r = length(vUv), g = atan(vUv.y, vUv.x), own = vWhat.y * 60.0;
        vec3 ray = vec3(cos(g), sin(g), 0.0);
        float edge = 0.42 + 0.30 * wNoise(ray * 1.7 + own) + 0.34 * pow(wNoise(ray * 5.5 + own + 7.0), 3.0);
        float in_ = edge - r, px = max(fwidth(r), 1e-4);
        vec2 q = vUv * 5.0 + own, cell = floor(q);                          // the small ones that went further
        vec2 mid = vec2(wNoise(vec3(cell * 3.1, own)), wNoise(vec3(cell * 2.3, own + 5.0)));
        float dot_ = (0.10 + 0.22 * wNoise(vec3(cell * 1.9, own + 9.0))) * (1.0 - smoothstep(0.55, 0.92, length((cell + 0.5 - own) / 5.0))) - length(fract(q) - 0.3 - 0.4 * mid);
        float s = max(in_, dot_ / 5.0), a = smoothstep(0.0, px * 1.5, s) * vColour.a;
        if (a < 0.004) discard;
        vec3 way = normalize(vAt - uAnchor - (uHead[V])), up = vZ;
        float rise = 1.0 - smoothstep(0.0, 0.13, s);
        vec3 n = normalize(up + (vX * vUv.x + vY * vUv.y) / max(r, 0.01) * rise * 0.8 + 0.12 * (wNoise(vec3(vUv * 7.0, own)) - 0.5) * vX);
        wet(n, way, vColour.rgb * mix(0.95, 0.60, vWhat.z), 1.0 - rise * 0.6, a * mix(0.85, 1.0, rise));
        return;
    }
    if (vWhat.x > 9.5) {
        float l = min(vBall.w, 1.5) / 1.5, t = vUv.y, own = vWhat.y * 50.0;     // round when slow; fast, a thread with beads in it, thicker before
        float w = mix(sqrt(max(1.0 - t * t, 0.0)) * (0.72 + 0.28 * wNoise(vec3(vUv * 1.3, own + vWhat.z * 20.0))), (1.0 - t * t) * (0.55 + 0.45 * t) * mix(0.35, 1.25, wNoise(vec3(t * (1.5 + 1.2 * vBall.w), own, vWhat.z * 16.0))), l);
        float x = vUv.x / max(w, 0.01), px = max(fwidth(vUv.x) / max(w, 0.01), 1e-4);
        if (abs(x) > 1.0) discard;
        float a = min((1.0 - abs(x)) / px, 1.0) * vColour.a;
        wet(normalize(vX * x + vY * t * mix(0.9, 0.35, l) + vZ * sqrt(max(1.0 - x * x, 0.03))), -vZ, vColour.rgb, (1.0 - x * x) * 0.8, a);
        return;
    }
    if (vWhat.x > 5.5) { hung(vWhat.x); return; }
    float r = length(vUv);
    if (vWhat.x < 0.5) {
        if (r > 1.0) discard;
        float turn = vWhat.y * 6.28 + vWhat.z * (vWhat.y - 0.5) * 2.5, c = cos(turn), s = sin(turn);
        vec3 q = vec3(mat2(c, s, -s, c) * vUv * 1.25 + vWhat.y * 40.0, vWhat.y * 17.0 + vWhat.z * 1.2);
        float torn = wFbm(q * 1.35), a = (1.0 - smoothstep(0.15, 1.0, r + (torn - 0.5) * 1.15)) * smoothstep(0.10, 0.42, torn + 0.18) * vColour.a;
        if (a < 0.004) discard;
        vec3 n = normalize(vX * vUv.x + vY * vUv.y + vZ * sqrt(max(1.0 - r * r, 0.0)) + (torn - 0.5) * 0.8);
        float lit = 0.35 + 0.65 * smoothstep(-0.7, 0.9, dot(n, uSun));
        vec3 light = vColour.rgb * (mix(uLow, uHigh, 0.40 + 0.25 * n.y) * 0.72 + uSunColour * lit * 0.42 + uSunColour * pow(max(dot(-vZ, uSun), 0.0), 5.0) * 0.25);
        fragColour = vec4(film(fogged(light, vAt)) * a, a);
    } else if (vWhat.x < 1.5) {
        float g = exp(-r * r * 5.0) - exp(-5.0), core = exp(-r * r * 60.0);
        fragColour = vec4((vColour.rgb * max(g, 0.0) + vec3(1.0, 0.93, 0.80) * core * vColour.r) * vColour.a, 0.0);
    } else if (vWhat.x < 2.5) {
        float a = (1.0 - vUv.x * vUv.x) * smoothstep(-1.0, 0.75, vUv.y) * smoothstep(1.0, 0.9, vUv.y);
        fragColour = vec4(mix(vColour.rgb, vec3(1.0, 0.95, 0.8), 0.5 * a) * a * vColour.a, 0.0);
    } else if (vWhat.x > 4.5) {   // an arrow head, filled, with a dark line round it
        float s = max(abs(vUv.x) * 0.92 + vUv.y * 0.40 - 0.34, -vUv.y - 0.62), px = max(fwidth(s), 1e-4), notch = -vUv.y - 0.62 + 0.55 * max(1.0 - abs(vUv.x) * 2.2, 0.0);
        s = max(s, notch);
        float in_ = 1.0 - smoothstep(-px, px, s), all = 1.0 - smoothstep(-px, px, s - 0.10), a = all * vColour.a;
        if (a < 0.01) discard;
        fragColour = vec4(vColour.rgb * in_ * a, a * mix(0.55, 0.9, in_));
    } else {
        float px = fwidth(r), at = vWhat.x < 3.5 ? 0.80 : 0.55, ring = 1.0 - smoothstep(0.6, 1.6, abs(r - at) / max(px, 1e-4)), dot_ = vWhat.x < 3.5 ? 0.0 : 1.0 - smoothstep(0.8, 1.8, r / max(px, 1e-4));
        float a = max(ring, dot_) * vColour.a;
        if (a < 0.01) discard;
        fragColour = vec4(vColour.rgb * a, a * 0.6);
    }
}
)";

inline constexpr const char* kSkyVert = R"(
out vec2 vAt;
void main() { vAt = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; gl_Position = vec4(vAt, FAR_Z, 1.0); }
)";
inline constexpr const char* kSkyFrag = R"(
in vec2 vAt;
uniform mat3 uRays[2];   // across, up, ahead: an eye need not look out of the middle of its picture
uniform vec3 uMoon, uPole;
uniform float uWheel, uSunIs;   // how far round the sky has gone; whether it is the sun that shines
vec3 milkyWay(vec3 d) {
    float b = dot(d, normalize(vec3(0.31, 0.82, -0.48))), band = exp(-b * b * 40.0);
    if (band < 0.01) return vec3(0.0);
    float clumps = wNoise(d * 6.0) * 0.5 + wNoise(d * 13.0) * 0.3 + wNoise(d * 29.0) * 0.2, grain = wNoise(d * 90.0) * 0.6 + wNoise(d * 210.0) * 0.4;
    return vec3(0.78, 0.82, 1.0) * band * (0.35 + 0.9 * clumps * clumps) * (0.7 + 0.6 * grain) * (1.0 - 0.5 * exp(-b * b * 900.0) * smoothstep(0.35, 0.75, wNoise(d * 18.0 + 3.0)));
}
out vec4 fragColour;
void main() {
    vec3 d = normalize(uRays[V] * vec3(vAt, 1.0)), c = skyAt(d);
    c += uSunColour * pow(max(dot(d, uSun), 0.0), 2600.0) * 3.0 * uSunIs;
    if (uNight > 0.4) {   // stars: never less than a pixel, and then dimmer instead
        vec3 ds = d * cos(uWheel) - cross(uPole, d) * sin(uWheel) + uPole * (dot(uPole, d) * (1.0 - cos(uWheel)));   // (they wheel about the pole as the hours go)
        c += milkyWay(ds) * 0.050 * smoothstep(0.45, 1.0, uNight) * smoothstep(0.03, 0.35, d.y);
        vec3 q = ds * 230.0, cell = floor(q);
        ivec3 i = ivec3(cell);
        float r = wRand(i), px = length(fwidth(d)) * 0.7, size = max(0.00055, px);
        if (r > 0.982) {
            float off = length(normalize(cell + 0.3 + 0.4 * vec3(wRand(i + 9), wRand(i + 17), wRand(i + 31))) - ds) / size;
            c += mix(vec3(0.7, 0.8, 1.0), vec3(1.0, 0.85, 0.7), wRand(i + 51)) * exp(-off * off * 1.6) * (0.25 + 1.6 * pow((r - 0.982) / 0.018, 6.0)) * min(0.0009 / size, 1.4) * smoothstep(0.4, 0.95, uNight) * smoothstep(0.06, 0.4, d.y) * mix(1.0, smoothstep(0.62, 0.40, wFbm(vec3(d.xz / (max(d.y, 0.0) + 0.16) * 0.6, 8.0 + uTime * 0.002))), uFlat);
        }
    }
    float am = length(d - uMoon) / 0.0125;     // the moon, nearly full
    if (uNight > 0.6 && am < 1.05) {
        vec3 mx = normalize(cross(vec3(0.0, 1.0, 0.0), uMoon)), my = cross(uMoon, mx);
        vec2 q = vec2(dot(d - uMoon, mx), dot(d - uMoon, my)) / 0.0125;
        vec3 n = vec3(q, sqrt(max(1.0 - dot(q, q), 0.0)));
        float lit = clamp(dot(n, normalize(vec3(0.42, 0.20, 1.0))) * 1.6 + 0.15, 0.0, 1.0), seas = 1.0 - 0.38 * smoothstep(0.42, 0.62, wNoise(vec3(q * 1.7, 2.0)) * 0.7 + wNoise(vec3(q * 5.0, 5.0)) * 0.3);
        c = mix(c, vec3(0.86, 0.90, 1.0) * 1.7 * lit * seas + vec3(0.02, 0.03, 0.05), (1.0 - smoothstep(0.95, 1.03, am)) * smoothstep(0.6, 0.9, uNight));
    }
    c = overSky(c, d);
    if (d.y < 0.05) c = mix(uLow * 0.92 + uSunColour * pow(max(dot(d, uSun), 0.0), 6.0) * 0.10, c, smoothstep(-0.02, 0.05, d.y));
    if (uMist > 0.0)   // the sky low down is in the same mist as what stands before it
        c = mix(uLow * 0.92 + uSunColour * pow(max(dot(d, uSun), 0.0), 6.0) * 0.10 + vec3(0.004, 0.03, 0.09) * uNight * smoothstep(0.0, 3000.0, uEye.z + d.z * uMist), c, smoothstep(0.02, 0.20, d.y));
    fragColour = vec4(film(c), 1.0);
}
)";

// The picture of the sky: all round, and from the horizon to `uSpan` up. Towers of cloud in the morning and the evening, each by itself and far off; the aurora by night.
// (The march toward the light and the dark undersides, and the aurora's folded sheets, are The Small Island's; the towers are this sky's own.)
inline constexpr const char* kPaintVert = R"(
void main() { gl_Position = vec4(vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0); }
)";
inline constexpr const char* kPaintFrag = R"(
uniform float uSpan, uAmount, uSkyClock, uAurora;
uniform float uFrom;         // how high up the towers begin to be painted: below that is mist, on the chips that have it
uniform vec2 uSize;
uniform vec4 uTower[20];     // x, z, radius, height
uniform vec3 uMelted[20];    // how far the foot of each has melted, and its top; and how far it had grown
uniform int uTowers, uSteps;
out vec4 fragColour;
const float kFoot = 1150.0;
float billow(vec3 p, int fine) {   // the ridges of the noise folded up into heaps
    float s = 0.0, a = 0.5, all = 0.0;
    for (int i = 0; i < fine; ++i) { s += a * (1.0 - abs(2.0 * wNoise(p) - 1.0)), all += a, p = p * 2.07 + 17.1, a *= 0.52; }
    return s / all;
}
float dens(vec3 p, int j, int fine) {   // heads of cloud, one grown out of another, the lower ones broad and the upper ones fewer
    vec4 w = uTower[j];
    vec3 q = vec3(p.x - w.x, p.y - kFoot, p.z - w.y);
    float up = q.y / w.w;
    if (up <= 0.0 || up > 1.3) return 0.0;
    int seed = int(w.z) * 31 + j;
    q.xz += vec2(0.42, -0.26) * w.z * up * up;                                           // it leans with the wind
    float body = -9.0, risen = uMelted[j].z * 1.10;
    if (up > risen + 0.45) return 0.0;
    for (int k = 0; k < 20; ++k) {   // four turrets, each as high as it got, five heads on each
        int m = k % 4, l = k / 4;
        float f = float(l) / 4.0, turn = 1.5707963 * (float(m) + wRand(ivec3(seed, m, 1))), tall = m == 0 ? 0.90 : mix(0.30, 0.74, wRand(ivec3(seed, m, 2)));
        float high = tall * (0.06 + 0.86 * f), swell = smoothstep(high, high + 0.25, risen);   // (from the foot up: each head swells out of the one below)
        if (swell <= 0.0) continue;
        float way = 6.2831853 * wRand(ivec3(seed, k, 3)), big = swell * w.z * mix(0.62, 0.40, f) * (0.70 + 0.60 * wRand(ivec3(seed, k, 4))) * (m == 0 ? 1.0 : 0.82);
        vec2 at = vec2(cos(turn), sin(turn)) * w.z * (m == 0 ? 0.12 : 0.78) * (1.0 - 0.35 * f) + vec2(cos(way), sin(way)) * w.z * 0.24;
        body = max(body, 1.0 - length((q - vec3(at.x, w.w * high, at.y)) / vec3(big, big * 1.15, big)));
    }
    if (body < -1.0) return 0.0;
    vec3 roll = p / 2300.0 + vec3(float(seed % 97), -uSkyClock * 0.010, 3.0);             // (it boils upward)
    body += (billow(roll, fine) - 0.62) * 2.0;
    // It melts from its foot up and from its top down: worn thin there first, then in rags, then not there.
    float worn = (max(mix(0.0, 0.70, uMelted[j].x) - up, 0.0) + max(up - mix(1.02, 0.20, uMelted[j].y), 0.0)) / 0.24;
    return clamp((body - worn) * mix(6.0, 1.3, min(worn, 1.0)), 0.0, 1.0) * smoothstep(0.0, 0.025, up);
}
vec4 towers(vec3 d) {
    vec3 eye = vec3(0.0, 120.0, 0.0), S = vec3(0.0);
    float T = 1.0, flat_ = length(d.xz);
    int hit[5]; vec2 from[5]; int many = 0;
    for (int j = 0; j < uTowers && many < 5; ++j) {
        vec2 c = uTower[j].xy, way = d.xz / flat_;
        float m = dot(c, way), off = dot(c, c) - m * m, R = uTower[j].z * 2.1;
        if (m < 0.0 || off > R * R) continue;
        float e = sqrt(R * R - off), a = (m - e) / flat_, b = (m + e) / flat_;
        a = max(a, (kFoot - eye.y) / max(d.y, 1e-4)), b = min(b, (kFoot + uTower[j].w * 1.35 - eye.y) / max(d.y, 1e-4));
        if (b <= a) continue;
        int k = many++;
        for (; k > 0 && from[k - 1].x > a; --k) hit[k] = hit[k - 1], from[k] = from[k - 1];   // the nearest first
        hit[k] = j, from[k] = vec2(a, b);
    }
    float cs = dot(d, uSun), phase = 0.55 + 1.5 * pow(max(cs, 0.0), 5.0) + 0.25 * max(-cs, 0.0);
    vec3 sun = mix(uSunColour, vec3(dot(uSunColour, vec3(0.42, 0.42, 0.16))), 0.22);                    // (up there it is less red)
    for (int k = 0; k < many; ++k) {
        float dt = (from[k].y - from[k].x) / float(uSteps);
        for (int i = 0; i < uSteps && T > 0.015; ++i) {
            float t = from[k].x + (float(i) + 0.5) * dt;
            vec3 p = eye + d * t;
            float dn = dens(p, hit[k], 5);
            if (dn <= 0.0) continue;
            float od = 0.0, ls = 80.0, at = 0.0;
            for (int q = 0; q < 6; ++q) { od += dens(p + uSun * (at + ls * 0.5), hit[k], 3) * ls, at += ls, ls *= 1.6; }
            od *= 0.0062;
            float up = clamp((p.y - kFoot) / uTower[hit[k]].w, 0.0, 1.0);
            vec3 L = sun * (exp(-od) + 0.28 * exp(-od * 0.22)) * phase * 0.66 + mix(uLow * 0.30, uHigh * 1.5 + uLow * 0.30, smoothstep(0.0, 0.7, up)) * (0.50 + 0.35 * (1.0 - dn));
            float gone = exp(-t / 95000.0) * (1.0 - 0.75 * exp(-max(p.y - 700.0, 0.0) / 1100.0));             // the haze, thickest low down
            L = mix(uLow * 0.92 + uSunColour * pow(max(cs, 0.0), 6.0) * 0.10, L, gone);
            float st = exp(-dn * 0.0042 * dt * 1.5);
            S += T * L * (1.0 - st), T *= st;
        }
    }
    float fade = smoothstep(0.0, 0.03, d.y);
    return vec4(S * fade, mix(1.0, T, fade));
}
float line(float x) { return wNoise(vec3(x, 7.31, 0.37)); }
// Curtains 92 to 320 km up: each a thin sheet on a folded line across the sky, green at its sharp lower edge, red and violet above, combed into rays.
vec3 aurora(vec3 d) {
    float dy = max(d.y, 0.07), dh = 228.0 / 112.0, ds = dh / dy, thick = 18.0 + 1.1 * ds * ds, thin = sqrt(18.0 / thick), tm = uSkyClock;
    vec3 col = vec3(0.0);
    for (int i = 0; i < 112; ++i) {
        float h = 92.0 + (float(i) + 0.5) * dh, dist = h / dy, foot = dist * 0.0021;
        vec2 p = d.xz * dist;
        float f1 = clamp(1.0 - foot * 0.5, 0.0, 1.0), f2 = clamp(1.0 - foot * 1.6, 0.0, 1.0), e = 0.0, lowh = 0.0;
        for (int k = 0; k < 2; ++k) {
            float zz = p.y + float(k) * 130.0, cell = floor(zz / 260.0), zl = zz - cell * 260.0 - 130.0;
            float fk = wRand(ivec3(int(cell), k + 3, 5)) * 50.0, lit = wRand(ivec3(int(cell), k + 11, 5));
            if (lit < 0.3) continue;
            float x = p.x * 0.9 + fk * 37.0;
            float zc = 55.0 * sin(x * 0.0065 + tm * 0.02 + fk) + 40.0 * (line(x * 0.012 + tm * 0.03 + fk) - 0.5) + 12.0 * (line(x * 0.05 - tm * 0.05 + fk) - 0.5), dz = abs(zl - zc);
            float sheet = dz * dz > thick * 9.0 ? 0.0 : thin * exp(-dz * dz / thick) * smoothstep(0.25, 0.6, line(x * 0.004 + fk + tm * 0.004)) * lit;
            if (sheet < 0.002) continue;
            float base = 100.0 + 14.0 * line(x * 0.02 + fk * 7.0), prof = smoothstep(base - 2.0, base + 2.5, h) * exp(-max(h - base, 0.0) / (40.0 + 30.0 * fract(fk)));
            float s = sheet * prof * (0.25 + 0.75 * mix(0.2, pow(line(x * 0.45 + tm * 0.4 + fk * 19.0), 3.0), f1) + 0.35 * mix(0.13, pow(line(x * 1.3 - tm * 0.9 + fk * 3.0), 4.0), f2));
            e += s, lowh += s * smoothstep(base + 6.0, base, h);
        }
        vec3 c = mix(vec3(0.12, 1.0, 0.38), vec3(0.85, 0.12, 0.35), smoothstep(150.0, 240.0, h));
        col += (mix(c, vec3(0.55, 0.25, 1.0), smoothstep(250.0, 310.0, h) * 0.6) * e + vec3(0.5, 0.2, 0.9) * lowh * 0.35) * ds;
    }
    return col * 0.0125 * smoothstep(0.05, 0.24, d.y);
}
void main() {
    vec2 q = gl_FragCoord.xy / uSize * vec2(6.2831853, uSpan);
    vec3 d = vec3(cos(q.y) * cos(q.x), sin(q.y), cos(q.y) * sin(q.x));
    float show = uFrom > 0.0 ? smoothstep(uFrom, uFrom + 0.04, q.y) : 1.0;
    fragColour = uAmount > 0.0 && show > 0.0 ? mix(vec4(0.0, 0.0, 0.0, 1.0), towers(d), show) : vec4(0.0, 0.0, 0.0, 1.0);
    if (uAurora > 0.0 && fragColour.a > 0.01) fragColour.rgb += aurora(d) * (uAurora * fragColour.a);   // (behind what is left of them)
}
)";

}  // namespace graveyard::glsl
