// The Atlas inside the game: drawing (plutovg, on the CPU, into one surface shown as a texture). Coordinates are the
// page's CSS pixels ("logical"): the canvas is scaled to the window. Text goes through a glyph cache (blitted when the
// transform is only a scale and a move; drawn as paths otherwise), the page's drawings (SVG) through a picture cache.
// A frame is recorded first (begin ... end): each drawing with its transform, clip and a hash. end() compares it
// with the frame before and paints again only the parts that changed (in 32-pixel tiles), split among the raster
// threads; it returns those rectangles, the only ones to upload.
#pragma once
#include <functional>
#include <memory>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

typedef struct plutovg_surface plutovg_surface_t;
typedef struct plutovg_canvas plutovg_canvas_t;
typedef struct plutovg_font_face plutovg_font_face_t;
typedef struct plutovg_path plutovg_path_t;

namespace atlas {

struct Col {
    float r = 0, g = 0, b = 0, a = 1;
    Col() {}
    Col(float R, float G, float B, float A = 1) : r(R), g(G), b(B), a(A) {}
    Col alpha(float k) const { return Col(r, g, b, a * k); }
    bool none() const { return a <= 0; }
};
inline Col hex(uint32_t rgb, float a = 1) { return Col(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a); }
Col parseColor(const std::string& s, bool* ok = nullptr);   // #rgb #rrggbb rgba() and a few names
Col mix(Col a, Col b, float t);

// the page's colours (:root)
namespace C {
extern const Col paper, paper2, paper3, ink, inkSoft, line, flesh, blood, ok, gold, blue, night, wall, floor, black, white, none;
}

enum Font { HAND, HAND_B, MONO, MONO_B };
// the page's corners: "6px 12px 8px 14px" (top-left, top-right, bottom-right, bottom-left)
struct R4 { float tl = 0, tr = 0, br = 0, bl = 0; R4() {} R4(float r) : tl(r), tr(r), br(r), bl(r) {} R4(float a, float b, float c, float d) : tl(a), tr(b), br(c), bl(d) {} };
extern const R4 kR;   // --r: 8px 11px 7px 12px

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    Rect() {}
    Rect(float X, float Y, float W, float H) : x(X), y(Y), w(W), h(H) {}
    bool in(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    float r() const { return x + w; } float b() const { return y + h; }
    float cx() const { return x + w / 2; } float cy() const { return y + h / 2; }
    Rect inset(float d) const { return Rect(x + d, y + d, w - 2 * d, h - 2 * d); }
    Rect inset(float dx, float dy) const { return Rect(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
    bool overlaps(const Rect& o) const { return x < o.r() && o.x < r() && y < o.b() && o.y < b(); }
};

struct IconOpt { bool gray = false; float alpha = 1; };   // gray: the page's "grayscale(1) contrast(.75)"

struct IRect { int x, y, w, h; };

class Gfx {
public:
    ~Gfx();
    // a frame of w x h device pixels at `scale` device pixels per logical one: recorded until end()
    void begin(int w, int h, float scale);
    // paints what changed since the frame before; returns those rectangles (device pixels)
    const std::vector<IRect>& end();
    void invalidate() { full = true; }   // (the next frame is painted whole)
    const uint32_t* pixels() const;   // premultiplied ARGB, w * h
    int pw = 0, ph = 0; float s = 1, W = 0, H = 0;

    void save(); void restore();
    void translate(float x, float y); void rotate(float deg, float cx, float cy); void scaleAt(float k, float cx, float cy);
    void clip(const Rect& r);                       // (intersects the current clip)
    void clipCircle(float cx, float cy, float r);   // (text inside is drawn as paths: slower, for transitions)
    void opacity(float a);                          // multiplies what follows (until restore)
    bool visible(const Rect& r) const;              // (r, in the current transform) touches the clip at all

    void fill(const Rect& r, Col c);
    void rrect(const Rect& r, R4 rad, Col fill, Col stroke = C::none, float lw = 0, float dash = 0, float gap = 0);
    void ellipse(float cx, float cy, float rx, float ry, Col fill, Col stroke = C::none, float lw = 0);
    void line(float x1, float y1, float x2, float y2, Col c, float lw, bool round = true, float dash = 0, float gap = 0);
    void path(const std::string& d, Col fill, Col stroke = C::none, float lw = 0);   // an SVG path's "d"
    void shadow(const Rect& r, R4 rad, float dx, float dy, Col c);                   // the page's hard box-shadows
    void radial(const Rect& r, float cx, float cy, float rx, float ry, Col inner, Col outer, float stop = 1);   // an ellipse's gradient over r
    void vgrad(const Rect& r, Col top, Col bottom);

    // text: y is the top of the line; lineH is size * 1.4 (the page's line-height), the baseline in it
    float textW(Font f, float size, const std::string& t);
    void text(Font f, float size, float x, float y, const std::string& t, Col c, int align = 0);   // align: 0 left, 1 centre (x: middle), 2 right (x: end)
    std::vector<std::string> wrap(Font f, float size, const std::string& t, float width);
    float ascent(Font f, float size);
    // the page's drawings: ICON[name] or any <svg> text, fitted in r
    void icon(const std::string& svg, const Rect& r, IconOpt o = IconOpt());
    void iconNamed(const std::string& name, const Rect& r, IconOpt o = IconOpt());

    // a backdrop that doesn't change: what draw() draws is painted once and kept (while key and the size stay)
    void backdrop(const std::string& key, const std::function<void()>& draw);

    struct Glyph { int w = 0, h = 0, ox = 0, oy = 0; float adv = 0; std::vector<uint8_t> a; };
    struct ClipSt { float x0, y0, x1, y1; bool circ; float ccx, ccy, cr; };   // device pixels
    struct Op {
        int t = 0, clip = 0; float m[6];
        Rect r; R4 rad; Col c1, c2; float f[6] = {0, 0, 0, 0, 0, 0};
        std::shared_ptr<plutovg_path_t> path;
        std::string str; int font = 0; float size = 0;
        std::vector<std::pair<const Glyph*, int>> gl;   // O_TEXT: the glyphs and their device x (f[0]: the baseline's device y)
        plutovg_surface_t* pic = nullptr;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // device box (clipped)
        uint64_t h = 0;
    };
private:
    plutovg_surface_t* surf = nullptr;
    bool full = true;
    // recording
    struct St { float m[6]; float op; int clip; };
    float m[6] = {1, 0, 0, 1, 0, 0}; float op = 1; int clipIx = 0;
    std::vector<St> stack;
    std::vector<ClipSt> clips;
    std::vector<Op>* ops = nullptr;
    std::vector<std::unique_ptr<std::vector<Op>>> opLists;
    struct Prev { uint64_t h; int x0, y0, x1, y1; };
    std::vector<Prev> prev;
    std::vector<IRect> dirty;
    std::string bdKey; std::vector<uint32_t> bdPx;
    // caches (filled while recording, only read while painting)
    std::unordered_map<uint64_t, Glyph> glyphs;
    struct Pic { plutovg_surface_t* s = nullptr; uint32_t used = 0; };
    std::unordered_map<std::string, Pic> pics; uint32_t frame = 0;
    const Glyph& glyph(int faceIx, float px, uint32_t cp);
    Op& add(int type, const Rect& localBox, float pad);
    void paint(const std::vector<Op>& list, uint32_t* dst, int stride, const std::vector<IRect>& targets, const uint32_t* backdrop);
};
uint32_t utf8Next(const std::string& s, size_t& i);
std::string utf8Lower(const std::string& s);

}  // namespace atlas
