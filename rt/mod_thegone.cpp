// The Gone (mods/TheGone.mod): a new character, in the spirit of Rebirth's The Lost.
//
// Character select: one more place on the ring of characters, after the last one (before Isaac), with a white,
// see-through Isaac and its own card. The ring is the game's (_root.men.men.cha: its onEnterFrame turns it and picks
// _root.skiner from cha.skiner); the mod wraps that function: the game's code runs as for Isaac, then the portraits
// are laid out again on a ring with one more place (same formulas), and the card shows The Gone's.
//   Moving onto it: cha.skiner going past the last character (chars) or below 0 (-1); from it, +1 is Isaac and -1 the
//   last character. While it is selected the game sees Isaac (cha.skiner 0).
//
// In a run started with it (the game plays Isaac):
//   - it starts with Spirit of the Night (given as the game gives starting items) and looks white instead of black
//     (a snapshot-only colour transform of the player: the inverse of the item's dark body);
//   - no hearts: every tick red hearts and containers are 0 and soul hearts at most half a heart (the game's own rule
//     kills when a hit leaves no red and no soul hearts), eternal hearts are dropped, and the HUD's hearts are hidden;
//     hearts on the floor or for sale can't be picked up (they're pushed around, as at full health);
//   - no extra lives: 1up!, Dead Cat and the Ankh are taken off as soon as they're picked up;
//   - devil rooms: one deal for free (the game's own purchase, paid as if it cost coins and given back), and then the
//     other deals of the room disappear.
// Everything goes through the game's own code and state, so a run with The Gone is as repeatable as any other.
#include "mods.h"
#include "core.h"
#include "display.h"
#include "swfdata.h"
#include "snapshot.h"
#include "mod_ui.h"
#include "mod_hook.h"
#include <algorithm>
#include <functional>
#include <cmath>
#include <map>
#include <set>
#include <cstdio>
#include <string>
#include <vector>

#include "platform.h"
#include "../third_party/stb_image.h"

namespace fl {
bool recompInGameplay(bool* inGame);
int clabCharacter();   // mod_challengelab.cpp
bool clabRunActive();
extern bool g_saveLocked;
extern std::string g_modsSaveDir;
bool continuumResuming();   // mod_continuum.cpp
extern void (*g_soSaveHook)(const Value& data, bool before);
void extrasTick();   // (below: what The Gone and Bumba share)

namespace {
Value V(const Value& o, const char* k) { return o.isObj() ? getMemK(o, intern(k)) : VUNDEF; }
void S(const Value& o, const char* k, const Value& v) { if (o.isObj()) setMemK(o, intern(k), v); }
double num(const Value& v, double def = 0) { double d = toNum(v); return std::isfinite(d) ? d : def; }
Value root() { return Value((Object*)vm.root); }
std::string game() { return g_game ? g_game->tag : "wotl"; }
Value call(const Value& obj, const char* fn, std::initializer_list<Value> args) {
    std::vector<Value> av(args);
    Act ac{vm.globalScope, VUNDEF, vm.root, nullptr};
    Value r = callMethodK(ac, obj, intern(fn), (int)av.size(), av.data());
    runActions();
    return r;
}
Value arrGet(const Value& a, int i) {
    if (!a.isObj() || a.o->kind != OK_ARRAY) return VUNDEF;
    Array* arr = (Array*)a.o;
    return i >= 0 && i < (int)arr->el.size() ? arr->el[i] : VUNDEF;
}
void arrZero(const Value& a, int i) { if (a.isObj() && a.o->kind == OK_ARRAY && num(arrGet(a, i)) != 0) setMem(a, Value((double)i), Value(0.0)); }

// ============================================================ character select
// The ring can hold more than one character of the mods: The Gone (this file) and Bumba (mod_bumba.inc), after the
// game's last character in that order, each only while its mod is on (Bumba: not in the original game)
enum { X_GONE, X_BUMBA, X_N };
int s_selX = -1;               // the mod character selected on the ring (X_*), -1: one of the game's
bool s_goneRun = false;        // the current run is The Gone's
Object* g_cha = nullptr;       // the ring clip whose onEnterFrame is wrapped
Function* g_wrap = nullptr; Function* g_orig = nullptr;
struct XChar { MovieClip* portrait = nullptr; MovieClip* card = nullptr; MovieClip* cardLocked = nullptr; DisplayObject* lockedLabel = nullptr; };
XChar g_x[X_N];
double s_rp = 360, s_rb = 0;
bool xAvail(int x);       // its mod is on (and the game has what it needs)
bool xUnlocked(int x);
std::vector<int> xList() { std::vector<int> v; for (int x = 0; x < X_N; x++) if (xAvail(x)) v.push_back(x); return v; }
const double kPi = 3.141592653589793;

int charCount() {
    bool more = truthy(arrGet(V(root(), "locker"), 41));
    return game() == "og" ? (more ? 6 : 5) : (more ? 7 : 6);
}
// the portrait clip the game's ring code uses for slot e, and which skiner value shows it in front
MovieClip* slotClip(const Value& cha, int e, int chars) {
    std::string n = "i" + std::to_string(e);
    if (game() == "og") { if (e == 5) n = "i4"; else if (e == 4) n = "i5"; }
    else { if (e == 5) n = chars == 6 ? "i6" : "i4"; else if (e == 4) n = "i5"; }
    Value v = V(cha, n.c_str());
    return v.isObj() && v.o->kind == OK_CLIP ? (MovieClip*)v.o : nullptr;
}
int frontValue(int e, int chars) {   // o (the game's angle offset in places) -> the skiner value that brings it to the front
    static const int og5[] = {0, 2, 3, 4, 1}, og6[] = {0, 3, 4, 5, 2, 1}, w6[] = {0, 3, 2, 1, 4, 5}, w7[] = {0, 3, 2, 1, 4, 5, 6};
    int o;
    if (game() == "og") o = chars == 5 ? og5[e] : og6[e];
    else o = -(chars == 6 ? w6[e] : w7[e]);
    return ((-o) % chars + chars) % chars;
}
void place(DisplayObject* d, double angDeg, int e, bool ghost) {   // (ghost: The Gone's portrait, a little see-through)
    double a = angDeg / 180 * kPi;
    double x = -std::sin(a) * 100 + 100, y = std::cos(a) * 25 + 65;
    Value v((Object*)d);
    setMemK(v, intern("_x"), Value(x)); setMemK(v, intern("_y"), Value(y));
    setMemK(v, intern("_xscale"), Value(y)); setMemK(v, intern("_yscale"), Value(y));
    if (ghost) d->cx.am = (float)std::min(1.0, (y + 20) / 100.0) * 0.8f;
    else setMemK(v, intern("_alpha"), Value(y + 20));
    swapDepths(d, Value(std::round(y) * 10 + e));
}
// ---- The Gone's card in the game's own lettering. The cards of the other characters (the ring's `inc` clip, a frame per
// character) are shapes: name, tally marks and item names drawn by hand. Their letters are taken apart (each
// shape's outlines, grouped into rows and then into letters by where they lie) and put together again into new
// shapes: "THE GONE" and the starting item's name, in the same hand and grey. The four icons (heart, speed, damage,
// item) are the game's own clips, as on every card.
struct Glyph { std::vector<Path> paths; float x0, y0, x1, y1; };
struct GlyphKit { std::map<char, Glyph> g; Glyph tally; bool tallyOk = false; FillStyle fill; bool ok = false; uint16_t heart = 0, speed = 0, dmg = 0, box = 0; double rowY[3] = {0, 41, 75}; double iconX[4] = {0, 66.7, 140.7, 35}; };
struct SubP { Path p; float x0, y0, x1, y1; };
std::vector<SubP> subpaths(const Path& p) {
    std::vector<SubP> out; size_t k = 0;
    for (size_t i = 0; i < p.verbs.size(); i++) {
        uint8_t v = p.verbs[i]; int n = v == 2 ? 4 : 2;
        if (v == 0) out.push_back({Path(), 1e9f, 1e9f, -1e9f, -1e9f});
        if (out.empty()) { k += n; continue; }
        SubP& s = out.back(); s.p.verbs.push_back(v);
        for (int j = 0; j < n; j++) s.p.pts.push_back(p.pts[k + j]);
        for (int j = 0; j < n; j += 2) { float x = p.pts[k + j], y = p.pts[k + j + 1]; s.x0 = std::min(s.x0, x); s.y0 = std::min(s.y0, y); s.x1 = std::max(s.x1, x); s.y1 = std::max(s.y1, y); }
        k += n;
    }
    return out;
}
// rows (top to bottom) of letters (left to right) of a card shape
std::vector<std::vector<Glyph>> letters(ShapeDef* sd, FillStyle* fill) {
    shapeEnsure(sd);
    std::vector<SubP> all;
    for (auto& L : sd->layers) for (size_t f = 0; f < L.fillPaths.size(); f++) {
        if (fill && f < L.fills.size()) *fill = L.fills[f];
        for (auto& sp : subpaths(L.fillPaths[f])) all.push_back(sp);
    }
    std::sort(all.begin(), all.end(), [](const SubP& a, const SubP& b) { return a.y0 + a.y1 < b.y0 + b.y1; });
    std::vector<std::vector<SubP>> rows;
    for (auto& sp : all) {
        double cy = (sp.y0 + sp.y1) / 2;
        if (rows.empty()) { rows.push_back({sp}); continue; }
        double ry0 = 1e9, ry1 = -1e9; for (auto& q : rows.back()) { ry0 = std::min(ry0, (double)q.y0); ry1 = std::max(ry1, (double)q.y1); }
        if (cy > ry1 + 2) rows.push_back({sp}); else rows.back().push_back(sp);
    }
    std::vector<std::vector<Glyph>> out;
    for (auto& r : rows) {
        std::sort(r.begin(), r.end(), [](const SubP& a, const SubP& b) { return a.x0 < b.x0; });
        std::vector<Glyph> gl;
        for (auto& sp : r) {
            // (inside the previous letter, or mostly over it: a hole, a dot, the second stroke of the same letter)
            if (!gl.empty() && sp.x0 < gl.back().x1 - 0.35 * std::min(sp.x1 - sp.x0, gl.back().x1 - gl.back().x0)) {
                Glyph& g = gl.back(); g.paths.push_back(sp.p);
                g.x0 = std::min(g.x0, sp.x0); g.y0 = std::min(g.y0, sp.y0); g.x1 = std::max(g.x1, sp.x1); g.y1 = std::max(g.y1, sp.y1);
            } else gl.push_back({{sp.p}, sp.x0, sp.y0, sp.x1, sp.y1});
        }
        out.push_back(gl);
    }
    return out;
}
ShapeDef* cardShape(const Value& incV, int frame, int sub = 1) {   // the lettering shape of card `frame` (1-based; sub 2: locked)
    if (!incV.isObj() || incV.o->kind != OK_CLIP) return nullptr;
    MovieClip* inc = (MovieClip*)incV.o;
    CharDef* cd = g_movie.get(inc->charId);
    if (!cd || cd->type != CH_SPRITE) return nullptr;
    SpriteDef* sp = (SpriteDef*)cd; spriteEnsure(sp);
    auto depth1 = [](SpriteDef* s, int f) -> uint16_t {
        uint16_t id = 0;
        for (int i = 0; i <= f && i < (int)s->frames.size(); i++)
            for (auto& c : s->frames[i]) if (c.kind == FrameCmd::PLACE && c.place >= 0) { const PlaceCmd& p = s->places[c.place]; if (p.depth == 1 && p.hasId) id = p.id; }
        return id;
    };
    uint16_t id = depth1(sp, frame - 1);
    CharDef* c = g_movie.get(id);
    if (c && c->type == CH_SPRITE) { SpriteDef* s2 = (SpriteDef*)c; spriteEnsure(s2); c = g_movie.get(depth1(s2, sub - 1)); }
    return c && c->type == CH_SHAPE ? (ShapeDef*)c : nullptr;
}
void dumpCards(const Value& inc) {
    for (int f = 1; f <= 14; f++) {
        ShapeDef* sd = cardShape(inc, (f - 1) % 7 + 1, f > 7 ? 2 : 1); if (!sd) { logf("[gonecard] frame %d: no shape\n", f); continue; }
        auto rows = letters(sd, nullptr);
        for (size_t r = 0; r < rows.size(); r++) {
            std::string o; char b[64];
            for (auto& g : rows[r]) { snprintf(b, sizeof b, " %.0f-%.0f/%.0f-%.0f", g.x0, g.x1, g.y0, g.y1); o += b; }
            logf("[gonecard] frame %d (shape %d) row %zu: %zu letters:%s\n", f, sd->id, r, rows[r].size(), o.c_str());
        }
    }
}
// where each letter is found: (card frame, row, x centre of the letter in that row). The cards (same in the three
// games): 1 ISAAC / tallies / NONE, 2 MAGDALENE / YUM HEART, 3 CAIN / LUCK FOOT, 4 JUDAS / BOOK OF BELIAL,
// 5 EVE / DEAD BIRD / WHORE OF BABYLON, 6 ??? / THE POOP, 7 SAMSON / BLOOD LUST. Item-sized letters (row 2+) where
// possible: a few letters touch their neighbour and come out as one outline (the G of MAGDALENE): G is a C with a bar.
struct LetterSrc { char c; int frame, row; double cx; };
const LetterSrc kLetters[] = {
    {'T', 2, 2, 174.6}, {'H', 2, 2, 106}, {'E', 2, 2, 123}, {'A', 2, 2, 138}, {'R', 2, 2, 159.5}, {'U', 2, 2, 63.8},
    {'Y', 2, 2, 50.6}, {'M', 2, 2, 79.4}, {'N', 1, 2, 82.5}, {'O', 1, 2, 99.5}, {'L', 3, 2, 58}, {'C', 3, 2, 89.5},
    {'K', 3, 2, 104}, {'F', 3, 2, 127}, {'D', 5, 2, 53}, {'B', 5, 2, 119.5}, {'I', 5, 2, 133}, {'P', 6, 3, 117.5},
    {'S', 1, 0, 75.5}, {'J', 4, 0, 62}, {'V', 5, 0, 95},
};
struct CardKit {
    bool ok = false; FillStyle fill; std::map<char, Glyph> g;
    std::vector<Glyph> tallies;                                  // Isaac's speed and damage tallies (II, II), in place
    struct Icon { uint16_t id; double x, y; }; std::vector<Icon> icons;   // heart, speed, damage, item box
    double nameCy = 12, itemCy = 89;
};
CardKit g_kit;
void buildKit(const Value& inc) {
    g_kit = CardKit();
    std::map<int, std::vector<std::vector<Glyph>>> rows;
    for (int f = 1; f <= 7; f++) if (ShapeDef* sd = cardShape(inc, f)) rows[f] = letters(sd, f == 1 ? &g_kit.fill : nullptr);
    for (const LetterSrc& L : kLetters) {
        auto it = rows.find(L.frame);
        if (it == rows.end() || L.row >= (int)it->second.size()) return;
        const Glyph* best = nullptr; double bd = 1e9;
        for (const Glyph& gl : it->second[L.row]) { double d = std::fabs((gl.x0 + gl.x1) / 2 - L.cx); if (d < bd) { bd = d; best = &gl; } }
        if (!best || bd > 4) { logf("thegone: letter %c not found on the cards\n", L.c); return; }
        g_kit.g[L.c] = *best;
    }
    if (rows[1].size() < 3) return;
    for (const Glyph& gl : rows[1][1]) if (gl.x0 > 100) g_kit.tallies.push_back(gl);
    g_kit.nameCy = (rows[1][0].front().y0 + rows[1][0].front().y1) / 2 + 3;
    g_kit.itemCy = (rows[1][2].front().y0 + rows[1][2].front().y1) / 2;
    // the icons: the clips placed on Isaac's card (frame 1) besides its lettering
    if (MovieClip* m = (MovieClip*)inc.o) {
        SpriteDef* sp = (SpriteDef*)g_movie.get(m->charId);
        uint16_t sub = 0;
        for (auto& c : sp->frames[0]) if (c.kind == FrameCmd::PLACE && c.place >= 0 && sp->places[c.place].depth == 1) sub = sp->places[c.place].id;
        CharDef* cd = g_movie.get(sub);
        if (cd && cd->type == CH_SPRITE) {
            SpriteDef* s2 = (SpriteDef*)cd; spriteEnsure(s2);
            for (auto& c : s2->frames[0]) if (c.kind == FrameCmd::PLACE && c.place >= 0) {
                const PlaceCmd& pc = s2->places[c.place];
                if (pc.depth > 1 && pc.hasId) g_kit.icons.push_back({pc.id, pc.m.tx, pc.m.ty});
            }
        }
    }
    g_kit.ok = g_kit.icons.size() == 4 && g_kit.tallies.size() == 4;
    if (!g_kit.ok) logf("thegone: the character cards are not as expected (%zu icons, %zu tallies)\n", g_kit.icons.size(), g_kit.tallies.size());
}
// a text in the cards' lettering, as one shape: centred on (cx, cy), letters scaled by k, at most maxW wide
uint16_t letteringShape(const std::string& text, double k, double cx, double cy, double maxW, double* outX0 = nullptr, bool left = false) {
    const double gap = 1.2, space = 7;
    auto glyph = [](char c) -> const Glyph* { auto it = g_kit.g.find(c == 'G' ? 'C' : c); return it == g_kit.g.end() ? nullptr : &it->second; };
    double w = 0;
    for (char c : text) { if (c == ' ') { w += space; continue; } if (const Glyph* g = glyph(c)) w += (g->x1 - g->x0) + gap; }
    w -= gap;
    double kk = w * k > maxW ? maxW / w : k;
    static std::map<std::string, std::pair<uint16_t, double>> cache;   // (built once: the shapes stay)
    char key[160]; snprintf(key, sizeof key, "%s|%g|%g|%g|%g|%d", text.c_str(), k, cx, cy, maxW, (int)left);
    auto ci = cache.find(key);
    if (ci != cache.end()) { if (outX0) *outX0 = ci->second.second; return ci->second.first; }
    auto* sd = new ShapeDef(); sd->type = CH_SHAPE;
    ShapeLayer L; L.fills.push_back(g_kit.fill);
    Path out;
    double x = left ? cx : cx - w * kk / 2, x0 = x;
    if (outX0) *outX0 = x0;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    auto addPath = [&](const Path& p, double ox, double oy, double sx, double sy, double gx0, double gcy) {
        size_t k2 = 0;
        for (uint8_t v : p.verbs) {
            int n = v == 2 ? 4 : 2;
            out.verbs.push_back(v);
            for (int j = 0; j < n; j += 2) {
                float X = (float)(ox + (p.pts[k2 + j] - gx0) * sx), Y = (float)(oy + (p.pts[k2 + j + 1] - gcy) * sy);
                out.pts.push_back(X); out.pts.push_back(Y);
                bx0 = std::min(bx0, X); by0 = std::min(by0, Y); bx1 = std::max(bx1, X); by1 = std::max(by1, Y);
            }
            k2 += n;
        }
    };
    for (char c : text) {
        if (c == ' ') { x += space * kk; continue; }
        const Glyph* g = glyph(c); if (!g) continue;
        double gcy = (g->y0 + g->y1) / 2, gw = g->x1 - g->x0;
        for (const Path& p : g->paths) addPath(p, x, cy, kk, k, g->x0, gcy);
        if (c == 'G') {   // the bar that makes a C a G
            double bxa = x + gw * kk * 0.42, bxb = x + gw * kk * 0.98, bya = cy + (g->y1 - gcy) * k * 0.05, byb = bya + 3.2 * k;
            Path bar; bar.verbs = {0, 1, 1, 1, 1}; bar.pts = {(float)bxa, (float)bya, (float)bxb, (float)(bya - 0.4), (float)bxb, (float)byb, (float)bxa, (float)(byb + 0.3), (float)bxa, (float)bya};
            addPath(bar, 0, 0, 1, 1, 0, 0);
        }
        x += (gw + gap) * kk;
    }
    L.fillPaths.push_back(out);
    sd->layers.push_back(L);
    sd->bounds = {bx0, by0, bx1, by1};
    uint16_t id = synthAddChar(sd);
    cache[key] = {id, x0};
    return id;
}
const int kShopPrice[] = {0, 3, 5, 5, 15, 2, 3, 3, 7, 1, 2, 3, 5, 5, 0, 0, 3, 3};   // the game's shop / deal prices by slot frame
#include "mod_thegone_unlocks.inc"
void giveStartItem(const Value& a, double it);   // (below)
void stripD6(const Value& a, bool early);
// ---- PNG pictures (the mods' own art, decoded once with stb_image) shown in a clip of their own
#include "mod_select_art.inc"
BitmapData* pngBitmap(const unsigned char* png, size_t n) {
    static std::map<const unsigned char*, BitmapData*> cache; static Object* hold = nullptr;
    auto it = cache.find(png);
    if (it != cache.end()) return it->second;
    int w = 0, h = 0, c = 0;
    unsigned char* px = stbi_load_from_memory(png, (int)n, &w, &h, &c, 4);
    if (!px) return cache[png] = nullptr;
    BitmapData* b = gcNew<BitmapData>(); b->proto = protos::bitmapdata; b->w = w; b->h = h; b->transparent = true;
    b->px.resize((size_t)w * h);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const unsigned char* q = px + i * 4; uint32_t a = q[3];
        uint32_t r = q[0] * a / 255, g = q[1] * a / 255, bl = q[2] * a / 255;
        b->px[i] = a ? pxFromArgb(a << 24 | r << 16 | g << 8 | bl) : 0;
    }
    stbi_image_free(px);
    b->dirty(0, 0, w, h);
    if (!hold) { hold = gcNew<Array>(); hold->proto = protos::array; gcAddRoot((GcObj**)&hold); }
    ((Array*)hold)->el.push_back(Value((Object*)b));
    return cache[png] = b;
}
// a child clip of parent showing the picture, its top left at (x, y), s units a pixel
MovieClip* pngChild(MovieClip* parent, const char* name, int depth, const unsigned char* png, size_t n, double x, double y, double s) {
    BitmapData* b = pngBitmap(png, n);
    if (!b || !parent) return nullptr;
    MovieClip* m = createEmptyMovieClip(parent, intern(name), depth);
    if (!m) return nullptr;
    call(Value((Object*)m), "attachBitmap", {Value((Object*)b), Value(1.0), Value(mkstr("auto")), VTRUE});
    m->m = Mat(); m->m.a = m->m.d = s; m->m.tx = x; m->m.ty = y; m->scriptXform = true;
    return m;
}
#define PNG(a) a, sizeof a
// their card's name and starting item rows, where the author's card has them against the stats row (which is the
// game's icons and tally marks, as before; Isaac's card: from x 0 to 183.6, from y 40.15): top left in card units (the
// rows are 3 pixels a unit). The names centred as Isaac's (x 96.6), at most as wide as Magdalene's (111.7): The Gone's
// at 88 %
const double kGoneNameXY[3] = {40.75, 2.16, 0.8795}, kGoneItemXY[2] = {1.83, 74.9}, kBumbaNameXY[3] = {43.77, -2.39, 1}, kBumbaItemXY[2] = {7.99, 74.03};

#include "mod_bumba.inc"

void buildCard(MovieClip* cha) {
    g_x[X_GONE].card = createEmptyMovieClip(cha, intern("__gonecard"), 30);
    if (!g_x[X_GONE].card) return;
    Value inc = V(Value((Object*)cha), "inc");
    if (inc.isObj() && inc.o->kind == OK_CLIP) {   // in the card's own place
        g_x[X_GONE].card->m = ((MovieClip*)inc.o)->m; g_x[X_GONE].card->scriptXform = true;
        static bool tried = false;
        if (!tried) { tried = true; buildKit(inc); }
    }
    if (!g_kit.ok) return;
    int dp = 1;
    // name: the author's
    pngChild(g_x[X_GONE].card, "nm", dp++, PNG(kGoneCardNamePng), kGoneNameXY[0], kGoneNameXY[1], kGoneNameXY[2] / 3);
    // stats: hearts (none), speed and damage as Isaac's (his speed; 3.5 damage), the icons where the cards have them
    for (int i = 0; i < 3; i++) synthPut(g_x[X_GONE].card, g_kit.icons[i].id, dp++, g_kit.icons[i].x, g_kit.icons[i].y);
    static uint16_t tallyId = 0;
    if (!tallyId) {
        auto* sd = new ShapeDef(); sd->type = CH_SHAPE;
        ShapeLayer L; L.fills.push_back(g_kit.fill); Path all; float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        for (const Glyph& t : g_kit.tallies) {
            for (const Path& p : t.paths) { all.verbs.insert(all.verbs.end(), p.verbs.begin(), p.verbs.end()); all.pts.insert(all.pts.end(), p.pts.begin(), p.pts.end()); }
            bx0 = std::min(bx0, t.x0); by0 = std::min(by0, t.y0); bx1 = std::max(bx1, t.x1); by1 = std::max(by1, t.y1);
        }
        L.fillPaths.push_back(all); sd->layers.push_back(L); sd->bounds = {bx0, by0, bx1, by1};
        tallyId = synthAddChar(sd);
    }
    synthPut(g_x[X_GONE].card, tallyId, dp++, 0, 0);
    // the starting item: the author's row (Spirit of the Night); the original game's two, lettered (the item box and
    // the name, the pair centred as on the cards, two rows like Eve's)
    if (game() != "og") { pngChild(g_x[X_GONE].card, "it", dp++, PNG(kGoneCardItemPng), kGoneItemXY[0], kGoneItemXY[1], 1 / 3.0); return; }
    std::vector<std::string> items = {"TRANSCENDENCE", "OUIJA BOARD"};
    const CardKit::Icon& box = g_kit.icons[3];
    for (size_t i = 0; i < items.size(); i++) {
        double cy = g_kit.itemCy + i * 31.6, boxW = 34, maxText = 172;
        // measure at full size, then centre box + text around the cards' middle (~91)
        double x0 = 0;
        uint16_t probe = letteringShape(items[i], 1.0, 0, cy, maxText, &x0, true);
        CharDef* pd = g_movie.get(probe);
        double tw = pd ? ((ShapeDef*)pd)->bounds.x1 - ((ShapeDef*)pd)->bounds.x0 : 100;
        double left = 91 - (boxW + 6 + tw) / 2;
        synthPut(g_x[X_GONE].card, box.id, dp++, left, box.y + (cy - g_kit.itemCy));
        synthPut(g_x[X_GONE].card, probe, dp++, left + boxW + 6, 0);
    }
}
// The Gone's card while he is locked, as the other locked characters': his name, "UNLOCKED BY" (the game's own, from
// Magdalene's locked card) and how, in the cards' lettering
void buildLockedCard(MovieClip* cha) {
    g_x[X_GONE].cardLocked = createEmptyMovieClip(cha, intern("__gonelocked"), 31);
    if (!g_x[X_GONE].cardLocked) return;
    Value inc = V(Value((Object*)cha), "inc");
    if (inc.isObj() && inc.o->kind == OK_CLIP) { g_x[X_GONE].cardLocked->m = ((MovieClip*)inc.o)->m; g_x[X_GONE].cardLocked->scriptXform = true; }
    if (!g_kit.ok) return;
    int dp = 1;
    pngChild(g_x[X_GONE].cardLocked, "nm", dp++, PNG(kGoneCardNamePng), kGoneNameXY[0], kGoneNameXY[1], kGoneNameXY[2] / 3);
    double y = 45;
    static uint16_t ubId = 0; static double ubY1 = 0;
    if (!ubId) {
        ShapeDef* sd = cardShape(inc, 2, 2);
        if (sd) {
            FillStyle fill; auto rows = letters(sd, &fill);
            if (rows.size() >= 2) {
                auto* out = new ShapeDef(); out->type = CH_SHAPE; ShapeLayer L; L.fills.push_back(g_kit.fill); Path all;
                double y0 = 1e9, y1 = -1e9, x0 = 1e9, x1 = -1e9;
                for (auto& g : rows[1]) { for (auto& p : g.paths) { all.verbs.insert(all.verbs.end(), p.verbs.begin(), p.verbs.end()); all.pts.insert(all.pts.end(), p.pts.begin(), p.pts.end()); }
                    y0 = std::min(y0, (double)g.y0); y1 = std::max(y1, (double)g.y1); x0 = std::min(x0, (double)g.x0); x1 = std::max(x1, (double)g.x1); }
                L.fillPaths.push_back(all); out->layers.push_back(L); out->bounds = {x0, y0, x1, y1};
                ubId = synthAddChar(out); ubY1 = y1;
            }
        }
    }
    if (ubId) { synthPut(g_x[X_GONE].cardLocked, ubId, dp++, 0, 0); y = ubY1 + 13; }
    for (const char* line : {"BEATING THREE FLOORS", "BACK TO BACK", "NO HITS AND NO HEARTS"}) {
        synthPut(g_x[X_GONE].cardLocked, letteringShape(line, 0.72, 93, y, 184), dp++, 0, 0);
        y += 17;
    }
}
// "LOCKED" over his portrait, as over the other locked ones' (the game's own, from another portrait's locked frame)
uint16_t lockedLabel(const Value& cha, int chars, double* outCx, double* outCy) {
    static uint16_t id = 0; static double cx = 0, cy = 0;
    if (!id) {
        for (int e = 1; e < chars && !id; e++) {
            MovieClip* t = slotClip(cha, e, chars);
            if (!t) continue;
            CharDef* cd = g_movie.get(t->charId);
            if (!cd || cd->type != CH_SPRITE) continue;
            SpriteDef* sp = (SpriteDef*)cd; spriteEnsure(sp);
            if (sp->nframes < 2) continue;
            ShapeDef* best = nullptr; double area = 0;
            for (int i = 0; i < 2 && i < (int)sp->frames.size(); i++)
                for (auto& c : sp->frames[i]) if (c.kind == FrameCmd::PLACE && c.place >= 0 && sp->places[c.place].hasId) {
                    CharDef* d = g_movie.get(sp->places[c.place].id);
                    if (i == 1 && d && d->type == CH_SHAPE) { ShapeDef* s2 = (ShapeDef*)d; double ar = (s2->bounds.x1 - s2->bounds.x0) * (s2->bounds.y1 - s2->bounds.y0); if (ar > area) { area = ar; best = s2; } }
                }
            if (!best) continue;
            auto rows = letters(best, nullptr);
            if (rows.empty() || rows[0].size() < 4 || rows[0].size() > 8) continue;
            auto* out = new ShapeDef(); out->type = CH_SHAPE; ShapeLayer L; FillStyle fill; letters(best, &fill); L.fills.push_back(fill); Path all;
            double y0 = 1e9, y1 = -1e9, x0 = 1e9, x1 = -1e9;
            for (auto& g : rows[0]) { for (auto& p : g.paths) { all.verbs.insert(all.verbs.end(), p.verbs.begin(), p.verbs.end()); all.pts.insert(all.pts.end(), p.pts.begin(), p.pts.end()); }
                y0 = std::min(y0, (double)g.y0); y1 = std::max(y1, (double)g.y1); x0 = std::min(x0, (double)g.x0); x1 = std::max(x1, (double)g.x1); }
            L.fillPaths.push_back(all); out->layers.push_back(L); out->bounds = {x0, y0, x1, y1};
            id = synthAddChar(out); cx = (x0 + x1) / 2; cy = (y0 + y1) / 2;
        }
    }
    *outCx = cx; *outCy = cy;
    return id;
}
// a mod character's portrait on the ring (made once per ring), as the game's: The Gone a pale, see-through Isaac;
// Bumba his own drawing (mod_bumba.inc)
MovieClip* bumbaPortrait(MovieClip* ring, MovieClip* isaacPortrait);
void bumbaBuildCard(MovieClip* cha);
void bumbaBuildLockedCard(MovieClip* cha);
bool bumbaPortraitBounds(RectF& r);
RectF g_xPB[X_N];   // their portraits' bounds, in the ring's portrait coordinates
void xPortrait(int x, MovieClip* c, int chars, const Value& cha) {
    XChar& X = g_x[x];
    if (X.portrait && !X.portrait->removed && X.portrait->parent == c) return;
    X.portrait = nullptr; X.lockedLabel = nullptr;
    MovieClip* i0 = slotClip(cha, 0, chars);
    if (!i0) return;
    // the author's drawings (as drawn: "n", locked: "l"), as tall as Isaac's less 5 %, on his feet's line, centred on
    // him. (A free depth: the portraits use round(y) * 10 + e, 400-910, and placing at a used one would replace it)
    MovieClip* P = createEmptyMovieClip(c, intern(x == X_GONE ? "__gone" : "__bumba"), 5000 + x);
    if (!P) return;
    RectF pb;
    if (!frameBounds(i0->charId, 1, pb)) pb = {-30, -70, 30, 0};
    const unsigned char* pn = x == X_GONE ? kGoneSelPng : kBumbaSelPng; size_t nn = x == X_GONE ? sizeof kGoneSelPng : sizeof kBumbaSelPng;
    const unsigned char* pl = x == X_GONE ? kGoneSelLockedPng : kBumbaSelLockedPng; size_t nl = x == X_GONE ? sizeof kGoneSelLockedPng : sizeof kBumbaSelLockedPng;
    BitmapData* b = pngBitmap(pn, nn);
    if (!b) return;
    const double s = (pb.y1 - pb.y0) * 0.95 / b->h, w = b->w * s, h = b->h * s, x0 = (pb.x0 + pb.x1) / 2 - w / 2, y0 = pb.y1 - h;
    pngChild(P, "n", 1, pn, nn, x0, y0, s);
    pngChild(P, "l", 2, pl, nl, x0, y0, s);
    g_xPB[x] = {x0, y0, x0 + w, y0 + h};
    X.portrait = P;
}
void xStyle(int x, bool locked) {   // locked: a dark figure, as the other locked characters
    MovieClip* P = g_x[x].portrait;
    if (!P) return;
    P->cx = CX();   // (the author's drawing for each: as drawn, or locked)
    P->scriptColor = true;
    Value pv((Object*)P);
    for (const char* k : {"n", "l"}) { Value c = V(pv, k); if (c.isObj() && c.o->isDisplay()) ((DisplayObject*)c.o)->visible = (k[0] == 'l') == locked; }
    // "LOCKED" in the other portraits' grey: the portrait's darkening undone on it
    if (DisplayObject* L = g_x[x].lockedLabel) {
        L->cx = CX();
        if (P->cx.rm > 0.01f) { L->cx.rm = L->cx.gm = L->cx.bm = 1 / P->cx.rm; L->cx.ra = L->cx.ga = L->cx.ba = -P->cx.ra / P->cx.rm; }
        if (P->cx.am > 0.01f) L->cx.am = 1 / P->cx.am;
        L->scriptColor = true;
    }
}
Value wRing(Act& ac, Value thisv, int argc, Value* argv) {
    Value cha = thisv.isObj() ? thisv : Value(g_cha);
    int chars = charCount();
    std::vector<int> xs = xList();
    const int E = (int)xs.size();
    int at = -1; for (int i = 0; i < E; i++) if (xs[i] == s_selX) at = i;
    double raw = num(V(cha, "skiner"));
    // after the last character come the mods' (one more place each), then Isaac again; while one of them is
    // selected the game sees Isaac (cha.skiner 0): its +1 / -1 move along the mods' places
    if (E > 0) {
        if (at < 0) {
            if (raw == chars) { at = 0; S(cha, "skiner", Value(0.0)); }
            else if (raw == -1) { at = E - 1; S(cha, "skiner", Value(0.0)); }
        } else if (raw != 0) {
            if (raw == 1) { if (at + 1 < E) at++; else at = -1; S(cha, "skiner", Value(0.0)); }
            else if (raw == -1) { if (at > 0) { at--; S(cha, "skiner", Value(0.0)); } else { at = -1; S(cha, "skiner", Value(chars - 1.0)); } }
            else at = -1;
        }
    } else at = -1;
    s_selX = at >= 0 ? xs[at] : -1;
    Value r = g_orig ? callValue(ac, Value((Object*)g_orig), thisv, argc, argv) : VUNDEF;
    if (!cha.isObj() || cha.o->kind != OK_CLIP || E == 0) return r;
    MovieClip* c = (MovieClip*)cha.o;
    // the ring again, with the mods' places after the game's characters (same formulas)
    int n = chars + E;
    double step = 360.0 / n, v = at >= 0 ? chars + at : num(V(cha, "skiner"));
    double x = s_rp + s_rb * 3 - v * step;
    while (x >= 180) x -= 360;
    while (x < -180) x += 360;
    while (s_rp < 180) s_rp += 360;
    s_rb -= x * 0.1; s_rb *= 0.8; s_rp += s_rb;
    for (int e = 0; e < chars; e++) if (MovieClip* t = slotClip(cha, e, chars)) place(t, s_rp - frontValue(e, chars) * step, e, false);
    if (!g_portraitShape) if (MovieClip* i0 = slotClip(cha, 0, chars)) for (DisplayObject* k : i0->kids) if (k->kind == OK_SHAPE) { g_portraitShape = k->charId; break; }
    bool selLocked = false;
    for (int i = 0; i < E; i++) {
        int xi = xs[i]; XChar& X = g_x[xi];
        xPortrait(xi, c, chars, cha);
        const bool locked = !xUnlocked(xi), sel = at == i;
        if (sel) selLocked = locked;
        if (X.portrait) {
            place(X.portrait, s_rp - (chars + i) * step, chars + i, false);
            xStyle(xi, locked);
            if (locked && (!X.lockedLabel || X.lockedLabel->removed || X.lockedLabel->parent != X.portrait)) {
                double lx = 0, ly = 0; uint16_t lid = lockedLabel(cha, chars, &lx, &ly);
                X.lockedLabel = lid ? synthPut(X.portrait, lid, 10, 0, 0) : nullptr;
                if (X.lockedLabel) {
                    // (centred over the head, where the other portraits have it)
                    RectF pb; double topY = -60, midX = 0;
                    pb = g_xPB[xi]; topY = pb.y0; midX = (pb.x0 + pb.x1) / 2;
                    X.lockedLabel->m = Mat(); X.lockedLabel->m.tx = midX - lx; X.lockedLabel->m.ty = topY - 16 - ly; X.lockedLabel->scriptXform = true;
                }
            }
            if (X.lockedLabel) X.lockedLabel->visible = locked;
        }
        if (!X.card || X.card->removed || X.card->parent != c) { if (xi == X_GONE) buildCard(c); else bumbaBuildCard(c); }
        if (!X.cardLocked || X.cardLocked->removed || X.cardLocked->parent != c) { if (xi == X_GONE) buildLockedCard(c); else bumbaBuildLockedCard(c); }
        if (X.card) X.card->visible = sel && !locked;
        if (X.cardLocked) X.cardLocked->visible = sel && locked;
    }
    if (at >= 0 && selLocked) S(root(), "skiner", Value(99.0));   // (the game's Select / Space: no such character, nothing starts)
    if (getenv("ISAAC_GONECARDS")) { static bool once = false; if (!once) { once = true; dumpCards(V(cha, "inc")); } }
    return r;
}
// "Random" (the card's button, or R): the game picks one of the unlocked characters (cha.rand, then starts the run);
// each unlocked mod character is one more choice, as likely as each of the others
Function* g_randWrap = nullptr; Function* g_randOrig = nullptr;
Value wRander(Act& ac, Value thisv, int argc, Value* argv) {
    Value cha = thisv.isObj() ? thisv : Value(g_cha);
    bool wasDone = truthy(V(cha, "done"));
    Value rand = V(cha, "rand");
    int n = rand.isObj() && rand.o->kind == OK_ARRAY ? (int)((Array*)rand.o)->el.size() - 1 : 0;   // (rand = [0] + the unlocked)
    std::vector<int> xu; for (int x : xList()) if (xUnlocked(x)) xu.push_back(x);
    // (its own little generator: the game's random numbers stay as they would be without the mod)
    static uint32_t seed = 0; seed = seed * 1664525u + 1013904223u + g_player.tick * 2654435761u;
    int pick = -1;
    if (n > 0 && !xu.empty()) { uint32_t k = (seed >> 8) % (uint32_t)(n + xu.size()); if (k >= (uint32_t)n) pick = xu[k - n]; }
    Value r = g_randOrig ? callValue(ac, Value((Object*)g_randOrig), thisv, argc, argv) : VUNDEF;
    if (pick >= 0 && !wasDone && truthy(V(cha, "done"))) { S(cha, "skiner", Value(0.0)); s_selX = pick; logf("thegone: Random picked %s\n", pick == X_GONE ? "The Gone" : "Bumba"); }
    else if (!wasDone && truthy(V(cha, "done"))) s_selX = -1;
    return r;
}
// wraps the ring's onEnterFrame (a new ring each time the menu is built)
void ringTick() {
    // (the ring: _root.men.men.cha in Wrath of the Lamb and Eternal, unnamed in the original: the clip with i0 and inc)
    Value sheet = V(V(root(), "men"), "men");
    if (!sheet.isObj() || sheet.o->kind != OK_CLIP) return;
    {   // the run starts (pos 4) with what was selected when Select was checked, and never a locked mod character
        // (the game's own start check is a frame late: patches.cpp charSelectGuard)
        static int lastPos = -1; static int selAtCheck = -1;
        int pos = (int)num(V(sheet, "pos"), -1);
        if (pos == 4 && lastPos == 3 && !truthy(V(V(sheet, "cha"), "done"))) s_selX = selAtCheck >= 0 && xAvail(selAtCheck) && xUnlocked(selAtCheck) ? selAtCheck : -1;
        if (pos == 3) selAtCheck = s_selX;
        lastPos = pos;
    }
    Value cha = V(sheet, "cha");
    if (!cha.isObj() || cha.o->kind != OK_CLIP) {
        cha = VUNDEF;
        for (DisplayObject* k : ((MovieClip*)sheet.o)->kids)
            if (k->kind == OK_CLIP && ((MovieClip*)k)->childByName(intern("i0")) && ((MovieClip*)k)->childByName(intern("inc"))) { cha = Value((Object*)k); break; }
        if (!cha.isObj()) return;
    }
    if (cha.o != g_cha) { g_cha = cha.o; g_orig = nullptr; s_selX = -1; s_rp = 360; s_rb = 0; for (XChar& X : g_x) X = XChar(); }
    if (!g_wrap) { Function* f = gcNew<Function>(); f->proto = protos::function; f->nat = wRing; f->dbgName = "thegoneRing"; gcPin(f); g_wrap = f; }
    if (!g_randWrap) { Function* f = gcNew<Function>(); f->proto = protos::function; f->nat = wRander; f->dbgName = "thegoneRandom"; gcPin(f); g_randWrap = f; gcAddRoot((GcObj**)&g_randOrig); }
    Value rv = V(cha, "rander");
    if (rv.isObj() && rv.o->kind == OK_FUNCTION && rv.o != (Object*)g_randWrap) { g_randOrig = (Function*)rv.o; S(cha, "rander", Value((Object*)g_randWrap)); }
    Value cur = V(cha, "onEnterFrame");
    if (!(cur.isObj() && cur.o == (Object*)g_wrap) && cur.isObj() && cur.o->kind == OK_FUNCTION) {
        g_orig = (Function*)cur.o;
        S(cha, "onEnterFrame", Value((Object*)g_wrap));
    }
    // the card: the game's (Isaac's) is hidden while a mod character is selected
    if (s_selX >= 0) { Value inc = V(cha, "inc"); if (inc.isObj() && inc.o->isDisplay()) g_snapOv[(DisplayObject*)inc.o].hide = true; }
}

// ============================================================ the run
bool s_running = false;
bool goneRunNow() { return s_goneRun && s_running; }
MovieClip* g_hudPatch = nullptr;   // covers the HUD's "-LIFE-" (drawn in the HUD band's own colour)
double s_dealRoom = -1e9; bool s_dealTaken = false;
Function* g_bjWrap = nullptr; Function* g_bjOrig = nullptr; Object* g_bjA = nullptr;

Value wBalljunk(Act& ac, Value thisv, int argc, Value* argv) {
    auto orig = [&]() { return g_bjOrig ? callValue(ac, Value((Object*)g_bjOrig), thisv, argc, argv) : VUNDEF; };
    Value a((Object*)g_bjA), lows = V(a, "lows"), highs = V(a, "highs"), player = V(a, "player");
    if (!player.isObj() || !lows.isObj() || lows.o != player.o || !highs.isObj() || num(V(highs, "s")) != 5 || truthy(V(highs, "dones"))) return orig();
    Value d = V(highs, "d");
    if (!d.isObj() || d.o->kind != OK_CLIP) return orig();
    int fr = ((MovieClip*)d.o)->cur;
    Value dd = V(d, "d");
    int sub = dd.isObj() && dd.o->kind == OK_CLIP ? ((MovieClip*)dd.o)->cur : 0;
    const bool heart = fr == 1 || (fr == 15 && (sub == 1 || sub == 5 || sub == 13 || sub == 17));   // (on the floor or for sale)
    // (Bumba's coin shots: a treasure room's item costs 25 cents, once)
    if (fr == 10 && treasureForSale(highs)) {
        Value R = root();
        double coins = num(V(R, "coins"));
        if (coins < kTreasurePrice) { S(a, "nohit", VFALSE); return VUNDEF; }
        S(R, "coins", Value(coins - kTreasurePrice));
        Value itBefore = V(highs, "it");
        Value r = orig();
        bool took = truthy(V(highs, "done")) || truthy(V(highs, "empty")) || !strictEq(V(highs, "it"), itBefore);
        if (took) setMemK(highs, intern("__bpaid"), VTRUE);
        else S(R, "coins", Value(num(V(R, "coins")) + kTreasurePrice));
        return r;
    }
    // Bumba's coin shots (his runs, or Penny Shot): the shop's prices are five times the game's (the game takes its
    // own price; the rest is taken before and given back if nothing was bought)
    if (fr == 15 && !truthy(V(a, "satan")) && coinPrices()) {
        double base = sub >= 0 && sub < (int)(sizeof kShopPrice / sizeof kShopPrice[0]) ? kShopPrice[sub] : 0;
        if (base > 0) {
            Value R = root();
            double coins = num(V(R, "coins"));
            if ((s_goneRun && heart) || coins < base * 5) { S(a, "nohit", VFALSE); return VUNDEF; }
            S(R, "coins", Value(coins - base * 4));
            Value r = orig();
            Value d2 = V(highs, "d");
            bool took = truthy(V(highs, "done")) || !(d2.isObj() && d2.o->kind == OK_CLIP && ((MovieClip*)d2.o)->cur == 15);
            if (!took) S(R, "coins", Value(num(V(R, "coins")) + base * 4));
            else if (heart && !s_goneRun) heartPicked();
            return r;
        }
    }
    if (!s_goneRun) {   // (other characters: a heart picked up ends the streak towards The Gone)
        Value r = orig();
        if (heart && (truthy(V(highs, "dones")) || truthy(V(highs, "done")))) heartPicked();
        return r;
    }
    if (heart) {
        S(a, "nohit", VFALSE);
        return VUNDEF;
    }
    if (fr == 15 && truthy(V(a, "satan"))) {   // a devil deal
        // (the room: its index on the floor and the floor; reset with each run too: a devil room of a later run that had
        // the same index used to keep every deal locked - issue #39)
        double lev = num(V(root(), "lev")) + 1000 * num(V(root(), "chaps"));
        if (lev != s_dealRoom) { s_dealRoom = lev; s_dealTaken = false; }
        if (s_dealTaken) { S(a, "nohit", VFALSE); return VUNDEF; }
        double price = sub >= 0 && sub < (int)(sizeof kShopPrice / sizeof kShopPrice[0]) ? kShopPrice[sub] : 0;
        Value coins = V(root(), "coins");
        S(a, "satan", VFALSE); S(root(), "coins", Value(num(coins) + price));
        Value itBefore = V(root(), "it");
        Value r = orig();
        S(a, "satan", VTRUE);
        // taken: the deal is done, or (an active item while one is in hand) the pedestal now holds the item the player
        // had, not for sale any more (its frame isn't 15) and not done
        Value d2 = V(highs, "d");
        bool took = truthy(V(highs, "done")) || !(d2.isObj() && d2.o->kind == OK_CLIP && ((MovieClip*)d2.o)->cur == 15) || !strictEq(V(root(), "it"), itBefore);
        if (took) {
            s_dealTaken = true;
            // what the game counts for a deal taken (angel rooms, the ??? unlock)
            double evs = num(V(root(), "evs")) + 1; S(root(), "evs", Value(evs));
            if (evs > 1) { Value lk = V(root(), "locker"); if (lk.isObj()) setMem(lk, Value(54.0), VTRUE); }
            // the other deals disappear
            Value balls = V(a, "ball");
            if (balls.isObj() && balls.o->kind == OK_ARRAY)
                for (const Value& b : ((Array*)balls.o)->el) {
                    if (!b.isObj() || b.o == highs.o || num(V(b, "s")) != 5 || truthy(V(b, "done"))) continue;
                    Value bd = V(b, "d");
                    if (bd.isObj() && bd.o->kind == OK_CLIP && ((MovieClip*)bd.o)->cur == 15) S(b, "done", VTRUE);
                }
        } else S(root(), "coins", coins);
        return r;
    }
    return orig();
}
void dealsDebug() {   // tests: the room's pickups for sale ("eval gone deals")
    Value a = V(root(), "a"), balls = V(a, "ball");
    logf("[gone] it %s coins %g satan %d\n", toStr(V(root(), "it"))->s.c_str(), num(V(root(), "coins")), (int)truthy(V(a, "satan")));
    if (balls.isObj() && balls.o->kind == OK_ARRAY)
        for (const Value& b : ((Array*)balls.o)->el) {
            if (!b.isObj() || num(V(b, "s")) != 5) continue;
            Value d = V(b, "d"), dd = V(d, "d");
            logf("[gone]   at %.0f,%.0f done %d dones %d frame %d sub %d\n", num(V(b, "xp")), num(V(b, "yp")), (int)truthy(V(b, "done")), (int)truthy(V(b, "dones")),
                 d.isObj() && d.o->kind == OK_CLIP ? ((MovieClip*)d.o)->cur : -1, dd.isObj() && dd.o->kind == OK_CLIP ? ((MovieClip*)dd.o)->cur : -1);
        }
}
void hookBalljunk(const Value& a) {
    if (!g_bjWrap) {
        Function* f = gcNew<Function>(); f->proto = protos::function; f->nat = wBalljunk; f->dbgName = "thegoneBalljunk"; gcPin(f);
        g_bjWrap = f; gcAddRoot((GcObj**)&g_bjOrig); gcAddRoot((GcObj**)&g_bjA);
    }
    Value cur = V(a, "balljunk");
    if (cur.isObj() && cur.o != (Object*)g_bjWrap && cur.o->kind == OK_FUNCTION) {
        g_bjOrig = (Function*)cur.o; g_bjA = a.o;
        S(a, "balljunk", Value((Object*)g_bjWrap));
    }
}
// ---- "Buffed" (option buffed = 1): x1.2 damage, Negative Isaac to start with (once unlocked), and a trinket for each
// floor's boss beaten (the original game has no trinkets: a card). Not in Challenge Lab runs, which set their own rules.
bool s_buffedOpt = false;
bool buffedRun() { return s_buffedOpt && goneRunNow() && clabCharacter() < 0; }
GameHook g_wDmgdoB{"dmgdo"};
Value wDmgdoBuffed(Act& ac, Value t, int argc, Value* argv) {
    Value r = callGameOrig(g_wDmgdoB, ac, t, argc, argv);
    if (buffedRun() && r.isNum() && !std::isfinite(genesisOverride(2))) return Value(r.n * 1.2);
    return r;
}
// the boss rooms (bossl, and bossl2 on an XL floor): cleared after they were seen shut, or Mom down
double s_bossRoomSeen = -1; bool s_bossSawShut = false; std::set<double> s_bossPaid;
void buffedTick(const Value& a) {
    Value R = root();
    double chaps = num(V(R, "chaps")), lev = num(V(R, "lev"), -1), key = chaps * 1000 + lev;
    if (key != s_bossRoomSeen) { s_bossRoomSeen = key; s_bossSawShut = false; }
    bool boss = lev == num(V(R, "bossl"), -2) || lev == num(V(R, "bossl2"), -2);
    if (!boss || s_bossPaid.count(key)) return;
    bool clear = num(V(a, "shutdoor"), 1) == 0 && num(V(a, "ashut"), 1) == 0;
    if (!clear) { s_bossSawShut = true; return; }
    if (!s_bossSawShut && !(num(V(a, "momdown")) > 0)) return;
    s_bossPaid.insert(key);
    // the game's own random trinket (5.35; a random card, 5.3, in the original game), left of the room's centre
    call(a, "create", {Value(250.0), Value(280.0), Value(0.0), Value(0.0), Value(0.0), Value(0.0), Value(game() == "og" ? 5.3 : 5.35)});
    logf("thegone: buffed: %s for the boss (floor %g, room %g)\n", game() == "og" ? "a card" : "a trinket", chaps, lev);
}
// Isaac's D6, which the game gives whoever it takes for Isaac (on a Retry too, after the run has begun): taken from
// him while it is the held item, and from the items listed on the pause screen while it isn't
void stripD6(const Value& a, bool early) {
    Value R = root();
    bool held = early && num(V(R, "it")) == 105;   // (later on, one found is his)
    if (held) {
        S(R, "it", Value(0.0)); S(R, "itc", Value(1.0)); S(R, "wtfuuz", VTRUE);
        for (const Value& u : {V(R, "ups"), V(a, "ups")}) if (u.isObj() && num(arrGet(u, 105)) > 0) setMem(u, Value(105.0), Value(0.0));
    }
    Value c = V(R, "cols");
    if (c.isObj() && c.o->kind == OK_ARRAY) { auto& el = ((Array*)c.o)->el; for (size_t i = 0; i < el.size();) if (num(el[i]) == 105) el.erase(el.begin() + i); else i++; }
    // (and colit: the active item the pause screen lists after cols - the game sets it when an active item is given,
    // so the D6 of a Retry came back there)
    if (num(V(R, "colit")) == 105 && num(V(R, "it")) != 105) S(R, "colit", Value(0.0));
}
// a starting item, as the game gives a character's (highs = the player, powerlevel) but quietly, as at the start of
// a floor: the game's own are given in the first images of the room (no jingle then), and its hold-up pose and name
// banner are undone (a Retry starts the run with the room already shown)
void giveStartItem(const Value& a, double it) {
    Value p = V(a, "player");
    if (!p.isObj()) return;
    double fra = num(V(a, "fra"));
    S(a, "fra", Value(0.0));
    S(p, "empty", VFALSE); S(a, "lastcra", Value(-100.0)); S(a, "highs", p); S(p, "it", Value(it));
    call(a, "powerlevel", {});
    S(a, "fra", Value(fra)); S(a, "lastcra", Value(-100.0)); S(a, "lastcraf", Value(-100.0));
    Value d = V(p, "d"); if (d.isObj() && d.o->kind == OK_CLIP) gotoFrame((MovieClip*)d.o, 1, true);
    for (Value st : {V(V(root(), "hud"), "st1"), V(root(), "st2")}) if (st.isObj() && st.o->isDisplay()) ((DisplayObject*)st.o)->visible = false;
}
void startRun(const Value& a) {
    s_dealRoom = -1e9; s_dealTaken = false;
    s_bossRoomSeen = -1; s_bossSawShut = false; s_bossPaid.clear();
    Value p = V(a, "player");
    if (!p.isObj()) return;
    // Spirit of the Night, as the game gives a character's starting items (the original game doesn't have it: its
    // two effects as two items, Transcendence and the Ouija Board)
    for (double it : game() == "og" ? std::vector<double>{20, 115} : std::vector<double>{159}) giveStartItem(a, it);
    S(root(), "armor", Value(game() == "og" ? 0.0 : 0.5));
    // no active item: the game gives Isaac's (the D6 / The Dice, once unlocked) to whoever it thinks is Isaac
    S(root(), "it", Value(0.0)); S(root(), "itc", Value(1.0));
    S(root(), "wtfuuz", VTRUE);   // (the game's "already given" mark for Isaac's D6)
    // (if the game already gave it - Replay: before this tick - it goes from his items too)
    for (const char* k : {"ups"}) { Value u = V(root(), k); if (u.isObj() && num(arrGet(u, 105)) > 0) setMem(u, Value(105.0), Value(0.0)); }
    { Value u = V(a, "ups"); if (u.isObj() && num(arrGet(u, 105)) > 0) setMem(u, Value(105.0), Value(0.0)); }
    { Value c = V(root(), "cols"); if (c.isObj() && c.o->kind == OK_ARRAY) { auto& el = ((Array*)c.o)->el; for (size_t i = 0; i < el.size();) if (num(el[i]) == 105) el.erase(el.begin() + i); else i++; } }
    if (buffedRun() && unlocked(U_CARD)) S(root(), "pilc", Value((double)kCardCol));   // (held, as a card picked up)
    logf("thegone: a run as The Gone%s\n", buffedRun() ? " (buffed)" : "");
}
}  // namespace

// Continuum: whether the run being saved is The Gone's, and a saved run going on (his items already given)
bool goneRunActive() { return goneRunNow(); }
// Marksman: The Gone is the character chosen on the character select
bool goneSelected() { return modActive("thegone") && s_selX == X_GONE; }
// Challenge Lab: its starting items are given before this mod's tick has wrapped the run's powerlevel: wrapped now,
// so the Black Mirror becomes the held active item (and the others are taken as his)
void goneHookItems(const Value& a) { if (modActive("thegone") && a.isObj()) hookFn(g_wPower, a, wPower); }
// the character cards' lettering, for other mods' texts (Challenge Lab's names): the kit is taken from the character
// select's cards (_root.men.men.cha.inc), which the menu has whether this mod is on or not
bool cardLetters() {
    static bool tried = false;
    if (g_kit.g.empty() && !tried) {
        Value inc = V(V(V(V(root(), "men"), "men"), "cha"), "inc");
        if (inc.isObj() && inc.o->kind == OK_CLIP) { tried = true; buildKit(inc); }
    }
    return g_kit.g.size() >= 20;
}
bool cardHasLetter(char c) { return c == ' ' || g_kit.g.count(c == 'G' ? 'C' : c) > 0; }
double cardLetterH() {
    double h = 0; int n = 0;
    for (char c : {'T', 'H', 'E', 'A', 'R'}) { auto it = g_kit.g.find(c); if (it != g_kit.g.end()) { h += it->second.y1 - it->second.y0; n++; } }
    return n ? h / n : 10;
}
double cardTextW(const std::string& t, double k) {
    double w = 0;
    for (char c : t) { if (c == ' ') { w += 7; continue; } auto it = g_kit.g.find(c == 'G' ? 'C' : c); if (it != g_kit.g.end()) w += (it->second.x1 - it->second.x0) + 1.2; }
    return std::max(0.0, w - 1.2) * k;
}
uint16_t cardTextShape(const std::string& t, double k, double x, double cy) { return letteringShape(t, k, x, cy, 1e9, nullptr, true); }
void thegoneDebug(const std::string& cmd) {
    if (cmd == "deals") dealsDebug();
    else if (cmd.compare(0, 7, "create ") == 0) {   // create <type>: a pickup, and what it is
        Value a = V(root(), "a");
        double t = 0, x = 320, y = 300; sscanf(cmd.c_str() + 7, "%lf %lf %lf", &t, &x, &y);
        Value r = call(a, "create", {Value(x), Value(y), Value(0.0), Value(0.0), Value(0.0), Value(0.0), Value(t)});
        std::string k; if (r.isObj()) for (auto& p : r.o->props.v) if (!(p.v.isObj() && p.v.o->kind == OK_FUNCTION)) k += std::string(p.k->s) + "=" + toStr(p.v)->s + " ";
        logf("[gone] created %s: %s\n", toStr(r)->s.c_str(), k.c_str());
    }
}
void goneResume(bool gone) { s_running = true; s_goneRun = gone; s_bossRoomSeen = -1; s_bossSawShut = false; s_bossPaid.clear(); }

bool goneThingInfo(bool card, int id, std::string& name, std::string& desc, bool& active, int& quality) {
    active = false;
    if (card) {
        if (id != kCardCol) return false;
        name = "Negative Isaac"; quality = 0;
        desc = "A shield for 15 seconds, as Book of Shadows: nothing can hurt you until it fades (it blinks first) or you leave the room.";
        return true;
    }
    int k = itemIndex(id);
    if (k < 0 || !itemAvail(k)) return false;
    name = kItemName[k];
    if (k == 3) { quality = 2; active = true; desc = "6 charges. A piggy bank charges in a straight line at the nearest enemy and explodes like a Mr. Mega bomb on the first thing in its way (an enemy or boss, a rock, a wall), dropping 1 to 6 coins."; return true; }
    if (k == 4) { quality = 2; desc = "+10 coins. Your tears become coins, slower shots that speed up as they fly: a penny most often, a nickel or a dime (the rarest), each paid with its value (a penny x2.2 damage and a quicker next shot, a nickel x3.6, a dime x5 and a slower next shot); every tear of a shot is a coin paid on its own. Each coin drops a coin again, once, where you can reach it: where it lands, near the enemy it hurts, or where the enemy it kills died (maybe a better one). Those coins go after 10 seconds if not picked up. A coin in each floor's first room, some in its boss room (fewer the more coins you have); treasure rooms' items cost 25 cents and the shop five times as much. Out of coins: dry tears. As Bumba: +25 coins and up to two soul hearts."; return true; }
    if (k == 5) { quality = 2; desc = "A small Bumba with a pink bow follows you and shoots coins with you, a little slower than Brother Bobby, at 0.9 times your coins' damage: a penny, a nickel or a dime as you can pay, paid by you one time in two (with no coins, a free penny). The shots you pay drop their coin again, as yours."; return true; }
    if (k == 0) { quality = 3; desc = "One enemy shot in four goes straight through you. When you do get hurt, one time in twenty every enemy in the room takes 50 damage."; }
    else if (k == 1) { quality = 2; active = true; desc = "3 charges. The room turns negative and, for seven seconds, half the enemies turn round (those that came for you keep away, those that kept away come for you, and they shoot the other way) and the others go for each other."; }
    else { quality = 0; desc = "Should do something?"; }
    return true;
}
// the mod item pointed at in the collection this tick (its id; -1 one not found yet; 0 none of the mod's)
int goneCollectionHover() { return g_collHoverTick == g_player.tick || g_collHoverTick + 1 == g_player.tick ? g_collHoverId : 0; }
void goneUnlockAll() {   // (GenesisConsole's "unlock": everything, until the game is closed)
    for (int set = 0; set < 2; set++) {
        unlLoad(set);
        for (int i = 0; i < kSets[set].n; i++) g_us[set].session[i] = true;
        for (int j = 0; j < 3; j++) g_us[set].collSession[j] = true;   // (in the collection too, as the game's own items)
    }
}
// what The Gone and Bumba share (the ring, their unlock cards, the items' pictures and the collection): once a tick,
// from whichever of the two mods is on
void extrasTick() {
    static uint32_t last = 0xffffffffu;
    if (g_player.tick == last) return;
    last = g_player.tick;
    static bool rooted = false;
    if (!rooted) {
        rooted = true;
        for (GcObj** r : {(GcObj**)&g_cha, (GcObj**)&g_orig, (GcObj**)&g_hudPatch, (GcObj**)&g_mirrorA, (GcObj**)&g_nothingA}) gcAddRoot(r);
        for (XChar& X : g_x) for (GcObj** r : {(GcObj**)&X.portrait, (GcObj**)&X.card, (GcObj**)&X.cardLocked, (GcObj**)&X.lockedLabel}) gcAddRoot(r);
    }
    Value R = root();
    if (!g_itemSprite) {   // (the items' pictures: the collection's large one on the menu, before any item is seen in a run -
                           //  a Challenge Lab run can start holding the Black Mirror)
        Value itt = V(V(V(R, "men"), "men"), "itt");
        if (itt.isObj() && itt.o->kind == OK_CLIP) learnItemSprite((MovieClip*)itt.o);
    }
    int frame = vm.root->kind == OK_CLIP ? ((MovieClip*)vm.root)->cur : 0;
    if (frame == 5) {   // (pictures the cards need, learnt while the menus show)
        Value col = V(V(V(R, "men"), "men"), "col");
        Value i0 = V(col, "i0");
        if (i0.isObj() && i0.o->kind == OK_CLIP) learnSketchSprite((MovieClip*)i0.o);
        ringTick();
    }
    Value a = V(R, "a");
    bool inGame = false; recompInGameplay(&inGame);
    menuSetExtras("thegone", {});   // (collectionTick sets them again while the collection shows)
    unlLoad(0); unlLoad(1);
    if (!g_soSaveHook) g_soSaveHook = saveHook;
    secretsInMenu(frame == 5);
    if (inGame && a.isObj()) itemsTick(a);
    pictureTick();
    popupTick();
    if (frame == 5) {
        Value st1 = V(R, "st1");
        for (int k = 0; k < kNItems; k++) if (itemAvail(k) && st1.isObj() && arrGet(st1, kItemId[k]).t != T_STR) setMem(st1, Value((double)kItemId[k]), Value(mkstr(kItemName[k])));
        collectionTick();
    } else collectionOff();
}
int s_goneTicks = 0;
void cardsTick();
void thegoneTick(const ModInfo& mod) {
    cardsTick();
    { std::string b = mod.opt("buffed", "0"); s_buffedOpt = b == "1" || b == "yes" || b == "on" || b == "true"; }
    extrasTick();
    Value R = root();
    int frame = vm.root->kind == OK_CLIP ? ((MovieClip*)vm.root)->cur : 0;
    // the run
    Value a = V(R, "a");
    bool inGame = false, play = recompInGameplay(&inGame);
    bool newRun = truthy(V(R, "newstartt"));
    static uint32_t serial = 0; bool restarted = modsRunSerial() != serial; serial = modsRunSerial();
    if (s_running && (frame == 5 || newRun || restarted)) { s_running = false; s_goneRun = false; }
    if (!s_running && play && !newRun && frame != 5 && !continuumResuming()) {   // (a run Continuum brings back: goneResume)
        s_running = true;
        int lab = clabCharacter();   // (a Challenge Lab run: its own character)
        s_goneRun = lab >= 0 ? lab == 7 : s_selX == X_GONE && unlocked(U_GONE);
        if (s_goneRun) startRun(a);
        s_goneTicks = 0;
    }
    // the unlocks: progress, the new things' effects
    trackTick(a, inGame, play, frame, s_goneRun && s_running);
    if (inGame && a.isObj()) { hookBalljunk(a); effectsTick(a, play); }
    if (!s_goneRun || !inGame || !a.isObj()) {
        if (g_hudPatch && !g_hudPatch->removed && g_hudPatch->parent) removeObject(g_hudPatch);
        g_hudPatch = nullptr;
        return;
    }
    hookBalljunk(a);
    stripD6(a, ++s_goneTicks < 450);
    if (s_buffedOpt && clabCharacter() < 0) { hookGameFn(g_wDmgdoB, a, wDmgdoBuffed); if (play) buffedTick(a); }
    Value p = V(a, "player"), ups = V(R, "ups"), aups = V(a, "ups");
    static const bool noHp = getenv("ISAAC_GONE_NOHP"), noHud = getenv("ISAAC_GONE_NOHUD"), noCx = getenv("ISAAC_GONE_NOCX");   // (testing)
    if (p.isObj() && !noHp) {
        // (the original game only hurts a player with hp > 0: there red hearts are kept at half a heart, which is
        // never drawn - the HUD's hearts are hidden - and no soul heart (armor 0): a hit takes the half heart, dead.
        // With a soul heart the hit took it and he lived on: that game recomputes his heart containers (mhp) every
        // frame, so its "no hearts left" test never saw 0 containers)
        double hp0 = game() == "og" ? 0.5 : 0;
        if (num(V(p, "hp")) != hp0 && !truthy(V(p, "dones"))) S(p, "hp", Value(hp0));
        if (num(V(p, "mhp")) != 0) S(p, "mhp", Value(0.0));
    }
    double armorMax = game() == "og" ? 0 : 0.5;
    if (num(V(R, "armor")) > armorMax) S(R, "armor", Value(armorMax));
    if (truthy(V(R, "eta"))) S(R, "eta", VFALSE);
    for (int i : {11, 81, 161}) { arrZero(ups, i); arrZero(aups, i); }
    if (num(V(R, "catlives")) != 0) S(R, "catlives", Value(0.0));
    // drawn: no hearts in the HUD, and a white body
    Value hud = V(R, "hud"), lif = V(hud, "lif");
    if (!noHud && lif.isObj() && lif.o->isDisplay()) g_snapOv[(DisplayObject*)lif.o].hide = true;
    if (hud.isObj() && hud.o->kind == OK_CLIP && (!g_hudPatch || g_hudPatch->removed || g_hudPatch->parent != (MovieClip*)hud.o)) {
        g_hudPatch = createEmptyMovieClip((MovieClip*)hud.o, intern("__thegone"), 1047920);
        int dp = 1;
        if (g_hudPatch) modui::rect(g_hudPatch, dp, 498, 2, 92, 22, 0xff1b1818u);
    }
    if (p.isObj() && p.o->isDisplay() && !noCx) {
        SnapOv& o = g_snapOv[(DisplayObject*)p.o];
        o.hasCx = true;
        if (game() == "og") { o.cx.rm = o.cx.gm = o.cx.bm = 0.3f; o.cx.ra = o.cx.ga = o.cx.ba = 175; }   // (pale: no dark body to turn)
        else { o.cx.rm = o.cx.gm = o.cx.bm = -0.8f; o.cx.ra = o.cx.ga = o.cx.ba = 235; }   // (dark -> light, light -> dark)
        o.cx.am = 0.85f;
    }
}
void cardsTick();
void bumbaTick(const ModInfo& m) { cardsTick(); bumbaTickImpl(m); }
// Continuum: whether the run being saved is Bumba's, and a saved run going on (his start already given)
bool bumbaRunActive() { return bumbaRunNow(); }
void bumbaResume(bool bumba) { s_bRunning = true; s_bumbaRun = bumba; }
bool bumbaSelected() { return bumbaAvail() && s_selX == X_BUMBA; }
// (Good Saac's Discord presence: the mods' own character in this run, or none)
// ---- their own pictures in the game's two scenes with the character: the boss intro ("Isaac VS Monstro": the lying
// character and its name) and the floor transition (the character lying, dreaming). Both scenes are _root.d on the
// root's frames "cuts" (3) and "bosscuts" (4); the character's clips there go to the character's frame (skiner + 1).
// Their pictures are drawn instead of those clips' contents (SnapOv: hideKids + extra), where Isaac's are.
#include "mod_cards_art.inc"
struct CardPic { const unsigned char* png; size_t n; MovieClip* clip; int w, h; };
CardPic g_cardPic[6] = {{kGoneArtPng, sizeof kGoneArtPng, nullptr, 0, 0}, {kBumbaArtPng, sizeof kBumbaArtPng, nullptr, 0, 0},
                        {kGoneNamePng, sizeof kGoneNamePng, nullptr, 0, 0}, {kBumbaNamePng, sizeof kBumbaNamePng, nullptr, 0, 0},
                        {kGoneBodyPng, sizeof kGoneBodyPng, nullptr, 0, 0}, {kBumbaBodyPng, sizeof kBumbaBodyPng, nullptr, 0, 0}};
Object* g_cardHold = nullptr;
MovieClip* cardPic(int k) {
    CardPic& p = g_cardPic[k];
    if (p.clip) return p.clip;
    int w = 0, h = 0, c = 0;
    unsigned char* px = stbi_load_from_memory(p.png, (int)p.n, &w, &h, &c, 4);
    if (!px) return nullptr;
    BitmapData* b = gcNew<BitmapData>(); b->proto = protos::bitmapdata; b->w = w; b->h = h; b->transparent = true;
    b->px.resize((size_t)w * h);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const unsigned char* q = px + i * 4; uint32_t a = q[3];
        uint32_t r = q[0] * a / 255, g = q[1] * a / 255, bl = q[2] * a / 255;
        b->px[i] = a ? pxFromArgb(a << 24 | r << 16 | g << 8 | bl) : 0;
    }
    stbi_image_free(px);
    b->dirty(0, 0, w, h);
    MovieClip* m = newDetachedClip();
    if (!g_cardHold) { g_cardHold = gcNew<Array>(); g_cardHold->proto = protos::array; gcAddRoot((GcObj**)&g_cardHold); }
    ((Array*)g_cardHold)->el.push_back(Value((Object*)m)); ((Array*)g_cardHold)->el.push_back(Value((Object*)b));
    call(Value((Object*)m), "attachBitmap", {Value((Object*)b), Value(1.0), Value(mkstr("auto")), VTRUE});
    p.clip = m; p.w = w; p.h = h;
    return m;
}
// (the scenes' clips, by game: the boss intro, its lying character and its name; the floor transition, its lying one)
struct CardIds { const char* game; uint16_t intro, art, name, dream, dreamArt; };
const CardIds kCardIds[] = {{"eternal", 7071, 7068, 6023, 7064, 6853}, {"wotl", 6991, 6988, 5948, 6984, 6773}, {"og", 5323, 4535, 5320, 5311, 4537}};
void cardsTick() {
    static uint32_t last = 0xffffffffu;
    if (last == g_player.tick) return;
    last = g_player.tick;
    const int who = goneRunNow() ? 0 : bumbaRunNow() ? 1 : -1;
    static const bool off = getenv("ISAAC_NOCARDS");   // (testing)
    if (who < 0 || off) return;
    const CardIds* ids = nullptr;
    for (const CardIds& c : kCardIds) if (game() == c.game) ids = &c;
    Value d = V(root(), "d");
    if (!ids || !d.isObj() || d.o->kind != OK_CLIP) return;
    MovieClip* dc = (MovieClip*)d.o;
    if (dc->charId != ids->intro && dc->charId != ids->dream) return;
    for (DisplayObject* k : dc->kids) {
        if (k->kind != OK_CLIP) continue;
        const bool art = k->charId == ids->art, dream = k->charId == ids->dreamArt, name = k->charId == ids->name;
        if (!art && !dream && !name) continue;
        const int pk = name ? 2 + who : dream ? 4 + who : who;
        MovieClip* pic = cardPic(pk);
        if (!pic) continue;
        const CardPic& cp = g_cardPic[pk];
        const double s = 1 / 2.25;   // (the pictures are made for the 1080p stage)
        Mat m; m.a = m.d = s;
        // (where Isaac's are, in those clips: his name from x -4.3, its middle at y 20.5; lying, puddle and all, from
        // 0 to 300.8 across - the picture as wide -, his bottom at 142.8. The floor transition's clip has only him,
        // the boss intro's one at 70.6 % from x 69.75: there the picture without its puddle, 1 / 0.706 as big, from 4.2)
        if (name) { m.tx = -4.3; m.ty = 20.5 - cp.h * s / 2; }
        else {
            const double k2 = 300.8 / (cp.w * s); m.a = m.d = s * k2; m.tx = 0; m.ty = 142.8 - cp.h * s * k2;
            if (dream) { const double z = 1 / 0.705719; m.a *= z; m.d *= z; m.tx = (m.tx - 69.75) * z + 4.2; m.ty *= z; }
        }
        pic->m = m; pic->scriptXform = true;
        SnapOv& o = g_snapOv[k]; o.hideKids = true; o.extra = pic;
    }
}
const char* modCharacterName() { return goneRunNow() ? "The Gone" : bumbaRunNow() ? "Bumba" : nullptr; }
}  // namespace fl
