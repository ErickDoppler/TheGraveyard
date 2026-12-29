// The Graveyard: aeroplanes fight over a coast where the great ships were left to die. Up to 32 players, over a local network or the Internet.
//
//   TheGraveyard        full screen, or as it was last set
//   TheGraveyard --window 1920x1080 [--vr|--novr] [--mute] [--host | --join address] [--name N] [--port N] [--settings file] [--no-router]
//
// What the keys are: kHelp (F1). The menu, the boards, the server and the client are in src/game; this file has the window, the keys, the sound and the headset.
// For development it can still be what it grew out of, a flight among the wrecks: --look, --camera, --film, --fly, --shots ... without --game.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <array>
#include <windows.h>
#endif
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "stb_image_write.h"
#pragma GCC diagnostic pop

#include "core/jobs.hpp"
#include "core/log.hpp"
#include "core/trail.hpp"
#include "dsp/aerosynth.h"
#include "dsp/biojet.h"
#include "dsp/ornithopter.h"
#include "game/game.hpp"
#include "gfx/gl.hpp"
#include "render/textpage.hpp"
#include "vr/vr.hpp"
#include "sticks.hpp"
#include "world.hpp"
#include "game/tone.hpp"

using namespace mc;

namespace {

constexpr float kFast = 10.0f;   // J
const char* const kName = "The Graveyard";

// What F1 shows.
const char* const kHelp =
    "# THE GRAVEYARD\n"
    "\n"
    "## MOUSE FLIES\n"
    "Mouse - where to: up, down, left, right\n"
    "W / S - engine power up / down\n"
    "Q / E - roll\n"
    "A / D, Z / X - tail\n"
    "\n"
    "## KEYBOARD FLIES\n"
    "W / S - nose down / up\n"
    "A / D - roll\n"
    "Q / E - engine power up / down\n"
    "Z / X - tail\n"
    "Mouse - look round\n"
    "\n"
    "## IN BOTH\n"
    "M - from one to the other\n"
    "Space, left button - shoot\n"
    "C, right button - decoy flares\n"
    "Ctrl, middle button - smoke in your colour\n"
    "Shift - faster\n"
    "Wheel - outside: how near; from the seat: zoom\n"
    "1 - from outside, from the pilot's seat\n"
    "|||\n"
    "# \xC2\xA0\n"
    "\n"
    "## THE MATCH\n"
    "J - the map\n"
    "Tab - the leaderboard\n"
    "F4 - write to the others; it flies itself meanwhile\n"
    "F2 - your own server: mute, send away, ban\n"
    "Esc - the menu\n"
    "T - an hour on, while alone\n"
    "F5 / F6 - computer pilots: more, less\n"
    "\n"
    "## IN THE AIR TO PICK UP\n"
    "Heart - the pilot is well again\n"
    "Toolbox - every damage one step back\n"
    "Shield - half of all hits, ten seconds\n"
    "Shoot a flyer, and its flock comes for you\n"
    "\n"
    "## WHERE THEY ARE\n"
    "A triangle over somebody - 10 to 30 km away\n"
    "An arrow at the edge - turn there\n"
    "\n"
    "## WHAT HOLDS HOW MUCH\n"
    "Every bullet hurts: 28 a second\n"
    "Wing, a section - 3; its root has a fuel tank\n"
    "Fuselage - 10, Engine - 5, a blade - 2\n"
    "Pilot - 2 in the body; in the legs it only gets stiff\n"
    "A burning tank explodes after 2 minutes\n"
    "A burning engine stops after 1 minute\n"
    "A burning fuselage loses its tail after 3\n"
    "Bird and dragonfly bleed instead of burning\n"
    "Who is hit bleeds to death in 5 minutes\n"
    "|||\n"
    "# \xC2\xA0\n"
    "\n"
    "## EVERYTHING\n"
    "N - sound on and off\n"
    "F12, Print Screen - save the picture\n"
    "V - headset on and off\n"
    "F1 - this page\n"
    "\n"
    "F1 again - game pad, flight stick, headset\n";
const char* const kHands =
    "# FLYING WITH YOUR HANDS\n"
    "\n"
    "## GAME PAD\n"
    "Left stick - roll, nose down / up\n"
    "Right stick - look round\n"
    "LB / RB - tail\n"
    "RT - shoot, LT - flares\n"
    "Cross up / down - engine power\n"
    "A - smoke, Y - pilot's seat / outside\n"
    "Start - this page\n"
    "|||\n"
    "# \xC2\xA0\n"
    "\n"
    "## FLIGHT STICK\n"
    "Stick, twist, throttle; hat - look\n"
    "1 shoot, 2 flares, 3 smoke\n"
    "4 pilot's seat / outside\n"
    "10 this page\n"
    "|||\n"
    "# \xC2\xA0\n"
    "\n"
    "## HEADSET\n"
    "Right grip held - your hand is on the stick: tilt it; twist it for the tail\n"
    "Left grip held - your hand is on the throttle\n"
    "Or left stick - roll, nose\n"
    "Right stick - turn yourself, engine power\n"
    "Right trigger - shoot, Left trigger - flares\n"
    "A - pilot's seat / outside, X - smoke\n"
    "B - the map, Y - the menu\n"
    "In the menu: left stick, right trigger; Y - back\n"
    "Both sticks held in for a second, or R - sit straight ahead\n";
const char* const kNoHeadset =
    "# NO HEADSET\n"
    "\n"
    "Switch the headset on, connect it to this computer (Meta Quest Link, SteamVR) and press V again.\n";
// While the world is built: its name, as it stands in the menu, in gold; and under it how far that is.
void loader(game::Ui& ui, int w, int h, float ready, float t) {
    const float a = smoothstep(0.2f, 1.2f, t);
    ui.begin(w, h, {}, 1.0f);
    const float m = ui.wide() * 0.5f, k = std::min(1.65f, ui.wide() / 700.0f), y = 540.0f - 78.0f * k;
    const auto gold = [&](float at, float size, const char* s, float apart) {   // (lit from above, as cast metal is)
        constexpr int kBands = 72;
        for (int b = 0; b < kBands; ++b) {
            const float u = (static_cast<float>(b) + 0.5f) / kBands, l = 1.0f - smoothstep(0.30f, 0.95f, u), g = std::exp(-(u - 0.52f) * (u - 0.52f) * 160.0f);
            ui.leaf(b ? at + size * 1.4f * static_cast<float>(b) / kBands : -1e9f, b + 1 < kBands ? at + size * 1.4f * static_cast<float>(b + 1) / kBands : 1e9f);
            ui.text(m, at, size, s, {0.78f + 0.22f * l, 0.53f + 0.29f * l + 0.10f * g, 0.16f + 0.26f * l + 0.18f * g, a}, 1, game::Ui::Deco, apart);
        }
        ui.leaf();
    };
    gold(y, 28.0f * k, "THE", 16.0f * k), gold(y + 28.0f * k, 92.0f * k, "GRAVEYARD", 7.0f * k);
    const float wide = 440.0f * k, foot = y + 146.0f * k;
    ui.plate(m - wide * 0.5f, foot, wide, 2.0f, {0.46f, 0.34f, 0.13f, 0.55f * a}), ui.plate(m - wide * 0.5f, foot - 1.0f, wide * std::clamp(ready, 0.0f, 1.0f), 4.0f, {1.0f, 0.78f, 0.34f, a});
    ui.flush();
}

GLuint makeProgram(const char* vert, const char* frag) {
    GLuint p = glCreateProgram();
    for (int k = 0; k < 2; ++k) {
        GLuint s = glCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char* src = k ? frag : vert;
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048];
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            logMessage("graveyard: page: %s", log);
            return 0;
        }
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}
#ifdef _WIN32
// The picture to the clipboard, as Print Screen should have it: Windows itself can get only black from a full screen of this kind.
bool clip(int w, int h, const char* toFile) {
    const std::size_t row = static_cast<std::size_t>(w) * 4u, bytes = row * static_cast<std::size_t>(h);
    BITMAPINFOHEADER head{};
    head.biSize = sizeof head;
    head.biWidth = w;
    head.biHeight = h;   // (from the bottom up, as GL reads)
    head.biPlanes = 1;
    head.biBitCount = 32;
    head.biSizeImage = static_cast<DWORD>(bytes);
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, sizeof head + bytes);
    if (!block) return false;
    auto* p = static_cast<unsigned char*>(GlobalLock(block));
    std::memcpy(p, &head, sizeof head);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, p + sizeof head);
    if (toFile) {   // (development: a .bmp instead, so that nobody's clipboard is touched)
        BITMAPFILEHEADER file{0x4D42, static_cast<DWORD>(sizeof file + sizeof head + bytes), 0, 0, static_cast<DWORD>(sizeof file + sizeof head)};
        if (std::FILE* f = std::fopen(toFile, "wb")) {
            std::fwrite(&file, sizeof file, 1, f);
            std::fwrite(p, 1, sizeof head + bytes, f);
            std::fclose(f);
        }
        GlobalUnlock(block);
        GlobalFree(block);
        return true;
    }
    GlobalUnlock(block);
    bool ok = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        ok = SetClipboardData(CF_DIB, block) != nullptr;
        CloseClipboard();
    }
    if (!ok) GlobalFree(block);
    return ok;
}
#endif

// The picture as a .png beside this program; where that folder takes no files (an installed screen saver's), in Pictures.
// (packed in its own thread: the picture goes on meanwhile)
std::thread savePicture(int w, int h) {
    std::vector<unsigned char> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    char when[64] = "";
    const std::time_t now = std::time(nullptr);
    std::strftime(when, sizeof when, "TheGraveyard %Y-%m-%d %H-%M-%S", std::localtime(&now));
    return std::thread([w, h, px = std::move(px), name = std::string(when)] {
        for (const char* dir : {SDL_GetBasePath(), SDL_GetUserFolder(SDL_FOLDER_PICTURES)}) {
            if (!dir) continue;
            std::string path = std::string(dir) + name + ".png";
            for (int n = 2; SDL_GetPathInfo(path.c_str(), nullptr); ++n) path = std::string(dir) + name + " (" + std::to_string(n) + ").png";
            SDL_IOStream* f = SDL_IOFromFile(path.c_str(), "wb");
            if (!f) continue;
            // (GL's rows run from the bottom up: packed from the last one back)
            const int packed = stbi_write_png_to_func([](void* to, void* data, int size) { SDL_WriteIO(static_cast<SDL_IOStream*>(to), data, static_cast<std::size_t>(size)); },
                                                      f, w, h, 3, px.data() + static_cast<std::size_t>(h - 1) * static_cast<std::size_t>(w) * 3, -w * 3);
            const bool ok = SDL_CloseIO(f) && packed;
            if (ok) {
                logMessage("graveyard: picture saved as %s", path.c_str());
                return;
            }
            SDL_RemovePath(path.c_str());
        }
        logMessage("graveyard: the picture could not be saved");
    });
}


// A page of text over the picture.
class Pages {
public:
    bool start() {
        program_ = makeProgram(
            "#version 330 core\nuniform mat4 uAt;\nuniform vec4 uPart;\nout vec2 vUV;\n"
            "void main() { vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1); vUV = uPart.xy + q * uPart.zw; gl_Position = uAt * vec4(q * 2.0 - 1.0, 0.0, 1.0); }\n",
            "#version 330 core\nuniform sampler2D uPage;\nuniform int uKind;\nuniform float uShow;\nin vec2 vUV;\nout vec4 oColour;\n"
            "void main() {\n"
            "    vec4 t = texture(uPage, vUV);\n"
            "    vec3 ink = vec3(0.86, 0.92, 0.98) * t.r + vec3(0.25, 0.92, 0.95) * t.g;\n"
            "    float a = max(t.r, t.g);\n"
            "    oColour = vec4(mix(vec3(0.008, 0.016, 0.030), ink / max(a, 0.01), a), mix(0.80, 1.0, a) * uShow);\n"
            "    if (uKind == 1) oColour.rgb *= oColour.a;\n"
            "}\n");
        glGenVertexArrays(1, &none_);
        return program_ != 0;
    }
    // Text as a texture, its body `px` pixels high.
    void set(const std::string& text, int width, int px) {
        if (text == text_ && width == width_) return;
        text_ = text;
        width_ = width;
        render::TextPage page;
        if (!render::layoutPage(text.c_str(), width, px, page)) {   // (no system fonts to set it in: to the console)
            for (const std::string& l : render::plainLines(text.c_str())) std::fprintf(stderr, "%s\n", l.c_str());
            w_ = h_ = 0;
            return;
        }
        // With a margin all round.
        const int m = px * 2;
        w_ = page.width + 2 * m;
        h_ = page.height + 2 * m;
        std::vector<unsigned char> all(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_) * 2u, 0);
        for (int y = 0; y < page.height; ++y)
            std::memcpy(&all[(static_cast<std::size_t>(h_ - 1 - m - y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(m)) * 2u],
                        &page.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(page.width) * 2u], static_cast<std::size_t>(page.width) * 2u);
        if (!texture_) glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, w_, h_, 0, GL_RG, GL_UNSIGNED_BYTE, all.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    // In the middle of the window, or its foot, a pixel of it on a pixel.
    void flat(int w, int h, float show, bool foot = false) {
        Mat4 m;
        m.m[0] = static_cast<float>(w_) / static_cast<float>(w);
        m.m[5] = static_cast<float>(h_) / static_cast<float>(h);
        m.m[12] = (w - w_) % 2 ? 1.0f / static_cast<float>(w) : 0.0f;   // (on whole pixels)
        m.m[13] = (h - h_) % 2 ? 1.0f / static_cast<float>(h) : 0.0f;
        if (foot) m.m[13] = static_cast<float>(h_ + (h / 24) * 2 - h) / static_cast<float>(h);
        quad(texture_, m, {0.0f, 0.0f, 1.0f, 1.0f}, 0, show);
    }
    // Standing in a room, `wide` metres across.
    void standing(const Mat4& view, Vec3 at, Vec3 right, float wide, float show) {
        const float x = 0.5f * wide, y = x * static_cast<float>(h_) / static_cast<float>(std::max(w_, 1));
        const Vec3 n = cross(right, Vec3{0.0f, 1.0f, 0.0f});
        Mat4 m;
        m.m[0] = right.x * x; m.m[1] = 0.0f; m.m[2] = right.z * x;
        m.m[5] = y;
        m.m[8] = n.x; m.m[9] = n.y; m.m[10] = n.z;
        m.m[12] = at.x; m.m[13] = at.y; m.m[14] = at.z;
        quad(texture_, view * m, {0.0f, 0.0f, 1.0f, 1.0f}, 0, show);
    }
    // Alone, filling what is bound: a sheet the headset hangs up by itself (premultiplied, as it wants it).
    void whole(float show) {
        glViewport(0, 0, w_, h_), glClearColor(0.0f, 0.0f, 0.0f, 0.0f), glClear(GL_COLOR_BUFFER_BIT);
        quad(texture_, Mat4{}, {0.0f, 0.0f, 1.0f, 1.0f}, 1, show);
    }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    void quad(GLuint texture, const Mat4& at, Vec4 part, int kind, float show) {
        if (!texture) return;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        if (kind == 0) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glUseProgram(program_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1i(glGetUniformLocation(program_, "uPage"), 0);
        glUniform1i(glGetUniformLocation(program_, "uKind"), kind);
        glUniform1f(glGetUniformLocation(program_, "uShow"), show);
        glUniform4f(glGetUniformLocation(program_, "uPart"), part.x, part.y, part.z, part.w);
        glUniformMatrix4fv(glGetUniformLocation(program_, "uAt"), 1, GL_FALSE, at.m);
        glBindVertexArray(none_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
    }
    GLuint program_ = 0, none_ = 0, texture_ = 0;
    std::string text_;
    int width_ = 0, w_ = 0, h_ = 0;
};

// The room the headset's wearer is in: it goes where the camera goes, but it is never tilted. It turns with the biplane's camera and the long flight, evenly, and by
// the stick; at a cut it is turned to the new camera.
struct Room {
    float yaw = 0.0f;
    bool seated = false;       // in the pilot's place the room is the biplane itself, however it leans: the cockpit stands still round the wearer
    Basis seat;
    float swivel = 0.0f;
    Vec3 out(Vec3 v) const {   // a direction of the room's in the world
        if (seated) return seat.apply(basisFromYawPitch(swivel, 0.0f).apply(v));
        const Vec3 f{std::sin(yaw), 0.0f, -std::cos(yaw)};
        return cross(f, Vec3{0.0f, 1.0f, 0.0f}) * v.x + Vec3{0.0f, v.y, 0.0f} - f * v.z;
    }
};

// The guns, the flares and what is hit: each a burst of noise and a thump, made as it is heard.
class Bangs {
public:
    std::atomic<int> shots{0}, flares{0}, hits{0}, breaks{0}, booms{0}, bursts{0}, glass{0}, splashes{0}, cries{0}, yells{0}, gifts{0}, wanes{0}, gift{0}, shells{0}, stabs{0};
    std::atomic<float> loud{0.0f}, smoke{0.0f};
    void add(float* both, int frames) {   // 48000 a second, two channels
        if (const int n = shots.exchange(0); n > 0) start(0, 1.0f);
        if (const int n = flares.exchange(0); n > 0) start(1, 1.0f);
        if (const int n = hits.exchange(0); n > 0) start(2, 0.5f + 0.5f * unit());
        if (const int n = breaks.exchange(0); n > 0) start(3, std::min(0.8f + 0.1f * static_cast<float>(n), 1.3f));
        if (const int n = booms.exchange(0); n > 0) start(4, 1.5f);
        if (const int n = bursts.exchange(0); n > 0) start(7, 1.5f);
        if (const int n = glass.exchange(0); n > 0) start(12, 1.2f);
        if (const int n = splashes.exchange(0); n > 0) start(5, std::min(0.6f + 0.25f * static_cast<float>(n), 1.3f));
        if (const int n = cries.exchange(0); n > 0) start(6, 0.6f);
        if (const int n = yells.exchange(0); n > 0) start(6, 2.4f);      // (over its own jets)
        if (const int n = gifts.exchange(0); n > 0) start(gift.load() == 3 ? 14 : 8 + gift.load(), 1.0f);
        if (const int n = shells.exchange(0); n > 0) start(13, 1.5f);
        if (const int n = stabs.exchange(0); n > 0) start(15, 1.1f);
        if (const int n = wanes.exchange(0); n > 0) start(11, 0.9f);
        const float want = loud.load(std::memory_order_relaxed), more = smoke.load(std::memory_order_relaxed);
        for (int k = 0; k < frames; ++k) {
            gain_ += (want - gain_) * 0.0008f, hiss_ += (more - hiss_) * 0.0002f;
            float l = 0.0f, r = 0.0f;
            for (One& o : ones_) {
                if (o.t < 0.0f) continue;
                const float t = o.t, n = unit() * 2.0f - 1.0f;
                o.t += 1.0f / 48000.0f;
                float v = 0.0f;
                if (o.kind == 0) {         // a gun: a crack, and the thump of it in the frame
                    o.low += (n - o.low) * (0.09f + 0.45f * std::exp(-t * 130.0f));
                    v = o.low * (1.1f * std::exp(-t * 46.0f) + 0.10f * std::exp(-t * 9.0f)) + 0.55f * std::sin(kTau * (62.0f * t + 1.5f * (1.0f - std::exp(-t * 60.0f)))) * std::exp(-t * 34.0f);
                    if (t > 0.35f) o.t = -1.0f;
                } else if (o.kind == 1) {  // a flare: a cough of the tube, and it burns away behind
                    o.low += (n - o.low) * (0.05f + 0.22f * std::exp(-t * 3.0f));
                    v = o.low * (0.75f * std::exp(-t * 24.0f) + 0.42f * std::min(t * 30.0f, 1.0f) * std::exp(-t * 2.6f)) + 0.38f * std::sin(kTau * (88.0f * t + 1.1f * (1.0f - std::exp(-t * 40.0f)))) * std::exp(-t * 22.0f);
                    if (t > 1.6f) o.t = -1.0f;
                } else if (o.kind == 3) {  // wood and wire giving way: a crack, and more small ones after it
                    if (unit() < 0.0016f * std::exp(-t * 5.0f)) o.kick = 0.5f + 0.5f * unit();
                    o.kick *= 0.9955f, o.low += (n - o.low) * 0.33f;
                    v = o.low * (1.6f * std::exp(-t * 30.0f) + 1.1f * o.kick) + 0.5f * std::sin(kTau * (118.0f * t + 2.0f * (1.0f - std::exp(-t * 26.0f)))) * std::exp(-t * 17.0f);
                    if (t > 1.1f) o.t = -1.0f;
                } else if (o.kind == 4) {  // it blows up
                    o.low += (n - o.low) * (0.012f + 0.30f * std::exp(-t * 7.0f)), o.kick += (o.low - o.kick) * 0.10f;
                    v = (o.low * 1.3f + o.kick * 2.4f) * std::min(t * 400.0f, 1.0f) * (std::exp(-t * 2.2f) + 0.3f * std::exp(-t * 0.9f)) + 1.1f * std::sin(kTau * (34.0f * t + 1.8f * (1.0f - std::exp(-t * 14.0f)))) * std::exp(-t * 3.6f);
                    if (t > 4.5f) o.t = -1.0f;
                } else if (o.kind == 5) {  // into the water
                    o.low += (n - o.low) * (0.10f + 0.20f * std::min(t * 2.0f, 1.0f));
                    v = o.low * (1.3f * std::exp(-t * 9.0f) + 0.8f * std::min(t * 5.0f, 1.0f) * std::exp(-t * 2.0f)) + 0.8f * std::sin(kTau * (46.0f * t + 1.0f * (1.0f - std::exp(-t * 20.0f)))) * std::exp(-t * 11.0f);
                    if (t > 2.6f) o.t = -1.0f;
                } else if (o.kind == 6) {  // one of those that fly here: a hoarse cry that falls
                    const float f = 980.0f * std::exp(-t * 1.5f) + 60.0f * std::sin(kTau * 23.0f * t), e = std::min(t * 40.0f, 1.0f) * std::exp(-t * 4.2f);
                    o.kick += kTau * f / 48000.0f, o.low += (n - o.low) * 0.4f;
                    v = 0.55f * std::sin(o.kick + 1.8f * std::sin(o.kick * 0.5f)) * (0.7f + 0.9f * o.low) * e;
                    if (t > 1.2f) o.t = -1.0f;
                } else if (o.kind == 7) {  // something living bursts: a dull thump, a wet tearing, and what falls after it
                    if (unit() < 0.0011f * std::min(t * 6.0f, 1.0f) * std::exp(-t * 1.7f)) o.kick = 0.4f + 0.6f * unit();
                    o.kick *= 0.9972f;
                    const float slosh = 0.55f + 0.45f * std::sin(kTau * (13.0f * t - 2.2f * t * t) + 2.5f * std::sin(kTau * 5.3f * t));
                    o.low += (n - o.low) * (0.035f + 0.16f * slosh * std::exp(-t * 3.0f) + 0.10f * o.kick);
                    v = o.low * (2.6f * std::exp(-t * 11.0f) + 1.7f * slosh * std::min(t * 25.0f, 1.0f) * std::exp(-t * 3.4f) + 1.6f * o.kick) + 1.0f * std::sin(kTau * (58.0f * t + 1.6f * (1.0f - std::exp(-t * 22.0f)))) * std::min(t * 500.0f, 1.0f) * std::exp(-t * 9.0f)
                        + 0.30f * o.kick * std::sin(kTau * (240.0f * t + 60.0f * t * o.side));
                    if (t > 3.2f) o.t = -1.0f;
                } else if (o.kind == 12) { // a bowl of glass: the crack, its pieces ringing each at its own pitch, and the water
                    static constexpr float kRing[7] = {2310.0f, 3170.0f, 3890.0f, 4730.0f, 5610.0f, 6980.0f, 8350.0f};
                    if (unit() < 0.0020f * std::exp(-t * 3.2f)) o.kick = 0.35f + 0.65f * unit();
                    o.kick *= 0.9975f, o.low += (n - o.low) * 0.16f;
                    v = n * 0.75f * std::exp(-t * 42.0f) + o.low * 1.1f * std::min(t * 14.0f, 1.0f) * std::exp(-t * 3.0f) + 0.25f * n * o.kick * o.kick;
                    for (int j = 0; j < 7; ++j) v += 0.085f * std::sin(kTau * kRing[j] * (1.0f + 0.03f * o.side) * t) * (std::exp(-t * (9.0f + 2.0f * static_cast<float>(j))) + 0.8f * o.kick * (j % 2 ? 1.0f : 0.5f));
                    if (t > 2.0f) o.t = -1.0f;
                } else if (o.kind == 13) { // the cannon: a blow, and its echo from the wrecks
                    o.low += (n - o.low) * (0.03f + 0.42f * std::exp(-t * 45.0f));
                    v = o.low * (1.5f * std::exp(-t * 20.0f) + 0.55f * std::exp(-t * 4.5f)) + 1.1f * std::sin(kTau * (43.0f * t + 1.9f * (1.0f - std::exp(-t * 38.0f)))) * std::exp(-t * 12.0f);
                    if (t > 1.1f) o.t = -1.0f;
                } else if (o.kind == 15) { // a hornet's sting: an angry buzz, a crack at its head
                    o.kick += kTau * (185.0f + 60.0f * std::exp(-t * 6.0f) + 22.0f * std::sin(kTau * 27.0f * t)) / 48000.0f, o.low += (n - o.low) * 0.5f;
                    const float saw = std::remainder(o.kick, kTau) / 3.14159265f;
                    v = 0.42f * saw * std::min(t * 60.0f, 1.0f) * std::exp(-t * 3.6f) * (0.7f + 0.3f * std::sin(kTau * 51.0f * t)) + o.low * 0.9f * std::exp(-t * 70.0f);
                    if (t > 1.2f) o.t = -1.0f;
                } else if (o.kind > 7) {   // picked up: four notes like struck glass, each kind its own; and two that fall, when a shield has run out
                    static constexpr float kNotes[5][4] = {{523.25f, 659.26f, 783.99f, 1046.5f}, {392.0f, 392.0f, 587.33f, 783.99f}, {349.23f, 523.25f, 698.46f, 1046.5f}, {523.25f, 349.23f, 0.0f, 0.0f}, {466.16f, 739.99f, 622.25f, 932.33f}};
                    for (int j = 0; j < 4; ++j) {
                        const float f = kNotes[o.kind == 14 ? 4 : o.kind - 8][j], s = t - 0.085f * static_cast<float>(j);
                        if (f > 0.0f && s > 0.0f) v += 0.34f * std::min(s * 250.0f, 1.0f) * (std::sin(kTau * f * s) * std::exp(-s * 4.5f) + 0.25f * std::sin(kTau * f * 2.76f * s) * std::exp(-s * 13.0f));
                    }
                    if (t > 1.5f) o.t = -1.0f;
                } else {                   // a hit, far off
                    o.low += (n - o.low) * 0.055f;
                    v = o.low * 1.0f * std::min(t * 60.0f, 1.0f) * std::exp(-t * 13.0f);
                    if (t > 0.5f) o.t = -1.0f;
                }
                v *= o.much;
                l += v * (1.0f - 0.35f * o.side), r += v * (1.0f + 0.35f * o.side);
            }
            low_ += ((unit() * 2.0f - 1.0f) - low_) * 0.18f;
            l += low_ * 0.06f * hiss_, r += low_ * 0.06f * hiss_;
            const auto round_ = [](float x) { return x / (1.0f + std::abs(x)); };   // (it can never go over)
            both[k * 2] = std::clamp(both[k * 2] + round_(l * gain_ * 0.75f), -1.0f, 1.0f), both[k * 2 + 1] = std::clamp(both[k * 2 + 1] + round_(r * gain_ * 0.75f), -1.0f, 1.0f);
        }
    }

private:
    struct One { float t = -1.0f, low = 0.0f, much = 1.0f, side = 0.0f; int kind = 0; float kick = 0.0f; } ones_[14];
    float gain_ = 0.0f, hiss_ = 0.0f, low_ = 0.0f;
    unsigned dice_ = 2463534242u;
    int next_ = 0;
    float unit() { dice_ ^= dice_ << 13, dice_ ^= dice_ >> 17, dice_ ^= dice_ << 5; return static_cast<float>(dice_ >> 8) * (1.0f / 16777216.0f); }
    void start(int kind, float much) { ones_[next_] = {0.0f, 0.0f, much * (0.85f + 0.3f * unit()), unit() * 2.0f - 1.0f, kind, 0.0f}, next_ = (next_ + 1) % 14; }
};

// The biplane's sound, for the .exe: made as it plays, on the sound card's own thread; what the world says of it is handed over once a frame.
class Sound {
public:
    bool start() {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
        synth_ = aero_create(48000.0f, 7u);
        if (!synth_) return false;
        jets_ = biojet_create(48000.0f, 7u), wings_ = orni_create(48000.0f, 7u);
        const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, [](void* s, SDL_AudioStream* to, int more, int) {
            float l[256], r[256], both[512];
            for (int left = more / 8; left > 0; left -= 256) {
                const int n = std::min(left, 256);
                Sound& own = *static_cast<Sound*>(s);
                // An engine, living jets or beating wings: from the one to the other in half a second.
                const int by = own.by_.load(std::memory_order_relaxed);
                float was[3], now[3];
                for (int k = 0; k < 3; ++k) was[k] = own.share_[k], now[k] = own.share_[k] = k == by ? std::min(was[k] + 0.01f, 1.0f) : std::max(was[k] - 0.01f, 0.0f);
                std::fill(both, both + n * 2, 0.0f);
                const auto add = [&](float a, float b) { for (int k = 0; k < n; ++k) { const float g = std::sqrt(a + (b - a) * static_cast<float>(k + 1) / static_cast<float>(n)); both[k * 2] += l[k] * g, both[k * 2 + 1] += r[k] * g; } };
                if (std::max(was[0], now[0]) > 0.0f) aero_process(own.synth_, l, r, n), add(was[0], now[0]);
                if (std::max(was[1], now[1]) > 0.0f) biojet_process(own.jets_, l, r, n), add(was[1], now[1]);
                if (std::max(was[2], now[2]) > 0.0f) orni_process(own.wings_, l, r, n), add(was[2], now[2]);
                own.bangs_.add(both, n);
                SDL_PutAudioStreamData(to, both, n * 8);
            }
        }, this);
        aero_set(synth_, AERO_MASTER_GAIN, 0.0f), aero_settle(synth_);
        biojet_set(jets_, BIOJET_MASTER_GAIN, 0.0f), biojet_settle(jets_);
        orni_set(wings_, ORNI_MASTER_GAIN, 0.0f), orni_set(wings_, ORNI_PHASE_OFFSET, 1.0f - 2.2f / 6.2831853f), orni_settle(wings_);   // (biplane.hpp: the hind pair is that much ahead)
        if (!stream_) { logMessage("graveyard: no sound: %s", SDL_GetError()); stop(); return false; }
        SDL_ResumeAudioStreamDevice(stream_);
        logMessage("graveyard: sound on, %s", SDL_GetCurrentAudioDriver());
        return true;
    }
    void stop() {
        if (stream_) SDL_DestroyAudioStream(stream_);
        aero_destroy(synth_), biojet_destroy(jets_), orni_destroy(wings_), stream_ = nullptr, synth_ = nullptr, jets_ = nullptr, wings_ = nullptr;
    }
    float engine = 1.0f, wind = 1.0f, guns = 1.0f;     // the settings
    void hear(const graveyard::Cues& c, graveyard::Mode mode, float speed, float loud) {
        if (!synth_) return;
        const bool with = mode == graveyard::Mode::Biplane;
        aero_set(synth_, AERO_THROTTLE, c.throttle), aero_set(synth_, AERO_LOAD, c.load), aero_set(synth_, AERO_MIXTURE_FAULT, (0.3f + 0.3f * c.shaken) * c.fault), aero_set(synth_, AERO_MISFIRE_RATE, std::clamp(0.55f * (c.fault - 0.2f) + 0.35f * (1.0f - c.engine) * c.engine * 4.0f, 0.0f, 0.8f));
        aero_set(synth_, AERO_AIRSPEED, with ? c.airspeed : std::clamp(0.10f + speed / 900.0f, 0.0f, 0.9f));
        aero_set(synth_, AERO_OBSTACLE_PROXIMITY, with ? c.proximity : 0.0f), aero_set(synth_, AERO_OBSTACLE_CLEARANCE, c.clearance);
        aero_set(synth_, AERO_CAVITY_SIZE, c.cavity), aero_set(synth_, AERO_REVERB_SEND, c.reverb);
        aero_set(synth_, AERO_DISTANCE, std::clamp((c.away - 14.0f) / 900.0f, 0.0f, 1.0f)), aero_set(synth_, AERO_PAN, c.pan * std::clamp(c.away / 40.0f, 0.0f, 1.0f));
        aero_set(synth_, AERO_WIND_GAIN, (with ? 0.8f : 0.55f) * wind), aero_set(synth_, AERO_ENGINE_GAIN, 0.8f * c.engine * engine), aero_set(synth_, AERO_MASTER_GAIN, 0.75f * loud);
        by_ = c.alive && jets_ ? 1 : c.wings && wings_ ? 2 : 0;
        if (wings_ && c.wings) {   // the dragonfly's: its strokes are those that are seen; it bites with the stick and the throttle, and holds its wings stiller when it has no strength
            const float ill = std::clamp(c.fault, 0.0f, 1.0f), much = c.throttle * (1.0f - 0.35f * ill), pull = std::max(c.load - 0.35f, 0.0f);
            orni_sync(wings_, c.beat, c.beats), orni_set(wings_, ORNI_FLAP_RATE, std::log(std::max(c.beats, 6.0f) / 6.0f) / std::log(3.0f));
            orni_set(wings_, ORNI_COLLECTIVE_PITCH, std::clamp(0.22f + 0.50f * much + 0.75f * pull, 0.0f, 1.0f)), orni_set(wings_, ORNI_THROTTLE, std::clamp(much + 0.25f * c.shaken, 0.0f, 1.0f));
            orni_set(wings_, ORNI_GLIDE_BLEND, std::clamp(0.80f * (1.0f - c.engine) + 0.30f * (1.0f - std::min(c.throttle / 0.18f, 1.0f)), 0.0f, 0.9f));
            orni_set(wings_, ORNI_AIRSPEED, with ? c.airspeed : std::clamp(0.10f + speed / 900.0f, 0.0f, 0.9f));
            orni_set(wings_, ORNI_OBSTACLE_PROXIMITY, with ? c.proximity : 0.0f), orni_set(wings_, ORNI_OBSTACLE_CLEARANCE, c.clearance);
            orni_set(wings_, ORNI_CAVITY_SIZE, c.cavity), orni_set(wings_, ORNI_REVERB_SEND, c.reverb);
            orni_set(wings_, ORNI_DISTANCE, std::clamp((c.away - 14.0f) / 900.0f, 0.0f, 1.0f)), orni_set(wings_, ORNI_PAN, c.pan * std::clamp(c.away / 40.0f, 0.0f, 1.0f));
            orni_set(wings_, ORNI_WIND_GAIN, (with ? 0.8f : 0.55f) * wind), orni_set(wings_, ORNI_WING_GAIN, (0.45f + 0.55f * c.engine) * engine), orni_set(wings_, ORNI_ACTUATION_GAIN, c.engine * engine), orni_set(wings_, ORNI_MASTER_GAIN, 0.75f * loud);
        }
        if (jets_ && c.alive) {   // the octopus's: it blows as it is asked to, fills itself as it gathers speed, and beats harder when it is hurt or pulled about
            const float ill = std::clamp(c.fault, 0.0f, 1.0f), thrust = c.throttle * (1.0f - 0.35f * ill);
            biojet_set(jets_, BIOJET_THRUST, thrust), biojet_set(jets_, BIOJET_MANTLE_PRESSURE, std::clamp(0.25f + 0.65f * thrust + 0.25f * (c.load - 0.4f), 0.0f, 1.0f));
            biojet_set(jets_, BIOJET_EXERTION, std::clamp(0.55f * std::max(c.load - 0.35f, 0.0f) + 0.8f * ill + 0.3f * c.shaken, 0.0f, 1.0f)), biojet_set(jets_, BIOJET_PULSE_RATE, std::clamp(0.22f + 0.30f * thrust + 0.45f * ill, 0.0f, 1.0f));
            biojet_set(jets_, BIOJET_AIRSPEED, with ? c.airspeed : std::clamp(0.10f + speed / 900.0f, 0.0f, 0.9f));
            biojet_set(jets_, BIOJET_OBSTACLE_PROXIMITY, with ? c.proximity : 0.0f), biojet_set(jets_, BIOJET_OBSTACLE_CLEARANCE, c.clearance);
            biojet_set(jets_, BIOJET_CAVITY_SIZE, c.cavity), biojet_set(jets_, BIOJET_REVERB_SEND, c.reverb);
            biojet_set(jets_, BIOJET_DISTANCE, std::clamp((c.away - 14.0f) / 900.0f, 0.0f, 1.0f)), biojet_set(jets_, BIOJET_PAN, c.pan * std::clamp(c.away / 40.0f, 0.0f, 1.0f));
            biojet_set(jets_, BIOJET_WIND_GAIN, (with ? 0.9f : 0.6f) * wind), biojet_set(jets_, BIOJET_JET_GAIN, c.engine * engine), biojet_set(jets_, BIOJET_MASTER_GAIN, 0.75f * loud);
            if (thrust > thrust_ + 0.10f && c.throttle > 0.3f) biojet_chuff(jets_, std::min(0.5f + 2.0f * (thrust - thrust_), 1.0f)), thrust_ = thrust;   // asked for more: a beat of it at once
            thrust_ = std::min(thrust_ + 0.004f, thrust);
            if (c.coughs != coughs_) biojet_chuff(jets_, 0.8f);
        }
        if (c.coughs != coughs_) coughs_ = c.coughs, aero_cough(synth_, 0.55f + 0.09f * static_cast<float>(coughs_ * 7 % 5));
        bangs_.loud = guns * loud * std::clamp(1.0f - (c.away - 14.0f) / 700.0f, 0.0f, 1.0f), bangs_.smoke = c.smoke;
        if (c.shots != shots_) { shots_ = c.shots; if (c.shells == shells_) ++bangs_.shots; }
        if (c.flares != flares_) flares_ = c.flares, ++bangs_.flares;
        if (c.hits != hits_) hits_ = c.hits, ++bangs_.hits;
        if (c.breaks != breaks_) breaks_ = c.breaks, ++bangs_.breaks;
        if (c.booms != booms_) booms_ = c.booms, ++bangs_.booms;
        if (c.bursts != bursts_) bursts_ = c.bursts, ++bangs_.bursts;
        if (c.glass != glass_) glass_ = c.glass, ++bangs_.glass;
        if (c.splashes != splashes_) splashes_ = c.splashes, ++bangs_.splashes;
        if (c.cries != cries_) cries_ = c.cries, ++bangs_.cries;
        if (c.yells != yells_) yells_ = c.yells, ++bangs_.yells;
        if (c.gifts != gifts_) gifts_ = c.gifts, bangs_.gift = c.gift, ++bangs_.gifts;
        if (c.wanes != wanes_) wanes_ = c.wanes, ++bangs_.wanes;
        if (c.shells != shells_) shells_ = c.shells, ++bangs_.shells;
        if (c.stabs != stabs_) stabs_ = c.stabs, ++bangs_.stabs;
    }

private:
    aero_synth* synth_ = nullptr;
    biojet* jets_ = nullptr;
    orni* wings_ = nullptr;
    std::atomic<int> by_{0};
    float share_[3] = {1.0f, 0.0f, 0.0f}, thrust_ = 0.0f;               // (share_: the sound card's thread's own)
    SDL_AudioStream* stream_ = nullptr;
    Bangs bangs_;
    int coughs_ = 0, shots_ = 0, flares_ = 0, hits_ = 0, breaks_ = 0, booms_ = 0, bursts_ = 0, glass_ = 0, splashes_ = 0, cries_ = 0, yells_ = 0, gifts_ = 0, wanes_ = 0, shells_ = 0, stabs_ = 0;
};

// Is this file the screen saver, by its name? Then it is silent, however it was started.
bool namedSaver(const char* self) {
    const std::string s = self ? self : "";
    return s.size() > 4 && SDL_strcasecmp(s.c_str() + s.size() - 4, ".scr") == 0;
}

void writePng(const char* path, unsigned framebuffer, int w, int h) {
    std::vector<unsigned char> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    stbi_write_png(path, w, h, 3, px.data(), w * 3);
    stbi_flip_vertically_on_write(0);
}

// (development) What changes all at once, and not as things do that move: in squares of 24 pixels, much more stir in one frame than in the one before and the
// one after (MegaCities-TheJar/docs/STABLE-VIEW.md, check B).
struct Jumps {
    static constexpr int kTile = 24;
    std::vector<unsigned char> seen[2], was, is;
    std::vector<float> stir[3];
    int many = 0, x = 0, y = 0, at = 0, w = 0, h = 0;
    float most = 0.0f;
    std::vector<int> when = std::vector<int>(200, 0);
    void take(int w_, int h_, int local, double) {
        w = w_, h = h_;
        const int tw = w / kTile, th = h / kTile;
        std::vector<unsigned char> now(static_cast<std::size_t>(w * h * 3));
        glBindFramebuffer(GL_FRAMEBUFFER, 0), glPixelStorei(GL_PACK_ALIGNMENT, 1), glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, now.data());
        std::vector<float> d(static_cast<std::size_t>(tw * th), 0.0f);
        if (local > 0) parallelFor(th, [&](int j) {
            for (int i = 0; i < tw; ++i) {
                int s = 0;
                for (int r = 0; r < kTile; ++r) { const std::size_t o = static_cast<std::size_t>(((j * kTile + r) * w + i * kTile) * 3); for (std::size_t k = 0; k < kTile * 3; ++k) s += std::abs(static_cast<int>(now[o + k]) - static_cast<int>(seen[1][o + k])); }
                d[static_cast<std::size_t>(j * tw + i)] = static_cast<float>(s) / static_cast<float>(kTile * kTile * 3);
            }
        });
        stir[0].swap(stir[1]), stir[1].swap(stir[2]), stir[2] = d;
        if (local > 14) for (int j = 1; j + 1 < th; ++j) for (int i = 1; i + 1 < tw; ++i) {
            float side = 0.0f;
            for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) { const auto k = static_cast<std::size_t>((j + b) * tw + i + a); side = std::max({side, stir[0][k], stir[2][k]}); }
            const float score = stir[1][static_cast<std::size_t>(j * tw + i)] - 1.3f * side;
            if (score > 2.0f) ++many, ++when[static_cast<std::size_t>(local - 1)];
            if (score > most) most = score, at = local - 1, x = i * kTile, y = h - (j + 1) * kTile, was = seen[0], is = seen[1];
        }
        seen[0].swap(seen[1]), seen[1].swap(now);
    }
    void tell(const char* to, int place, double into) {
        std::string frames_;
        for (std::size_t k = 0; k < when.size(); ++k) if (when[k]) frames_ += " " + std::to_string(k) + ":" + std::to_string(when[k]);
        logMessage("jumps: place %d, %.0f s in: %d squares, the worst %.1f of 255 at frame %d, %d %d; by frame:%s", place, into, many, static_cast<double>(most), at, x, y, frames_.substr(0, 180).c_str());
        if (most > 2.0f) {
            std::vector<unsigned char> two(static_cast<std::size_t>(480 * 240 * 3));
            const int x0 = std::clamp(x - 108, 0, w - 240), y0 = std::clamp(y - 108, 0, h - 240);
            for (int r = 0; r < 240; ++r) for (int k = 0; k < 2; ++k) std::memcpy(&two[static_cast<std::size_t>((r * 480 + k * 240) * 3)], &(k ? is : was)[static_cast<std::size_t>(((h - 1 - y0 - r) * w + x0) * 3)], 720);
            stbi_write_png((std::string(to) + std::to_string(place) + ".png").c_str(), 480, 240, 3, two.data(), 480 * 3);
        }
        many = 0, most = 0.0f, std::fill(when.begin(), when.end(), 0);
    }
};

}  // namespace

#ifdef _WIN32
// On a laptop with two graphics cards: the fast one.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

// AMD testing: what the driver itself has to say - errors, and that it is doing something the slow way. It may call from a thread of its own.
void APIENTRY driverSaid(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei, const GLchar* message, const void*) {
    static std::mutex hold;
    static std::map<std::pair<GLenum, GLuint>, int> times;
    static int told = 0;
    if (severity == 0x826B /* GL_DEBUG_SEVERITY_NOTIFICATION */) return;
    const std::lock_guard lock(hold);
    if (++times[{type, id}] > 3 || told >= 200) return;
    ++told;
    logMessage("driver (source %x, type %x, id %u, severity %x), while at %s: %s", source, type, id, severity, trail::at.load(), message);
}

int main(int argc, char** argv) {
    using graveyard::Mode;
    int width = 0, height = 0, frames = 0, held = -1, stirred = 0;
    double into = 0.0;
    bool hidden = false, headset = false, noHeadset = false, asSaver = false, help = false, mute = false, film = false, flying = false, looking = false, onePass = false, turning = false, wantedPicture = false;
    float patrol = 0.0f, hour = -1.0f, flyTo[5] = {}, lookAt[3] = {}, rate = 1.0f, hands[4] = {};
    std::vector<std::string> shots;   // (development) one picture after another in one go: "look 90,10,8", "fly x,y,z,yaw,pitch", "camera 3", "hour 1", "wait 60"; apart by ;
    const char *dump = nullptr, *grab = nullptr, *log = nullptr, *jumps = nullptr;
    float loose = 0.8f;
    bool asGame = true, forced = false, noRouter = false, asWorn = false;
    double giftEvery = match::kGiftEvery;
    std::uint64_t landIs = 0;
    std::string kept, page0;
    std::vector<std::pair<std::string, std::string>> given;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const auto next = [&]() { return i + 1 < argc ? argv[++i] : ""; };
        if ((a[0] == '/' || a[0] == '-') && (a[1] == 'c' || a[1] == 'C' || a[1] == 'p' || a[1] == 'P') && (a[2] == 0 || a[2] == ':')) return 0;
        if ((a[0] == '/' || a[0] == '-') && (a[1] == 's' || a[1] == 'S') && a[2] == 0) asSaver = true;   // (Windows started it as the screen saver)
        else if (!std::strcmp(a, "--window")) std::sscanf(next(), "%dx%d", &width, &height);
        else if (!std::strcmp(a, "--camera")) held = std::clamp(std::atoi(next()), 0, 9);
        else if (!std::strcmp(a, "--film")) film = true;
        else if (!std::strcmp(a, "--into")) into = std::atof(next());
        else if (!std::strcmp(a, "--frames")) frames = std::atoi(next());
        else if (!std::strcmp(a, "--dump")) dump = next();
        else if (!std::strcmp(a, "--log")) log = next();
        else if (!std::strcmp(a, "--grab")) grab = next();             // (development: where Print Screen writes instead of the clipboard)
        else if (!std::strcmp(a, "--stir")) stirred = std::atoi(next());   // (development: pixels the mouse is made to move in each of 30 frames)
        else if (!std::strcmp(a, "--hidden")) hidden = true;
        else if (!std::strcmp(a, "--vr")) headset = true;
        else if (!std::strcmp(a, "--novr")) noHeadset = true;          // (no looking for a headset)
        else if (!std::strcmp(a, "--mute")) mute = true;
        else if (!std::strcmp(a, "--turning")) turning = true;         // (development: and the hours on their way in every one of the six)
        else if (!std::strcmp(a, "--jumps")) jumps = next();           // (development) 200 frames at each of six places: what changes all at once; the worst of each to <this>N.png
        else if (!std::strcmp(a, "--loose")) loose = static_cast<float>(std::atof(next()));   // (development) pixels a simpler form may be off by; 0: nothing simplified
        else if (!std::strcmp(a, "--onepass")) onePass = true;         // (both eyes at once: here it was the slower, 19.5 ms against 17.3)
        else if (!std::strcmp(a, "--hour")) hour = static_cast<float>(std::atof(next()));   // (development) 0 to 24
        else if (!std::strcmp(a, "--fly")) flying = std::sscanf(next(), "%f,%f,%f,%f,%f", flyTo, flyTo + 1, flyTo + 2, flyTo + 3, flyTo + 4) == 5;   // (development: x,y,z,yaw,pitch by hand)
        else if (!std::strcmp(a, "--look")) looking = std::sscanf(next(), "%f,%f,%f", lookAt, lookAt + 1, lookAt + 2) == 3;   // (development: the biplane from side,up,metres)
        else if (!std::strcmp(a, "--patrol")) patrol = static_cast<float>(std::atof(next()));   // (development) seconds; below 0 by hand
        else if (!std::strcmp(a, "--shots")) {
            std::string all = next();
            for (std::size_t k = 0; k <= all.size();) { const std::size_t e = std::min(all.find(';', k), all.size()); shots.push_back(all.substr(k, e - k)), k = e + 1; }
        }
        else if (!std::strcmp(a, "--hands")) std::sscanf(next(), "%f,%f,%f,%f", hands, hands + 1, hands + 2, hands + 3);     // (development: right,up,forward,fast held down)
        else if (!std::strcmp(a, "--help-page")) help = true;
        else if (!std::strcmp(a, "--fast")) rate = kFast;
        else if (!std::strcmp(a, "--game")) forced = true;             // (development: the game, though pictures are asked for)
        else if (!std::strcmp(a, "--host")) page0 = "host!";
        else if (!std::strcmp(a, "--join")) page0 = "join!", given.push_back({"server", next()});
        else if (!std::strcmp(a, "--page")) page0 = next();
        else if (!std::strcmp(a, "--name")) given.push_back({"name", next()});
        else if (!std::strcmp(a, "--port")) given.push_back({"port", next()});
        else if (!std::strcmp(a, "--password")) given.push_back({"password", next()});
        else if (!std::strcmp(a, "--tone")) given.push_back({"tone", next()});
        else if (!std::strcmp(a, "--craft")) given.push_back({"craft", next()});
        else if (!std::strcmp(a, "--no-router")) noRouter = true;
        else if (!std::strcmp(a, "--as-worn")) asWorn = true;   // (development, and only where nobody can see it: as if a headset was worn)
        else if (!std::strcmp(a, "--land")) landIs = std::strtoull(next(), nullptr, 10);   // (development)
        else if (!std::strcmp(a, "--gifts")) giftEvery = std::max(std::atof(next()), 0.1);   // (development: seconds from one to the next)
        else if (!std::strcmp(a, "--settings")) kept = next();
    }
    asGame = forced || !(dump || jumps || grab || patrol != 0.0f || held >= 0 || film || flying || looking || into > 0.0 || frames > 0);
    if (asGame && kept.empty()) if (char* dir = SDL_GetPrefPath(nullptr, "TheGraveyard")) kept = std::string(dir) + "settings.txt", SDL_free(dir);
    game::Game game;
    game.file = kept, game.noRouter = noRouter, game.giftEvery = giftEvery, game.landIs = landIs, game.asWorn = asWorn && hidden;
    if (asGame) {
        game.set.load(kept);
        for (const auto& [k, v] : given) {
            if (k == "server") game.set.server = v; else if (k == "name") game.set.name = v; else if (k == "password") game.set.password = v;
            else if (k == "port") game.set.port = std::clamp(std::atoi(v.c_str()), 1024, 65535); else if (k == "craft") game.set.craft = std::clamp(std::atoi(v.c_str()), 0, 5); else if (k == "tone") game.set.tone = std::clamp(std::atoi(v.c_str()), 0, 31);
        }
    }
    // The game keeps the last run's log, LOGS/TheGraveyard.log: what a driver refused and where time was lost are in it. Elsewhere none unless asked for.
    if (log || asSaver || !asGame) {
#ifdef _WIN32
        logSetFile(log ? log : "NUL");
#else
        logSetFile(log ? log : "/dev/null");
#endif
    }
    if (patrol != 0.0f) {
        graveyard::World w;
        w.prepare(), w.patrol(std::abs(patrol), patrol < 0.0f), logFlush();
        return 0;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);   // (AMD testing: so that the driver says what it does)
    const bool sized = width > 0;
    const bool full = !sized && (!asGame || game.set.full);
    if (!full && !sized) width = 1600, height = 900;
    SDL_Window* win = SDL_CreateWindow(kName, full ? 1920 : width, full ? 1080 : height,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY | (asGame && !hidden ? SDL_WINDOW_RESIZABLE : 0) | (full ? SDL_WINDOW_FULLSCREEN : 0) | (hidden ? SDL_WINDOW_HIDDEN : 0));
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : nullptr;
    if (!ctx || gl::loadFunctions()) {
        if (!hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kName, "This computer's graphics driver has no OpenGL 3.3. A newer driver may have it.", win);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    if (asGame) {
        using Said = void(APIENTRY*)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar*, const void*);
        using Tell = void(APIENTRY*)(Said, const void*);
        const auto tell = reinterpret_cast<Tell>(SDL_GL_GetProcAddress("glDebugMessageCallback"));
        if (tell) glEnable(0x92E0 /* GL_DEBUG_OUTPUT */), tell(driverSaid, nullptr);
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(win, &w, &h);
        logMessage("AMD testing build: %d logical processors, %d MB of memory, %s, window %dx%d; the maker of the card %s; the driver %s", SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM(), SDL_GetPlatform(), w, h,
                   reinterpret_cast<const char*>(glGetString(GL_VENDOR)), tell ? "tells what it does" : "has no way to tell what it does");
    }
    if (full && !asGame) SDL_HideCursor();
   // (a game has a menu, and a pointer in it: from there on the loop below shows and hides it)
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(win);

    // A freeze that never ends would leave no hitch to write: a thread of its own watches, from the loading on, and says where it is stuck.
    struct Watch {   // (however main is left, it is stopped and waited for)
        std::atomic<bool> over{false};
        std::thread it;
        void stop() { over = true; if (it.joinable()) it.join(); }
        ~Watch() { stop(); }
    } watch;
    if (asGame) watch.it = std::thread([&watch] {
        int told = 0;
        while (!watch.over) {
            SDL_Delay(100);
            const Uint64 from = trail::beat.load();
            const double s = from ? static_cast<double>(SDL_GetTicksNS() - from) * 1e-9 : 0.0;
            if (s < 1.0) { told = 0; continue; }
            if (told < 60 && s >= (told < 5 ? 1.0 + 2.0 * told : 9.0 + 10.0 * (told - 4))) ++told, logMessage("graveyard: no new frame for %.0f s so far, at: %s", s, trail::at.load());
        }
    });
    graveyard::World world;
    Pages pages, foot;
    game::Ui title;
    bool good = pages.start() && foot.start() && title.start(), seen = !(hidden && dump);
    if (good) {   // it is built on the other cores, some seconds long; the window goes on answering meanwhile
        std::atomic<bool> built{false};
        std::thread builder([&] { world.prepare(), built = true; });
        const Uint64 t0 = SDL_GetTicksNS();
        double saidAt = 0.0;
        logMessage("graveyard: loading: building the world");
        while (!built) {
            trail::mark("building the world"), trail::beat.store(SDL_GetTicksNS());
            if (const double s = static_cast<double>(SDL_GetTicksNS() - t0) * 1e-9; s >= saidAt + 5.0) saidAt = s, logMessage("graveyard: loading: still building after %.0f s, %.0f %%", s, static_cast<double>(world.ready()) * 100.0);
            SDL_Event e;
            while (SDL_PollEvent(&e))
                if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE)) {
                    SDL_HideWindow(win);
                    logFlush();
                    std::_Exit(0);   // (the builders cannot be stopped half way; nothing of it is worth waiting for)
                }
            int w = width, h = height;
            SDL_GetWindowSizeInPixels(win, &w, &h);
            glViewport(0, 0, w, h), glClear(GL_COLOR_BUFFER_BIT);
            const float t = static_cast<float>(static_cast<double>(SDL_GetTicksNS() - t0) * 1e-9);
            loader(title, w, h, world.ready(), t);
            if (!seen && t > 1.4f) seen = true, writePng((std::string(dump) + ".loader.png").c_str(), 0, w, h);   // (development)
            SDL_GL_SwapWindow(win);
            if (hidden) SDL_Delay(15);
        }
        builder.join();
        logMessage("graveyard: loading: built in %.1f s; now the graphics card: its programs, textures and models", static_cast<double>(SDL_GetTicksNS() - t0) * 1e-9);
    }
    trail::mark("getting the graphics card ready"), trail::beat.store(SDL_GetTicksNS());
    if (!good || !world.start()) {
        logFlush();
        if (!hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kName, "This computer's graphics driver refused to draw the world. A newer driver may do it.\n\nThe driver's own words are in LOGS\\TheGraveyard.log, beside the game.", win);
        return 1;
    }
    logMessage("graveyard: loading: the world is on the card");
    trail::mark("starting the menu and the sound"), trail::beat.store(SDL_GetTicksNS());
    graveyard::Input none;
    if (landIs) world.land(landIs);
    if (hour >= 0.0f) world.setHour(hour);
    world.onePass(onePass), world.fineness(loose);
    if (into > 0.0) world.jumpTo(into);
    if (held >= 0 && held != 1) world.choose(held);
    if (film) world.toFilm();
    if (looking) world.look(lookAt[0], lookAt[1], lookAt[2]);
    if (flying) world.fly({flyTo[0], flyTo[1], flyTo[2]}, flyTo[3], flyTo[4]);
    if (held >= 0 || film || into > 0.0) for (int k = 0; k < 240; ++k) world.advance(1.0f / 60.0f, none);   // (past the cut)

    if (asGame) {
        if (!game.start(world)) {
            if (!hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kName, "This computer's graphics driver refused to draw the menu. A newer driver may do it.\n\nThe driver's own words are in LOGS\\TheGraveyard.log, beside the game.", win);
            return 1;
        }
        world.choose(1);
        if (!page0.empty()) game.go(page0);
    }
    Sound sound;
    const bool heard = !asSaver && !mute && !namedSaver(argc > 0 ? argv[0] : "") && !(hidden && dump && !std::getenv("SDL_AUDIO_DISK_OUTPUT_FILE")) && sound.start();
    bool loud = true;

    struct Hand {
        bool key[7] = {};   // W S A D up down, Shift
        static int which(SDL_Scancode k) {
            switch (k) {
                case SDL_SCANCODE_W: return 0;
                case SDL_SCANCODE_S: return 1;
                case SDL_SCANCODE_A: return 2;
                case SDL_SCANCODE_D: return 3;
                case SDL_SCANCODE_SPACE: return 4;
                case SDL_SCANCODE_LCTRL:
                case SDL_SCANCODE_RCTRL: return 5;
                case SDL_SCANCODE_LSHIFT:
                case SDL_SCANCODE_RSHIFT: return 6;
                default: return -1;
            }
        }
        bool craft[8] = {};   // W S A D Q E Z X: the biplane's
        static int stick(SDL_Scancode k) {
            constexpr SDL_Scancode kKeys[8] = {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_Z, SDL_SCANCODE_X};
            for (int i = 0; i < 8; ++i) if (kKeys[i] == k) return i;
            return -1;
        }
        bool space = false, button = false;   // the guns
        void letGo() { std::fill(std::begin(key), std::end(key), false), std::fill(std::begin(craft), std::end(craft), false), space = button = false; }
    } hand;
    bool mouseFlies = asGame && game.set.mouseFlies, takes = false;    // the second mode; and the stick has just been taken
    graveyard::Sticks sticks;
    sticks.start(hidden);
    bool again = false, wasDead = false, wasIll = false, wasByHand = false;
    struct Grip { bool held = false; Basis from; float at = 0.0f, power = 0.0f; } grips[2];   // the hands on the stick and the throttle
    Basis seatWas;
    SDL_Joystick* made = nullptr;              // (development: a stick that is not there)
    int flares = 0;
    std::string caption;                       // what is said at the picture's foot, and how long yet
    float captionFor = 0.0f, captionShow = 0.0f;
    const auto say = [&](std::string what, float how) { caption = std::move(what), captionFor = how; };
    const auto toNext = [&] {
        const char* to = world.nextSpot();
        if (!to) say("The autopilot cannot fly this one any more. Backspace: another biplane", 5.0f);
        else if (*to) say(std::string("Autopilot: to ") + to, 4.0f);
    };
    float drag[2] = {0.0f, 0.0f};              // (development: the mouse, pixels a frame)
    Room room;
    float turned = 0.0f;   // how far the stick has turned the wearer from where the camera looks
    room.yaw = world.cameraYaw();

    int leavingMenu = 0;
    bool running = true, blanked = false, comfort = true;
    std::int64_t shownWas = 0;
    int frame = 0, slow = 0, pace = -1, cutsWas = world.cuts();
    std::vector<float> times;   // (development) every frame's length
    float page = 0.0f, note = 0.0f, stir = 0.0f, zoom = 1.0f, narrow = 0.0f, bothHeld = 0.0f, opening = 0.0f;
    Basis boardWay;
    Vec3 boardAt{0.0f, 0.0f, 0.0f};   // the page in the headset's room
    bool board = false;
    const char* words = kHelp;
    bool hands_ = false;              // the second page of it
    const auto setPace = [&](int interval) {
        if (std::getenv("MC_NOVSYNC")) interval = 0;   // (development: what a frame really costs)
        if (pace != interval) SDL_GL_SetSwapInterval(interval), pace = interval;
    };
    const auto toHeadset = [&](bool on) {
        if (on && !vr::running()) {
            if (vr::init(kName)) board = false, turned = 0.0f;
            else note = 7.0f;
        } else if (!on && vr::running()) vr::shutdown();
    };
    if (headset) toHeadset(true);
    // A headset is looked for by itself: at the start, and again every little while until one is there (V puts it away, and then it is not looked for).
    // Not when Windows started it as the screen saver: nobody asked for the headset then (V still takes it up).
    const bool lookFor = !asSaver && !headset && !noHeadset && !(asGame && !game.set.headset) && !hidden && !dump && frames <= 0 && !grab;
    bool putAway = false;
    Uint64 lastLook = SDL_GetTicksNS();
    if (lookFor && vr::init(kName)) board = false;
    if (!hidden) SDL_RaiseWindow(win);   // (the keys and the mouse are its own from the start)
    if (!hidden && !asGame) SDL_SetWindowRelativeMouseMode(win, true);
    bool held_ = false, writes = false, wasFull = full;
    std::thread saving;
    Uint64 was = SDL_GetTicksNS();
    const Uint64 began = was;
    float mouseX = 0.0f, mouseY = 0.0f;
    GLsync queued = nullptr;          // the frame before this one, as far as the card has got with it
    struct Ten { Uint64 from = 0; int frames = 0; double waited = 0.0; } ten;   // (AMD testing) what the last ten seconds were like
    int hitches = 0;
    while (running) {
        trail::mark("the events"), trail::beat.store(SDL_GetTicksNS());
        // The headset's frame comes first: it waits for the headset, and says where the head will be.
        if (vr::running() && vr::ended()) vr::shutdown();
        const bool wanted_ = asGame && !hidden && !noHeadset && game.wants();   // (it was taken off in a game for headsets)
        if (((lookFor && !putAway && (!asGame || game.looks())) || wanted_) && !vr::running() && SDL_GetTicksNS() - lastLook > 15000000000ull) {
            lastLook = SDL_GetTicksNS();
            if (vr::init(kName)) board = false, turned = 0.0f;
        }
        if (vr::running()) trail::mark("waiting for the headset");
        const bool worn = vr::running() && vr::beginFrame(), stereo = worn && vr::shouldRender();
        SDL_Event e;
        stir *= 0.9f;
        mouseX = mouseY = 0.0f;
        bool touched = false;
        if (stirred && frame >= 40 && frame < 70) {
            SDL_Event m{};
            m.type = SDL_EVENT_MOUSE_MOTION;
            m.motion.xrel = static_cast<float>(stirred);
            SDL_PushEvent(&m);
        }
        if (asGame) {
            if (game.changed) {   // the settings, as they are now
                game.changed = false;
                if (game.set.picture < 0) game.set.picture = world.weakChip() ? 2 : 0;   // (not chosen yet)
                if (game.set.upscale < 0) game.set.upscale = game.set.picture == 2 ? 3 : game.set.picture == 1 ? 1 : 0;   // (as small as light and lightest were drawn before there was a choice)
                const game::Settings& o = game.set;
                world.picture(o.picture), world.upscale(o.upscale), world.fog(o.fog < 0 ? -1 : o.fog > 50 ? 0 : std::max(o.fog, 8));
                world.fineness(o.detail == 0 ? 1.8f : o.detail == 1 ? 0.8f : 0.0f), world.fieldOfView(static_cast<float>(o.view)), world.marksWide(static_cast<float>(o.marks) * 0.01f), world.marksAre(match::markOf(o.aimMark), match::markOf(o.noseMark)), world.shakes(static_cast<float>(o.shake) * 0.01f), world.onePass(o.onePass || onePass);
                comfort = o.comfort, mouseFlies = o.mouseFlies;
                logMessage("graveyard: settings: wait for the screen %d, detail %d, picture %d, upscaling %d, fog %d, full screen %d, field of view %d", o.sync, o.detail, o.picture, o.upscale, o.fog, o.full, o.view);
                sound.engine = static_cast<float>(o.engine) * 0.01f, sound.wind = static_cast<float>(o.wind) * 0.01f, sound.guns = static_cast<float>(o.guns) * 0.01f;
                if (!hidden && !sized && o.full != wasFull) SDL_SetWindowFullscreen(win, wasFull = o.full);
            }
            if (!hidden) {
                const bool hold = !game.pointer() && (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS);
                if (hold != held_) SDL_SetWindowRelativeMouseMode(win, held_ = hold), hold ? SDL_HideCursor() : SDL_ShowCursor(), hand.letGo();
                if (game.writes() != writes) { writes = game.writes(); if (writes) SDL_StartTextInput(win); else SDL_StopTextInput(win); }
            }
            if (game.quits) running = false;
        }
        while (SDL_PollEvent(&e)) {
            if (asGame && game.event(e)) continue;
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: hand.letGo(); break;
                case SDL_EVENT_MOUSE_MOTION:
                    if (stereo || frame <= 20) break;
                    stir += std::abs(e.motion.xrel) + std::abs(e.motion.yrel);   // a real movement, not a table's trembling
                    if (world.mode() != Mode::Free && stir < (world.mode() == Mode::Film ? 24.0f : 8.0f)) break;
                    if (world.mode() == Mode::Film || world.mode() == Mode::Place) world.seize();
                    mouseX += e.motion.xrel / zoom, mouseY += e.motion.yrel / zoom, touched = true;
                    if (asGame) { const float k = static_cast<float>(mouseFlies ? game.set.aim : game.set.look) * 0.01f; mouseX = mouseX - e.motion.xrel / zoom + e.motion.xrel * k, mouseY = mouseY - e.motion.yrel / zoom + e.motion.yrel * k * (game.set.turnedOver && mouseFlies ? -1.0f : 1.0f); }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (stereo || world.mode() != Mode::Biplane) break;
                    if (e.button.button == SDL_BUTTON_LEFT) hand.button = true;
                    else if (e.button.button == SDL_BUTTON_RIGHT) ++flares;
                    else if (e.button.button == SDL_BUTTON_MIDDLE) world.smoke();
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (e.button.button == SDL_BUTTON_LEFT) hand.button = false;
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if (world.mode() == Mode::Biplane) world.dolly(e.wheel.y);   // (by the biplane, the wheel moves the camera; from its seat it draws the distance nearer)
                    else zoom = std::clamp(zoom * std::exp(0.18f * e.wheel.y), 0.7f, 12.0f);
                    break;
                case SDL_EVENT_KEY_UP:
                    if (e.key.scancode == SDL_SCANCODE_PRINTSCREEN) wantedPicture = true;   // (on release: after Windows has put its own there)
                    if (const int k = Hand::which(e.key.scancode); k >= 0) hand.key[k] = false;
                    if (const int k = Hand::stick(e.key.scancode); k >= 0) hand.craft[k] = false;
                    if (e.key.scancode == SDL_SCANCODE_SPACE) hand.space = false;
                    break;
                case SDL_EVENT_KEY_DOWN: {
                    if (e.key.repeat) break;
                    const SDL_Scancode c = e.key.scancode;
                    if (c == SDL_SCANCODE_ESCAPE) {
                        if (help) help = false;   // (the panel first: Escape closes what is open, and only then the program)
                        else if (note > 0.0f) note = 0.0f;   // (then the message about the headset, then the program)
                        else running = false;
                    }
                    else if (c == SDL_SCANCODE_F1) { if (!help) help = true, hands_ = false; else if (!hands_) hands_ = true; else help = false; note = 0.0f; }
                    else if (c == SDL_SCANCODE_F12) wantedPicture = true;
                    else if (c == SDL_SCANCODE_T) world.nextHour();
                    else if (c == SDL_SCANCODE_F) {
                        if (world.mode() != Mode::Biplane) world.choose(1), zoom = 1.0f;
                        toNext();
                    }
                    else if (c == SDL_SCANCODE_BACKSPACE) { if (world.mode() == Mode::Biplane) again = true; }
                    else if (c == SDL_SCANCODE_M) {
                        if (world.mode() != Mode::Biplane) world.choose(1), zoom = 1.0f;
                        mouseFlies = !mouseFlies, takes = mouseFlies, game.set.mouseFlies = mouseFlies;
                        caption = mouseFlies ? "Mouse flies. W / S power, A / D tail, Q / E roll" : "Keyboard flies. W / S nose, A / D roll, Q / E power, Z / X tail", captionFor = 5.0f;
                    }
                    else if (world.mode() == Mode::Biplane && Hand::stick(c) >= 0) hand.craft[Hand::stick(c)] = true;
                    else if (world.mode() == Mode::Biplane && c == SDL_SCANCODE_SPACE) hand.space = true;
                    else if (world.mode() == Mode::Biplane && (c == SDL_SCANCODE_LCTRL || c == SDL_SCANCODE_RCTRL)) world.smoke();
                    else if (world.mode() == Mode::Biplane && c == SDL_SCANCODE_C) ++flares;
                    else if (c == SDL_SCANCODE_Q) world.slower(), touched = true;
                    else if (c == SDL_SCANCODE_E) world.faster(), touched = true;
                    else if (c == SDL_SCANCODE_J) rate = rate > 1.0f ? 1.0f : kFast;
                    else if (c == SDL_SCANCODE_N) loud = !loud;
                    else if (c == SDL_SCANCODE_R) vr::recenter(), turned = 0.0f;
                    else if (c == SDL_SCANCODE_B) comfort = !comfort;
                    else if (c == SDL_SCANCODE_V) {
                        if (note > 0.0f) note = 0.0f;
                        else if (vr::running() || !asGame || game.mayWear()) toHeadset(!vr::running()), putAway = !vr::running();
                    }
                    else if ((c >= SDL_SCANCODE_1 && c <= SDL_SCANCODE_0) || (c >= SDL_SCANCODE_KP_1 && c <= SDL_SCANCODE_KP_0)) {
                        world.choose((static_cast<int>(c) - static_cast<int>(c >= SDL_SCANCODE_KP_1 ? SDL_SCANCODE_KP_1 : SDL_SCANCODE_1) + 1) % 10), zoom = 1.0f, stir = 0.0f;
                        if (world.camera() == 1 && (c == SDL_SCANCODE_1 || c == SDL_SCANCODE_KP_1)) hand.letGo();
                    }
                    else if (c == SDL_SCANCODE_RETURN || c == SDL_SCANCODE_KP_ENTER) world.toFilm(), zoom = 1.0f;
                    else if (const int k = Hand::which(c); k >= 0) {
                        hand.key[k] = true;
                        if (k != 6 && (world.mode() == Mode::Film || world.mode() == Mode::Place)) world.seize();
                    }
                    break;
                }
                case SDL_EVENT_JOYSTICK_ADDED:
                case SDL_EVENT_JOYSTICK_REMOVED: sticks.on(e); break;
                default: break;
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        const float real = static_cast<float>(static_cast<double>(now - was) * 1e-9);
        float dt = (dump && !asGame) || jumps ? 1.0f / 60.0f : std::min(real, 0.1f);
        if (dump && asGame && real < 1.0f / 62.0f) SDL_DelayNS(static_cast<Uint64>((1.0f / 62.0f - real) * 1e9f));   // (two copies that play together keep the same time)
        if (stereo && !dump) {
            // In the headset the world is stepped by the time between the frames' display times, not by the clock of the loop: the loop's own time
            // wanders by a millisecond or two a frame, and the eyes see that as everything going forward, back and forward again.
            const std::int64_t shown = vr::displayTimeNs();
            if (shownWas > 0 && shown > shownWas) dt = std::min(static_cast<float>(static_cast<double>(shown - shownWas) * 1e-9), 0.1f);
            else dt = 1.0f / vr::displayRate();
            shownWas = shown;
        } else shownWas = 0;
        was = now;
        if (frame > 2 && real > (stereo ? 1.5f / vr::displayRate() : 0.0185f)) ++slow;
        if (frame > 2) times.push_back(real);
        if (frame > 30 && real > 0.1f && hitches < 300)
            ++hitches, logMessage("graveyard: a hitch of %.0f ms; in ms: %s", static_cast<double>(real) * 1000.0, trail::taken().c_str());
        trail::forget();

        // The hands, the headset's controllers among them.
        graveyard::Input in;
        in.lookX = mouseX, in.lookY = mouseY;
        in.fast = hand.key[6] || hands[3] > 0.0f;
        in.move = {static_cast<float>(hand.key[3] - hand.key[2]) + hands[0], static_cast<float>(hand.key[4] - hand.key[5]) + hands[1], static_cast<float>(hand.key[0] - hand.key[1]) + hands[2]};
        in.headset = stereo;
        const bool byPlane = world.mode() == Mode::Biplane;
        if (drag[0] != 0.0f || drag[1] != 0.0f) mouseX = drag[0], mouseY = drag[1], touched = true;
        if (byPlane) {
            const auto two = [&](int more, int less) { return static_cast<float>(hand.craft[more]) - static_cast<float>(hand.craft[less]); };   // W S A D Q E Z X
            if (mouseFlies) in.power = two(0, 1), in.yaw = std::clamp(two(3, 2) + two(7, 6), -1.0f, 1.0f), in.roll = two(5, 4);
            else in.pitch = two(1, 0), in.roll = two(3, 2), in.power = two(4, 5), in.yaw = two(7, 6);
            in.mouseFlies = mouseFlies, in.takes = takes && mouseFlies;
            if (mouseFlies && (world.flownByHand() || takes)) in.aimX = mouseX, in.aimY = mouseY, in.lookX = in.lookY = 0.0f;
            else in.lookX = mouseX, in.lookY = mouseY;
            in.fire = hand.space || hand.button, in.flares = flares;
        } else hand.space = hand.button = false;
        takes = false, flares = 0;
        // Sticks and pads.
        sticks.read();
        if (!sticks.arrived.empty()) { if (!asSaver) say(sticks.arrived + " is ready. F1 twice says what it does", 5.0f); sticks.arrived.clear(); }
        const auto nextCamera = [&](int by) { const int at = world.camera(); world.choose(at < 0 ? (by > 0 ? 1 : 0) : (at + by + 10) % 10), zoom = 1.0f; };
        if (byPlane) {
            const auto more = [](float a, float b) { return std::clamp(a + b, -1.0f, 1.0f); };
            if (sticks.roll != 0.0f || sticks.pitch != 0.0f) mouseFlies = in.mouseFlies = false;
            in.roll = more(in.roll, sticks.roll), in.pitch = more(in.pitch, sticks.pitch), in.yaw = more(in.yaw, sticks.yaw), in.power = more(in.power, sticks.power);
            in.lever = sticks.lever, in.fire = in.fire || sticks.fire, in.flares += sticks.flares, in.fast = in.fast || sticks.fast, again = again || (sticks.again && !asGame);
            if (world.flownByHand() && !wasByHand && in.lever < 0.0f) in.lever = sticks.stands();
            if (sticks.smoke) world.smoke();
            if (sticks.view) world.choose(1);
        } else {
            in.move = in.move + Vec3{sticks.moveX, sticks.moveY, sticks.moveZ}, in.fast = in.fast || sticks.fast;
            if (sticks.view) world.choose(1), zoom = 1.0f;
            if ((sticks.moveX != 0.0f || sticks.moveZ != 0.0f || sticks.lookX != 0.0f) && (world.mode() == Mode::Film || world.mode() == Mode::Place)) world.seize();
        }
        wasByHand = world.flownByHand();
        in.lookX += sticks.lookX * 900.0f * dt, in.lookY += sticks.lookY * 700.0f * dt;
        if (sticks.autopilot && !asGame) { if (!byPlane) world.choose(1), zoom = 1.0f; toNext(); }
        if (asGame) { if (sticks.any && (sticks.fire || sticks.flares > 0 || sticks.smoke || sticks.view)) game.push(); }
        if (sticks.hour) { if (asGame) game.hourOn(); else world.nextHour(); }
        if (sticks.help) help = !help, hands_ = true, note = 0.0f;
        if ((sticks.next || sticks.last) && !asGame) nextCamera(sticks.next ? 1 : -1);
        touched = touched || sticks.any;
        float spinning = 0.0f;
        if (stereo) {
            const vr::Input& pad = vr::input();
            in.gaze = room.out(vr::view(0)->basis.z * -1.0f);
            const auto dead = [](float v) { return std::abs(v) < 0.18f ? 0.0f : (v - (v > 0.0f ? 0.18f : -0.18f)) / 0.82f; };
            const Vec3 push{dead(pad.stickX[0]), std::abs(pad.stickY[1]) > std::abs(pad.stickX[1]) ? dead(pad.stickY[1]) : 0.0f, dead(pad.stickY[0])};
            static bool pulled = false;
            if (byPlane) {
                if (push.x != 0.0f) in.roll = push.x;
                if (push.z != 0.0f) in.pitch = -push.z;
                if (push.y != 0.0f) in.power = push.y;
                in.mouseFlies = false, in.fire = in.fire || pad.trigger[1] > 0.5f;
                if (pad.trigger[0] > 0.5f && !pulled) ++in.flares;
                for (int h = 0; h < 2; ++h) {
                    Grip& g = grips[h];
                    const bool now_ = pad.active[h] && pad.squeeze[h] > (g.held ? 0.35f : 0.6f);
                    if (now_ && !g.held) g.from = pad.gripBasis[h], g.at = pad.gripPosition[h].z, g.power = world.power();
                    g.held = now_;
                    if (!now_) continue;
                    if (h == 0) { in.lever = std::clamp(g.power + (g.at - pad.gripPosition[0].z) / 0.28f, 0.0f, 1.0f); continue; }
                    // How the hand has turned since it took the stick: about the seat's own three axes.
                    const Basis &a = g.from, &b = pad.gripBasis[1];
                    const auto turn = [&](Vec3 v) { return b.x * dot(a.x, v) + b.y * dot(a.y, v) + b.z * dot(a.z, v); };
                    const Vec3 x = turn({1.0f, 0.0f, 0.0f}), y = turn({0.0f, 1.0f, 0.0f}), z = turn({0.0f, 0.0f, 1.0f});
                    const auto much = [](float v, float whole) { const float s = std::max(std::abs(v) - 0.05f, 0.0f) / whole; return std::clamp(v < 0.0f ? -s : s, -1.0f, 1.0f); };
                    in.pitch = much((y.z - z.y) * 0.5f, 0.45f), in.yaw = much((x.z - z.x) * 0.5f, 0.45f), in.roll = much((y.x - x.y) * 0.5f, 0.50f);
                }
            } else in.move = in.move + push;
            pulled = pad.trigger[0] > 0.5f;
            if (!byPlane) grips[0].held = grips[1].held = false;
            if (!byPlane && (pad.squeeze[1] > 0.5f || pad.squeeze[0] > 0.5f)) in.fast = true;
            if (length(push) > 0.0f && (world.mode() == Mode::Film || world.mode() == Mode::Place)) world.seize();
            if (std::abs(pad.stickX[1]) >= std::abs(pad.stickY[1])) spinning = dead(pad.stickX[1]), turned += spinning * 1.75f * dt;   // (about 100 degrees a second at the end)
            if (byPlane) {
                if (pad.lowerEdge[1]) world.choose(1);
                if (pad.lowerEdge[0]) world.smoke();
                if (pad.upperEdge[1]) { if (asGame) game.go("map"); else toNext(); }
                if (pad.stickClickEdge[0] && !pad.stickClick[1] && !asGame) nextCamera(1);
            } else {
                if (pad.lowerEdge[1]) nextCamera(1);
                if (pad.lowerEdge[0]) nextCamera(-1);
                if (pad.upperEdge[1]) world.toFilm();
            }
            if (asGame) {         // the menu by the left stick and the right trigger
                static bool pressed = false;
                static float pushed = 0.0f;
                const bool now_ = pad.trigger[1] > 0.6f;
                if (now_ && !pressed) { if (game.pointer()) game.press(); else game.push(); }
                pressed = now_;
                const float to = std::max(std::abs(push.x), std::abs(push.z));
                if (game.pointer() && to > 0.5f && pushed <= 0.0f) { if (std::abs(push.z) >= std::abs(push.x)) game.step(push.z > 0.0f ? -1 : 1, 0); else game.step(0, push.x > 0.0f ? 1 : -1); pushed = 0.28f; }
                pushed = to > 0.5f ? pushed - dt : 0.0f;
                if (pad.upperEdge[0]) { SDL_Event k{}; k.type = SDL_EVENT_KEY_DOWN, k.key.scancode = SDL_SCANCODE_ESCAPE, game.event(k); }
            } else if (pad.upperEdge[0]) help = !help, hands_ = true, note = 0.0f;
            if (pad.stickClick[0] && pad.stickClick[1]) {
                if (bothHeld < 1.0f && (bothHeld += dt) >= 1.0f) vr::recenter(), turned = 0.0f;
            } else {
                bothHeld = 0.0f;
                if (pad.stickClickEdge[0] && !byPlane) rate = rate > 1.0f ? 1.0f : kFast;
                if (pad.stickClickEdge[1]) { if (asGame) game.hourOn(); else world.nextHour(); }
            }
        }
        in.touched = touched || spinning != 0.0f || length(in.move) > 0.0f;
        if (byPlane && !in.touched) in.touched = in.roll != 0.0f || in.pitch != 0.0f || in.yaw != 0.0f || in.power != 0.0f || in.fire || in.flares > 0 || in.lever >= 0.0f;
        in.again = again, again = false;
        const Mode modeWas = world.mode();
        const bool satWas = room.seated;
        trail::mark("the game");
        if (asGame) game.frame(dt, in, stereo);
        if (!asGame || !game.hides() || stereo || leavingMenu > 0) world.advance(dt * (frame > 0 ? 1.0f : 0.0f) * rate, in);
        trail::mark("the game, after flying");
        leavingMenu = asGame && game.hides() ? 3 : std::max(leavingMenu - 1, 0);
        if (asGame) game.after();
        trail::mark("drawing");
        room.seated = stereo && world.seated(), room.seat = world.seat();
        if (room.seated != satWas) turned = 0.0f;
        room.swivel = turned;
        if (world.mode() == Mode::Biplane && !asSaver && !asGame) {   // what has happened to it
            if (world.dead() && !wasDead) say(std::string("Lost to ") + world.lostTo() + ". Any flying key: another biplane", 7.0f);
            else if (!world.dead() && wasDead) captionFor = 0.0f;
            else if (world.unwell() > 0.25f && !wasIll && !world.dead()) say("The engine is hit, and losing what it runs on. Backspace: another biplane", 6.0f);
        }
        wasDead = world.dead(), wasIll = world.unwell() > 0.25f;
        {
            const graveyard::Cues c = world.cues();
            sticks.shake(byPlane && !world.dead() ? 0.8f * c.shaken + 0.35f * c.fault : world.dead() ? c.shaken : 0.0f, byPlane && in.fire && !world.dead() ? 0.35f : 0.0f);
        }
        if (world.cuts() != cutsWas) cutsWas = world.cuts(), turned = 0.0f, room.yaw = world.cameraYaw();   // a cut: the headset's room turns to the new camera
        if (world.mode() == Mode::Free && (modeWas == Mode::Free || stereo)) {
            if (stereo) room.yaw += spinning * 1.75f * dt;
        } else if (world.mode() != Mode::Place) room.yaw = world.cameraYaw() + turned;
        else room.yaw += spinning * 1.75f * dt;
        if (!stereo && world.mode() == Mode::Free) room.yaw = world.cameraYaw();
        // The edges darken when the wearer is flown fast or turned: what is seen moving at the edge of the eye is what makes people sick.
        const Basis seatNow = world.seat();
        const float rolling = std::acos(std::clamp((dot(seatNow.x, seatWas.x) + dot(seatNow.y, seatWas.y) + dot(seatNow.z, seatWas.z) - 1.0f) * 0.5f, -1.0f, 1.0f)) / std::max(dt, 1e-3f);
        seatWas = seatNow;
        const float moving = !stereo || !comfort ? 0.0f : std::max(room.seated ? 0.6f * smoothstep(0.7f, 2.4f, rolling) : world.mode() == Mode::Free ? smoothstep(20.0f, 260.0f, world.speed()) : world.mode() == Mode::Film ? 0.35f : 0.0f, std::abs(spinning));
        narrow += (0.55f * moving - narrow) * (1.0f - std::exp(-dt * 5.0f));

        note = std::max(note - dt, 0.0f);
        page += std::clamp((help || note > 0.0f ? 1.0f : 0.0f) - page, -dt * 4.0f, dt * 4.0f);
        if (help || note > 0.0f) words = help ? (hands_ ? kHands : kHelp) : kNoHeadset;
        opening = dump || jumps ? 1.0f : std::min(opening + dt / 1.6f, 1.0f);
        const float fade = world.lit() * smoothstep(0.0f, 1.0f, opening);
        if (heard) sound.hear(world.cues(), world.mode(), world.speed(), (loud ? opening * (0.35f + 0.65f * world.lit()) : 0.0f) * (asGame ? game.quiet() * static_cast<float>(game.set.loud) * 0.0125f : 1.0f));
        int w = width, h = height;
        SDL_GetWindowSizeInPixels(win, &w, &h);
        if (stereo) {
            setPace(0);
            const bool gamePage = asGame && game.panel();
            if (page <= 0.0f && !gamePage) board = false;
            else {
                if (!board) {   // it hangs where the wearer looked when it was called
                    const vr::View& v = *vr::view(0);
                    Vec3 f{-v.basis.z.x, 0.0f, -v.basis.z.z};
                    f = length(f) > 0.05f ? normalize(f) : Vec3{0.0f, 0.0f, -1.0f};
                    boardAt = v.position + f * 1.7f;
                    boardWay.x = cross(f, Vec3{0.0f, 1.0f, 0.0f}), boardWay.y = {0.0f, 1.0f, 0.0f}, boardWay.z = f * -1.0f;
                    board = true;
                }
                if (page > 0.0f) pages.set(words, words != kNoHeadset ? 1700 : 900, 26);
            }
            graveyard::Eye eyes[2];
            unsigned into_[2] = {0, 0};
            const int n = std::min(vr::viewCount(), 2);
            for (int i = 0; i < n; ++i) {
                const vr::View& v = *vr::view(i);
                eyes[i].basis.x = room.out(v.basis.x), eyes[i].basis.y = room.out(v.basis.y), eyes[i].basis.z = room.out(v.basis.z);
                eyes[i].anchor = world.cameraAt(), eyes[i].head = room.out(v.position);
                eyes[i].left = v.tanLeft, eyes[i].right = v.tanRight, eyes[i].down = v.tanDown, eyes[i].up = v.tanUp;
                into_[i] = v.framebuffer;
            }
            world.draw(eyes, n, vr::view(0)->width, vr::view(0)->height, into_, fade, narrow);
            if (gamePage && page <= 0.0f) {   // the menu, the map, the leaderboard: on a sheet before the wearer
                for (int i = 0; i < n; ++i) if (const unsigned s = vr::sheet(vr::kSheetHud, i, 1920, 1200)) {
                    glBindFramebuffer(GL_FRAMEBUFFER, s), glViewport(0, 0, 1920, 1200), glClearColor(0.0f, 0.0f, 0.0f, 0.0f), glClear(GL_COLOR_BUFFER_BIT);
                    if (i == 0) game.draw(1920, 1200, true); else game.again();
                    vr::sheetAt(vr::kSheetHud, i, boardWay, boardAt, 2.2f, 2.2f * 1200.0f / 1920.0f);
                }
            } else if (asGame) game.quietly();
            for (int i = 0; i < n && page > 0.0f && pages.width() > 0; ++i) {
                // The page hangs on a sheet the headset puts in its place itself, sharp whatever the world's pace; where it has none, in the picture.
                const float wide = words != kNoHeadset ? 2.0f : 1.1f, show = smoothstep(0.0f, 1.0f, page);
                if (const unsigned s = vr::sheet(vr::kSheetHud, i, pages.width(), pages.height())) {
                    glBindFramebuffer(GL_FRAMEBUFFER, s);
                    pages.whole(show);
                    vr::sheetAt(vr::kSheetHud, i, boardWay, boardAt, wide, wide * static_cast<float>(pages.height()) / static_cast<float>(pages.width()));
                } else {
                    const vr::View& v = *vr::view(i);
                    glBindFramebuffer(GL_FRAMEBUFFER, v.framebuffer), glViewport(0, 0, v.width, v.height);
                    pages.standing(mat4Frustum(v.tanLeft, v.tanRight, v.tanDown, v.tanUp, 0.05f, 50.0f) * mat4View(v.basis, v.position), boardAt, boardWay.x, wide, show);
                }
            }
            // Nothing is mirrored onto the screen while the headset is worn: a window swapped beside it costs a frame of the headset's time. The window is
            // blanked once, and left alone.
            if (!blanked) {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, w, h);
                glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                SDL_GL_SwapWindow(win);
                blanked = true;
            }
        } else if (worn) {
            setPace(0);   // (the headset is worn but wants no picture this frame: the window is still left alone)
        } else if (w > 0 && h > 0) {
            setPace(asGame && !game.set.sync ? 0 : 1);
            graveyard::Eye eye = world.eye(static_cast<float>(w) / static_cast<float>(h), world.mode() == Mode::Biplane ? 1.0f : zoom);
            if (asGame && game.picks()) { const float up = eye.up * 0.34f; eye.up -= up, eye.down -= up; }   // (the aeroplane to be chosen stands above the panel)
            const unsigned screen = 0;
            if (asGame && game.hides()) glBindFramebuffer(GL_FRAMEBUFFER, 0), glViewport(0, 0, w, h), glClear(GL_COLOR_BUFFER_BIT);
            else world.draw(&eye, 1, w, h, &screen, fade, 0.0f);
            trail::mark("the menu and words");
            if (asGame) world.overlay(), glBindFramebuffer(GL_FRAMEBUFFER, 0), game.draw(w, h, false), world.overlayDone(game.showing().c_str());
            if (page > 0.0f) {
                const int px = std::max(std::min(h / 45, w / 80), 11);
                pages.set(words, words != kNoHeadset ? px * 70 : px * 36, px);
                pages.flat(w, h, smoothstep(0.0f, 1.0f, page));
            }
            captionFor = std::max(captionFor - dt, 0.0f), captionShow += std::clamp((captionFor > 0.0f && page <= 0.0f ? 1.0f : 0.0f) - captionShow, -dt * 3.0f, dt * 5.0f);
            if (captionShow > 0.0f) {
                const int px = std::max(std::min(h / 50, w / 80), 11);
                foot.set(caption, px * std::clamp(static_cast<int>(caption.size()) * 3 / 5, 8, 60), px), foot.flat(w, h, 0.85f * smoothstep(0.0f, 1.0f, captionShow), true);
            }
        }
        if (jumps && w > 0 && h > 0) {
            static Jumps look;
            const int local = frame % 200;
            look.take(w, h, local, into);
            if (local == 199) {
                look.tell(jumps, frame / 200, into);
                if (frame / 200 == 5) running = false;
                const double part = into - std::floor(into / 1257.0) * 1257.0;   // (the way is 65 km long)
                into = part + 209.5, world.jumpTo(into), world.setHour(std::array<float, 6>{18.0f, 0.0f, 6.0f, 10.0f, 20.0f, 16.0f}[static_cast<std::size_t>(frame / 200) % 6]);
                if (turning) world.nextHour();
            }
        }
        if (turning && !jumps && frame % 180 == 20) world.nextHour();   // (development)
        ++frame;
        if (dump && !shots.empty()) {   // (development)
            static std::size_t shot = 0;
            static int wait = 0;
            static bool taken = true;
            if (!taken && --wait <= 0) {
                const std::string to = std::string(dump) + "." + std::to_string(shot);
                if (stereo) for (int i = 0; i < vr::viewCount(); ++i) writePng((to + (i ? ".right.png" : ".left.png")).c_str(), vr::view(i)->framebuffer, vr::view(i)->width, vr::view(i)->height);
                else writePng((to + ".png").c_str(), 0, w, h);
                world.log();
                taken = true;
            }
            while (taken && shot < shots.size()) {
                const char* c = shots[shot].c_str();
                float v[5] = {};
                wait = 20;
                if (std::sscanf(c, "look %f,%f,%f", v, v + 1, v + 2) == 3) world.look(v[0], v[1], v[2]);
                else if (std::sscanf(c, "fly %f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4) == 5) world.fly({v[0], v[1], v[2]}, v[3], v[4]);
                else if (std::sscanf(c, "watch %f,%f,%f,%f", v, v + 1, v + 2, v + 3) == 4) world.watch(static_cast<int>(v[0]), v[1], v[2], v[3]);
                else if (std::sscanf(c, "camera %f", v) == 1) world.choose(static_cast<int>(v[0])), wait = 120;
                else if (!std::strcmp(c, "film")) world.toFilm(), wait = 120;
                else if (std::sscanf(c, "craft %f", v) == 1) world.craft(static_cast<int>(v[0]));
                else if (std::sscanf(c, "hour %f", v) == 1) world.setHour(v[0]);
                else if (!std::strcmp(c, "on")) world.nextHour();
                else if (std::sscanf(c, "hit %f,%f", v, v + 1) == 2) world.hurt(static_cast<int>(v[0]), v[1]), wait = 1;
                else if (std::sscanf(c, "put %f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4) == 5) world.put({v[0], v[1], v[2]}, v[3], v[4], 50.0f), wait = 1;
                else if (!std::strcmp(c, "hunt")) world.hunt(), wait = 1;
                else if (std::sscanf(c, "clock %f", v) == 1) wait = std::max(static_cast<int>((static_cast<double>(v[0]) - static_cast<double>(SDL_GetTicks()) * 0.001) * 61.0), 1);   // (so long after the start)
                else if (!std::strncmp(c, "page ", 5)) game.go(std::string(c + 5)), wait = 2;
                else if (!std::strcmp(c, "say")) logMessage("game: %s; the pointer %s", game.log().c_str(), SDL_CursorVisible() ? "shown" : "hidden"), wait = 1;
                else if (std::sscanf(c, "shot %f,%f", v, v + 1) == 2) world.struckBy(static_cast<int>(v[0]), static_cast<int>(v[1]), 0), wait = 1;   // (a bullet of the first player that hurts: the part, the cell)
                else if (std::sscanf(c, "lift %f", v) == 1) world.lift(v[0]), wait = 1;
                else if (!std::strcmp(c, "faint")) world.faints(), wait = 1;
                else if (!std::strcmp(c, "burst")) world.bursts(), wait = 1;
                else if (!std::strcmp(c, "have")) world.have(), wait = 1;
                else if (!std::strcmp(c, "airs")) world.airs(), wait = 1;
                else if (!std::strcmp(c, "anger")) world.anger(), wait = 1;
                else if (std::sscanf(c, "swarm %f", v) == 1) world.swarm(v[0]), wait = 1;
                else if (std::sscanf(c, "gift %f,%f,%f", v, v + 1, v + 2) == 3) { const graveyard::Flyer me = world.me(); world.gift(60000 + static_cast<int>(shot), static_cast<match::Gift>(static_cast<int>(v[0])), me.at + me.turn.forward() * v[1] + me.turn.x * v[2]), wait = 1; }   // (the kind, metres ahead, to the right: only here)
                else if (!std::strcmp(c, "ram")) world.ram(), wait = 1;
                else if (std::sscanf(c, "power %f", v) == 1) { const int k = std::clamp(static_cast<int>(v[0]), 0, match::kPowers); world.power(static_cast<match::Power>(k), match::kHolds[k].seconds, match::kHolds[k].many), wait = 1; }   // (without the server: only we see it)
                else if (std::sscanf(c, "seat %f", v) == 1) world.seat(v[0] > 0.5f), wait = 1;
                else if (!std::strcmp(c, "sting")) world.stings(), wait = 1;
                else if (std::sscanf(c, "ram %f", v) == 1) world.ram(v[0]), wait = 1;
                else if (std::sscanf(c, "plug %f", v) == 1) {   // 1 a flight stick, 2 a game pad
                    SDL_VirtualJoystickDesc d;
                    SDL_INIT_INTERFACE(&d);
                    d.type = static_cast<Uint16>(v[0] > 1.5f ? SDL_JOYSTICK_TYPE_GAMEPAD : SDL_JOYSTICK_TYPE_FLIGHT_STICK), d.naxes = v[0] > 1.5f ? 6 : 4, d.nbuttons = v[0] > 1.5f ? 15 : 12, d.nhats = v[0] > 1.5f ? 0 : 1, d.name = v[0] > 1.5f ? "Pretended pad" : "Pretended stick";
                    if (made) SDL_DetachVirtualJoystick(SDL_GetJoystickID(made)), SDL_CloseJoystick(made);
                    made = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
                    if (!made) logMessage("graveyard: no pretended stick: %s", SDL_GetError());
                }
                else if (std::sscanf(c, "axis %f,%f", v, v + 1) == 2) SDL_SetJoystickVirtualAxis(made, static_cast<int>(v[0]), static_cast<Sint16>(v[1] * 32767.0f)), wait = 2;
                else if (std::sscanf(c, "press %f,%f", v, v + 1) == 2) SDL_SetJoystickVirtualButton(made, static_cast<int>(v[0]), v[1] > 0.5f), wait = 2;
                else if (std::sscanf(c, "hat %f", v) == 1) SDL_SetJoystickVirtualHat(made, 0, static_cast<Uint8>(v[0])), wait = 2;
                else if (std::sscanf(c, "mouse %f,%f", v, v + 1) == 2) drag[0] = v[0], drag[1] = v[1], wait = 1;
                else if (!std::strncmp(c, "down ", 5) || !std::strncmp(c, "up ", 3)) {   // a key by its name: down and up
                    SDL_Event k{};
                    k.type = c[0] == 'd' ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP, k.key.scancode = SDL_GetScancodeFromName(std::strchr(c, ' ') + 1);
                    SDL_PushEvent(&k), wait = 1;
                }
                else if (std::sscanf(c, "into %f", v) == 1) world.jumpTo(static_cast<double>(v[0]));
                else if (std::sscanf(c, "wheel %f", v) == 1) { SDL_Event e{}; e.type = SDL_EVENT_MOUSE_WHEEL, e.wheel.y = v[0], SDL_PushEvent(&e), wait = 40; }
                else if (std::sscanf(c, "wait %f", v) == 1) wait = static_cast<int>(v[0]);
                ++shot, taken = false;
            }
            if (taken) running = false;
        }
        const bool last = frames > 0 && frame >= frames;
        if (last && dump && !stereo) writePng(dump, 0, w, h);
        if (last && dump && stereo)
            for (int i = 0; i < vr::viewCount(); ++i) writePng((std::string(dump) + (i ? ".right.png" : ".left.png")).c_str(), vr::view(i)->framebuffer, vr::view(i)->width, vr::view(i)->height);
#ifdef _WIN32
        if (wantedPicture || (grab && last)) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            if (!clip(w, h, grab)) logMessage("graveyard: the clipboard would not take the picture");
        }
#endif
        if (wantedPicture) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            if (saving.joinable()) saving.join();
            saving = savePicture(w, h);
            wantedPicture = false;
        }
        if (worn) trail::mark("handing to the headset"), vr::endFrame();
        if (std::getenv("MC_NOVSYNC")) glFinish();
        trail::mark("showing the picture");
        if (!worn) blanked = false, SDL_GL_SwapWindow(win);
        if (!worn) {   // The card is let to be one frame behind, no more. Some drivers (seen: Intel) otherwise take frame after frame and then stand still to catch up.
            trail::mark("waiting for the card");
            const Uint64 asked = SDL_GetTicksNS();
            const GLsync sent = glFenceSync(0x9117 /* GL_SYNC_GPU_COMMANDS_COMPLETE */, 0);
            if (queued) glClientWaitSync(queued, 1 /* GL_SYNC_FLUSH_COMMANDS_BIT */, 1000000000ull), glDeleteSync(queued);
            queued = sent;
            ten.waited += static_cast<double>(SDL_GetTicksNS() - asked) * 1e-6;
        }
        if (++ten.frames; asGame && SDL_GetTicksNS() - ten.from >= 10000000000ull) {
            if (ten.from) logMessage("graveyard: the last 10 s: %.1f frames a second; of each, %.1f ms waited for the card", ten.frames * 1e9 / static_cast<double>(SDL_GetTicksNS() - ten.from), ten.waited / ten.frames);
            ten = {SDL_GetTicksNS(), 0, 0.0};
        }
        trail::mark("the frame's end");
        if (last) running = false;
    }
    watch.stop();
    if (frames > 0 || asGame) {
        logMessage("graveyard: %d frames, %.1f a second, %d late", frame, static_cast<double>(frame) * 1e9 / static_cast<double>(std::max<Uint64>(SDL_GetTicksNS() - began, 1)), slow);
        world.log();
        if (!times.empty()) {
            std::sort(times.begin(), times.end());
            const auto at = [&](double q) { return static_cast<double>(times[std::min(times.size() - 1, static_cast<std::size_t>(q * static_cast<double>(times.size())))]) * 1000.0; };
            logMessage("graveyard: frame ms median %.2f, 95%% %.2f, 99%% %.2f, worst %.2f", at(0.5), at(0.95), at(0.99), static_cast<double>(times.back()) * 1000.0);
        }
    }
    if (asGame) game.stop();
    if (heard) sound.stop();
    if (made) SDL_CloseJoystick(made);
    sticks.stop();
    if (saving.joinable()) saving.join();
    if (vr::running()) vr::shutdown();
    world.stop();
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
