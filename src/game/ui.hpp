// Lines, plates and letters over the picture, for the menus and the boards: measured in 1/1080 of the picture's height, whatever its size.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/mathx.hpp"
#include "gfx/gl.hpp"

namespace game {

using mc::Vec2;
using mc::Vec4;

// What the player does to it, this frame.
struct Hands {
    float x = -1.0f, y = -1.0f;                        // the mouse, in pixels
    bool moved = false, down = false, click = false;   // held; just pressed
    int up = 0, along = 0, tab = 0, next = 0;          // keys: how many steps down, to the right, to the next page, to the next thing of all
    bool enter = false, back = false, erase = false;
    float wheel = 0.0f;
    std::string typed;
};

class Ui {
public:
    enum Face { Text, Strong, Deco, Mono };
    bool start();
    void begin(int w, int h, const Hands& hands, float letters);
    void flush();                                      // all of it into what is bound
    float wide() const { return w_ / unit_; }          // in units; it is 1080 high
    Hands hands;                                       // (the mouse in units)

    void plate(float x, float y, float w, float h, Vec4 c);
    void fade(float x, float y, float w, float h, Vec4 top, Vec4 foot, bool across = false);
    void line(Vec2 a, Vec2 b, float thick, Vec4 c);
    void frame(float x, float y, float w, float h, float thick, Vec4 c);
    void tri(Vec2 a, Vec2 b, Vec2 c, Vec4 col);
    void wedge(Vec2 a, Vec2 b, Vec2 c, Vec4 col);       // the same without its edges smoothed: many side by side
    void ring(Vec2 at, float r, float thick, Vec4 c, float from = 0.0f, float to = mc::kTau);
    void disc(Vec2 at, float r, Vec4 c);
    void image(unsigned texture, float x, float y, float w, float h, mc::Vec4 part, Vec4 c);
    // Its width. side 0: it begins at x, 1: its middle is there, 2: it ends there. y: the top of the line.
    float text(float x, float y, float size, const std::string& s, Vec4 c, int side = 0, Face face = Text, float apart = 0.0f);
    // Only what lies between these two heights is drawn, and folded by so much towards a line (a flap that turns over). No arguments: all of it again.
    void leaf(float top = -1e9f, float foot = 1e9f, float hinge = 0.0f, float fold = 1.0f) { top_ = top, foot_ = foot, hinge_ = hinge, fold_ = fold; }
    float widthOf(float size, const std::string& s, Face face = Text, float apart = 0.0f);
    // The same as text(), but never wider than this: smaller letters where it would not fit (the panels are as wide as they are, whatever size the letters were set to).
    float fit(float x, float y, float size, const std::string& s, Vec4 c, float room, int side = 0, Face face = Text, float apart = 0.0f);

private:
    struct Point { float x, y, u, v; float c[4]; float kind; };
    struct Run { unsigned texture; std::size_t from, many; };
    struct Word { unsigned texture = 0; int w = 0, h = 0; long used = 0; };
    const Word& word(int px, const std::string& s, Face face, int apart);
    void quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Vec4 ca, Vec4 cb, Vec4 cc, Vec4 cd, Vec4 uv, float kind, unsigned texture);
    std::vector<Point> points_;
    std::vector<Run> runs_;
    std::map<std::string, Word> words_;
    unsigned program_ = 0, array_ = 0, buffer_ = 0;
    float w_ = 1.0f, h_ = 1.0f, unit_ = 1.0f, letters_ = 1.0f;
    long now_ = 0;
    float top_ = -1e9f, foot_ = 1e9f, hinge_ = 0.0f, fold_ = 1.0f;
};

}  // namespace game
