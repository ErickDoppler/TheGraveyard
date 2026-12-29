#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core/log.hpp"

namespace game {
using namespace mc;

bool Ui::start() {
    const char* const vert = "#version 330 core\nlayout(location=0) in vec2 aAt; layout(location=1) in vec2 aUv; layout(location=2) in vec4 aC; layout(location=3) in float aKind;\n"
        "uniform vec2 uSize; out vec2 vUv; out vec4 vC; flat out float vKind;\nvoid main() { vUv = aUv, vC = aC, vKind = aKind; gl_Position = vec4(aAt.x / uSize.x * 2.0 - 1.0, 1.0 - aAt.y / uSize.y * 2.0, 0.0, 1.0); }\n";
    const char* const frag = "#version 330 core\nuniform sampler2D uPage; in vec2 vUv; in vec4 vC; flat in float vKind; out vec4 o;\n"   // 0 full, 1 letters, 2 a picture, above 2 a line: half its width + 3
        "void main() { o = vC; if (vKind == 1.0) o.a *= texture(uPage, vUv).r; else if (vKind == 2.0) o *= texture(uPage, vUv); else if (vKind > 2.0) o.a *= clamp(vKind - 3.0 + 0.5 - abs(vUv.y), 0.0, 1.0); }\n";
    program_ = glCreateProgram();
    for (int k = 0; k < 2; ++k) {
        const GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, k ? &frag : &vert, nullptr), glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, nullptr, log), logMessage("graveyard: menu: %s", log); return false; }
        glAttachShader(program_, s);
    }
    glLinkProgram(program_);
    glGenVertexArrays(1, &array_), glGenBuffers(1, &buffer_), glBindVertexArray(array_), glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    const auto at = [](std::size_t n) { return reinterpret_cast<const void*>(n); };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Point), at(0)), glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Point), at(8)), glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Point), at(16)), glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Point), at(32));
    for (GLuint k = 0; k < 4; ++k) glEnableVertexAttribArray(k);
    glBindVertexArray(0);
    return true;
}
void Ui::begin(int w, int h, const Hands& in, float letters) {
    w_ = static_cast<float>(std::max(w, 1)), h_ = static_cast<float>(std::max(h, 1)), unit_ = std::min(h_ / 1080.0f, w_ / 1440.0f), letters_ = letters;
    hands = in, hands.x /= unit_, hands.y = hands.y / unit_ - (h_ / unit_ - 1080.0f) * 0.5f;
    points_.clear(), runs_.clear(), ++now_;
    if (words_.size() > 500) for (auto it = words_.begin(); it != words_.end();) { if (now_ - it->second.used > 240) glDeleteTextures(1, &it->second.texture), it = words_.erase(it); else ++it; }
}
void Ui::quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec4 ca, Vec4 cb, Vec4 cc, Vec4 cd, Vec4 uv, float kind, unsigned texture) {
    const float up = (h_ / unit_ - 1080.0f) * 0.5f;    // (a picture higher than wide has its margins above and below)
    const auto p = [&](Vec2 q, float u, float v, Vec4 k) { return Point{q.x * unit_, (q.y + up) * unit_, u, v, {k.x, k.y, k.z, k.w}, kind}; };
    if (runs_.empty() || (texture && runs_.back().texture != texture && runs_.back().texture)) runs_.push_back({texture, points_.size(), 0});
    if (texture) runs_.back().texture = texture;
    const Point q[4] = {p(a, uv.x, uv.y, ca), p(b, uv.z, uv.y, cb), p(c, uv.z, uv.w, cc), p(d, uv.x, uv.w, cd)};
    for (const int k : {0, 1, 2, 0, 2, 3}) points_.push_back(q[k]);
    runs_.back().many += 6;
}
void Ui::plate(float x, float y, float w, float h, Vec4 c) { quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c, c, c, c, {}, 0.0f, 0); }
void Ui::fade(float x, float y, float w, float h, Vec4 a, Vec4 b, bool across) { quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, a, across ? b : a, b, across ? a : b, {}, 0.0f, 0); }
void Ui::line(Vec2 a, Vec2 b, float thick, Vec4 c) {
    Vec2 d{b.x - a.x, b.y - a.y};
    const float l = std::hypot(d.x, d.y);
    if (l < 1e-4f) return;
    const float half = std::max(thick * unit_ * 0.5f, 0.5f), out = (half + 1.0f) / unit_;
    const Vec2 n{-d.y / l * out, d.x / l * out};
    quad({a.x + n.x, a.y + n.y}, {b.x + n.x, b.y + n.y}, {b.x - n.x, b.y - n.y}, {a.x - n.x, a.y - n.y}, c, c, c, c, {0.0f, -(half + 1.0f), 0.0f, half + 1.0f}, 3.0f + half, 0);
}
void Ui::frame(float x, float y, float w, float h, float t, Vec4 c) { plate(x, y, w, t, c), plate(x, y + h - t, w, t, c), plate(x, y + t, t, h - 2.0f * t, c), plate(x + w - t, y + t, t, h - 2.0f * t, c); }
void Ui::tri(Vec2 a, Vec2 b, Vec2 c, Vec4 k) { quad(a, b, c, c, k, k, k, k, {}, 0.0f, 0), line(a, b, 0.5f, k), line(b, c, 0.5f, k), line(c, a, 0.5f, k); }
void Ui::wedge(Vec2 a, Vec2 b, Vec2 c, Vec4 k) { quad(a, b, c, c, k, k, k, k, {}, 0.0f, 0); }
void Ui::ring(Vec2 at, float r, float thick, Vec4 c, float from, float to) {
    const int n = std::clamp(static_cast<int>(std::abs(to - from) * std::sqrt(r) * 1.6f), 4, 160);
    for (int k = 0; k < n; ++k) { const float a = lerp(from, to, static_cast<float>(k) / static_cast<float>(n)), b = lerp(from, to, static_cast<float>(k + 1) / static_cast<float>(n)); line({at.x + std::sin(a) * r, at.y - std::cos(a) * r}, {at.x + std::sin(b) * r, at.y - std::cos(b) * r}, thick, c); }
}
void Ui::disc(Vec2 at, float r, Vec4 c) { const int n = std::clamp(static_cast<int>(8.0f * std::sqrt(r)), 12, 96); for (int k = 0; k < n; ++k) { const float a = kTau * static_cast<float>(k) / static_cast<float>(n), b = kTau * static_cast<float>(k + 1) / static_cast<float>(n); const Vec2 p{at.x + std::sin(a) * r, at.y - std::cos(a) * r}, q{at.x + std::sin(b) * r, at.y - std::cos(b) * r}; quad(at, p, q, q, c, c, c, c, {}, 0.0f, 0); } }
void Ui::image(unsigned t, float x, float y, float w, float h, Vec4 part, Vec4 c) { runs_.push_back({t, points_.size(), 0}), quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c, c, c, c, {part.x, part.y, part.x + part.z, part.y + part.w}, 2.0f, t); }

const Ui::Word& Ui::word(int px, const std::string& s, Face face, int apart) {
    std::string key = s;
    key += '\1', key += std::to_string(px * 4 + face), key += ' ', key += std::to_string(apart);
    Word& o = words_[key];
    o.used = now_;
    if (o.texture || s.empty()) return o;
    std::wstring t(s.size() + 1, L'\0');
    t.resize(static_cast<std::size_t>(std::max(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), t.data(), static_cast<int>(t.size())), 0)));
    constexpr const wchar_t* kFaces[] = {L"Bahnschrift SemiLight SemiConden", L"Bahnschrift SemiBold SemiConden", L"Bahnschrift SemiBold Condensed", L"Consolas"};
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-px, 0, 0, 0, face == Text || face == Mono ? FW_NORMAL : FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, kFaces[face]);
    HGDIOBJ was = SelectObject(dc, font);
    SetTextCharacterExtra(dc, apart);
    SIZE size{};
    GetTextExtentPoint32W(dc, t.c_str(), static_cast<int>(t.size()), &size);
    const int w = std::clamp(static_cast<int>(size.cx) + 4, 1, 8192), h = std::max(static_cast<int>(size.cy), 1);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER), bi.bmiHeader.biWidth = w, bi.bmiHeader.biHeight = -h, bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32, bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP map = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (map && bits) {
        HGDIOBJ old = SelectObject(dc, map);
        std::memset(bits, 0, static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
        SetBkMode(dc, TRANSPARENT), SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 1, 0, t.c_str(), static_cast<int>(t.size())), GdiFlush();
        std::vector<unsigned char> one(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        for (std::size_t k = 0; k < one.size(); ++k) one[k] = static_cast<const unsigned char*>(bits)[k * 4 + 1];
        glGenTextures(1, &o.texture), glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, o.texture), glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, one.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        o.w = w, o.h = h;
        SelectObject(dc, old), DeleteObject(map);
    }
    SelectObject(dc, was), DeleteObject(font), DeleteDC(dc);
    return o;
}
float Ui::widthOf(float size, const std::string& s, Face face, float apart) { return static_cast<float>(word(std::max(static_cast<int>(size * unit_ * letters_ + 0.5f), 6), s, face, static_cast<int>(apart * unit_ + 0.5f)).w) / unit_; }
float Ui::fit(float x, float y, float size, const std::string& s, Vec4 c, float room, int side, Face face, float apart) {
    const float first = size;
    for (int k = 0; k < 6 && size > 8.0f; ++k) {       // (letters come in whole pixels: a second go may be wanted)
        const float w = widthOf(size, s, face, apart) - apart;
        if (w <= room) break;
        const float by = std::max(room / w * 0.99f, 0.5f);
        size *= by, apart *= by;
    }
    return text(x, y + (first - size) * (0.6f + 0.05f * letters_), size, s, c, side, face, apart);   // (its middle stays where it was)
}
float Ui::text(float x, float y, float size, const std::string& s, Vec4 c, int side, Face face, float apart) {
    if (s.empty()) return 0.0f;
    const Word& o = word(std::max(static_cast<int>(size * unit_ * letters_ + 0.5f), 6), s, face, static_cast<int>(apart * unit_ + 0.5f));
    const float w = static_cast<float>(o.w) / unit_, h = static_cast<float>(o.h) / unit_;
    x -= side == 1 ? (w - apart) * 0.5f : side == 2 ? w - apart : 0.0f, y -= size * (letters_ - 1.0f) * 0.6f;
    x = std::round(x * unit_) / unit_;
    const float up = (h_ / unit_ - 1080.0f) * 0.5f;
    y = std::round((y + up) * unit_) / unit_ - up;     // (a pixel of it on a pixel)
    const float a = std::max(y, top_), b = std::min(y + h, foot_);
    const auto at = [&](float v) { return hinge_ + (v - hinge_) * fold_; };
    if (o.texture && b > a) quad({x, at(a)}, {x + w, at(a)}, {x + w, at(b)}, {x, at(b)}, c, c, c, c, {0.0f, (a - y) / h, 1.0f, (b - y) / h}, 1.0f, o.texture);
    return w;
}
void Ui::flush() {
    if (points_.empty()) return;
    glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE), glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, static_cast<GLsizei>(w_), static_cast<GLsizei>(h_));
    glUseProgram(program_), glUniform2f(glGetUniformLocation(program_, "uSize"), w_, h_), glUniform1i(glGetUniformLocation(program_, "uPage"), 0), glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(array_), glBindBuffer(GL_ARRAY_BUFFER, buffer_), glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(points_.size() * sizeof(Point)), points_.data(), GL_STREAM_DRAW);
    for (const Run& r : runs_) glBindTexture(GL_TEXTURE_2D, r.texture), glDrawArrays(GL_TRIANGLES, static_cast<GLint>(r.from), static_cast<GLsizei>(r.many));
    glBindVertexArray(0), glDisable(GL_BLEND), glEnable(GL_DEPTH_TEST);
}

}  // namespace game
