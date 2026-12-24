// The Atlas inside the game: drawing. See gfx.h.
#include "gfx.h"
#include "json.h"
#include <plutovg.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "../raster.h"

namespace atlas {
#include "atlas_fonts.inc"

namespace C {
const Col paper = hex(0xe2dbcf), paper2 = hex(0xece6dc), paper3 = hex(0xf6f2ec), ink = hex(0x3f3c39), inkSoft = hex(0x6b665f), line = hex(0xc3baab),
          flesh = hex(0xc99694), blood = hex(0x8c2a2a), ok = hex(0x3d6b3a), gold = hex(0x8a6d1f), blue = hex(0x2f4a66), night = hex(0x0c0a09),
          wall = hex(0x2b211b), floor = hex(0x5b4a3e), black = hex(0x000000), white = hex(0xffffff), none = Col(0, 0, 0, 0);
}
const R4 kR(8, 11, 7, 12);

uint32_t utf8Next(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = c & (0x3F >> n);
    while (n-- > 0 && i < s.size()) cp = cp << 6 | ((unsigned char)s[i++] & 0x3F);
    return cp;
}
std::string utf8Lower(const std::string& s) { std::string o = s; for (auto& c : o) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return o; }

Col mix(Col a, Col b, float t) { return Col(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
Col parseColor(const std::string& v, bool* ok) {
    if (ok) *ok = true;
    std::string s = utf8Lower(v);
    if (s.size() == 4 && s[0] == '#') { unsigned x = (unsigned)strtoul(s.c_str() + 1, nullptr, 16); return Col(((x >> 8) & 15) / 15.f, ((x >> 4) & 15) / 15.f, (x & 15) / 15.f); }
    if (s.size() == 7 && s[0] == '#') return hex((uint32_t)strtoul(s.c_str() + 1, nullptr, 16));
    if (!s.compare(0, 4, "rgba") || !s.compare(0, 3, "rgb")) {
        float c[4] = {0, 0, 0, 1}; int n = 0; size_t p = s.find('(') + 1;
        while (n < 4 && p < s.size()) { c[n++] = (float)atof(s.c_str() + p); p = s.find(',', p); if (p == std::string::npos) break; p++; }
        return Col(c[0] / 255, c[1] / 255, c[2] / 255, c[3]);
    }
    if (s == "white") return C::white;
    if (s == "black" || s == "currentcolor") return C::black;
    if (ok) *ok = s != "none" && s != "transparent";
    return C::none;
}

// ---- fonts (one copy per thread: plutovg's font faces keep caches and aren't shared between threads)
static thread_local plutovg_font_face_t* g_faces[4];
static plutovg_font_face_t* loadFace(int i) {
    if (!g_faces[i]) {
        const unsigned char* d[4] = {kFontHand, kFontHandBold, kFontMono, kFontMonoBold};
        unsigned n[4] = {sizeof kFontHand, sizeof kFontHandBold, sizeof kFontMono, sizeof kFontMonoBold};
        g_faces[i] = plutovg_font_face_load_from_data(d[i], n[i], 0, nullptr, nullptr);
    }
    return g_faces[i];
}
// Kalam has no arrows, ticks or shapes: those come from the monospace font
static bool handHas(uint32_t cp) {
    if ((cp >= 0x2190 && cp <= 0x21FF) || (cp >= 0x2700 && cp <= 0x27BF) || (cp >= 0x25A0 && cp <= 0x25FF) || (cp >= 0x2600 && cp <= 0x26FF)) return false;
    return true;
}
static int faceIx(Font f, uint32_t cp) {
    bool bold = f == HAND_B || f == MONO_B;
    if ((f == HAND || f == HAND_B) && !handHas(cp)) return bold ? 3 : 2;
    return (int)f;
}

// ---- a recorded drawing
enum OpT { O_FILL, O_RRECT, O_ELLIPSE, O_LINE, O_PATH, O_RADIAL, O_VGRAD, O_TEXT, O_TEXTPATH, O_ICON, O_BACKDROP };

namespace {
struct Hash {
    uint64_t v = 1469598103934665603ull;
    void bytes(const void* p, size_t n) { const unsigned char* b = (const unsigned char*)p; for (size_t i = 0; i < n; i++) { v ^= b[i]; v *= 1099511628211ull; } }
    template <class T> void add(const T& x) { bytes(&x, sizeof x); }
    void str(const std::string& s) { size_t n = s.size(); add(n); bytes(s.data(), n); }
};
void matMul(float* o, const float* a, const float* b) {   // o = (apply a, then b)
    float r[6] = {a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3], a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3],
                  a[4] * b[0] + a[5] * b[2] + b[4], a[4] * b[1] + a[5] * b[3] + b[5]};
    memcpy(o, r, sizeof r);
}
void mapBox(const float* m, const Rect& r, float& x0, float& y0, float& x1, float& y1) {
    float xs[4] = {r.x, r.r(), r.x, r.r()}, ys[4] = {r.y, r.y, r.b(), r.b()};
    x0 = y0 = 1e30f; x1 = y1 = -1e30f;
    for (int i = 0; i < 4; i++) {
        float X = m[0] * xs[i] + m[2] * ys[i] + m[4], Y = m[1] * xs[i] + m[3] * ys[i] + m[5];
        x0 = std::min(x0, X); y0 = std::min(y0, Y); x1 = std::max(x1, X); y1 = std::max(y1, Y);
    }
}
plutovg_matrix_t pm(const float* m) { plutovg_matrix_t r = {m[0], m[1], m[2], m[3], m[4], m[5]}; return r; }
}  // namespace

// ---- the frame
Gfx::~Gfx() {
    for (auto& p : pics) plutovg_surface_destroy(p.second.s);
    if (surf) plutovg_surface_destroy(surf);
}
void Gfx::begin(int w, int h, float scale) {
    if (!surf || w != pw || h != ph) {
        if (surf) plutovg_surface_destroy(surf);
        surf = plutovg_surface_create(w, h); pw = w; ph = h; full = true;
    }
    if (scale != s) { glyphs.clear(); full = true; }
    s = scale; W = w / s; H = h / s;
    float m0[6] = {s, 0, 0, s, 0, 0}; memcpy(m, m0, sizeof m);
    op = 1; stack.clear();
    clips.clear(); clips.push_back({0, 0, (float)w, (float)h, false, 0, 0, 0}); clipIx = 0;
    if (opLists.empty()) opLists.emplace_back(new std::vector<Op>());
    ops = opLists[0].get(); ops->clear();
    frame++;
    if (pics.size() > 600) {   // (pictures not drawn for a while go)
        for (auto it = pics.begin(); it != pics.end();) { if (frame - it->second.used > 120) { plutovg_surface_destroy(it->second.s); it = pics.erase(it); } else ++it; }
    }
    if (glyphs.size() > 6000) { glyphs.clear(); full = true; }
}
const uint32_t* Gfx::pixels() const { return (const uint32_t*)plutovg_surface_get_data(surf); }

void Gfx::save() { stack.push_back({{m[0], m[1], m[2], m[3], m[4], m[5]}, op, clipIx}); }
void Gfx::restore() { if (stack.empty()) return; memcpy(m, stack.back().m, sizeof m); op = stack.back().op; clipIx = stack.back().clip; stack.pop_back(); }
void Gfx::translate(float x, float y) { float t[6] = {1, 0, 0, 1, x, y}; matMul(m, t, m); }
void Gfx::rotate(float deg, float cx, float cy) {
    float a = deg * 3.14159265f / 180, c = std::cos(a), sn = std::sin(a);
    float t1[6] = {1, 0, 0, 1, -cx, -cy}, r[6] = {c, sn, -sn, c, 0, 0}, t2[6] = {1, 0, 0, 1, cx, cy}, k[6];
    matMul(k, t1, r); matMul(k, k, t2); matMul(m, k, m);
}
void Gfx::scaleAt(float kk, float cx, float cy) {
    float t1[6] = {1, 0, 0, 1, -cx, -cy}, r[6] = {kk, 0, 0, kk, 0, 0}, t2[6] = {1, 0, 0, 1, cx, cy}, k[6];
    matMul(k, t1, r); matMul(k, k, t2); matMul(m, k, m);
}
void Gfx::opacity(float a) { op *= a; }
void Gfx::clip(const Rect& r) {
    float x0, y0, x1, y1; mapBox(m, r, x0, y0, x1, y1);
    ClipSt c = clips[clipIx];
    c.x0 = std::max(c.x0, x0); c.y0 = std::max(c.y0, y0); c.x1 = std::min(c.x1, x1); c.y1 = std::min(c.y1, y1);
    clips.push_back(c); clipIx = (int)clips.size() - 1;
}
void Gfx::clipCircle(float cx, float cy, float r) {
    ClipSt c = clips[clipIx];
    c.circ = true; c.ccx = m[0] * cx + m[2] * cy + m[4]; c.ccy = m[1] * cx + m[3] * cy + m[5]; c.cr = r * std::sqrt(std::fabs(m[0] * m[3] - m[1] * m[2]));
    c.x0 = std::max(c.x0, c.ccx - c.cr); c.y0 = std::max(c.y0, c.ccy - c.cr); c.x1 = std::min(c.x1, c.ccx + c.cr); c.y1 = std::min(c.y1, c.ccy + c.cr);
    clips.push_back(c); clipIx = (int)clips.size() - 1;
}
bool Gfx::visible(const Rect& r) const {
    float x0, y0, x1, y1; mapBox(m, r, x0, y0, x1, y1);
    const ClipSt& c = clips[clipIx];
    return x0 < c.x1 && y0 < c.y1 && x1 > c.x0 && y1 > c.y0;
}
// a drawing: its device box (local box through the transform, `pad` logical pixels more, clipped); a dummy when
// nothing of it shows (t = -1: not kept)
Gfx::Op& Gfx::add(int type, const Rect& lb, float pad) {
    static thread_local Op dummy;
    float x0, y0, x1, y1; mapBox(m, Rect(lb.x - pad, lb.y - pad, lb.w + 2 * pad, lb.h + 2 * pad), x0, y0, x1, y1);
    const ClipSt& c = clips[clipIx];
    x0 = std::max(x0 - 1, c.x0); y0 = std::max(y0 - 1, c.y0); x1 = std::min(x1 + 1, c.x1); y1 = std::min(y1 + 1, c.y1);
    if (x1 <= x0 || y1 <= y0 || op <= 0) { dummy = Op(); dummy.t = -1; return dummy; }
    ops->emplace_back();
    Op& o = ops->back();
    o.t = type; o.clip = clipIx; memcpy(o.m, m, sizeof m);
    o.x0 = (int)std::floor(x0); o.y0 = (int)std::floor(y0); o.x1 = (int)std::ceil(x1); o.y1 = (int)std::ceil(y1);
    return o;
}
static Col withOp(Col c, float op) { return Col(c.r, c.g, c.b, c.a * op); }
static uint64_t finish(Gfx::Op& o, const Gfx::ClipSt& c) {   // the hash: everything that decides the pixels
    Hash h; h.add(o.t); h.bytes(o.m, sizeof o.m); h.add(o.r); h.add(o.rad); h.add(o.c1); h.add(o.c2); h.bytes(o.f, sizeof o.f);
    h.str(o.str); h.add(o.font); h.add(o.size); h.add(o.pic); h.add(c.x0); h.add(c.y0); h.add(c.x1); h.add(c.y1); h.add((int)c.circ); h.add(c.ccx); h.add(c.ccy); h.add(c.cr); h.add(o.x0); h.add(o.y0); h.add(o.x1); h.add(o.y1);
    return h.v;
}

void Gfx::fill(const Rect& r, Col c) {
    if (c.none()) return;
    Op& o = add(O_FILL, r, 0); if (o.t < 0) return;
    o.r = r; o.c1 = withOp(c, op); o.h = finish(o, clips[o.clip]);
}
void Gfx::rrect(const Rect& r, R4 rad, Col fill, Col stroke, float lw, float dash, float gap) {
    if (r.w <= 0 || r.h <= 0 || (fill.none() && (stroke.none() || lw <= 0))) return;
    Op& o = add(O_RRECT, r, 0); if (o.t < 0) return;
    o.r = r; o.rad = rad; o.c1 = withOp(fill, op); o.c2 = withOp(stroke, op); o.f[0] = lw; o.f[1] = dash; o.f[2] = gap;
    o.h = finish(o, clips[o.clip]);
}
void Gfx::ellipse(float cx, float cy, float rx, float ry, Col fill, Col stroke, float lw) {
    Op& o = add(O_ELLIPSE, Rect(cx - rx, cy - ry, 2 * rx, 2 * ry), 0); if (o.t < 0) return;
    o.c1 = withOp(fill, op); o.c2 = withOp(stroke, op); o.f[0] = cx; o.f[1] = cy; o.f[2] = rx; o.f[3] = ry; o.f[4] = lw;
    o.h = finish(o, clips[o.clip]);
}
void Gfx::line(float x1, float y1, float x2, float y2, Col c, float lw, bool round, float dash, float gap) {
    Op& o = add(O_LINE, Rect(std::min(x1, x2), std::min(y1, y2), std::fabs(x2 - x1), std::fabs(y2 - y1)), lw); if (o.t < 0) return;
    o.c1 = withOp(c, op); o.f[0] = x1; o.f[1] = y1; o.f[2] = x2; o.f[3] = y2; o.f[4] = lw; o.f[5] = dash; o.r = Rect(gap, round ? 1.f : 0.f, 0, 0);
    o.h = finish(o, clips[o.clip]);
}
void Gfx::path(const std::string& d, Col fill, Col stroke, float lw) {
    plutovg_path_t* p = plutovg_path_create();
    if (!plutovg_path_parse(p, d.c_str(), (int)d.size())) { plutovg_path_destroy(p); return; }
    plutovg_rect_t e; plutovg_path_extents(p, &e, false);
    Op& o = add(O_PATH, Rect(e.x, e.y, e.w, e.h), stroke.none() ? 0 : lw); if (o.t < 0) { plutovg_path_destroy(p); return; }
    o.path.reset(p, plutovg_path_destroy); o.str = d; o.c1 = withOp(fill, op); o.c2 = withOp(stroke, op); o.f[0] = lw;
    o.h = finish(o, clips[o.clip]);
}
void Gfx::shadow(const Rect& r, R4 rad, float dx, float dy, Col c) { rrect(Rect(r.x + dx, r.y + dy, r.w, r.h), rad, c); }
void Gfx::radial(const Rect& r, float cx, float cy, float rx, float ry, Col inner, Col outer, float stop) {
    Op& o = add(O_RADIAL, r, 0); if (o.t < 0) return;
    o.r = r; o.c1 = withOp(inner, op); o.c2 = withOp(outer, op); o.f[0] = cx; o.f[1] = cy; o.f[2] = rx; o.f[3] = ry; o.f[4] = stop;
    o.h = finish(o, clips[o.clip]);
}
void Gfx::vgrad(const Rect& r, Col top, Col bottom) {
    Op& o = add(O_VGRAD, r, 0); if (o.t < 0) return;
    o.r = r; o.c1 = withOp(top, op); o.c2 = withOp(bottom, op); o.h = finish(o, clips[o.clip]);
}

// ---- text
float Gfx::ascent(Font f, float size) { float a, d, g; plutovg_font_face_get_metrics(loadFace((int)f), size, &a, &d, &g, nullptr); return a; }
float Gfx::textW(Font f, float size, const std::string& t) {
    float w = 0;
    for (size_t i = 0; i < t.size();) {
        uint32_t cp = utf8Next(t, i); float adv;
        plutovg_font_face_get_glyph_metrics(loadFace(faceIx(f, cp)), size, cp, &adv, nullptr, nullptr);
        w += adv;
    }
    return w;
}
const Gfx::Glyph& Gfx::glyph(int fi, float px, uint32_t cp) {
    uint64_t key = (uint64_t)cp | (uint64_t)fi << 21 | (uint64_t)(int)(px * 4) << 37;
    auto it = glyphs.find(key);
    if (it != glyphs.end()) return it->second;
    Glyph& g = glyphs[key];
    plutovg_font_face_t* fc = loadFace(fi);
    float a, d, lg; plutovg_font_face_get_metrics(fc, px, &a, &d, &lg, nullptr);
    float adv; plutovg_font_face_get_glyph_metrics(fc, px, cp, &adv, nullptr, nullptr);
    g.adv = adv;
    int pad = (int)(px * 0.4f) + 2, w = (int)adv + 2 * pad, h = (int)(a - d) + 2 * pad;
    if (w <= 0 || h <= 0 || w > 2000 || h > 2000) return g;
    plutovg_surface_t* sf = plutovg_surface_create(w, h);
    plutovg_canvas_t* c = plutovg_canvas_create(sf);
    plutovg_path_t* p = plutovg_path_create();
    plutovg_font_face_get_glyph_path(fc, px, (float)pad, (float)pad + a, cp, p);
    plutovg_canvas_add_path(c, p); plutovg_canvas_set_rgba(c, 1, 1, 1, 1); plutovg_canvas_fill(c);
    const uint32_t* px32 = (const uint32_t*)plutovg_surface_get_data(sf); int st = plutovg_surface_get_stride(sf) / 4;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (px32[y * st + x] >> 24) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    if (x1 >= 0) {
        g.w = x1 - x0 + 1; g.h = y1 - y0 + 1; g.ox = x0 - pad; g.oy = y0 - pad - (int)std::lround(a);
        g.a.resize((size_t)g.w * g.h);
        for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++) g.a[(size_t)y * g.w + x] = (uint8_t)(px32[(y0 + y) * st + x0 + x] >> 24);
    }
    plutovg_path_destroy(p); plutovg_canvas_destroy(c); plutovg_surface_destroy(sf);
    return g;
}
void Gfx::text(Font f, float size, float x, float y, const std::string& t, Col c, int align) {
    if (t.empty() || c.a * op <= 0) return;
    float tw = textW(f, size, t);
    if (align) x -= align == 1 ? tw / 2 : tw;
    float a, d, gp; plutovg_font_face_get_metrics(loadFace((int)f), size, &a, &d, &gp, nullptr);
    float base = y + (1.4f * size - (a - d)) / 2 + a;   // (the page's line box: line-height 1.4, the font's ascent + descent in its middle)
    bool simple = std::fabs(m[1]) < 1e-4f && std::fabs(m[2]) < 1e-4f && std::fabs(m[0] - m[3]) < 1e-4f && m[0] > 0 && !clips[clipIx].circ;
    Op& o = add(simple ? O_TEXT : O_TEXTPATH, Rect(x, y, tw, 1.4f * size), size * 0.45f); if (o.t < 0) return;
    o.str = t; o.font = (int)f; o.size = size; o.c1 = withOp(c, op); o.f[1] = x; o.f[2] = base;
    if (simple) {   // (the glyphs now: painting only reads them; the box: theirs)
        float px = size * m[0], dx = m[4] + x * m[0], dy = m[5] + base * m[3];
        o.f[0] = (float)std::lround(dy);
        int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -(1 << 30), by1 = -(1 << 30);
        for (size_t i = 0; i < t.size();) {
            uint32_t cp = utf8Next(t, i);
            const Glyph& g = glyph(faceIx(f, cp), px, cp);
            int gx = (int)std::lround(dx);
            if (g.w) { o.gl.push_back({&g, gx}); bx0 = std::min(bx0, gx + g.ox); bx1 = std::max(bx1, gx + g.ox + g.w); by0 = std::min(by0, (int)o.f[0] + g.oy); by1 = std::max(by1, (int)o.f[0] + g.oy + g.h); }
            dx += g.adv;
        }
        const ClipSt& cl = clips[o.clip];
        o.x0 = std::max(bx0, (int)std::floor(cl.x0)); o.y0 = std::max(by0, (int)std::floor(cl.y0));
        o.x1 = std::min(bx1, (int)std::ceil(cl.x1)); o.y1 = std::min(by1, (int)std::ceil(cl.y1));
        if (o.x1 <= o.x0 || o.y1 <= o.y0) { ops->pop_back(); return; }
    }
    o.h = finish(o, clips[o.clip]);
}
std::vector<std::string> Gfx::wrap(Font f, float size, const std::string& t, float width) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p <= t.size()) {
        size_t nl = t.find('\n', p); std::string para = t.substr(p, nl == std::string::npos ? std::string::npos : nl - p);
        std::string line; size_t q = 0;
        while (q < para.size()) {
            size_t sp = para.find(' ', q); std::string word = para.substr(q, sp == std::string::npos ? std::string::npos : sp - q);
            std::string cand = line.empty() ? word : line + " " + word;
            if (!line.empty() && textW(f, size, cand) > width) { out.push_back(line); line = word; }
            else line = cand;
            while (textW(f, size, line) > width && line.size() > 1) {   // (a word longer than the line: cut it)
                size_t cut = line.size() - 1; while (cut > 1 && textW(f, size, line.substr(0, cut)) > width) cut--;
                while (cut > 0 && ((unsigned char)line[cut] & 0xC0) == 0x80) cut--;
                if (cut == 0) break;
                out.push_back(line.substr(0, cut)); line = line.substr(cut);
            }
            if (sp == std::string::npos) break; q = sp + 1;
        }
        out.push_back(line);
        if (nl == std::string::npos) break; p = nl + 1;
    }
    return out;
}

// ---- the page's drawings: a small SVG reader (svg, g, path, rect, circle, ellipse, text; fill, stroke, opacity,
// rotate()), drawn once per size into a picture and kept
namespace {
struct SvgState { Col fill = C::black, stroke = C::none; float lw = 1, op = 1, fop = 1, sop = 1; bool round = false, capRound = false; };
std::string attr(const std::string& tag, const char* name) {
    std::string k = std::string(" ") + name + "=\"";
    size_t p = tag.find(k); if (p == std::string::npos) return std::string();
    p += k.size(); size_t e = tag.find('"', p); return tag.substr(p, e - p);
}
float fattr(const std::string& tag, const char* name, float def = 0) { std::string v = attr(tag, name); return v.empty() ? def : (float)atof(v.c_str()); }
void applyStyle(const std::string& tag, SvgState& st) {
    std::string v;
    if (!(v = attr(tag, "fill")).empty()) st.fill = parseColor(v);
    if (!(v = attr(tag, "stroke")).empty()) st.stroke = parseColor(v);
    if (!(v = attr(tag, "stroke-width")).empty()) st.lw = (float)atof(v.c_str());
    if (!(v = attr(tag, "stroke-linejoin")).empty()) st.round = v == "round";
    if (!(v = attr(tag, "stroke-linecap")).empty()) st.capRound = v == "round";
    if (!(v = attr(tag, "opacity")).empty()) st.op *= (float)atof(v.c_str());
    if (!(v = attr(tag, "fill-opacity")).empty()) st.fop = (float)atof(v.c_str());
    if (!(v = attr(tag, "stroke-opacity")).empty()) st.sop = (float)atof(v.c_str());
}
void applyTransform(plutovg_canvas_t* cv, const std::string& tr) {
    size_t p = 0;
    while ((p = tr.find('(', p)) != std::string::npos) {
        size_t n0 = tr.rfind(' ', p); std::string fn = tr.substr(n0 == std::string::npos || n0 > p ? 0 : n0 + 1, p - (n0 == std::string::npos || n0 > p ? 0 : n0 + 1));
        while (!fn.empty() && fn[0] == ' ') fn.erase(0, 1);
        size_t e = tr.find(')', p); std::string args = tr.substr(p + 1, e - p - 1);
        for (auto& c : args) if (c == ',') c = ' ';
        float a[6] = {0}; int n = 0; const char* s = args.c_str(); char* end;
        while (n < 6) { float v = strtof(s, &end); if (end == s) break; a[n++] = v; s = end; }
        if (fn == "rotate") { if (n >= 3) plutovg_canvas_translate(cv, a[1], a[2]); plutovg_canvas_rotate(cv, a[0] * 3.14159265f / 180); if (n >= 3) plutovg_canvas_translate(cv, -a[1], -a[2]); }
        else if (fn == "translate") plutovg_canvas_translate(cv, a[0], n > 1 ? a[1] : 0);
        else if (fn == "scale") plutovg_canvas_scale(cv, a[0], n > 1 ? a[1] : a[0]);
        else if (fn == "matrix" && n == 6) { plutovg_matrix_t m = {a[0], a[1], a[2], a[3], a[4], a[5]}; plutovg_canvas_transform(cv, &m); }
        p = e;
    }
}
void paintShape(plutovg_canvas_t* cv, const SvgState& st) {
    if (!st.fill.none()) { plutovg_canvas_set_rgba(cv, st.fill.r, st.fill.g, st.fill.b, st.fill.a * st.op * st.fop); plutovg_canvas_fill_preserve(cv); }
    if (!st.stroke.none() && st.lw > 0) {
        plutovg_canvas_set_rgba(cv, st.stroke.r, st.stroke.g, st.stroke.b, st.stroke.a * st.op * st.sop);
        plutovg_canvas_set_line_width(cv, st.lw);
        plutovg_canvas_set_line_join(cv, st.round ? PLUTOVG_LINE_JOIN_ROUND : PLUTOVG_LINE_JOIN_MITER);
        plutovg_canvas_set_line_cap(cv, st.capRound ? PLUTOVG_LINE_CAP_ROUND : PLUTOVG_LINE_CAP_BUTT);
        plutovg_canvas_stroke_preserve(cv);
    }
    plutovg_canvas_new_path(cv);
}
}  // namespace

static void drawSvg(plutovg_canvas_t* cv, const std::string& svg, float w, float h) {
    size_t p = svg.find("<svg"); if (p == std::string::npos) return;
    size_t e = svg.find('>', p); std::string root = svg.substr(p, e - p);
    float vb[4] = {0, 0, 100, 100}; std::string v = attr(root, "viewBox");
    if (!v.empty()) sscanf(v.c_str(), "%f %f %f %f", &vb[0], &vb[1], &vb[2], &vb[3]);
    float k = std::min(w / vb[2], h / vb[3]);   // (xMidYMid meet)
    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, (w - vb[2] * k) / 2, (h - vb[3] * k) / 2); plutovg_canvas_scale(cv, k, k); plutovg_canvas_translate(cv, -vb[0], -vb[1]);
    std::vector<SvgState> stack(1); int depth = 1;
    p = e + 1;
    while ((p = svg.find('<', p)) != std::string::npos) {
        e = svg.find('>', p); if (e == std::string::npos) break;
        std::string tag = svg.substr(p, e - p + 1);
        bool closing = tag[1] == '/', selfClose = tag[tag.size() - 2] == '/';
        size_t sp = tag.find_first_of(" />", 1); std::string name = tag.substr(closing ? 2 : 1, sp - (closing ? 2 : 1));
        p = e + 1;
        if (closing) { if (name == "g" && depth > 1) { stack.pop_back(); depth--; plutovg_canvas_restore(cv); } continue; }
        SvgState st = stack.back(); applyStyle(tag, st);
        std::string tr = attr(tag, "transform");
        if (name == "g") { plutovg_canvas_save(cv); if (!tr.empty()) applyTransform(cv, tr); if (!selfClose) { stack.push_back(st); depth++; } else plutovg_canvas_restore(cv); continue; }
        plutovg_canvas_save(cv); if (!tr.empty()) applyTransform(cv, tr);
        plutovg_canvas_new_path(cv);
        if (name == "path") {
            std::string d = attr(tag, "d"); plutovg_path_t* ph = plutovg_path_create();
            if (plutovg_path_parse(ph, d.c_str(), (int)d.size())) plutovg_canvas_add_path(cv, ph);
            plutovg_path_destroy(ph); paintShape(cv, st);
        } else if (name == "rect") {
            float rx = fattr(tag, "rx", -1), ry = fattr(tag, "ry", -1); if (rx < 0) rx = ry < 0 ? 0 : ry; if (ry < 0) ry = rx;
            plutovg_canvas_round_rect(cv, fattr(tag, "x"), fattr(tag, "y"), fattr(tag, "width"), fattr(tag, "height"), rx, ry); paintShape(cv, st);
        } else if (name == "circle") { plutovg_canvas_circle(cv, fattr(tag, "cx"), fattr(tag, "cy"), fattr(tag, "r")); paintShape(cv, st); }
        else if (name == "ellipse") { plutovg_canvas_ellipse(cv, fattr(tag, "cx"), fattr(tag, "cy"), fattr(tag, "rx"), fattr(tag, "ry")); paintShape(cv, st); }
        else if (name == "text") {
            size_t te = svg.find("</text>", p); std::string txt = svg.substr(p, te - p); p = te + 7;
            for (auto& r : {std::make_pair(std::string("&gt;"), std::string(">")), std::make_pair(std::string("&lt;"), std::string("<")), std::make_pair(std::string("&amp;"), std::string("&"))}) {
                size_t q; while ((q = txt.find(r.first)) != std::string::npos) txt.replace(q, r.first.size(), r.second);
            }
            std::string fam = utf8Lower(attr(tag, "font-family"));
            bool mono = fam.find("mono") != std::string::npos || fam.find("consolas") != std::string::npos, bold = attr(tag, "font-weight") == "bold";
            plutovg_font_face_t* fc = loadFace(mono ? (bold ? 3 : 2) : (bold ? 1 : 0));
            float fs = fattr(tag, "font-size", 16), x = fattr(tag, "x"), y = fattr(tag, "y");
            float tw = plutovg_font_face_text_extents(fc, fs, txt.c_str(), (int)txt.size(), PLUTOVG_TEXT_ENCODING_UTF8, nullptr);
            std::string an = attr(tag, "text-anchor"); if (an == "middle") x -= tw / 2; else if (an == "end") x -= tw;
            plutovg_canvas_set_font(cv, fc, fs);
            plutovg_canvas_set_rgba(cv, st.fill.r, st.fill.g, st.fill.b, st.fill.a * st.op * st.fop);
            plutovg_canvas_fill_text(cv, txt.c_str(), (int)txt.size(), PLUTOVG_TEXT_ENCODING_UTF8, x, y);
        }
        plutovg_canvas_restore(cv);
    }
    while (depth-- > 1) plutovg_canvas_restore(cv);
    plutovg_canvas_restore(cv);
}
void Gfx::icon(const std::string& svg, const Rect& r, IconOpt o) {
    if (svg.empty() || r.w <= 0 || r.h <= 0 || !visible(r)) return;
    float k = std::sqrt(std::fabs(m[0] * m[3] - m[1] * m[2]));   // (device pixels per unit, now)
    int w = std::max(1, (int)std::ceil(r.w * k)), h = std::max(1, (int)std::ceil(r.h * k));
    // (overflow: visible - strokes go past the box: a margin of 12%)
    int mw = (int)std::ceil(w * 0.12f), mh = (int)std::ceil(h * 0.12f);
    Rect area(r.x - mw / k, r.y - mh / k, (w + 2 * mw) / k, (h + 2 * mh) / k);
    Op& op_ = add(O_ICON, area, 0); if (op_.t < 0) return;
    char kb[64]; snprintf(kb, sizeof kb, "|%dx%d|%d", w, h, o.gray ? 1 : 0);
    std::string key = std::to_string(std::hash<std::string>()(svg)) + kb;
    Pic& pic = pics[key];
    if (!pic.s) {
        pic.s = plutovg_surface_create(w + 2 * mw, h + 2 * mh);
        plutovg_canvas_t* c = plutovg_canvas_create(pic.s);
        plutovg_canvas_translate(c, (float)mw, (float)mh);
        drawSvg(c, svg, (float)w, (float)h);
        plutovg_canvas_destroy(c);
        if (o.gray) {   // grayscale(1) contrast(.75)
            uint32_t* d = (uint32_t*)plutovg_surface_get_data(pic.s); int n = plutovg_surface_get_stride(pic.s) / 4 * plutovg_surface_get_height(pic.s);
            for (int i = 0; i < n; i++) {
                uint32_t px = d[i]; int a = px >> 24; if (!a) continue;
                float L = (0.2126f * ((px >> 16) & 255) + 0.7152f * ((px >> 8) & 255) + 0.0722f * (px & 255)) / a;   // (0-1, unpremultiplied)
                float v = (L - 0.5f) * 0.75f + 0.5f; int g = (int)(std::max(0.f, std::min(1.f, v)) * a + .5f);
                d[i] = (uint32_t)a << 24 | (uint32_t)g << 16 | (uint32_t)g << 8 | (uint32_t)g;
            }
        }
    }
    pic.used = frame;
    op_.pic = pic.s; op_.r = area; op_.f[0] = k; op_.f[1] = o.alpha * op; op_.str = key;
    op_.h = finish(op_, clips[op_.clip]);
}
void Gfx::iconNamed(const std::string& name, const Rect& r, IconOpt o) { icon(data()["global"]["ICON"][name].str(), r, o); }

// ---- the backdrop: recorded into a list of its own, painted once into bdPx
void Gfx::backdrop(const std::string& key, const std::function<void()>& draw) {
    char sz[48]; snprintf(sz, sizeof sz, "|%dx%d|%.3f", pw, ph, s);
    std::string k = key + sz;
    if (k != bdKey || bdPx.size() != (size_t)pw * ph) {
        if (opLists.size() < 2) opLists.emplace_back(new std::vector<Op>());
        std::vector<Op>* keep = ops; ops = opLists[1].get(); ops->clear();
        int sc = (int)stack.size();
        draw();
        while ((int)stack.size() > sc) restore();
        ops = keep;
        bdPx.assign((size_t)pw * ph, 0xFF000000u);
        paint(*opLists[1], bdPx.data(), pw, {{0, 0, pw, ph}}, nullptr);
        opLists[1]->clear();
        bdKey = k;
    }
    Op& o = add(O_BACKDROP, Rect(0, 0, W, H), 0); if (o.t < 0) return;
    o.str = k; o.h = finish(o, clips[o.clip]);
}

static void rrPath(plutovg_canvas_t* cv, const Rect& r, R4 q) {
    float m = std::min(r.w, r.h) / 2;
    float tl = std::min(q.tl, m), tr = std::min(q.tr, m), br = std::min(q.br, m), bl = std::min(q.bl, m);
    const float k = 0.5523f;
    plutovg_canvas_move_to(cv, r.x + tl, r.y);
    plutovg_canvas_line_to(cv, r.r() - tr, r.y);
    if (tr > 0) plutovg_canvas_cubic_to(cv, r.r() - tr + tr * k, r.y, r.r(), r.y + tr - tr * k, r.r(), r.y + tr);
    plutovg_canvas_line_to(cv, r.r(), r.b() - br);
    if (br > 0) plutovg_canvas_cubic_to(cv, r.r(), r.b() - br + br * k, r.r() - br + br * k, r.b(), r.r() - br, r.b());
    plutovg_canvas_line_to(cv, r.x + bl, r.b());
    if (bl > 0) plutovg_canvas_cubic_to(cv, r.x + bl - bl * k, r.b(), r.x, r.b() - bl + bl * k, r.x, r.b() - bl);
    plutovg_canvas_line_to(cv, r.x, r.y + tl);
    if (tl > 0) plutovg_canvas_cubic_to(cv, r.x, r.y + tl - tl * k, r.x + tl - tl * k, r.y, r.x + tl, r.y);
    plutovg_canvas_close_path(cv);
}
// ---- painting: the drawings that touch each target rectangle, clipped to it; the rectangles are cut in strips,
// painted by the raster threads at once (each with its own canvas on its rows of the frame)
void Gfx::paint(const std::vector<Op>& list, uint32_t* dst, int stride, const std::vector<IRect>& targets, const uint32_t* bd) {
    struct Task { IRect r; };
    std::vector<Task> tasks;
    int nth = std::max(1, fl::atlasThreads() + 1);
    for (auto& t : targets) {
        if (t.w <= 0 || t.h <= 0) continue;
        int area = t.w * t.h, strips = std::max(1, std::min(nth * 2, area / (64 * 1024) + 1));
        int sh = (t.h + strips - 1) / strips;
        for (int y = t.y; y < t.y + t.h; y += sh) tasks.push_back({{t.x, y, t.w, std::min(sh, t.y + t.h - y)}});
    }
    const std::vector<ClipSt>& cls = clips;
    auto job = [&](int ti) {
        const IRect tr = tasks[ti].r;
        // clear (or the backdrop)
        for (int y = tr.y; y < tr.y + tr.h; y++) {
            uint32_t* row = dst + (size_t)y * stride;
            if (bd) memcpy(row + tr.x, bd + (size_t)y * pw + tr.x, (size_t)tr.w * 4);
            else for (int x = tr.x; x < tr.x + tr.w; x++) row[x] = 0xFF000000u;
        }
        plutovg_surface_t* sf = plutovg_surface_create_for_data((unsigned char*)(dst + (size_t)tr.y * stride), stride, tr.h, stride * 4);
        plutovg_canvas_t* cv = plutovg_canvas_create(sf);
        plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
        plutovg_canvas_save(cv);
        int cur = -1;
        float cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;   // (the clip now, device pixels)
        for (const Op& o : list) {
            if (o.x1 <= tr.x || o.x0 >= tr.x + tr.w || o.y1 <= tr.y || o.y0 >= tr.y + tr.h) continue;
            if (o.clip != cur) {
                cur = o.clip; const ClipSt& c = cls[cur];
                plutovg_canvas_restore(cv); plutovg_canvas_save(cv);
                cx0 = std::max(c.x0, (float)tr.x); cy0 = std::max(c.y0, (float)tr.y); cx1 = std::min(c.x1, (float)(tr.x + tr.w)); cy1 = std::min(c.y1, (float)(tr.y + tr.h));
                plutovg_canvas_reset_matrix(cv);
                plutovg_canvas_clip_rect(cv, cx0, cy0 - tr.y, std::max(0.f, cx1 - cx0), std::max(0.f, cy1 - cy0));
                if (c.circ) { plutovg_canvas_new_path(cv); plutovg_canvas_circle(cv, c.ccx, c.ccy - tr.y, c.cr); plutovg_canvas_clip(cv); }
            }
            if (cx1 <= cx0 || cy1 <= cy0) continue;
            if (o.t == O_BACKDROP) {   // (the kept picture's pixels)
                int X0 = std::max((int)cx0, o.x0), X1 = std::min((int)std::ceil(cx1), o.x1), Y0 = std::max((int)cy0, o.y0), Y1 = std::min((int)std::ceil(cy1), o.y1);
                for (int y = Y0; y < Y1; y++) memcpy(dst + (size_t)y * stride + X0, bdPx.data() + (size_t)y * pw + X0, (size_t)std::max(0, X1 - X0) * 4);
                continue;
            }
            if (o.t == O_TEXT) {   // (glyph blits, clipped by hand)
                uint32_t* d0 = dst; float ca = o.c1.a;
                int cr = (int)(o.c1.r * 255 + .5f), cg = (int)(o.c1.g * 255 + .5f), cb = (int)(o.c1.b * 255 + .5f);
                int X0 = (int)std::ceil(cx0 - 0.5f), Y0 = (int)std::ceil(cy0 - 0.5f), X1 = (int)std::ceil(cx1 - 0.5f), Y1 = (int)std::ceil(cy1 - 0.5f);
                X0 = std::max(X0, tr.x); Y0 = std::max(Y0, tr.y); X1 = std::min(X1, tr.x + tr.w); Y1 = std::min(Y1, tr.y + tr.h);
                for (auto& gp : o.gl) {
                    const Glyph& g = *gp.first; int gx = gp.second + g.ox, gy = (int)o.f[0] + g.oy;
                    for (int y = std::max(gy, Y0); y < std::min(gy + g.h, Y1); y++) {
                        const uint8_t* a = &g.a[(size_t)(y - gy) * g.w];
                        uint32_t* row = d0 + (size_t)y * stride;
                        for (int x = std::max(gx, X0); x < std::min(gx + g.w, X1); x++) {
                            int k = (int)(a[x - gx] * ca + .5f); if (!k) continue;
                            uint32_t d = row[x]; int ik = 255 - k;
                            int A = k + (int)(d >> 24) * ik / 255, R = (cr * k + (int)((d >> 16) & 255) * ik) / 255, Gc = (cg * k + (int)((d >> 8) & 255) * ik) / 255, B = (cb * k + (int)(d & 255) * ik) / 255;
                            row[x] = (uint32_t)A << 24 | (uint32_t)R << 16 | (uint32_t)Gc << 8 | (uint32_t)B;
                        }
                    }
                }
                continue;
            }
            float off[6] = {1, 0, 0, 1, 0, (float)-tr.y}, mm[6]; matMul(mm, o.m, off);
            plutovg_matrix_t M = pm(mm); plutovg_canvas_set_matrix(cv, &M);
            auto setC = [&](Col c) { plutovg_canvas_set_rgba(cv, c.r, c.g, c.b, c.a); };
            switch (o.t) {
            case O_FILL: setC(o.c1); plutovg_canvas_fill_rect(cv, o.r.x, o.r.y, o.r.w, o.r.h); break;
            case O_RRECT: {
                if (!o.c1.none()) { plutovg_canvas_new_path(cv); rrPath(cv, o.r, o.rad); setC(o.c1); plutovg_canvas_fill(cv); }
                float lw = o.f[0];
                if (!o.c2.none() && lw > 0) {   // (CSS borders are inside the box)
                    Rect in = o.r.inset(lw / 2);
                    R4 q(std::max(0.f, o.rad.tl - lw / 2), std::max(0.f, o.rad.tr - lw / 2), std::max(0.f, o.rad.br - lw / 2), std::max(0.f, o.rad.bl - lw / 2));
                    plutovg_canvas_new_path(cv); rrPath(cv, in, q);
                    setC(o.c2); plutovg_canvas_set_line_width(cv, lw);
                    if (o.f[1] > 0) { float dd[2] = {o.f[1], o.f[2] > 0 ? o.f[2] : o.f[1]}; plutovg_canvas_set_dash(cv, 0, dd, 2); }
                    plutovg_canvas_stroke(cv);
                    if (o.f[1] > 0) plutovg_canvas_set_dash(cv, 0, nullptr, 0);
                }
                break;
            }
            case O_ELLIPSE:
                if (!o.c1.none()) { plutovg_canvas_new_path(cv); plutovg_canvas_ellipse(cv, o.f[0], o.f[1], o.f[2], o.f[3]); setC(o.c1); plutovg_canvas_fill(cv); }
                if (!o.c2.none() && o.f[4] > 0) { plutovg_canvas_new_path(cv); plutovg_canvas_ellipse(cv, o.f[0], o.f[1], o.f[2] - o.f[4] / 2, o.f[3] - o.f[4] / 2); setC(o.c2); plutovg_canvas_set_line_width(cv, o.f[4]); plutovg_canvas_stroke(cv); }
                break;
            case O_LINE:
                plutovg_canvas_new_path(cv); plutovg_canvas_move_to(cv, o.f[0], o.f[1]); plutovg_canvas_line_to(cv, o.f[2], o.f[3]);
                setC(o.c1); plutovg_canvas_set_line_width(cv, o.f[4]); plutovg_canvas_set_line_cap(cv, o.r.y > 0 ? PLUTOVG_LINE_CAP_ROUND : PLUTOVG_LINE_CAP_BUTT);
                if (o.f[5] > 0) { float dd[2] = {o.f[5], o.r.x > 0 ? o.r.x : o.f[5]}; plutovg_canvas_set_dash(cv, 0, dd, 2); }
                plutovg_canvas_stroke(cv);
                if (o.f[5] > 0) plutovg_canvas_set_dash(cv, 0, nullptr, 0);
                plutovg_canvas_set_line_cap(cv, PLUTOVG_LINE_CAP_BUTT);
                break;
            case O_PATH:
                if (!o.c1.none()) { plutovg_canvas_new_path(cv); plutovg_canvas_add_path(cv, o.path.get()); setC(o.c1); plutovg_canvas_fill(cv); }
                if (!o.c2.none() && o.f[0] > 0) { plutovg_canvas_new_path(cv); plutovg_canvas_add_path(cv, o.path.get()); setC(o.c2); plutovg_canvas_set_line_width(cv, o.f[0]); plutovg_canvas_stroke(cv); }
                break;
            case O_RADIAL: {
                float cx = o.f[0], cy = o.f[1], rx = o.f[2], ry = o.f[3];
                plutovg_canvas_translate(cv, cx, cy); plutovg_canvas_scale(cv, 1, ry / std::max(rx, 0.01f));
                plutovg_gradient_stop_t st[2] = {{0, {o.c1.r, o.c1.g, o.c1.b, o.c1.a}}, {o.f[4], {o.c2.r, o.c2.g, o.c2.b, o.c2.a}}};
                plutovg_canvas_set_radial_gradient(cv, 0, 0, rx, 0, 0, 0, PLUTOVG_SPREAD_METHOD_PAD, st, 2, nullptr);
                float k = rx / std::max(ry, 0.01f);
                plutovg_canvas_fill_rect(cv, o.r.x - cx, (o.r.y - cy) * k, o.r.w, o.r.h * k);
                break;
            }
            case O_VGRAD: {
                plutovg_gradient_stop_t st[2] = {{0, {o.c1.r, o.c1.g, o.c1.b, o.c1.a}}, {1, {o.c2.r, o.c2.g, o.c2.b, o.c2.a}}};
                plutovg_canvas_set_linear_gradient(cv, o.r.x, o.r.y, o.r.x, o.r.b(), PLUTOVG_SPREAD_METHOD_PAD, st, 2, nullptr);
                plutovg_canvas_fill_rect(cv, o.r.x, o.r.y, o.r.w, o.r.h);
                break;
            }
            case O_TEXTPATH: {   // (rotated or squeezed text, or inside a round clip)
                setC(o.c1); float x = o.f[1];
                for (size_t i = 0; i < o.str.size();) {
                    size_t i0 = i; uint32_t cp = utf8Next(o.str, i);
                    plutovg_canvas_set_font(cv, loadFace(faceIx((Font)o.font, cp)), o.size);
                    x += plutovg_canvas_fill_text(cv, o.str.c_str() + i0, (int)(i - i0), PLUTOVG_TEXT_ENCODING_UTF8, x, o.f[2]);
                }
                break;
            }
            case O_ICON: {
                float k = o.f[0];
                plutovg_matrix_t tm; plutovg_matrix_init_translate(&tm, o.r.x, o.r.y);
                plutovg_matrix_t sc; plutovg_matrix_init_scale(&sc, 1 / k, 1 / k);
                plutovg_matrix_multiply(&tm, &sc, &tm);
                plutovg_canvas_set_texture(cv, o.pic, PLUTOVG_TEXTURE_TYPE_PLAIN, o.f[1], &tm);
                plutovg_canvas_fill_rect(cv, o.r.x, o.r.y, o.r.w, o.r.h);
                break;
            }
            default: break;
            }
        }
        plutovg_canvas_destroy(cv); plutovg_surface_destroy(sf);
    };
    fl::atlasParallelFor((int)tasks.size(), job);
}

const std::vector<IRect>& Gfx::end() {
    while (!stack.empty()) restore();
    std::vector<Op>& cur = *ops;
    dirty.clear();
    const int T = 32, gw = (pw + T - 1) / T, gh = (ph + T - 1) / T;
    std::vector<uint8_t> tiles((size_t)gw * gh, 0);
    auto mark = [&](int x0, int y0, int x1, int y1) {
        x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(pw, x1); y1 = std::min(ph, y1);
        if (x1 <= x0 || y1 <= y0) return;
        for (int ty = y0 / T; ty <= (y1 - 1) / T; ty++) for (int tx = x0 / T; tx <= (x1 - 1) / T; tx++) tiles[(size_t)ty * gw + tx] = 1;
    };
    if (full) { full = false; std::fill(tiles.begin(), tiles.end(), 1); }
    else {   // (drawings in one frame and not in the other: their places)
        std::unordered_map<uint64_t, int> n;
        n.reserve(prev.size() * 2);
        for (auto& p : prev) n[p.h]++;
        for (auto& o : cur) { auto it = n.find(o.h); if (it != n.end() && it->second > 0) it->second--; else mark(o.x0, o.y0, o.x1, o.y1); }
        std::unordered_map<uint64_t, int> c; c.reserve(cur.size() * 2);
        for (auto& o : cur) c[o.h]++;
        for (auto& p : prev) { auto it = c.find(p.h); if (it != c.end() && it->second > 0) it->second--; else mark(p.x0, p.y0, p.x1, p.y1); }
    }
    // tiles -> rectangles: runs in each row, joined with the same run of the row above
    int count = 0; for (auto t : tiles) count += t;
    if (count * 10 > (int)tiles.size() * 7) dirty.push_back({0, 0, pw, ph});
    else {
        std::vector<IRect> open;
        for (int ty = 0; ty < gh; ty++) {
            std::vector<IRect> row;
            for (int tx = 0; tx < gw;) {
                if (!tiles[(size_t)ty * gw + tx]) { tx++; continue; }
                int s0 = tx; while (tx < gw && tiles[(size_t)ty * gw + tx]) tx++;
                row.push_back({s0 * T, ty * T, std::min(pw, tx * T) - s0 * T, std::min(ph, (ty + 1) * T) - ty * T});
            }
            std::vector<IRect> next;
            for (auto& r : row) {
                bool joined = false;
                for (auto& o : open) if (o.x == r.x && o.w == r.w && o.y + o.h == r.y) { o.h += r.h; next.push_back(o); o.w = -1; joined = true; break; }
                if (!joined) next.push_back(r);
            }
            for (auto& o : open) if (o.w >= 0) dirty.push_back(o);
            open = next;
        }
        for (auto& o : open) dirty.push_back(o);
    }
    if (!dirty.empty()) paint(cur, (uint32_t*)plutovg_surface_get_data(surf), pw, dirty, nullptr);
    prev.clear(); prev.reserve(cur.size());
    for (auto& o : cur) prev.push_back({o.h, o.x0, o.y0, o.x1, o.y1});
    return dirty;
}

}  // namespace atlas
