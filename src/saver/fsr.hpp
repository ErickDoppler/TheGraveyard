// The world drawn small, brought up to the screen's size: AMD FidelityFX Super Resolution 1, its edge-adaptive upsampling (EASU) and its robust
// contrast-adaptive sharpening (RCAS), after ffx_fsr1.h. The second lays the small picture's depth down as well, so that what is drawn afterwards
// at the whole size (one's own aeroplane) is hidden by the world where it should be.
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the
// "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish,
// distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the
// following conditions: The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
// Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
// MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
// CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
// SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
#pragma once

namespace graveyard::glsl {

inline constexpr const char* kEasuFrag = R"(
uniform sampler2D uFar;     // the small picture, as the eye is to see it
uniform vec2 uToSmall;      // small size over full size
out vec4 fragColour;
ivec2 last;
vec3 at(ivec2 p) { return texelFetch(uFar, clamp(p, ivec2(0), last), 0).rgb; }
float luma(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }

void shape(inout vec2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
    //   a
    // b c d
    //   e
    float lenX = max(abs(d - c), abs(c - b)), dirX = d - b;
    dir.x += dirX * w;
    lenX = clamp(abs(dirX) / max(lenX, 1e-5), 0.0, 1.0);
    len += lenX * lenX * w;
    float lenY = max(abs(e - c), abs(c - a)), dirY = e - a;
    dir.y += dirY * w;
    lenY = clamp(abs(dirY) / max(lenY, 1e-5), 0.0, 1.0);
    len += lenY * lenY * w;
}

void tap(inout vec3 sum, inout float weight, vec2 off, vec2 dir, vec2 len, float lob, float clip, vec3 c) {
    vec2 v = vec2(dot(off, dir), dot(off, vec2(-dir.y, dir.x))) * len;
    float d2 = min(dot(v, v), clip);
    float wB = 0.4 * d2 - 1.0, wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = 1.5625 * wB - 0.5625;
    float w = wB * wA;
    sum += c * w;
    weight += w;
}

void main() {
    last = textureSize(uFar, 0) - 1;
    vec2 pp = gl_FragCoord.xy * uToSmall - 0.5;
    vec2 fp = floor(pp);
    pp -= fp;
    ivec2 o = ivec2(fp);
    //   b c
    // e f g h
    // i j k l
    //   n o
    vec3 cb = at(o + ivec2(0, -1)), cc = at(o + ivec2(1, -1));
    vec3 ce = at(o + ivec2(-1, 0)), cf = at(o), cg = at(o + ivec2(1, 0)), ch = at(o + ivec2(2, 0));
    vec3 ci = at(o + ivec2(-1, 1)), cj = at(o + ivec2(0, 1)), ck = at(o + ivec2(1, 1)), cl = at(o + ivec2(2, 1));
    vec3 cn = at(o + ivec2(0, 2)), co = at(o + ivec2(1, 2));
    float bL = luma(cb), cL = luma(cc), eL = luma(ce), fL = luma(cf), gL = luma(cg), hL = luma(ch);
    float iL = luma(ci), jL = luma(cj), kL = luma(ck), lL = luma(cl), nL = luma(cn), oL = luma(co);
    vec2 dir = vec2(0.0);
    float len = 0.0;
    shape(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    shape(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    shape(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    shape(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    float dirR = dot(dir, dir);
    dir = dirR < 1.0 / 32768.0 ? vec2(1.0, 0.0) : dir * inversesqrt(dirR);
    len *= 0.5;
    len *= len;
    float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clip = 1.0 / lob;
    vec3 lo = min(min(cf, cg), min(cj, ck)), hi = max(max(cf, cg), max(cj, ck));
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    tap(sum, weight, vec2(0.0, -1.0) - pp, dir, len2, lob, clip, cb);
    tap(sum, weight, vec2(1.0, -1.0) - pp, dir, len2, lob, clip, cc);
    tap(sum, weight, vec2(-1.0, 1.0) - pp, dir, len2, lob, clip, ci);
    tap(sum, weight, vec2(0.0, 1.0) - pp, dir, len2, lob, clip, cj);
    tap(sum, weight, vec2(0.0, 0.0) - pp, dir, len2, lob, clip, cf);
    tap(sum, weight, vec2(-1.0, 0.0) - pp, dir, len2, lob, clip, ce);
    tap(sum, weight, vec2(1.0, 1.0) - pp, dir, len2, lob, clip, ck);
    tap(sum, weight, vec2(2.0, 1.0) - pp, dir, len2, lob, clip, cl);
    tap(sum, weight, vec2(2.0, 0.0) - pp, dir, len2, lob, clip, ch);
    tap(sum, weight, vec2(1.0, 0.0) - pp, dir, len2, lob, clip, cg);
    tap(sum, weight, vec2(1.0, 2.0) - pp, dir, len2, lob, clip, co);
    tap(sum, weight, vec2(0.0, 2.0) - pp, dir, len2, lob, clip, cn);
    fragColour = vec4(clamp(sum / weight, lo, hi), 1.0);
}
)";

inline constexpr const char* kRcasFrag = R"(
uniform sampler2D uUp, uDepth;   // what the upsampling made; the small picture's depth
uniform vec2 uToSmall;
out vec4 fragColour;
vec3 up(ivec2 p) { return texelFetch(uUp, clamp(p, ivec2(0), textureSize(uUp, 0) - 1), 0).rgb; }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec3 e = up(p), b = up(p + ivec2(0, -1)), d = up(p + ivec2(-1, 0)), f = up(p + ivec2(1, 0)), h = up(p + ivec2(0, 1));
    vec3 lo = min(min(b, d), min(f, h)), hi = max(max(b, d), max(f, h));
    vec3 hitMin = min(lo, e) / max(4.0 * hi, vec3(1e-5));
    vec3 hitMax = (1.0 - max(hi, e)) / min(4.0 * lo - 4.0, vec3(-1e-5));
    vec3 lobes = max(-hitMin, hitMax);
    float lobe = max(-(0.25 - 1.0 / 16.0), min(max(lobes.r, max(lobes.g, lobes.b)), 0.0)) * 0.8;
    fragColour = vec4(clamp((lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0), 0.0, 1.0), 1.0);
    gl_FragDepth = texelFetch(uDepth, min(ivec2(gl_FragCoord.xy * uToSmall), textureSize(uDepth, 0) - 1), 0).r;
}
)";

}  // namespace graveyard::glsl
