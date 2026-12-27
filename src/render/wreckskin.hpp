// The skin of the graveyard's ships (world/shipwrecks.hpp), for the game and the model view alike. One number, how far gone the ship is, eats it: paint,
// then rust, then holes with the frames standing in them and rooms behind, then nothing at all but the frames and what is really inside. The places it is
// eaten are the same here, in the shadows (so the sun comes in by the holes) and in world/wreckholes.hpp (so the sea runs out of them).
//   Give it: WreckIn. Take from it: Wreck. `gone`: throw the fragment away.
#pragma once

namespace mc {

inline constexpr const char* kWreckHoles = R"(
float wRand(ivec3 c) {
    uvec3 u = uvec3(c);
    uint h = (u.x * 73856093u) ^ (u.y * 19349663u) ^ (u.z * 83492791u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return float(h & 0xffffu) / 65535.0;
}
uniform sampler3D uDice;      // 64 cells each way and round again: of each, wRand of it and of its three neighbours in its layer
float wNoise(vec3 p) {
    vec3 f = floor(p), w = p - f;
    ivec3 i = ivec3(f) & 63;
    w = w * w * (3.0 - 2.0 * w);
    vec4 c = mix(texelFetch(uDice, i, 0), texelFetch(uDice, ivec3(i.xy, (i.z + 1) & 63), 0), w.z);
    vec2 d = mix(c.xz, c.yw, w.x);
    return mix(d.x, d.y, w.y);
}
// The same smoothed by the card, in 256 steps from one cell to the next: for colours, not for slopes and not for edges.
uniform sampler3D uSoftDice;
float wSoft(vec3 p) {
    vec3 f = floor(p), w = p - f;
    return textureLod(uSoftDice, (f + w * w * (3.0 - 2.0 * w) + 0.5) / 64.0, 0.0).x;
}
// And with which way it rises, and how steeply.
vec4 wRise(vec3 p) {
    vec3 f = floor(p), w = p - f;
    ivec3 i = ivec3(f) & 63;
    vec3 e = 6.0 * w * (1.0 - w);
    w = w * w * (3.0 - 2.0 * w);
    vec4 a = texelFetch(uDice, i, 0), b = texelFetch(uDice, ivec3(i.xy, (i.z + 1) & 63), 0), c = mix(a, b, w.z), u = b - a;
    vec2 d = mix(c.xz, c.yw, w.x), g = c.yw - c.xz, z = mix(u.xz, u.yw, w.x);
    return vec4(mix(d.x, d.y, w.y), e * vec3(mix(g.x, g.y, w.y), d.y - d.x, mix(z.x, z.y, w.y)));
}
// Above 0 the skin is gone there, above 0.03 there is nothing behind it either; a little under 0 it is only thin and red.
// (A ship half as big again has holes half as big again: wBig says how much bigger, so they are where they are in the others of its kind.)
float wBig = 1.0;
// Metres a pixel covers there: holes finer than that would only flicker.
float wSee = 0.0;
float wFine(float v, float size) { return mix(v, 0.5, smoothstep(0.22, 0.55, wSee / (size * wBig))); }
float wEaten(vec3 own, float torn, float ruin) {
    own /= wBig, torn /= wBig;
    float f = 0.52 * wNoise(own / 92.0) + 0.31 * wFine(wNoise(own / 31.0 + 40.0), 31.0) + 0.17 * wFine(wNoise(own / 9.5 + 90.0), 9.5);
    return f - mix(0.83, 0.525, ruin) + 0.13 * exp(-max(torn, 0.0) / 22.0);
}
vec2 wHexCell(vec2 p, float s, out vec2 id) {   // from the middle of the cell; id: which
    vec2 r = vec2(1.0, 1.7320508) * s, h = r * 0.5, a = mod(p, r) - h, b = mod(p - h, r) - h;
    vec2 g = dot(a, a) < dot(b, b) ? a : b;
    id = floor((p - g) / h + 0.5);
    return g;
}
float wHexEdge(vec2 g, float s) { g = abs(g); return s * 0.5 - max(g.x, dot(g, vec2(0.5, 0.8660254))); }
// Of a lattice: how much of it is bar at this place.
float wLattice(vec2 uv, float cell, float bar) {
    vec2 q = abs(fract(vec2(uv.x + uv.y, uv.x - uv.y) / cell) - 0.5) * cell * 0.7071;
    vec2 r = abs(fract(uv.yx / cell + 0.5) - 0.5) * cell;
    return min(min(q.x, q.y), r.x) - bar;
}
// Is there nothing here at all? (For the shadows; the look asks the same, and keeps the frames.)
bool wreckOpen(int skin, vec3 own, vec2 uv, float torn, float paint, float ruin) {
    if (torn < (skin == 5 ? 0.5 : skin == 9 ? 0.0 : 7.0 * wFine(wNoise(own / 6.0), 6.0) + 9.0 * wFine(wNoise(own / 17.0), 17.0))) return true;
    if (skin == 2 || skin == 11) return false;
    if (skin == 3) return wLattice(uv, 24.0, 1.5) > 0.0;
    if (skin == 13) {
        vec2 id, g = wHexCell(uv, 34.0, id);
        return wRand(ivec3(id, int(paint * 97.0))) < 0.06 + ruin * 0.66 + 0.25 * (wNoise(own / 120.0) - 0.5);
    }
    float e = wEaten(own, torn, ruin);
    if (skin == 9) return e > -0.045 + 0.05 * smoothstep(0.0, 40.0, torn);
    if (skin == 4) return e > 0.02 || wRand(ivec3(floor(uv / vec2(9.0, 7.0)), int(paint * 97.0))) < ruin * 0.8;
    if (skin == 14) return e > 0.0 || wRand(ivec3(floor(uv / 16.0), 3)) < ruin * 0.5;
    if (skin == 8 || skin == 6) return false;
    if (skin == 5) return e > 0.06;
    return e > 0.03;
}
)";

inline constexpr const char* kWreckSkin = R"(
struct WreckIn {
    int skin;
    vec3 own; vec2 uv; float torn, paint, ruin;
    vec3 normal, eye;          // out of it; toward the eye
    vec3 t, b;                 // the ways of uv.x and uv.y, unit
    vec3 ownT, ownB;           // the same, in its own measures
    float px;                  // metres a pixel covers here
    float foot;                // metres above the ground or the sea
    vec3 at;                   // in the world, for what runs down
    bool shore;                // stands in the sea
};
struct Wreck {
    vec3 albedo, normal, glow;
    float rough, shine;        // shine: how much of the sky it gives back, head on
    float shut;                // 1 open to the sky .. 0 deep inside
    bool gone;
    vec3 through;              // light that comes through it, as a share of the sun behind
    float glass;
};
float wFbm(vec3 p) { return 0.5 * wNoise(p) + 0.28 * wNoise(p * 2.1 + 9.0) + 0.15 * wNoise(p * 4.3 + 31.0) + 0.07 * wNoise(p * 8.9 + 70.0); }
float wFade(float px, float size) { return 1.0 - smoothstep(0.25, 0.9, px / size); }
vec3 wPaint(int p) {
    const vec3 c[45] = vec3[45](vec3(0.62, 0.56, 0.44), vec3(0.42, 0.62, 0.70), vec3(0.30, 0.33, 0.33), vec3(0.17, 0.11, 0.075), vec3(0.42, 0.36, 0.22), vec3(0.10, 0.115, 0.13),
                                vec3(0.13, 0.20, 0.20), vec3(0.36, 0.23, 0.12), vec3(0.38, 0.32, 0.24), vec3(0.46, 0.36, 0.11), vec3(0.21, 0.26, 0.30), vec3(0.36, 0.38, 0.40),
                                vec3(0.55, 0.55, 0.51), vec3(0.075, 0.095, 0.105), vec3(0.44, 0.27, 0.13), vec3(0.50, 0.47, 0.40), vec3(0.27, 0.045, 0.035), vec3(0.17, 0.27, 0.33),
                                vec3(0.33, 0.35, 0.36), vec3(0.40, 0.39, 0.36), vec3(0.24, 0.28, 0.29), vec3(0.48, 0.40, 0.56), vec3(0.20, 0.24, 0.32), vec3(0.56, 0.47, 0.36), vec3(0.34, 0.24, 0.13), vec3(0.40, 0.42, 0.39), vec3(0.23, 0.26, 0.20),
                                vec3(0.56, 0.44, 0.40), vec3(0.17, 0.15, 0.22), vec3(0.10, 0.18, 0.22), vec3(0.62, 0.40, 0.34), vec3(0.34, 0.34, 0.38), vec3(0.46, 0.46, 0.45), vec3(0.42, 0.38, 0.30), vec3(0.42, 0.33, 0.20), vec3(0.20, 0.13, 0.10),
                                vec3(0.36, 0.35, 0.33), vec3(0.30, 0.29, 0.31), vec3(0.33, 0.27, 0.21), vec3(0.26, 0.26, 0.29), vec3(0.42, 0.37, 0.29), vec3(0.40, 0.33, 0.24), vec3(0.30, 0.10, 0.08), vec3(0.28, 0.25, 0.23), vec3(0.34, 0.33, 0.28));
    return c[clamp(p, 0, 44)];
}
vec3 wCargo(int p) {
    const vec3 c[12] = vec3[12](vec3(0.36, 0.07, 0.045), vec3(0.06, 0.15, 0.30), vec3(0.50, 0.25, 0.05), vec3(0.08, 0.22, 0.13), vec3(0.42, 0.42, 0.40), vec3(0.40, 0.33, 0.08),
                                vec3(0.20, 0.09, 0.05), vec3(0.09, 0.24, 0.28), vec3(0.28, 0.29, 0.30), vec3(0.42, 0.12, 0.07), vec3(0.11, 0.11, 0.13), vec3(0.24, 0.32, 0.36));
    return c[clamp(p, 0, 11)];
}
float wSoftFbm(vec3 p) { return 0.5 * wSoft(p) + 0.28 * wSoft(p * 2.1 + 9.0) + 0.15 * wSoft(p * 4.3 + 31.0) + 0.07 * wSoft(p * 8.9 + 70.0); }
vec3 wRust(vec3 own, float px) {   // three reds, and black where it flakes
    float a = wSoftFbm(own / 21.0), b = wSoft(own / 2.6) * wFade(px, 2.0), c = wSoft(own / 5.5 + 33.0);
    vec3 r = mix(vec3(0.075, 0.034, 0.02), vec3(0.19, 0.080, 0.036), smoothstep(0.3, 0.7, a));
    r = mix(r, vec3(0.25, 0.115, 0.048), smoothstep(0.60, 0.80, c) * 0.5);
    return r * (0.72 + 0.5 * b);
}
// Plates and what is bolted on them: metres out.
float wPlates(vec2 uv, float px) {
    float h = 0.0;
    vec2 a = uv / vec2(46.0, 21.0);
    a.x += 0.5 * mod(floor(a.y), 2.0);
    vec2 f = abs(fract(a) - 0.5) * vec2(46.0, 21.0), ed = vec2(23.0, 10.5) - f;
    h += 0.55 * smoothstep(0.15, 0.7, min(ed.x, ed.y)) + 0.5 * wRand(ivec3(floor(a), 5));
    vec2 q = uv / 11.5, i = floor(q), g = abs(fract(q) - 0.5);
    float r = wRand(ivec3(i, 9));
    if (r > 0.62) {
        vec2 half_ = vec2(0.14 + 0.28 * wRand(ivec3(i, 11)), 0.12 + 0.26 * wRand(ivec3(i, 13)));
        vec2 o = half_ - g;
        h += (0.5 + 1.6 * (r - 0.62)) * smoothstep(0.0, 0.05, min(o.x, o.y)) * wFade(px, 6.0);
    }
    if (px < 1.2) {
        vec2 s = uv / 3.1, k = abs(fract(s) - 0.5);
        h += 0.10 * step(0.55, wRand(ivec3(floor(s), 17))) * smoothstep(0.02, 0.08, 0.42 - max(k.x, k.y)) * wFade(px, 2.0);
    }
    return h;
}
// Great slabs, no two courses alike: where in one this is, from its middle.
vec2 wSlab(vec2 uv, out ivec3 id, out vec2 size) {
    const vec2 c = vec2(118.0, 74.0);
    vec2 a = uv / c, i = floor(a);
    a.x += wRand(ivec3(i.y, 3, 41)), i = floor(a);
    float k = wRand(ivec3(i, 43));
    vec2 many = vec2(1.0 + floor(k * 3.99), 1.0 + floor(fract(k * 17.0) * 3.99)), f = fract(a) * many;
    id = ivec3(i * 8.0 + floor(f), 47), size = c / many;
    return (fract(f) - 0.5) * size;
}
// Rows of small openings in some of them: by these one sees how big it is.
float wSlots(vec2 at, ivec3 id, vec2 size, float px) {
    if (wRand(id + 3) < 0.66) return 0.0;
    vec2 e = 0.5 * size - abs(at) - vec2(4.0, 3.5), q = abs(fract(at / vec2(3.6, 6.0)) - 0.5) * vec2(3.6, 6.0);
    return step(0.0, min(e.x, e.y)) * (1.0 - smoothstep(0.75, 1.0, max(q.x, q.y * 0.55))) * wFade(px, 3.0);
}
struct WreckRough { vec4 a, b, c; };
vec4 wRisen(vec3 own, vec3 per, float px) { vec4 r = wRise(own * per); return vec4(r.x, r.yzw * per * wFade(px, 0.9 / max(per.x, per.z))); }
WreckRough wRough(int skin, WreckIn i) {
    WreckRough r;
    r.a = r.b = r.c = vec4(0.5, 0.0, 0.0, 0.0);
    if (skin == 0 || skin == 1) r.a = wRisen(i.own, vec3(1.0 / 26.0), i.px), r.b = wRisen(i.own, vec3(1.0 / 9.0), i.px);
    else if (skin == 5) r.a = wRisen(i.own, vec3(1.0 / 13.0), i.px), r.b = wRisen(i.own, 1.0 / vec3(3.0, 3.0, 11.0), i.px), r.c = wRisen(i.own, vec3(1.0 / 34.0), i.px);
    else if (skin == 7) r.a = wRisen(i.own, vec3(1.0 / 7.0), i.px);
    else if (skin == 8) r.a = wRisen(i.own, vec3(1.0 / 4.0), i.px), r.b = wRisen(i.own, vec3(1.0 / 6.0), i.px), r.c = wRisen(i.own, vec3(1.0 / 2.0), i.px);
    else if (skin == 10) r.a = wRisen(i.own, vec3(1.0 / 14.0), i.px);
    else if (skin == 12) r.a = wRisen(i.own, vec3(1.0 / 60.0), i.px), r.b = wRisen(i.own, vec3(1.0 / 19.0), i.px), r.c = wRisen(i.own, vec3(1.0 / 5.0), i.px);
    else if (skin == 15) r.a = wRisen(i.own, vec3(1.0 / 11.0), i.px);
    else if (skin != 9) r.a = wRisen(i.own, vec3(1.0 / 5.0), i.px), r.b = wRisen(i.own, vec3(1.0 / 1.7), i.px);
    return r;
}
// `aside`: how far from the place itself, metres.
float wBump(int skin, WreckIn i, WreckRough r, vec2 uv, vec3 aside) {
    float ra = r.a.x + dot(r.a.yzw, aside), rb = r.b.x + dot(r.b.yzw, aside), rc = r.c.x + dot(r.c.yzw, aside);
    if (skin == 0 || skin == 1) return wPlates(uv, i.px) + 1.5 * (ra + 0.5 * rb) * (0.3 + i.ruin);
    if (skin == 5) return 2.2 * ra + 0.9 * rb - 1.2 * (1.0 - smoothstep(0.0, 0.05, abs(rc - 0.5)));
    if (skin == 7) {   // plate over plate, each ribbed along its growth
        float s = uv.y / 34.0 + 0.35 * sin(uv.x / 38.0) + 0.3 * wNoise(vec3(uv / 40.0, 2.0));
        return 5.5 * pow(fract(s), 1.4) + 1.2 * wNoise(vec3(uv.x / 3.5, s * 1.5, 0.0)) + 0.8 * ra;
    }
    if (skin == 8) {
        ivec3 id;
        vec2 size, at = wSlab(uv, id, size), e = 0.5 * size - abs(at);
        return 1.5 * smoothstep(0.0, 1.4, min(e.x, e.y) + 0.8 * (ra - 0.5)) + 3.4 * wRand(id) * wRand(id) + 1.1 * rb + 0.5 * rc - 0.8 * wSlots(at, id, size, i.px);
    }
    if (skin == 9) { vec3 own = i.own + aside; return 1.6 * sin(uv.x / 3.2 + 5.0 * wNoise(own / 30.0)) * wNoise(own / 18.0) + 0.5 * wNoise(own / 4.0); }
    if (skin == 10) return 0.9 * smoothstep(-0.5, 0.5, sin(uv.x * 2.1)) * wFade(i.px, 2.0) + 1.4 * ra * i.ruin;
    if (skin == 12) return 3.0 * smoothstep(0.25, 0.0, abs(fract(uv.y / 23.0 + 0.4 * ra) - 0.5)) + 2.0 * rb + 0.5 * rc;
    if (skin == 15) return 0.3 * step(0.12, fract(uv.x / 4.0)) * wFade(i.px, 3.0) + 0.8 * ra;
    return 0.5 * ra + 0.25 * rb;
}
// A window, or a hole, looked into: the room behind it, by where the eye's ray meets its walls. `from`: how deep it starts.
vec3 wRoom(vec2 uv, float from, vec3 ray, vec3 size, float paint, float ruin, float px, out float deep, out vec3 glow) {
    vec2 p = uv + ray.xy * (from / ray.z);
    vec2 cell = floor(p / size.xy), f = p - cell * size.xy;
    float back = size.z * (0.6 + 0.9 * wRand(ivec3(cell, 21)));
    vec2 to = vec2(ray.x > 0.0 ? size.x - f.x : f.x, ray.y > 0.0 ? size.y - f.y : f.y) / max(abs(ray.xy), 0.001);
    float t = min(min(to.x, to.y), back / ray.z);
    vec3 q = vec3(f + ray.xy * t, ray.z * t);
    deep = q.z;
    vec3 wall = mix(vec3(0.20, 0.19, 0.17), wPaint(int(paint)) * 0.6, 0.3) * (0.6 + 0.6 * wRand(ivec3(cell, 23)));
    vec3 c;
    if (t == to.y) c = ray.y > 0.0 ? wall * 0.55 : wall * 0.9 * (0.7 + 0.5 * step(0.5, fract(q.x / 3.0)));                          // the ceiling, the floor
    else if (t == to.x) c = wall * 0.7 * (0.75 + 0.35 * step(0.18, fract(q.z / 5.0)));
    else c = wall * (0.55 + 0.4 * step(0.3, wRand(ivec3(floor(q.xy / vec2(3.0, 2.6)), int(cell.x) * 7 + int(cell.y)))));                 // the back, with cupboards of something
    c = mix(c, vec3(0.16, 0.06, 0.025), smoothstep(0.35, 0.65, wNoise(vec3(p / 7.0, q.z / 7.0)) + 0.35 * (ruin - 0.4)));
    float fallen = smoothstep(0.0, 1.5, wNoise(vec3(p.x / 4.0, float(cell.y), q.z / 4.0)) * 5.0 * ruin - q.y);                           // rubble on its floor
    c = mix(c, vec3(0.13, 0.10, 0.075), fallen);
    glow = vec3(0.0);
    float lamp = wRand(ivec3(cell, 29));
    if (lamp < 0.05 * (1.0 - ruin)) glow = mix(vec3(1.0, 0.45, 0.12), vec3(0.9, 0.08, 0.04), step(0.025, lamp)) * wall * 2.2 / (1.0 + 0.10 * dot(q - vec3(size.xy * vec2(0.5, 0.9), back * 0.5), q - vec3(size.xy * vec2(0.5, 0.9), back * 0.5)));
    return c;
}
Wreck wreckSkin(WreckIn i) {
    Wreck o;
    o.gone = false, o.glow = vec3(0.0), o.shine = 0.0, o.rough = 0.8, o.shut = 1.0, o.through = vec3(0.0), o.glass = 0.0;
    float jag = i.skin == 5 ? 0.5 : i.skin == 9 ? 0.0 : 7.0 * wFine(wNoise(i.own / 6.0), 6.0) + 9.0 * wFine(wNoise(i.own / 17.0), 17.0);
    if (i.torn < jag) { o.gone = true; o.albedo = vec3(0.0), o.normal = i.normal; return o; }
    bool within = dot(i.normal, i.eye) < 0.0;
    vec3 n = within ? -i.normal : i.normal;
    float e = wEaten(i.own, i.torn, i.ruin), edge = exp(-(i.torn - jag) / 2.2);   // edge: at a tear's lip
    int skin = i.skin;
    if (skin == 11 && !within && i.torn > 1.0 && i.torn < 900.5) skin = 2;   // an engine's bell, from outside
    vec3 ray = vec3(dot(-i.eye, i.t), dot(-i.eye, i.b), max(dot(i.eye, n), 0.04));       // into it: along uv, and in
    vec3 paint = wPaint(int(i.paint)), rust = wRust(i.own, i.px);
    float own = fract(i.paint);
    bool plated = skin == 0 || skin == 1 || skin == 10 || skin == 15 || skin == 12 || skin == 7;
    float rusty = 0.0, sunk = 0.0;

    // ---- what is eaten through ----
    bool frames = false;
    if (skin == 3) {
        float d = wLattice(i.uv, 24.0, 1.5 + 0.35 * i.px);
        if (d > 0.0) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
        skin = 2;
    } else if (skin == 13) {
        vec2 id, g = wHexCell(i.uv, 34.0, id);
        float d = wHexEdge(g, 34.0);
        if (wRand(ivec3(id, int(i.paint * 97.0))) < 0.06 + i.ruin * 0.66 + 0.25 * (wNoise(i.own / 120.0) - 0.5) ) {
            // (its rim stays for a moment, on the side the eye sees into)
            vec2 id2, g2 = wHexCell(i.uv + ray.xy / ray.z * 2.6, 34.0, id2);
            if (id2 == id || wRand(ivec3(id2, int(i.paint * 97.0))) < 0.06 + i.ruin * 0.66 + 0.25 * (wNoise(i.own / 120.0) - 0.5)) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
            o.albedo = rust * 0.6, o.normal = n, o.shut = 0.6;
            return o;
        }
        float seam = 1.0 - smoothstep(0.5, 1.1 + i.px, d);
        o.albedo = mix(paint * (0.65 + 0.7 * wRand(ivec3(id, 4))), rust, smoothstep(0.42, 0.62, wFbm(i.own / 40.0) + 0.35 * (i.ruin - 0.3) + 0.25 * seam));
        o.albedo *= 1.0 - 0.8 * seam;
        vec2 slope = normalize(g + 0.001) * smoothstep(5.0, 1.0, d) * 0.55;
        o.normal = normalize(n + i.t * slope.x + i.b * slope.y + (within ? 0.0 : 1.0) * (i.t * (wRand(ivec3(id, 6)) - 0.5) + i.b * (wRand(ivec3(id, 7)) - 0.5)) * 0.10);
        o.rough = 0.45, o.shine = 0.12, o.shut = within ? 0.45 : 1.0;
        return o;
    } else if (skin == 9) {
        if (e > -0.045 + 0.05 * smoothstep(0.0, 40.0, i.torn)) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
    } else if (skin == 14) {
        if (e > 0.0 || wRand(ivec3(floor(i.uv / 16.0), 3)) < i.ruin * 0.5) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
    } else if (skin == 5) {
        if (e > 0.06) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
    } else if (skin == 15) {
        if (e > 0.03) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
    } else if (plated && e > 0.0) {
        // The skin has a thickness: is the eye's ray still in its cut edge?
        vec3 in_ = i.ownT * ray.x + i.ownB * ray.y;
        if (!within && wEaten(i.own + in_ * (1.6 / ray.z), i.torn, i.ruin) < 0.0) {
            o.albedo = rust * vec3(1.25, 1.0, 0.85) * 0.75, o.normal = n, o.shut = 0.75;
            return o;
        }
        // Frames and stringers, 7 m of them, and the ray goes in among them.
        float hit = -1.0, face = 0.0;
        vec2 bars = skin == 10 ? vec2(9.0, 40.0) : skin == 12 ? vec2(70.0, 11.0) : vec2(17.0, 13.0), at = i.uv;
        for (int k = 0; k < 8; ++k) {
            float d = 1.0 + 0.85 * float(k);
            at = i.uv + ray.xy * (d / ray.z);
            vec2 m = abs(fract(at / bars) - 0.5) * bars;
            float w = k == 0 || k == 7 ? 1.25 : 0.42;
            w += 0.4 * i.px;
            bool there = wRand(ivec3(floor(at / bars), int(i.paint * 31.0))) > i.ruin * 0.45;    // (some of them have gone as well)
            if (there && m.x < w) { hit = d, face = k == 0 ? 0.0 : sign(ray.x); break; }
            if (there && k < 5 && m.y < w * 0.8) { hit = d, face = k == 0 ? 0.0 : 2.0 * sign(ray.y); break; }
        }
        if (hit > 0.0) {
            o.albedo = mix(rust, vec3(0.05, 0.035, 0.03), 0.35) * (0.7 + 0.5 * wNoise(vec3(at / 2.0, hit)));
            if (skin == 12 || skin == 7) o.albedo = mix(o.albedo, paint * 0.8 + 0.04, 0.7);
            o.normal = normalize(n + (abs(face) > 1.5 ? i.b * -sign(face) : i.t * -face) * 1.6);
            o.shut = within ? 0.45 : mix(0.8, 0.4, hit / 7.0);
            return o;
        }
        if (e > 0.03 || within) { o.gone = true; o.albedo = vec3(0.0), o.normal = n; return o; }
        float deep;
        vec3 lamp;
        o.albedo = wRoom(i.uv, 7.0, ray, vec3(17.0, 13.0, 26.0), i.paint, i.ruin, i.px, deep, lamp) * 0.75;
        o.glow = lamp;
        o.normal = n, o.shut = 0.42 * exp(-deep / 16.0);
        return o;
    }

    // ---- glass ----
    float window = 0.0;
    vec2 pane = vec2(0.0), inPane = vec2(0.0);
    if (skin == 4) {
        vec2 q = i.uv / vec2(9.0, 7.0);
        pane = floor(q), inPane = (fract(q) - 0.5) * vec2(9.0, 7.0);
        window = step(max(abs(inPane.x) - 3.95, abs(inPane.y) - 2.95), 0.0);
        if (window < 0.5) skin = 2;
    } else if (skin == 1 && !within) {
        float row = floor(i.uv.y / 26.0);                              // (uv.y runs along: rows of ports, in bands with plate between)
        vec2 q = i.uv.yx / vec2(7.0, 13.0);
        pane = floor(q), inPane = (fract(q) - 0.5) * vec2(7.0, 13.0);
        window = wRand(ivec3(pane.y, int(i.paint * 13.0), 2)) > 0.30 && wRand(ivec3(floor(pane.x / 9.0), pane.y, 8)) > 0.25 ? 1.0 : 0.0;
        window *= smoothstep(0.35 * i.px + 0.05, 0.0, max(abs(inPane.x) - 2.3, abs(inPane.y) - 2.0)) * wFade(i.px, 9.0);
    }
    float state = wRand(ivec3(pane, int(i.paint * 97.0)));             // whole, or cracked, or out
    float out_ = skin == 4 ? i.ruin * 0.8 : i.ruin * 0.95;

    // ---- the surface itself ----
    WreckRough rough = wRough(skin, i);
    float h0 = wBump(skin, i, rough, i.uv, vec3(0.0)), step_ = max(0.35, i.px * 0.7);
    float hu = wBump(skin, i, rough, i.uv + vec2(step_, 0.0), i.ownT * step_), hv = wBump(skin, i, rough, i.uv + vec2(0.0, step_), i.ownB * step_);
    vec2 slope = clamp(vec2(hu - h0, hv - h0) / step_, -1.6, 1.6);
    if (within) slope = -slope;
    o.normal = normalize(n - i.t * slope.x - i.b * slope.y);
    float large = wSoftFbm(i.own / 60.0), fine = wSoft(i.own / 3.3);
    vec3 down = vec3(i.at.xz / 4.5, i.at.y / 70.0);
    float streak = wSoft(down) * 0.6 + wSoft(down * vec3(2.7, 2.7, 1.6) + 7.0) * 0.4, steep = 1.0 - abs(n.y);
    if (skin == 0 || skin == 1 || skin == 2 || skin == 15 || skin == 10) {
        vec3 base = skin == 10 ? wCargo(int(i.paint)) : skin == 2 ? vec3(0.13, 0.125, 0.12) : skin == 15 ? vec3(0.15, 0.14, 0.125) : paint;
        if (skin == 0 || skin == 1) {
            vec2 a = i.uv / vec2(46.0, 21.0);
            a.x += 0.5 * mod(floor(a.y), 2.0);
            float r = wRand(ivec3(floor(a), 5));
            base *= 0.62 + 0.55 * r + 0.25 * own;
            if (r > 0.93) base = mix(base, vec3(0.44, 0.40, 0.33), 0.6);          // a plate from some other ship
            float band = fract(i.uv.y / 310.0 + own);
            if (own > 0.45 && band < 0.055) base = mix(vec3(0.42, 0.10, 0.04), vec3(0.50, 0.44, 0.30), step(0.5, fract(own * 7.0)));   // what is left of its marks
        }
        base *= 0.8 + 0.4 * large;
        rusty = smoothstep(-0.10, -0.005, e) + smoothstep(0.50, 0.72, large + 0.42 * (i.ruin - 0.25)) + smoothstep(0.62 - 0.22 * i.ruin, 0.86 - 0.2 * i.ruin, streak) * steep * 0.85 + 0.5 * edge;
        rusty = clamp(rusty + 0.18 * (fine - 0.5), 0.0, 1.0) * (skin == 2 ? 0.8 : 1.0);
        o.albedo = mix(base, rust, rusty);
        o.albedo *= 1.0 - 0.35 * smoothstep(0.5, 0.8, wSoft(down * 1.7 + 40.0)) * steep;       // soot and wash
        o.rough = mix(0.42, 0.95, rusty), o.shine = mix(0.10, 0.015, rusty);
        if (within) {
            vec2 m = abs(fract(i.uv / vec2(17.0, 13.0)) - 0.5) * vec2(17.0, 13.0);
            float rib = smoothstep(1.5, 1.1, min(m.x, m.y)) * wFade(i.px, 8.0);
            o.albedo = mix(rust * 0.55, vec3(0.07, 0.065, 0.06), 0.4) * (0.7 + 0.7 * rib);
            o.shine = 0.0, o.rough = 1.0;
        }
        sunk = clamp(0.5 - h0 * 0.35, 0.0, 0.5) * (skin <= 1 ? 1.0 : 0.0);
        o.albedo *= 1.0 - 0.55 * sunk;
    } else if (skin == 5) {
        float crack = 1.0 - smoothstep(0.0, 0.028 + 0.004 * i.px, abs(wNoise(i.own / 34.0) - 0.5)), pore = smoothstep(0.62, 0.8, wSoft(i.own / 4.0)) * wFade(i.px, 3.0);
        o.albedo = mix(vec3(0.56, 0.49, 0.36), vec3(0.30, 0.22, 0.13), smoothstep(0.35, 0.7, large + 0.25 * (i.ruin - 0.4)));
        o.albedo *= clamp(paint / vec3(0.62, 0.56, 0.44), 0.35, 1.5);
        o.albedo *= (1.0 - 0.62 * crack) * (1.0 - 0.45 * pore) * (0.75 + 0.45 * fine) * (0.8 + 0.3 * streak);
        o.albedo = mix(o.albedo, vec3(0.10, 0.085, 0.05), smoothstep(-0.06, 0.05, e) * 0.8);
        o.albedo *= 1.0 - 0.75 * exp(-max(i.torn, 0.0) / 9.0);
        o.shut = within ? 0.35 : 1.0 - 0.4 * exp(-max(i.torn, 0.0) / 14.0);
        o.rough = 0.7, o.shine = 0.03;
    } else if (skin == 6) {
        // Crystal: planes within planes; where it is broken, the cells it is grown of.
        float f = pow(1.0 - max(dot(o.normal, i.eye), 0.0), 3.0);
        float broken = smoothstep(-0.02, 0.0, e + 0.02 * (fine - 0.5));
        vec3 in_ = i.own + (i.ownT * ray.x + i.ownB * ray.y) * (26.0 / ray.z);
        float planes = abs(fract(dot(in_, vec3(0.013, 0.021, 0.009)) + 0.4 * wSoft(in_ / 80.0)) - 0.5), veil = wSoftFbm(in_ / 33.0);
        vec3 deep = mix(vec3(0.05, 0.16, 0.20), vec3(0.22, 0.17, 0.36), smoothstep(0.35, 0.65, wSoft(i.own / 210.0)));
        o.albedo = mix(deep, vec3(0.55, 0.68, 0.72), 0.25 + 0.4 * smoothstep(0.42, 0.5, planes) * veil) * (0.55 + 0.6 * own);
        o.glow = deep * (0.9 - 0.8 * i.ruin) * (0.25 + 1.6 * pow(veil, 3.0));
        o.normal = normalize(mix(o.normal, i.normal * (within ? -1.0 : 1.0), 0.75));
        o.rough = 0.16, o.shine = 0.10 + 0.6 * f;
        if (broken > 0.5) {
            vec2 id, g = wHexCell(i.uv, 15.0, id);
            float d = wHexEdge(g, 15.0), deepness = 4.0 + 22.0 * wRand(ivec3(id, 3));
            vec2 id2, g2 = wHexCell(i.uv + ray.xy * (deepness / ray.z), 15.0, id2);
            bool wall = id2 != id;
            float lip = 1.0 - smoothstep(0.8, 1.2 + i.px, d);
            vec3 cellc = mix(vec3(0.10, 0.19, 0.22), vec3(0.32, 0.40, 0.42), wRand(ivec3(id, 5)));
            o.albedo = mix(cellc * (wall ? 0.55 : 0.28), vec3(0.50, 0.58, 0.58), lip);
            o.glow = deep * (1.0 - i.ruin) * (wall ? 0.35 : 1.5) * (1.0 - lip) * wRand(ivec3(id, 8));
            o.shut = mix(wall ? 0.6 : 0.35, 1.0, lip), o.shine = 0.05 * lip, o.rough = 0.6;
        }
        o.albedo = mix(o.albedo, vec3(0.26, 0.21, 0.15), smoothstep(0.52, 0.72, large + 0.3 * (i.ruin - 0.4)) * 0.75);
    } else if (skin == 7) {
        float s = i.uv.y / 34.0 + 0.35 * sin(i.uv.x / 38.0) + 0.3 * wSoft(vec3(i.uv / 40.0, 2.0));
        if (within) {
            float c = 0.5 + 0.5 * dot(o.normal, i.eye) + 0.5 * wSoft(i.own / 60.0);
            o.albedo = 0.32 * (0.55 + 0.45 * cos(6.2831853 * (c * 1.4 + vec3(0.0, 0.33, 0.67)))) + 0.12;
            o.shine = 0.16, o.rough = 0.35, o.shut = 0.5;
        } else {
            vec3 horn = mix(vec3(0.075, 0.05, 0.035), vec3(0.34, 0.23, 0.13), smoothstep(0.1, 0.95, fract(s)) * (0.5 + 0.7 * large));
            horn = mix(horn, vec3(0.44, 0.37, 0.27), smoothstep(0.86, 0.97, fract(s)) * 0.7);
            o.albedo = horn * (0.7 + 0.5 * wSoft(vec3(i.uv.x / 3.5, s, 0.0)));
            o.albedo = mix(o.albedo, vec3(0.36, 0.33, 0.27), smoothstep(0.52, 0.75, large + 0.35 * (i.ruin - 0.4)) * 0.7);
            o.albedo *= 0.45 + 0.55 * smoothstep(0.0, 0.16, fract(s));
            o.shine = 0.07, o.rough = 0.4;
        }
        o.albedo = mix(o.albedo, vec3(0.42, 0.36, 0.28) * 0.7, smoothstep(-0.04, 0.0, e) * 0.7);
    } else if (skin == 8) {
        ivec3 id;
        vec2 size, at = wSlab(i.uv, id, size), ed = 0.5 * size - abs(at);
        float r = wRand(id + 1), joint = 1.0 - smoothstep(0.4, 1.0 + 0.6 * i.px, min(ed.x, ed.y)), slot = wSlots(at, id, size, i.px);
        o.albedo = paint * (0.78 + 0.24 * r) * (0.42 + 0.95 * large + 0.25 * fine) * (1.0 - 0.72 * slot);
        o.albedo = mix(o.albedo, vec3(0.13, 0.12, 0.10), smoothstep(0.5, 0.8, streak) * steep * 0.6);
        if (wRand(id + 6) < i.ruin * 0.11 && min(ed.x, ed.y) > 0.8) {          // a block fallen out: the hole, with its sides
            vec2 to = ((0.5 * size - 0.8) * vec2(ray.x > 0.0 ? 1.0 : -1.0, ray.y > 0.0 ? 1.0 : -1.0) - at) / ray.xy;
            float t = min(min(to.x, to.y), 10.0 / ray.z), d = t * ray.z;
            o.albedo *= 0.75;
            o.normal = t == to.x ? i.t * -sign(ray.x) : t == to.y ? i.b * -sign(ray.y) : n;
            o.shut = 0.75 * exp(-d / 7.0);
        } else o.albedo *= 1.0 - 0.45 * joint;
        // signs cut into some of them, and in a few there is light yet
        if (r > 0.86) {
            vec2 g = at / size, k = floor(g * vec2(12.0, 7.0));
            float sign_ = step(0.55, wRand(ivec3(k, int(r * 9999.0)))) * step(max(abs(k.x + 0.5), abs(k.y + 0.5) * 1.6), 4.2) * wFade(i.px, 4.0);
            o.albedo *= 1.0 - 0.55 * sign_, o.glow += vec3(1.0, 0.50, 0.12) * sign_ * step(0.988, r) * max(0.7 - i.ruin, 0.0);
        }
        o.rough = 0.95, o.shine = 0.01;
    } else if (skin == 9) {
        o.albedo = mix(vec3(0.60, 0.47, 0.24), vec3(0.40, 0.38, 0.36), smoothstep(0.35, 0.7, large + 0.3 * (i.ruin - 0.3)));
        vec2 f = abs(fract(i.uv / 27.0) - 0.5) * 27.0;
        float seam = smoothstep(0.7 + i.px * 0.4, 0.2, 13.5 - max(f.x, f.y));
        o.albedo *= 1.0 - 0.5 * seam;
        o.through = vec3(0.65, 0.42, 0.18) * (1.0 - 0.7 * seam) * (0.6 + 0.6 * large);
        o.shine = 0.32 * (1.0 - 0.6 * i.ruin), o.rough = 0.25;
    } else if (skin == 11) {
        float rings = 0.5 + 0.5 * sin(i.uv.y * 1.1), heat = max(1.0 - i.ruin * 1.15, 0.0);
        o.albedo = mix(vec3(0.05, 0.045, 0.045), rust * 0.6, smoothstep(0.35, 0.65, large)) * (0.6 + 0.6 * rings);
        float veins = smoothstep(0.58, 0.80, wSoftFbm(i.own / 14.0) + 0.15 * rings);
        o.glow = (vec3(0.10, 0.75, 1.0) * 0.8 + vec3(0.35, 0.9, 0.5) * veins * 1.8) * heat * (0.18 + 0.9 * veins);
        o.rough = 0.8, o.shut = 0.6;
    } else if (skin == 12) {
        float c = max(dot(o.normal, i.eye), 0.0) * 0.9 + 0.35 * wSoft(i.own / 90.0);
        vec3 film_ = 0.5 + 0.5 * cos(6.2831853 * (c * 1.1 + vec3(0.02, 0.30, 0.55)));
        o.albedo = mix(paint, paint * 0.6 + film_ * vec3(0.16, 0.20, 0.24), 0.65 * (1.0 - 0.6 * i.ruin)) * (0.75 + 0.45 * large);
        o.albedo = mix(o.albedo, vec3(0.30, 0.27, 0.22), smoothstep(0.50, 0.74, large + 0.35 * (i.ruin - 0.3)) * 0.75);   // it goes to chalk
        o.albedo = mix(o.albedo, vec3(0.05, 0.05, 0.045), smoothstep(-0.05, 0.0, e) * 0.7);
        float vein = 1.0 - smoothstep(0.0, 0.02, abs(wNoise(i.own / 44.0) - 0.5));
        o.glow = vec3(0.12, 0.85, 0.60) * vein * max(0.45 - i.ruin, 0.0) * 0.6;
        o.shine = 0.10 * (1.0 - 0.7 * i.ruin), o.rough = 0.35, o.shut = within ? 0.4 : 1.0;
    } else if (skin == 14) {
        vec2 f = abs(fract(i.uv / 4.0) - 0.5);
        float line = smoothstep(0.44, 0.49, max(f.x, f.y)) * wFade(i.px, 2.5);
        o.albedo = mix(vec3(0.02, 0.035, 0.09) * (0.6 + 0.9 * wRand(ivec3(floor(i.uv / 4.0), 2))), vec3(0.30, 0.30, 0.30), line);
        o.shine = 0.25, o.rough = 0.12;
    }
    if (skin == 4 && window > 0.5 || skin == 1 && window > 0.0) {
        float deep;
        vec3 lamp, room = wRoom(skin == 4 ? i.uv : i.uv.yx, 0.4, skin == 4 ? ray : vec3(ray.yx, ray.z), skin == 4 ? vec3(36.0, 28.0, 60.0) : vec3(14.0, 13.0, 18.0), i.paint, i.ruin, i.px, deep, lamp);
        vec3 c = room * 0.55 * exp(-deep / 14.0), g = lamp;
        float shine = 0.0, dirt = 0.0;
        if (state >= out_) {
            float f = 1.0 - max(dot(n, i.eye), 0.0);
            shine = 0.08 + 0.80 * f * f * f * f;
            dirt = smoothstep(0.42, 0.75, wSoftFbm(i.own / 5.0) + 0.3 * i.ruin + 0.25 * smoothstep(1.0, 3.0, abs(inPane.y)) - 0.12) * 0.75;
            if (state < out_ + 0.28) {                                    // starred, from where it was struck
                vec2 s = inPane - (vec2(wRand(ivec3(pane, 41)), wRand(ivec3(pane, 43))) - 0.5) * 3.0;
                float a = atan(s.y, s.x) * 11.0 / 6.2831853, r = length(s);
                float ray_ = abs(fract(a + 0.35 * wSoft(vec3(s, 3.0))) - 0.5) * r * 0.57, arc = abs(fract(r * 0.8 + 0.3 * sin(a * 3.0)) - 0.5);
                float crack = max(1.0 - smoothstep(0.02, 0.07 + 0.3 * i.px, ray_), 0.6 * (1.0 - smoothstep(0.02, 0.06 + 0.3 * i.px, arc)) * step(r, 2.6)) * wFade(i.px, 1.6);
                c = mix(c, vec3(0.5, 0.55, 0.56), crack * 0.7), shine *= 1.0 - 0.6 * crack;
                if (wRand(ivec3(floor(a), pane)) < 0.28) shine = 0.0, dirt = 0.0;   // a piece of it out
            }
        } else {                                                                     // out: teeth of it in the frame
            float tooth = max(abs(inPane.x) / (skin == 4 ? 3.95 : 2.3), abs(inPane.y) / (skin == 4 ? 2.95 : 2.0)) + 0.22 * wSoft(vec3(inPane * 2.1, state * 50.0));
            if (tooth > 1.04) shine = 0.25, c += 0.05;
            else if (skin == 4) { o.gone = true; return o; }
        }
        c = mix(c, vec3(0.20, 0.17, 0.12), dirt);
        shine *= 1.0 - dirt;
        o.albedo = mix(o.albedo, c, window), o.glow = mix(o.glow, g * (1.0 - dirt), window);
        o.normal = normalize(mix(o.normal, n + (vec3(wRand(ivec3(pane, 51)), wRand(ivec3(pane, 52)), wRand(ivec3(pane, 53))) - 0.5) * 0.05, window));
        o.shine = mix(o.shine, shine, window), o.rough = mix(o.rough, 0.04, window), o.glass = window * step(out_, state) * (1.0 - dirt);
    }
    if (within && o.shut > 0.5) o.shut = 0.5;

    if (i.px < 0.6) o.albedo *= mix(1.0, 0.72 + 0.36 * wSoft(i.own / 0.75) + 0.22 * wSoft(i.own / 0.23), (1.0 - o.glass) * wFade(i.px, 0.8));   // its grain, near by

    // ---- what the place puts on it ----
    // Sand and dust on what faces up, and a skirt of rust and dirt from the ground up.
    float up = o.normal.y, dusty = smoothstep(0.45, 0.85, up + 0.4 * (wSoft(i.own / 12.0) - 0.5)) * (0.35 + 0.5 * i.ruin) * (1.0 - o.glass);
    float ragged = 0.35 + 1.1 * wSoft(vec3(i.at.xz / 24.0, 3.0)) + 0.35 * wSoft(vec3(i.at.xz / 5.0, i.at.y / 9.0));
    vec3 sand = vec3(0.34, 0.255, 0.165);
    if (!i.shore) {
        float skirt = exp(-max(i.foot, 0.0) / (24.0 * ragged)), low = exp(-max(i.foot, 0.0) / (8.0 * ragged));
        vec3 crust = skin == 5 || skin == 6 || skin == 7 || skin == 8 ? vec3(0.17, 0.125, 0.08) : rust * 0.85;
        o.albedo = mix(o.albedo, crust, clamp(skirt * 1.05, 0.0, 0.88));
        o.albedo = mix(o.albedo, sand * (0.6 + 0.4 * fine), clamp(low * 1.25 + dusty * 0.9, 0.0, 0.93));
        o.shine *= 1.0 - clamp(skirt + dusty, 0.0, 1.0);
        o.shut *= 1.0 - 0.35 * low;
    } else {
        float line = 1.0 - smoothstep(12.0, 26.0, i.foot * (0.6 + 0.8 * ragged)), salt = smoothstep(10.0, 20.0, i.foot) * (1.0 - smoothstep(24.0, 44.0, i.foot * (0.6 + 0.6 * ragged)));
        o.albedo = mix(o.albedo, mix(vec3(0.035, 0.05, 0.035), rust * 0.4, smoothstep(0.4, 0.7, fine)), line * 0.85);
        o.albedo = mix(o.albedo, vec3(0.42, 0.41, 0.38), salt * smoothstep(0.45, 0.65, wSoft(i.own / 6.0)) * 0.5);
        o.albedo = mix(o.albedo, sand * 0.7, dusty * 0.5);
        o.glow += vec3(0.02, 0.35, 1.0) * line * smoothstep(0.70, 0.85, wSoft(i.own / 3.0)) * 0.25 * wFade(i.px, 3.0);
    }
    return o;
}
)";

}  // namespace mc
