// Flash Seed (mods/FlashSeed.mod): seeds, as in Rebirth. Every run has one; at the character select you can choose it.
//
// - The character select gets one more note on the board, above "Who am I?": "<button> TO SEED" - the controller's
//   left face button (PlayStation's square, Xbox's X, Nintendo's Y) when a controller is connected, else "TAP" with a
//   touch screen, else the E key. It opens the seed note: eight letters and digits (A-Z, 0-9), written as they are
//   typed (PC keyboard), from the console's keyboard (Switch), or with an arrow above and below each character (touch
//   screens and controllers: down goes A..Z, 0..9, up the other way). A seed chosen there is written in red on the
//   note, and the runs started from that character select (Retry too) play it, until the game goes back to the menu.
// - The pause screen shows the run's seed on a note: in the menus' ink for a random one, in red for a chosen one.
// - A run with a chosen seed is a run apart: nothing it does is kept (the save is copied when it starts and put back
//   when it ends, nothing is written meanwhile and no unlock can turn on; no marks, records or mod unlocks either).
// - Not in the challenges (the game's and Challenge Lab's): their runs have no seed.
// - The Daily Run (option "daily", mod_daily.inc): a second note, "Y TO DAILY RUN", starts the day's run - the same for
//   everyone, from the date - with the day's seed; its record goes on a note of the Stats sheet.
//
// How a seed makes a run (NOTES.md "v1.8: Flash Seed"): the game draws every random number from Flash's one generator
// (core.cpp avmRandom). The mod sets that generator from the seed at the moments that decide a run: when it starts
// (newstart(true), its starting items), when each floor is made (darky(120), the first thing the game does then:
// the floor's rooms, what is in them, its curse) and when a room is first entered (_root.lev written: what it
// gives). In between, the run draws numbers as always, so what happens inside a room (enemies, drops) is the game's
// usual chance; the floors and what each room holds are the seed's.
#include "mods.h"
#include "mod_hook.h"
#include "core.h"
#include "display.h"
#include "platform.h"
#include "swfdata.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace fl {
bool recompInGameplay(bool* inGame);
extern bool g_saveLocked;
extern bool g_rootGuardKeep;   // (core.cpp: other mods leave _root's write guard on)
extern bool (*g_modMouseHook2)(double x, double y, int type);   // display.cpp: a second mod's clickable things
extern bool (*g_modHandHook2)(double x, double y);              // menuui.cpp: the hand cursor over them
bool clabRunActive();   // mod_challengelab.cpp
bool clabDaily();
std::string clabName();
void clabStartDaily(const std::string& kv);
bool continuumHasSave();   // mod_continuum.cpp
extern void (*g_runStartHook)();   // mods.cpp: newstart(true)

namespace {
Value V(const Value& o, const char* k) { return o.isObj() ? getMemK(o, intern(k)) : VUNDEF; }
void S(const Value& o, const char* k, const Value& v) { if (o.isObj()) setMemK(o, intern(k), v); }
double num(const Value& v, double def = 0) { double d = toNum(v); return std::isfinite(d) ? d : def; }
Value root() { return Value((Object*)vm.root); }
std::string game() { return g_game ? g_game->tag : "wotl"; }
bool seedLog() { static int on = -1; if (on < 0) on = getenv("ISAAC_SEEDLOG") != nullptr; return on; }

// ============================================================ seeds
const int kLen = 8;
const char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";   // (the wheel's order: down goes this way)
bool seedChar(char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
std::string shown(const std::string& s) { return s.size() == kLen ? s.substr(0, 4) + " " + s.substr(4) : s; }   // "ABCD EFGH"
uint64_t mix64(uint64_t x) {   // (splitmix64's finaliser)
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
std::string randomSeed() {   // a new random seed (from the clock, not from the game's generator: the run is unchanged)
    static uint64_t n = 0;
    uint64_t h = mix64((uint64_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (++n * 0x51ED27ull));
    std::string s;
    for (int i = 0; i < kLen; i++) { s += kChars[h % 36]; h = mix64(h + i); }
    return s;
}
// the generator set from the seed and a salt (what is being decided)
void reseed(const std::string& seed, uint64_t salt, const char* what) {
    uint64_t h = 1469598103934665603ull;
    for (char c : seed) h = (h ^ (uint8_t)c) * 1099511628211ull;
    h = mix64(h ^ mix64(salt));
    uint32_t u = (uint32_t)(h ^ (h >> 32)); if (!u) u = 1;
    uint32_t st; uint64_t calls; rngSave(&st, &calls); rngRestore(u, calls);
    if (seedLog()) logf("[seed] %s: reseeded (salt %llx) at rng call %llu\n", what, (unsigned long long)salt, (unsigned long long)calls);
}

// ============================================================ the run
std::string s_armed;          // the seed chosen at the character select ("" none: random runs)
std::string s_seed;           // the run's seed ("" none: no run, or a challenge)
bool s_fixed = false;         // ... chosen (a run apart)
bool s_wasInGame = false;
int s_floorGen = 0;           // floors made in this run
uint32_t s_floorTick = ~0u;   // the tick a floor was made in (its writes of _root.lev are the making's)
double s_floorSalt = 0;
uint32_t s_startTick = ~0u;   // (the tick a run started in)
std::set<double> s_visited;   // rooms entered on this floor (their first entry is the seed's)

// ---- a run apart (a chosen seed): as Challenge Lab's - the save copied at the start, put back at the end
Object* s_snap = nullptr; bool s_apart = false; bool s_lockBefore = false;
Object* s_lk = nullptr; Object* s_ulk = nullptr;
Value deepCopy(const Value& v, std::unordered_map<Object*, Object*>& seen) {
    if (!v.isObj()) return v;
    Object* o = v.o;
    auto it = seen.find(o); if (it != seen.end()) return Value(it->second);
    if (o->kind == OK_ARRAY) {
        Array* src = (Array*)o; Array* a = gcNew<Array>(); seen[o] = a;
        a->el.reserve(src->el.size());
        for (const Value& e : src->el) a->el.push_back(deepCopy(e, seen));
        a->ord = src->ord; a->customOrd = src->customOrd;
        for (auto& p : o->props.v) a->props.set(p.k, deepCopy(p.v, seen), p.flags);
        return Value((Object*)a);
    }
    if (o->kind == OK_PLAIN) {
        Object* c = gcNew<Object>(o->proto); seen[o] = c;
        for (auto& p : o->props.v) c->props.set(p.k, deepCopy(p.v, seen), p.flags);
        return Value(c);
    }
    return v;
}
void beginApart() {
    Value R = root(), data = V(V(R, "so"), "data");
    if (!s_apart) {
        if (!data.isObj()) return;
        std::unordered_map<Object*, Object*> seen;
        Value cp = deepCopy(data, seen);
        s_snap = cp.isObj() ? cp.o : nullptr;
        s_apart = true; s_lockBefore = g_saveLocked;
        logf("flashseed: a run with a chosen seed: nothing it does is kept\n");
    }
    g_saveLocked = true;
    Value lk = V(R, "locker"), ul = V(R, "ulocker");
    s_lk = lk.isObj() ? lk.o : nullptr; s_ulk = ul.isObj() ? ul.o : nullptr;
    if (s_lk) s_lk->guarded = 1;
    if (s_ulk) s_ulk->guarded = 1;
}
void endApart() {
    if (!s_apart) return;
    s_apart = false;
    Value R = root(), so = V(R, "so");
    if (s_snap && so.isObj()) {
        std::unordered_map<Object*, Object*> seen;
        Value data = deepCopy(Value(s_snap), seen);
        S(so, "data", data);
        // (_root's own names for the same arrays, as the game sets them when the save is read)
        const char* pairs[][2] = {{"locker", "lock"}, {"lockor", "lockor"}, {"ulocker", "ulock"}, {"colss", "cols"}, {"bossk", "boss"}, {"lcomp", "lcomp"}, {"minwin", "mwin"}};
        for (auto& p : pairs) { Value v = V(data, p[1]); if (v.isObj()) S(R, p[0], v); }
    }
    s_snap = nullptr;
    if (s_lk) s_lk->guarded = 0;
    if (s_ulk) s_ulk->guarded = 0;
    s_lk = s_ulk = nullptr;
    g_saveLocked = s_lockBefore || genesisActive();
    logf("flashseed: the run with a chosen seed is over: the save is as it was\n");
}

const std::string kSep2 = "\x1f";   // (Challenge Lab's key=value pairs)
#include "mod_daily.inc"
// a challenge (no seed): the game's, Challenge Lab's - not the Daily Run, which has the day's
bool challengeNow() { return !clabDaily() && (clabRunActive() || num(V(root(), "chala")) != 0); }
void runStarts() {
    s_floorGen = 0; s_floorTick = ~0u; s_visited.clear();
    if (challengeNow()) { s_seed.clear(); s_fixed = false; endApart(); if (seedLog()) logf("[seed] a challenge: no seed\n"); return; }
    bool daily = clabDaily();
    s_fixed = !s_armed.empty() && !daily;   // (the Daily Run is a run apart already: Challenge Lab's)
    s_seed = daily ? dailySeedOf(dateOfName(clabName())) : s_fixed ? s_armed : randomSeed();
    logf("flashseed: a run with seed %s%s\n", shown(s_seed).c_str(), s_fixed ? " (chosen)" : "");
    if (s_fixed) beginApart(); else endApart();
    // what the game remembers from the run before and the first floor's making reads, as in a game's first run: the
    // last boss (a floor's boss is drawn again while it is the same one) and whether the player had all his health
    // (a sacrifice room is likelier then)
    S(root(), "bosss", VUNDEF); S(root(), "fullhp", VUNDEF);
    reseed(s_seed, 0x5354415254ull, "run start");
}
// newstats (the starting items, the item pools...): on a run's first floor the game calls it after darky(120) (from
// the menu) or from newstart (Retry, R held): set from the seed as the run starts, and the floor's numbers again after
// it, so the floor is made the same way both times
GameHook g_wNewstats{"newstats"};
Value wNewstats(Act& ac, Value t, int argc, Value* argv) {
    if (s_seed.empty()) return callGameOrig(g_wNewstats, ac, t, argc, argv);
    if (clabDaily()) {   // (the Daily Run starting again - Retry, R held -: its collection empty again, as Challenge Lab
                         //  makes it, so each attempt meets the same items)
        Array* cs = gcNew<Array>(); for (int i = 0; i < 260; i++) cs->el.push_back(VUNDEF);
        S(root(), "colss", Value((Object*)cs));
    }
    reseed(s_seed, 0x5354415254ull, "newstats");
    Value r = callGameOrig(g_wNewstats, ac, t, argc, argv);
    Value R = root();
    s_floorSalt = num(V(R, "chaps")) * 16;   // (not altchap: when a floor is made it can still be the floor before's)
    reseed(s_seed, 0x464c4f4f52000000ull + (uint64_t)s_floorSalt, "floor (after newstats)");
    return r;
}
void runStartOnce() { if (s_startTick != g_player.tick) { s_startTick = g_player.tick; runStarts(); } }
// darky(150): a run starts (newstats: the menu's start, Retry after dying, R held); darky(120): a floor is being made (the game may call it more than once while it does: once per tick counts)
GameHook g_wDarky{"darky"};
Value wDarky(Act& ac, Value t, int argc, Value* argv) {
    if (seedLog() && argc > 0 && num(argv[0]) >= 100) logf("[seed] darky(%g) tick %u chaps %g\n", num(argv[0]), g_player.tick, num(V(root(), "chaps")));
    if (argc > 0 && num(argv[0]) == 150) runStartOnce();   // (newstats: a run starts from the menu)
    if (argc > 0 && num(argv[0]) == 120 && !s_seed.empty() && s_floorTick != g_player.tick) {
        if (challengeNow()) { s_seed.clear(); s_fixed = false; endApart(); }
        else {
            s_floorTick = g_player.tick; s_floorGen++; s_visited.clear();
            Value R = root();
            s_floorSalt = num(V(R, "chaps")) * 16;   // (not altchap: when a floor is made it can still be the floor before's)
            // (the floor's number, not how many were made before: the same floor whatever way led to it)
            reseed(s_seed, 0x464c4f4f52000000ull + (uint64_t)s_floorSalt, "floor");
        }
    }
    if (argc > 0 && num(argv[0]) == 120) { Value a = V(root(), "a"); if (a.isObj()) hookGameFn(g_wNewstats, a, wNewstats); }   // (just defined on the new _root.a)
    return callGameOrig(g_wDarky, ac, t, argc, argv);
}
// _root.lev written: a room is entered (it is made right after). Its first entry on this floor is the seed's.
WriteGuardFn s_prevGuard = nullptr; Str* kLev = nullptr;
bool seedGuard(Object* o, Str* k, Value& v) {
    if (s_apart && (o == s_lk || o == s_ulk) && truthy(v) && !truthy(getProp(o, k))) return false;   // (no unlock)
    if (o == (Object*)vm.root && k == kLev && !s_seed.empty() && g_player.tick != s_floorTick) {
        double lev = num(v, -1), was = num(getProp(o, k), -1);
        if (lev != was && lev >= 0 && !s_visited.count(lev)) {
            s_visited.insert(lev);
            reseed(s_seed, 0x524f4f4d00000000ull + (uint64_t)s_floorSalt * 4096 + (uint64_t)lev, "room");
        }
    }
    return s_prevGuard ? s_prevGuard(o, k, v) : true;
}

// ============================================================ input (from the main thread)
std::atomic<int> s_prompt{SEED_PROMPT_KEY};
std::atomic<bool> s_noteShown{false}, s_open{false}, s_dailyShown{false};
bool s_dailyOn = true;   // (the mod's option "daily")
std::mutex s_qm;
struct Cmd { int op; std::string text; };   // op: an SK_* key, -1 text, -2 replace, -3 open
std::vector<Cmd> s_queue;
void push(int op, const std::string& t = "") { std::lock_guard<std::mutex> l(s_qm); s_queue.push_back({op, t}); }

// ============================================================ drawing
const uint32_t kInk = 0xff878484u, kGreen = 0xff7da879u, kInkFaint = 0x58878484u, kRed = 0xffb2392du, kDim = 0x8c000000u;
Mat inverse(const Mat& m) {
    double det = m.a * m.d - m.b * m.c; Mat r;
    if (std::fabs(det) < 1e-12) return r;
    r.a = m.d / det; r.b = -m.b / det; r.c = -m.c / det; r.d = m.a / det;
    r.tx = -(r.a * m.tx + r.c * m.ty); r.ty = -(r.b * m.tx + r.d * m.ty);
    return r;
}
Mat mul(const Mat& p, const Mat& q) {   // p after q
    Mat r;
    r.a = p.a * q.a + p.c * q.b; r.b = p.b * q.a + p.d * q.b;
    r.c = p.a * q.c + p.c * q.d; r.d = p.b * q.c + p.d * q.d;
    r.tx = p.a * q.tx + p.c * q.ty + p.tx; r.ty = p.b * q.tx + p.d * q.ty + p.ty;
    return r;
}
double U() { return g_stageH / 1080.0; }   // (the numbers here are for the PC's 1440x1080 stage)
// a clip under `parent` whose own coordinates are the stage's (as the parent is now)
MovieClip* stageClip(MovieClip* parent, const char* name, int depth) {
    MovieClip* c = createEmptyMovieClip(parent, intern(name), depth - DEPTH_BIAS);   // (it adds the scripts' depth bias)
    if (!c) return nullptr;
    c->setMatrix(inverse(worldMatrix(parent))); c->scriptXform = true;
    return c;
}
// a copy of a paper (the game's own clip `charId`) filling the stage rectangle centred on (cx, cy), turned by deg
DisplayObject* paper(MovieClip* c, int& dp, uint16_t charId, double cx, double cy, double w, double h, double deg, const CX& tint) {
    DisplayObject* d = synthPut(c, charId, dp++, 0, 0);
    if (!d) return nullptr;
    d->scriptXform = true;
    // (its rectangle as placed with no matrix, in c's own units)
    Mat inv = inverse(worldMatrix(c));
    RectF sb = stageBounds(d), r;
    if (!sb.valid()) return d;
    {
        double xs[4] = {sb.x0, sb.x1, sb.x0, sb.x1}, ys[4] = {sb.y0, sb.y0, sb.y1, sb.y1};
        r.x0 = r.y0 = 1e18; r.x1 = r.y1 = -1e18;
        for (int i = 0; i < 4; i++) {
            double lx = inv.a * xs[i] + inv.c * ys[i] + inv.tx, ly = inv.b * xs[i] + inv.d * ys[i] + inv.ty;
            r.x0 = std::min(r.x0, lx); r.x1 = std::max(r.x1, lx); r.y0 = std::min(r.y0, ly); r.y1 = std::max(r.y1, ly);
        }
    }
    double sx = w / (r.x1 - r.x0), sy = h / (r.y1 - r.y0), ox = (r.x0 + r.x1) / 2, oy = (r.y0 + r.y1) / 2;
    double a = deg * M_PI / 180, ca = std::cos(a), sa = std::sin(a);
    Mat m; m.a = sx * ca; m.b = sx * sa; m.c = -sy * sa; m.d = sy * ca;
    m.tx = cx - (m.a * ox + m.c * oy); m.ty = cy - (m.b * ox + m.d * oy);
    d->setMatrix(m);
    d->cx = tint; d->scriptColor = true;
    return d;
}
// marker text centred on (cx, cy) (H: capitals' height); its rectangle
RectF textAt(MovieClip* c, int& dp, const std::string& t, double H, uint32_t ink, double cx, double cy, double rotDeg = 0) {
    float w = 0; uint16_t id = synthHandText(t, (float)H, ink, &w);
    DisplayObject* d = synthPut(c, id, dp++, cx - w / 2, cy - H / 2);
    if (d && rotDeg != 0) {
        double a = rotDeg * M_PI / 180; Mat m; m.a = std::cos(a); m.b = std::sin(a); m.c = -m.b; m.d = m.a;
        m.tx = cx - (m.a * w / 2 + m.c * H / 2); m.ty = cy - (m.b * w / 2 + m.d * H / 2);
        d->setMatrix(m); d->scriptXform = true;
    }
    return RectF{cx - w / 2, cy - H / 2, cx + w / 2, cy + H / 2};
}
// shapes drawn with the marker's strokes: a triangle (the wheel's arrows), the controllers' buttons
uint16_t shapeOf(const std::string& key, const std::function<void(ShapeDef*)>& make) {
    static std::map<std::string, uint16_t> cache;
    auto it = cache.find(key); if (it != cache.end()) return it->second;
    auto* sd = new ShapeDef(); sd->type = CH_SHAPE;
    make(sd);
    return cache[key] = synthAddChar(sd);
}
uint16_t arrowShape(bool up, double w, uint32_t ink) {
    char key[64]; snprintf(key, sizeof key, "arrow%d|%.1f|%08x", (int)up, w, ink);
    return shapeOf(key, [&](ShapeDef* sd) {
        float h = (float)(w * 0.62), hw = (float)w / 2, y0 = up ? h / 2 : -h / 2, y1 = -y0;
        Path p; p.verbs = {0, 1, 1, 1}; p.pts = {-hw, y0, hw, y0, 0, y1, -hw, y0};
        ShapeLayer L; FillStyle f; f.argb = ink; L.fills.push_back(f); L.fillPaths.push_back(p);
        LineStyle ls; ls.width = (float)w * 0.14f; ls.argb = ink; L.lines.push_back(ls); L.linePaths.push_back(p);
        sd->layers.push_back(L); sd->bounds = {-hw - ls.width, -h, hw + ls.width, h};
    });
}
// a controller's left face button, `size` across, centred on 0,0: PlayStation's square, else a round button with
// its letter (Xbox X, Nintendo Y); top: its top face button (PlayStation's triangle, Xbox Y, Nintendo X)
uint16_t buttonShape(int prompt, double size, uint32_t ink, bool top = false) {
    char key[64]; snprintf(key, sizeof key, "btn%d%d|%.1f|%08x", prompt, (int)top, size, ink);
    return shapeOf(key, [&](ShapeDef* sd) {
        float r = (float)size / 2, sw = (float)size * 0.11f;
        ShapeLayer L; LineStyle ls; ls.width = sw; ls.argb = ink; ls.noClose = false;
        Path p;
        auto circle = [&](float rad) {
            const int n = 16;
            for (int i = 0; i <= n; i++) {
                float a = (float)(i * 2 * M_PI / n), x = rad * std::cos(a), y = rad * std::sin(a);
                if (i == 0) { p.verbs.push_back(0); p.pts.insert(p.pts.end(), {x, y}); }
                else {
                    float am = (float)((i - 0.5) * 2 * M_PI / n), k = rad / std::cos((float)M_PI / n);
                    p.verbs.push_back(2); p.pts.insert(p.pts.end(), {k * std::cos(am), k * std::sin(am), x, y});
                }
            }
        };
        circle(r);
        float q = r * 0.42f;
        int glyph = prompt == SEED_PROMPT_PS ? 0 : prompt == SEED_PROMPT_XBOX ? 1 : 2;   // square, X, Y
        if (top) glyph = prompt == SEED_PROMPT_PS ? 3 : prompt == SEED_PROMPT_XBOX ? 2 : 1;   // triangle, Y, X
        if (glyph == 3) {   // the triangle
            p.verbs.insert(p.verbs.end(), {0, 1, 1, 1}); p.pts.insert(p.pts.end(), {0, -q * 1.1f, q * 1.05f, q * 0.75f, -q * 1.05f, q * 0.75f, 0, -q * 1.1f});
        } else if (glyph == 0) {   // the square
            p.verbs.insert(p.verbs.end(), {0, 1, 1, 1, 1}); p.pts.insert(p.pts.end(), {-q, -q, q, -q, q, q, -q, q, -q, -q});
        } else if (glyph == 1) {   // X
            p.verbs.insert(p.verbs.end(), {0, 1, 0, 1}); p.pts.insert(p.pts.end(), {-q, -q, q, q, q, -q, -q, q});
        } else {   // Y
            p.verbs.insert(p.verbs.end(), {0, 1, 1, 0, 1}); p.pts.insert(p.pts.end(), {-q, -q * 1.1f, 0, 0, q, -q * 1.1f, 0, 0, 0, q * 1.1f});
        }
        L.lines.push_back(ls); L.linePaths.push_back(p);
        sd->layers.push_back(L); sd->bounds = {-r - sw, -r - sw, r + sw, r + sw};
    });
}
const CX kYellow = [] { CX c; c.rm = 1.0f; c.gm = 0.97f; c.bm = 0.80f; return c; }();

// ============================================================ the note on the character select
MovieClip* g_note = nullptr; Object* g_noteBoard = nullptr; uint16_t s_paperId = 0; CX s_paperCx;   // (the Select! note's paper and its colour)
RectF s_noteRect, s_dailyRect; std::string s_noteKey;
DisplayObject* s_seedPaper = nullptr; DisplayObject* s_dailyPaper = nullptr;   // (g_note's two papers)
MovieClip* g_count = nullptr;   // (the countdown's digits, in g_note)
void removeNote() {
    if (g_note && !g_note->removed && g_note->parent) removeObject(g_note);
    g_note = nullptr; g_noteBoard = nullptr; s_noteKey.clear(); s_noteShown = false; s_dailyShown = false;
    s_seedPaper = s_dailyPaper = nullptr; g_count = nullptr;
}
// the Select! note's paper (as Marksman finds it: its centre in the board's coordinates is 1183.5, 839.8)
DisplayObject* selectPaper(MovieClip* board) {
    const double u = U();
    Mat bi = inverse(worldMatrix(board));
    DisplayObject* found = nullptr;
    for (DisplayObject* k : board->kids) {
        if (k->kind != OK_CLIP || !k->visible) continue;
        RectF r = stageBounds(k);
        if (!r.valid() || r.x1 - r.x0 < 300 * u) continue;
        double cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2;
        double lx = bi.a * cx + bi.c * cy + bi.tx, ly = bi.b * cx + bi.d * cy + bi.ty;
        if (std::fabs(lx - 1183.5) < 8 && std::fabs(ly - 839.8) < 8) found = k;   // (the last one: the paper over its shadow)
    }
    return found;
}
// "<button> TO ...": the key's letter, TAP, or the controller's button (top: its top face button), centred on cx
void promptLine(MovieClip* c, int& dp, int p, const char* key, const std::string& rest, double H, double cx, double ty, double rot, bool top, double maxW = 0, uint32_t kInk = 0xff878484u) {
    std::string word = p == SEED_PROMPT_TAP ? "TAP" : p == SEED_PROMPT_KEY ? key : "";
    float tw = 0; synthHandText(rest, (float)H, kInk, &tw);
    if (maxW > 0) {   // (smaller, to fit its note: "TAP TO DAILY RUN")
        float w0 = 0; if (!word.empty()) synthHandText(word, (float)H, kInk, &w0);
        double all = (word.empty() ? H * 1.3 : w0) + tw;
        if (all > maxW) { H *= maxW / all; synthHandText(rest, (float)H, kInk, &tw); }
    }
    double iconW = word.empty() ? H * 1.3 : 0;
    float ww = 0; if (!word.empty()) synthHandText(word, (float)H, kInk, &ww);
    double total = (word.empty() ? iconW : ww) + tw, x0 = cx - total / 2;
    double a = rot * M_PI / 180, dyk = std::sin(a);   // (the line follows the note's slant a little)
    if (word.empty()) synthPut(c, buttonShape(p, H * 1.3, kInk, top), dp++, x0 + iconW / 2, ty + (x0 + iconW / 2 - cx) * dyk);
    else synthPut(c, synthHandText(word, (float)H, kInk, nullptr), dp++, x0, ty - H / 2 + (x0 + ww / 2 - cx) * dyk);   // (each piece by its middle)
    synthPut(c, synthHandText(rest, (float)H, kInk, nullptr), dp++, x0 + (total - tw), ty - H / 2 + (x0 + total - tw / 2 - cx) * dyk);
}
// the time left until the next day's run (to midnight), hh:mm:ss
std::string untilTomorrow() {
    time_t t = time(nullptr); struct tm lt;
#ifdef _WIN32
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    int left = 86400 - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec);
    if (getenv("ISAAC_DAILY_DATE")) left = 86399;   // (tests: a day that doesn't end)
    left = std::max(0, std::min(86399, left));
    char b[16]; snprintf(b, sizeof b, "%02d:%02d:%02d", left / 3600, left / 60 % 60, left % 60);
    return b;
}
std::string s_countText; double s_countX = 0, s_countY = 0, s_countRot = 0;
// the countdown's digits: one shape per character, kept (a new shape for each second's text would pile up)
void drawCount() {
    if (!g_count || g_count->removed) return;
    std::string t = untilTomorrow();
    if (t == s_countText) return;
    s_countText = t;
    for (DisplayObject* d : std::vector<DisplayObject*>(g_count->kids)) removeObject(d);
    const double u = U(), H = 36 * u;
    float cw = 0; synthHandText("0", (float)H, kInk, &cw);
    double cell = cw * 1.08, colon = cw * 0.55, total = 0;
    for (char c : t) total += c == ':' ? colon : cell;
    double a = s_countRot * M_PI / 180, ca = std::cos(a), sa = std::sin(a), x = -total / 2;
    int dp = 1;
    for (char c : t) {
        double w = c == ':' ? colon : cell; float gw = 0;
        uint16_t id = synthHandText(std::string(1, c), (float)H, kInk, &gw);
        double lx = x + (w - gw) / 2, ly = -H / 2;   // (the glyph's top left, in the note's turned frame)
        if (DisplayObject* d = synthPut(g_count, id, dp++, 0, 0)) {
            Mat m; m.a = ca; m.b = sa; m.c = -sa; m.d = ca;
            m.tx = s_countX + lx * ca - ly * sa; m.ty = s_countY + lx * sa + ly * ca;
            d->setMatrix(m); d->scriptXform = true;
        }
        x += w;
    }
}
void drawNote() {
    bool played = s_dailyOn && s_rec.lastPlayed == dailyToday();
    std::string key = std::to_string(s_prompt.load()) + "|" + s_armed + "|" + std::to_string((int)s_dailyOn) + std::to_string((int)played);
    if (key == s_noteKey || !g_note) { if (played) drawCount(); return; }
    s_noteKey = key;
    for (DisplayObject* d : std::vector<DisplayObject*>(g_note->kids)) removeObject(d);
    s_seedPaper = s_dailyPaper = nullptr; g_count = nullptr; s_countText.clear();
    const double u = U();
    int dp = 1;
    // the Daily Run's: left of the sheet's pin, over the sheet's top left corner; green until the day's run is played
    if (s_dailyOn) {
        const double cx = 452 * u, cy = 150 * u, w = 360 * u, h = 110 * u, rot = 2.0;
        if (played) {   // above it, the time until the next day's run
            s_countX = 506 * u; s_countY = 70 * u; s_countRot = -3.0;
            paper(g_note, dp, s_paperId, s_countX, s_countY, 236 * u, 76 * u, s_countRot, s_paperCx);
            g_count = createEmptyMovieClip(g_note, intern("__count"), dp++ - DEPTH_BIAS);
            if (g_count) { g_count->setMatrix(Mat()); g_count->scriptXform = true; }
        }
        s_dailyPaper = paper(g_note, dp, s_paperId, cx, cy, w, h, rot, s_paperCx);
        promptLine(g_note, dp, s_prompt.load(), "Y", " TO DAILY RUN", 40 * u, cx, cy + 3 * u, rot, true, w - 44 * u, played ? kInk : kGreen);
    }
    // above "Who am I?": right of the character sheet's pin, over the sheet's top edge
    const double cx = 868 * u, cy = 150 * u, w = 330 * u, h = (s_armed.empty() ? 110 : 150) * u, rot = -2.5;
    s_seedPaper = paper(g_note, dp, s_paperId, cx, cy, w, h, rot, s_paperCx);   // (as the board's own notes)
    const double H = 40 * u, ty = cy - (s_armed.empty() ? 0 : 24 * u);
    promptLine(g_note, dp, s_prompt.load(), "E", " TO SEED", H, cx, ty, rot, false);
    if (!s_armed.empty()) textAt(g_note, dp, shown(s_armed), 34 * u, kRed, cx, cy + 32 * u, rot);
    if (played) drawCount();
}
void noteTick(bool menu) {
    Value b = V(V(root(), "men"), "men");
    if (!menu || !b.isObj() || b.o->kind != OK_CLIP) { if (g_note) removeNote(); return; }
    MovieClip* board = (MovieClip*)b.o;
    if (!g_note || g_note->removed || g_note->parent != board || g_noteBoard != board) {
        if (num(V(board, "pos")) != 3) { s_noteShown = false; return; }   // (built at the character select)
        DisplayObject* sel = selectPaper(board);
        if (!sel) return;
        removeNote();
        s_paperId = sel->charId; s_paperCx = sel->cx;
        int depth = 0;
        for (DisplayObject* k : board->kids) depth = std::max(depth, k->depth);   // (over everything on the board)
        g_note = stageClip(board, "__flashseed", depth + 20);
        if (!g_note) return;
        // (its coordinates: the stage's when the board rests at the character select, the Select! paper centred at
        // 1138.9, 925.3 - the board slides from sheet to sheet, and may be on its way now)
        RectF sr = stageBounds(sel);
        Mat t; t.tx = (sr.x0 + sr.x1) / 2 - 1138.85 * U(); t.ty = (sr.y0 + sr.y1) / 2 - 925.25 * U();
        g_note->setMatrix(mul(inverse(worldMatrix(board)), t));
        g_noteBoard = board;
    }
    drawNote();
    // shown: the board at the character select (it slides away to the other sheets)
    bool atSelect = num(V(board, "pos")) == 3;
    RectF r = stageBounds(g_note);
    s_noteRect = s_seedPaper ? stageBounds(s_seedPaper) : r;
    s_dailyRect = s_dailyPaper ? stageBounds(s_dailyPaper) : RectF();
    bool on = atSelect && r.valid() && r.x0 > -50 && r.x1 < g_stageW + 50;
    s_noteShown = on;
    s_dailyShown = on && s_dailyPaper && s_dailyRect.valid() && !s_open.load();
}

// ============================================================ the Daily Run's record on the Stats sheet
// The main menu's board slides from sheet to sheet; at the Stats sheet (pos 1) it rests at 1098.8, 168.55 to the left
// and up: the note is drawn in the stage's coordinates of that moment, on the board, so it slides in with it.
MovieClip* g_stats = nullptr; Object* g_statsBoard = nullptr; std::string s_statsKey;
void removeStats() { if (g_stats && !g_stats->removed && g_stats->parent) removeObject(g_stats); g_stats = nullptr; g_statsBoard = nullptr; s_statsKey.clear(); }
void statsTick(bool menu) {
    Value b = V(V(root(), "men"), "men");
    if (!menu || !s_dailyOn || !b.isObj() || b.o->kind != OK_CLIP) { if (g_stats) removeStats(); return; }
    MovieClip* board = (MovieClip*)b.o;
    if (!g_stats || g_stats->removed || g_stats->parent != board || g_statsBoard != board) {
        if (num(V(board, "pos")) != 1 || !board->parent) return;   // (made when the board heads for the Stats sheet)
        DisplayObject* sel = selectPaper(board);   // (the board's notes' paper: the Select! one)
        if (!sel) return;
        removeStats();
        s_paperId = sel->charId; s_paperCx = sel->cx;
        int depth = 0;
        for (DisplayObject* k : board->kids) depth = std::max(depth, k->depth);
        g_stats = createEmptyMovieClip(board, intern("__dailystats"), depth + 21 - DEPTH_BIAS);
        if (!g_stats) return;
        Mat rest = board->m; rest.tx = -1098.8; rest.ty = -168.55;   // (the board at rest at the Stats sheet)
        g_stats->setMatrix(inverse(mul(worldMatrix(board->parent), rest))); g_stats->scriptXform = true;
        g_statsBoard = board;
    }
    std::string key = std::to_string(s_rec.wins) + "|" + std::to_string(s_rec.streak) + "|" + std::to_string(s_rec.maxStreak);
    if (key == s_statsKey) return;
    s_statsKey = key;
    for (DisplayObject* d : std::vector<DisplayObject*>(g_stats->kids)) removeObject(d);
    const double u = U(), cx = 1176 * u, cy = 236 * u, rot = 3.0;
    int dp = 1;
    paper(g_stats, dp, s_paperId, cx, cy, 440 * u, 190 * u, rot, s_paperCx);
    const double sa = std::sin(rot * M_PI / 180);   // (each line a little along the slant)
    textAt(g_stats, dp, "DAILY WINS: " + std::to_string(s_rec.wins), 34 * u, kInk, cx - 48 * u * sa, cy - 48 * u, rot);
    textAt(g_stats, dp, "ACTUAL STREAK: " + std::to_string(s_rec.streak), 34 * u, kInk, cx, cy, rot);
    textAt(g_stats, dp, "MAX STREAK: " + std::to_string(s_rec.maxStreak), 34 * u, kInk, cx + 48 * u * sa, cy + 48 * u, rot);
}

// ============================================================ the seed note (choosing a seed)
MovieClip* g_ui = nullptr; std::string s_uiKey;
char s_slot[kLen]; int s_cursor = 0;
struct Hit { int what; RectF r; };   // what: 0..7 arrow up, 10..17 arrow down, 20..27 slot, 30 OK, 31 BACK, 32 CLEAR
std::vector<Hit> s_hits; int s_pressed = -1;
bool complete() { for (char c : s_slot) if (!c) return false; return true; }
bool empty() { for (char c : s_slot) if (c) return false; return true; }
void openUi() {
    memset(s_slot, 0, sizeof s_slot);
    for (int i = 0; i < (int)s_armed.size() && i < kLen; i++) s_slot[i] = s_armed[i];
    s_cursor = 0;
    s_open = true; s_uiKey.clear(); s_pressed = -1;
    if (seedLog()) logf("[seed] the seed note opened\n");
}
void closeUi() {
    if (g_ui && !g_ui->removed && g_ui->parent) removeObject(g_ui);
    g_ui = nullptr; s_hits.clear(); s_open = false; s_uiKey.clear();
}
void roll(int i, int dir) {   // dir +1: down (A..Z, 0..9), -1: up
    if (i < 0 || i >= kLen) return;
    const char* p = s_slot[i] ? strchr(kChars, s_slot[i]) : nullptr;
    int n = p ? (int)(p - kChars) : (dir > 0 ? -1 : 36);
    n = ((n + dir) % 36 + 36) % 36;
    s_slot[i] = kChars[n];
}
void confirm() {
    if (!complete() && !empty()) return;
    s_armed = empty() ? "" : std::string(s_slot, kLen);
    logf("flashseed: %s\n", s_armed.empty() ? "random seeds" : ("seed " + shown(s_armed) + " chosen").c_str());
    closeUi();
}
void typed(const std::string& t) {
    for (char c : t) {
        c = (char)toupper((unsigned char)c);
        if (!seedChar(c)) continue;
        s_slot[s_cursor] = c;
        if (s_cursor < kLen - 1) s_cursor++;
    }
}
void key(int k) {
    switch (k) {
        case SK_LEFT: s_cursor = std::max(0, s_cursor - 1); break;
        case SK_RIGHT: s_cursor = std::min(kLen - 1, s_cursor + 1); break;
        case SK_UP: roll(s_cursor, -1); break;
        case SK_DOWN: roll(s_cursor, +1); break;
        case SK_BACKSPACE:
            if (s_slot[s_cursor] && (s_cursor == kLen - 1 || !s_slot[s_cursor + 1])) s_slot[s_cursor] = 0;
            else if (s_cursor > 0) { s_cursor--; s_slot[s_cursor] = 0; }
            break;
        case SK_DELETE: s_slot[s_cursor] = 0; break;
        case SK_CLEAR: memset(s_slot, 0, sizeof s_slot); s_cursor = 0; break;
        case SK_CONFIRM: confirm(); break;
        case SK_CANCEL: closeUi(); break;
    }
}
void drawUi() {
    int p = s_prompt.load();
    bool wheel = p != SEED_PROMPT_KEY, cursor = p != SEED_PROMPT_TAP;
    std::string key = std::string(s_slot, kLen) + "|" + std::to_string(s_cursor) + "|" + std::to_string(p);
    if (g_ui && key == s_uiKey) return;
    if (!g_ui || g_ui->removed) {
        g_ui = stageClip(vm.root, "__flashseedui", 1048200);
        if (!g_ui) return;
    }
    s_uiKey = key;
    for (DisplayObject* d : std::vector<DisplayObject*>(g_ui->kids)) removeObject(d);
    s_hits.clear();
    const double u = U(), cx = g_stageW / 2.0, cy = g_stageH / 2.0;
    int dp = 1;
    if (DisplayObject* d = synthPut(g_ui, synthRect(100, 100, kDim), dp++, 0, 0)) {   // (the board darker behind)
        Mat m; m.a = g_stageW / 100.0; m.d = g_stageH / 100.0; d->setMatrix(m); d->scriptXform = true;
    }
    paper(g_ui, dp, s_paperId, cx, cy, 860 * u, 560 * u, -1.0, s_paperCx);
    textAt(g_ui, dp, "SEED", 58 * u, kInk, cx, cy - 200 * u);
    const double H = 84 * u, pitch = 80 * u, gap = 44 * u;
    const double x0 = cx - (kLen * pitch + gap) / 2 + pitch / 2;
    for (int i = 0; i < kLen; i++) {
        double x = x0 + i * pitch + (i >= 4 ? gap : 0), y = cy - 10 * u;
        if (s_slot[i]) textAt(g_ui, dp, std::string(1, s_slot[i]), H, kInk, x, y);
        else textAt(g_ui, dp, "-", H * 0.6, kInkFaint, x, y);
        RectF slot{x - pitch / 2, y - H * 0.7, x + pitch / 2, y + H * 0.7};
        s_hits.push_back({20 + i, slot});
        if (cursor && i == s_cursor)   // (the underline under the character being written)
            if (DisplayObject* d = synthPut(g_ui, synthRect(100, 100, kInk), dp++, x - 28 * u, y + H * 0.62)) { Mat m; m.a = 0.56 * u; m.d = 0.07 * u; m.tx = x - 28 * u; m.ty = y + H * 0.62; d->setMatrix(m); d->scriptXform = true; }
        if (wheel) {
            double ay = y - H * 0.5 - 52 * u, by = y + H * 0.5 + 52 * u;
            synthPut(g_ui, arrowShape(true, 40 * u, kInk), dp++, x, ay);
            synthPut(g_ui, arrowShape(false, 40 * u, kInk), dp++, x, by);
            s_hits.push_back({i, RectF{x - pitch / 2, ay - 38 * u, x + pitch / 2, ay + 30 * u}});
            s_hits.push_back({10 + i, RectF{x - pitch / 2, by - 30 * u, x + pitch / 2, by + 38 * u}});
        }
    }
    const double by = cy + 205 * u, BH = 44 * u;
    bool ok = complete() || empty();
    s_hits.push_back({31, textAt(g_ui, dp, "BACK", BH, kInk, cx - 270 * u, by)});
    s_hits.push_back({32, textAt(g_ui, dp, "CLEAR", BH * 0.8, kInk, cx, by)});
    s_hits.push_back({30, textAt(g_ui, dp, "OK", BH, ok ? kInk : kInkFaint, cx + 270 * u, by)});
    if (p != SEED_PROMPT_KEY && p != SEED_PROMPT_TAP)   // (a controller: which button clears - Nintendo's X, the others' left one)
        synthPut(g_ui, buttonShape(p == SEED_PROMPT_NINTENDO ? SEED_PROMPT_XBOX : p, 34 * u, kInkFaint), dp++, cx, by + 44 * u);
}
int hitAt(double x, double y) {
    const double pad = 6 * U();
    for (auto& h : s_hits) if (x >= h.r.x0 - pad && x <= h.r.x1 + pad && y >= h.r.y0 - pad && y <= h.r.y1 + pad) return h.what;
    return -1;
}
void clickUi(int w) {
    if (w >= 0 && w < 8) { s_cursor = w; roll(w, -1); }
    else if (w >= 10 && w < 18) { s_cursor = w - 10; roll(w - 10, +1); }
    else if (w >= 20 && w < 28) s_cursor = w - 20;
    else if (w == 30) key(SK_CONFIRM);
    else if (w == 31) key(SK_CANCEL);
    else if (w == 32) key(SK_CLEAR);
}
bool noteHit(double x, double y) {
    const RectF& r = s_noteRect;
    return s_noteShown && r.valid() && x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1;
}
bool dailyHit(double x, double y) {
    const RectF& r = s_dailyRect;
    return s_dailyShown && r.valid() && x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1;
}
bool s_dailyPressed = false;
bool onMouse(double x, double y, int type) {   // (display.cpp, logic thread)
    if (!modActive("flashseed") || type == 0) return false;
    if (s_open) {   // (the seed note takes every click)
        int w = hitAt(x, y);
        if (type == 1) s_pressed = w;
        else { if (w >= 0 && w == s_pressed) clickUi(w); s_pressed = -1; }
        return true;
    }
    if (dailyHit(x, y)) {   // (pressed and released on it: the day's run)
        if (type == 1) s_dailyPressed = true;
        else if (s_dailyPressed) { s_dailyPressed = false; s_dailyShown = false; startDaily(); }
        return true;
    }
    if (type == 2) s_dailyPressed = false;
    if (noteHit(x, y)) { if (type == 2) openUi(); return true; }
    return false;
}
bool onHand(double x, double y) {
    if (!modActive("flashseed")) return false;
    if (s_open) return hitAt(x, y) >= 0;
    return noteHit(x, y) || dailyHit(x, y);
}

// ============================================================ the seed on the pause screen
MovieClip* g_pause = nullptr; std::string s_pauseKey;
void removePause() { if (g_pause && !g_pause->removed && g_pause->parent) removeObject(g_pause); g_pause = nullptr; s_pauseKey.clear(); }
void pauseTick(bool inGame) {
    Value ps = V(V(root(), "hud"), "paus");
    if (!inGame || s_seed.empty() || !ps.isObj() || ps.o->kind != OK_CLIP) { removePause(); return; }
    MovieClip* sheet = (MovieClip*)ps.o;
    if (sheet->cur != 2) { if (g_pause) g_pause->visible = false; return; }   // (the pause screen's own page only)
    if (g_pause && (g_pause->removed || g_pause->parent != sheet)) { g_pause = nullptr; s_pauseKey.clear(); }
    std::string key = s_seed + (s_fixed ? "!" : "");
    if (!g_pause || key != s_pauseKey) {
        // the pause screen's paper: its biggest child that isn't the whole screen
        const double u = U();
        DisplayObject* pap = nullptr;
        for (DisplayObject* k : sheet->kids) {
            if (k->kind != OK_CLIP || !k->visible) continue;
            RectF r = stageBounds(k);
            double w = r.x1 - r.x0;
            if (r.valid() && w > 0.5 * g_stageW && w < 0.85 * g_stageW) pap = k;
        }
        if (!pap) return;
        removePause();
        g_pause = stageClip(sheet, "__flashseed", DEPTH_BIAS + 9100);
        if (!g_pause) return;
        s_pauseKey = key;
        RectF pr = stageBounds(pap);
        // over the paper's bottom left corner, below "Exit to main menu"
        double cx = pr.x0 + 300 * u, cy = pr.y1 - 50 * u;
        int dp = 1;
        paper(g_pause, dp, pap->charId, cx, cy, 300 * u, 92 * u, 2.5, kYellow);
        textAt(g_pause, dp, shown(s_seed), 40 * u, s_fixed ? kRed : kInk, cx, cy, 2.5);
    }
    g_pause->visible = true;
}
}  // namespace

// ---- the main thread
bool dailyNoteShown() { return s_dailyShown.load() && !s_open.load(); }
void dailyStart() { push(-4); }
void seedSetPrompt(int p) { s_prompt = p; }
bool seedNoteShown() { return s_noteShown.load() && !s_open.load(); }
bool seedEntryOpen() { return s_open.load(); }
void seedOpen() { s_open = true; push(-3); }
void seedKey(int k) { push(k); }
void seedText(const std::string& t) { push(-1, t); }
void seedReplace(const std::string& t) { push(-2, t); }
void seedNav(int nav) {   // the menus' directions / confirm / back (menuui.h NAV_*)
    static const int map[] = {SK_UP, SK_DOWN, SK_LEFT, SK_RIGHT, SK_CONFIRM, SK_CANCEL};
    if (seedLog()) logf("[seed] nav %d\n", nav);
    if (nav >= 0 && nav < 6) push(map[nav]);
}
std::string seedCurrent() { return s_seed; }
void seedResume(const std::string& seed) {   // (a random seed's run: a chosen seed's is never saved)
    s_seed.clear();
    for (char c : seed) if (seedChar(c)) s_seed += c;
    if (s_seed.size() != kLen) s_seed.clear();
    s_fixed = false; endApart(); s_visited.clear();
    Value R = root();
    s_floorSalt = num(V(R, "chaps")) * 16;   // (not altchap: when a floor is made it can still be the floor before's)
    logf("flashseed: a saved run is back%s%s\n", s_seed.empty() ? " (no seed)" : ", seed ", shown(s_seed).c_str());
}
bool seedRunApart() { return s_apart; }

void flashseedDebug(const std::string& cmd) {   // tests: "eval seed ..."
    if (cmd == "state") {
        logf("[seed] armed '%s' run '%s' fixed %d apart %d note %d open %d prompt %d floors %d visited %zu slots '%.*s' cursor %d\n", s_armed.c_str(), s_seed.c_str(), (int)s_fixed, (int)s_apart,
             (int)s_noteShown.load(), (int)s_open.load(), s_prompt.load(), s_floorGen, s_visited.size(), kLen, s_slot, s_cursor);
        { bool ig = false; recompInGameplay(&ig); Value b = V(V(root(), "men"), "men"); logf("[seed] inGame %d board %d pos %g note %p paper %d\n", (int)ig, (int)b.isObj(), num(V(b, "pos"), -1), (void*)g_note, s_paperId);
          if (b.isObj()) if (DisplayObject* sp = selectPaper((MovieClip*)b.o)) { RectF r = stageBounds(sp); logf("[seed] select paper %.1f,%.1f-%.1f,%.1f\n", r.x0, r.y0, r.x1, r.y1); } }
        if (s_noteRect.valid()) logf("[seed] note %.0f,%.0f-%.0f,%.0f\n", s_noteRect.x0, s_noteRect.y0, s_noteRect.x1, s_noteRect.y1);
        for (auto& h : s_hits) logf("[seed]   hit %d: %.0f,%.0f-%.0f,%.0f\n", h.what, h.r.x0, h.r.y0, h.r.x1, h.r.y1);
        return;
    }
    if (cmd.compare(0, 5, "dump ") == 0) {   // dump <var of _root>: its elements, flattened (to compare floors)
        std::string out; std::function<void(const Value&, int)> f = [&](const Value& v, int d) {
            if (v.isObj() && v.o->kind == OK_ARRAY && d < 3) { out += "["; for (auto& e : ((Array*)v.o)->el) { f(e, d + 1); out += ","; } out += "]"; }
            else if (v.isObj() && !v.o->isDisplay() && v.o->kind != OK_FUNCTION && d < 3) { out += "{"; for (auto& p : v.o->props.v) { out += p.k->s + ":"; f(p.v, d + 1); out += ","; } out += "}"; }
            else out += toStr(v)->s;
        };
        f(V(root(), cmd.substr(5).c_str()), 0);
        uint64_t h = 1469598103934665603ull; for (char c : out) h = (h ^ (uint8_t)c) * 1099511628211ull;
        logf("[seed] dump %s: %016llx (%zu) %.2000s\n", cmd.substr(5).c_str(), (unsigned long long)h, out.size(), out.c_str());
        return;
    }
    if (cmd.compare(0, 4, "set ") == 0) { s_armed = cmd.substr(4); s_noteKey.clear(); return; }   // set <seed> ("" random)
    if (cmd == "random") { s_armed.clear(); s_noteKey.clear(); return; }
    if (cmd == "open") { seedOpen(); return; }
    if (cmd == "daily") { dailyStart(); return; }
    if (cmd == "items") {   // the room's pedestals: their items (it)
        std::string out; Value a = V(root(), "a");
        if (a.isObj() && a.o->kind == OK_CLIP) for (DisplayObject* k : ((MovieClip*)a.o)->kids) { Value it = getMemK(Value((Object*)k), intern("it")); if (it.isNum() && it.n > 0) out += " " + std::to_string((int)it.n); }
        logf("[seed] items (lev %g):%s\n", num(V(root(), "lev")), out.c_str()); return;
    }
    if (cmd == "tomenu") {   // (tests) what the game's "exit" buttons do
        Value R = root(); S(R, "levz", VUNDEF); Value a = V(R, "a");
        Act ac{vm.globalScope, VUNDEF, vm.root, nullptr};
        if (a.isObj()) callMethodK(ac, a, intern("moveon"), 0, nullptr);
        S(R, "door", VUNDEF);
        Value m = Value(mkstr("menu")); callMethodK(ac, R, intern("gotoAndStop"), 1, &m); runActions(); return;
    }
    if (cmd == "dailynow") { startDaily(); return; }   // (tests: from any menu sheet)
    if (cmd.compare(0, 6, "plans ") == 0) {   // plans <yyyymmdd> <days>: the days' runs, from that date on
        int d0 = 0, n = 1; sscanf(cmd.c_str() + 6, "%d %d", &d0, &n);
        struct tm t = {}; t.tm_year = d0 / 10000 - 1900; t.tm_mon = d0 / 100 % 100 - 1; t.tm_mday = d0 % 100; t.tm_hour = 12;
        for (int i = 0; i < n; i++) {
            struct tm u = t; u.tm_mday += i; mktime(&u);
            int d = (u.tm_year + 1900) * 10000 + (u.tm_mon + 1) * 100 + u.tm_mday;
            DayPlan p = dailyPlan(d);
            std::string kv = p.kv; for (auto& c : kv) if (c == '\x1f') c = ' ';
            logf("[daily] %d %s %s | %s\n", d, p.seed.c_str(), p.theme.c_str(), kv.c_str());
        }
        return;
    }
    if (cmd == "record") { logf("[daily] wins %d max %d streak %d last %d active %d susp %d\n", s_rec.wins, s_rec.maxStreak, s_rec.streak, s_rec.lastWon, s_rec.active, s_rec.suspended); return; }
    if (cmd.compare(0, 5, "type ") == 0) { seedText(cmd.substr(5)); return; }
    if (cmd.compare(0, 4, "key ") == 0) { seedKey(atoi(cmd.c_str() + 4)); return; }
    if (cmd.compare(0, 7, "prompt ") == 0) { seedSetPrompt(atoi(cmd.c_str() + 7)); return; }
}

void flashseedTick(const ModInfo& m) {
    static bool init = false;
    { std::string d = m.opt("daily", "1"); s_dailyOn = !(d == "0" || d == "no" || d == "off" || d == "false"); }
    if (!s_recLoaded) recLoad();
    if (!init) {
        init = true;
        gcAddRoot((GcObj**)&g_note); gcAddRoot((GcObj**)&g_noteBoard); gcAddRoot((GcObj**)&g_ui); gcAddRoot((GcObj**)&g_pause);
        gcAddRoot((GcObj**)&g_stats); gcAddRoot((GcObj**)&g_statsBoard); gcAddRoot((GcObj**)&s_seedPaper); gcAddRoot((GcObj**)&s_dailyPaper); gcAddRoot((GcObj**)&g_count);
        gcAddRoot((GcObj**)&s_snap); gcAddRoot((GcObj**)&s_lk); gcAddRoot((GcObj**)&s_ulk);
        kLev = intern("lev");
        s_prevGuard = g_writeGuard; g_writeGuard = seedGuard;   // (once: the guards are a chain)
        g_modMouseHook2 = onMouse; g_modHandHook2 = onHand;
        g_runStartHook = runStartOnce;   // (newstart(true): Retry after dying, R held - darky(150) isn't called again then)
    }
    g_rootGuardKeep = true;
    vm.root->guarded = 1;
    Value R = root(), a = V(R, "a");
    hookGameFn(g_wDarky, R, wDarky);
    if (a.isObj()) hookGameFn(g_wNewstats, a, wNewstats);
    bool inGame = false;
    recompInGameplay(&inGame);
    bool menu = V(V(R, "men"), "men").isObj() && !inGame;
    // back to the menu from a run: the chosen seed is forgotten, and a run apart is over
    if (s_wasInGame && !inGame && menu) {
        if (!s_armed.empty()) logf("flashseed: back to the menu: the chosen seed is forgotten\n");
        s_armed.clear(); s_seed.clear(); s_fixed = false; endApart();
    }
    if (inGame) s_wasInGame = true; else if (menu) s_wasInGame = false;
    if (s_apart) beginApart();   // (the unlock arrays can be new ones: guarded again)
    // the commands of the main thread
    std::vector<Cmd> q; { std::lock_guard<std::mutex> l(s_qm); q.swap(s_queue); }
    for (const Cmd& c : q) {
        if (c.op == -4) { if (!g_ui && !s_open && menu && s_dailyShown) { s_dailyShown = false; startDaily(); } continue; }
        if (c.op == -3) { if (!g_ui && menu && g_note && s_noteShown) openUi(); else if (!g_ui) s_open = false; continue; }
        if (!g_ui && !s_open) continue;
        if (c.op == -1) typed(c.text);
        else if (c.op == -2) { memset(s_slot, 0, sizeof s_slot); s_cursor = 0; typed(c.text); }
        else key(c.op);
    }
    if (s_open && (!menu || !g_note)) closeUi();   // (the menu went on without it)
    noteTick(menu);
    statsTick(menu);
    if (s_open) drawUi(); else if (g_ui) closeUi();
    pauseTick(inGame);
    { bool play = recompInGameplay(nullptr); int frame = vm.root->kind == OK_CLIP ? ((MovieClip*)vm.root)->cur : 0; dailyRunTick(play, frame == 5); }
}
}  // namespace fl
