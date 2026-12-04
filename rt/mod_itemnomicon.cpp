// Itemnomicon (mods/Itemnomicon.mod): walk up to an item, a trinket or a card you can pick up or buy, and a card
// above it says what it is: its name (in the colour of the item's quality), what kind of thing it is (passive or active,
// and its quality), the stats it changes (green up, red down) and a short description of what it does.
//
// The stat changes were measured in the game itself (each item given alone to Isaac at the start of a run, in each of
// the three versions; the tears from the game's own tear formula, which matches those measurements), so they are the
// game's numbers and not a wiki's: mod_itemnomicon_data.inc. They are what the item adds to a character with
// nothing else: some items stack differently with others.
//
// Read-only: it looks at the room's pickups (_root.a.ball entries with s == 5) and draws inside _root.hud, like
// StatOn, so runs play exactly the same with it on.
#include "mods.h"
#include "mod_ui.h"
#include "core.h"
#include "display.h"
#include "snapshot.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace fl {
bool recompInGameplay(bool* inGame);

namespace {
#include "mod_itemnomicon_data.inc"

Value V(const Value& o, const char* k) { return o.isObj() ? getMemK(o, intern(k)) : VUNDEF; }
double num(const Value& v, double def = 0) { double d = toNum(v); return std::isfinite(d) ? d : def; }
const double kRoomTop = 77.5;

enum Kind { K_NONE, K_ITEM, K_TRINKET, K_CARD };
}  // namespace
// (The Gone's unlocks: its items 230-232 and card 120; false for anything else)
bool goneThingInfo(bool card, int id, std::string& name, std::string& desc, bool& active, int& quality);
int goneCollectionHover();
namespace {
struct Target { Kind kind = K_NONE; int id = 0; bool shop = false; double x = 0, y = 0; };

// what a pickup is (nothing if it isn't something Itemnomicon describes)
Target classify(const Value& b) {
    Target t;
    if (!b.isObj() || num(V(b, "s")) != 5 || truthy(V(b, "empty")) || truthy(V(b, "dones"))) return t;   // (dones: being picked up)
    Value d = V(b, "d");
    if (!d.isObj() || d.o->kind != OK_CLIP) return t;
    MovieClip* dc = (MovieClip*)d.o;
    if (dc->removed || !dc->visible) return t;
    int fr = dc->cur;
    int it = (int)num(V(b, "it")), col = (int)num(V(b, "col"));
    const std::string game = g_game ? g_game->tag : "wotl";
    int nItems = game == "og" ? 132 : 198;
    t.x = num(V(b, "xp")); t.y = num(V(b, "yp"));
    if ((fr == 10 || fr == 15) && it >= 1 && it <= nItems) { t.kind = K_ITEM; t.id = it; t.shop = fr == 15; return t; }
    { std::string n, d; bool ac; int q;   // (The Gone's items and card)
      if ((fr == 10 || fr == 15) && goneThingInfo(false, it, n, d, ac, q)) { t.kind = K_ITEM; t.id = it; t.shop = fr == 15; return t; }
      if ((fr == 7 || fr == 15) && goneThingInfo(true, col, n, d, ac, q)) { t.kind = K_CARD; t.id = col; t.shop = fr == 15; return t; } }
    if (fr == 7 || fr == 15) {
        t.shop = fr == 15;
        int nTr = game == "og" ? 0 : game == "eternal" ? 34 : 33;
        if (col >= 29 && col < 29 + nTr) { t.kind = K_TRINKET; t.id = col - 28; return t; }
        if ((col >= 7 && col <= 28) || (game != "og" && col >= 70 && col <= 74)) { t.kind = K_CARD; t.id = col; return t; }
    }
    t.kind = K_NONE;
    return t;
}

// Item quality (0-4), as Rebirth / Repentance rate the same items (the item numbers are the same there); 43 and 61
// are not real items in these games
const uint8_t kQuality[199] = {0,3,2,3,4,1,1,3,1,0,2,2,4,2,2,1,1,2,2,1,2,1,0,0,0,0,0,1,1,1,1,1,2,1,2,1,0,1,1,0,0,0,1,0,0,1,1,1,2,2,3,3,3,1,1,1,0,1,3,1,1,0,2,2,2,0,1,1,3,3,3,2,2,2,2,2,1,1,3,3,3,3,2,1,2,2,0,2,1,1,2,1,2,1,1,1,1,1,2,1,2,3,1,1,2,4,2,1,3,1,1,0,2,2,4,2,2,1,4,2,1,2,2,1,1,2,0,3,1,1,2,1,2,3,2,2,0,0,2,1,1,1,2,2,1,2,3,1,1,3,2,1,2,3,2,2,2,2,3,3,1,3,2,1,1,2,2,2,4,4,2,1,3,2,1,2,2,0,2,3,1,3,4,2,3,3,0,2,1,3,2,2,1,2,1,1,2,2,1};
// the name's colour: quality 0 grey, 1 white, 2 blue, 3 violet, 4 gold; trinkets pink, cards teal
uint32_t qualityColor(int q) { static const uint32_t c[5] = {0xffb4aea6u, 0xfff6f2eau, 0xff6fb4ffu, 0xffc890ffu, 0xffffc94au}; return c[std::max(0, std::min(4, q))]; }

struct Line { std::string text; uint32_t argb; float size; };
const uint32_t kUp = 0xff7be07bu, kDown = 0xffe86a5eu, kBody = 0xffd9d0c1u, kDim = 0xff9a9184u;
// accent per kind: items gold, active items blue, trinkets violet, cards teal
uint32_t accent(Kind k, bool active) { return k == K_TRINKET ? 0xffb68ee0u : k == K_CARD ? 0xff6ccfc0u : active ? 0xff7fb2f0u : 0xfff0c674u; }

MovieClip* g_clip = nullptr; MovieClip* g_card = nullptr; DisplayObject* g_ptr = nullptr;
std::string g_key; float g_fade = 0; double g_w = 0, g_h = 0;
Target g_shown; double g_playerX = 0, g_playerY = 0;

void removeAll() {
    if (g_clip && !g_clip->removed && g_clip->parent) removeObject(g_clip);
    g_clip = g_card = nullptr; g_ptr = nullptr; g_key.clear(); g_fade = 0;
}

// builds the card for t in g_card (at the origin; moved later)
void build(const Target& t) {
    modui::clear(g_card);
    const std::string game = g_game ? g_game->tag : "wotl";
    std::string name, tag, desc, stats; bool active = false;
    int quality = t.kind == K_ITEM && t.id >= 0 && t.id < 199 ? kQuality[t.id] : 0;
    bool gone = goneThingInfo(t.kind == K_CARD, t.id, name, desc, active, quality);
    if (gone) tag = t.kind == K_CARD ? "CARD" : active ? "ACTIVE ITEM" : "PASSIVE ITEM";
    else if (t.kind == K_ITEM) {
        const ItmItem& it = kItmItems[t.id];
        name = it.name; desc = it.desc;
        const char* s = game == "og" ? it.og : game == "eternal" ? it.eternal : it.wotl;
        stats = s ? s : "";
        active = it.charges >= 0;
        tag = active ? "ACTIVE ITEM" : "PASSIVE ITEM";   // (the line under the name: only the kind and the quality)
    } else if (t.kind == K_TRINKET) {
        const ItmTrinket& tr = kItmTrinkets[t.id - 1];
        name = tr.name; desc = tr.desc; stats = game == "eternal" ? tr.statsEternal : tr.stats; tag = "TRINKET";
    } else {
        for (const ItmCard& c : kItmCards) if (c.col == t.id) { name = c.name; desc = c.desc; }
        tag = t.id >= 70 ? "PLAYING CARD" : "TAROT CARD";
    }
    // the name: items in the colour of their quality, trinkets and cards in their accent colour
    uint32_t nameColor = t.kind == K_ITEM ? qualityColor(quality) : accent(t.kind, false);
    if (t.kind == K_ITEM && t.id != 43 && t.id != 61) tag += " - QUALITY " + std::to_string(quality);
    // lines
    const float kTitle = 12.5f, kTag = 7.5f, kStat = 10, kDesc = 9;
    std::vector<Line> statLines;
    size_t p = 0;
    while (p < stats.size()) {
        size_t e = stats.find('|', p); if (e == std::string::npos) e = stats.size();
        std::string s = stats.substr(p, e - p);
        if (s.size() > 1) statLines.push_back({s.substr(1), s[0] == '+' ? kUp : kDown, kStat});
        p = e + 1;
    }
    // width: the title and the stat lines on one line each, between 150 and 230
    const double pad = 7;
    double w = modui::textW(name, kTitle) + 2 * pad + 4;
    for (auto& l : statLines) w = std::max(w, (double)modui::textW(l.text, kStat) + 2 * pad + 12);
    w = std::max(150.0, std::min(230.0, std::ceil(w)));
    std::vector<std::string> descLines = modui::wrap(desc, (float)(w - 2 * pad), kDesc);
    double h = pad + 15 + 11 + 5 + (statLines.empty() ? 0 : statLines.size() * 12.5 + 4) + descLines.size() * 11.5 + pad - 2;
    int dp = 1;
    uint32_t acc = accent(t.kind, active);
    g_ptr = modui::rect(g_card, dp, 0, 0, 100, 100, 0xe6120e0cu);      // the notch pointing at the thing (placed every tick)
    modui::rect(g_card, dp, 0, 0, w, h, 0xe6120e0cu);                 // the card
    modui::rect(g_card, dp, 0, 0, w, 2, acc);                         // its accent edge
    modui::rect(g_card, dp, 0, h - 1, w, 1, 0x40ffffffu);
    double y = pad - 2;
    modui::text(g_card, dp, pad, y, (float)(w - 2 * pad), kTitle, nameColor, 0, name); y += 15;
    modui::text(g_card, dp, pad, y, (float)(w - 2 * pad), kTag, kDim, 0, tag, false); y += 11;
    modui::rect(g_card, dp, pad, y, w - 2 * pad, 1, 0x30ffffffu); y += 5;
    for (auto& l : statLines) {
        // a small arrow-like mark, then the text
        modui::rect(g_card, dp, pad, y + 4.5, 5, 5, l.argb);
        modui::text(g_card, dp, pad + 10, y, (float)(w - 2 * pad - 10), l.size, l.argb, 0, l.text);
        y += 12.5;
    }
    if (!statLines.empty()) y += 4;
    for (auto& d : descLines) { modui::text(g_card, dp, pad, y, (float)(w - 2 * pad), kDesc, kBody, 0, d); y += 11.5; }
    g_w = w; g_h = h;
}
}  // namespace

// ============================================================ the collection's note
// In the collection ("Stuff I found"), the item pointed at gets a sticky note under the large picture's paper, a copy
// of that paper written with the menus' marker: what the item does. Option collection = 0 turns it off.
namespace {
MovieClip* g_cn = nullptr; Object* g_cnSheet = nullptr; std::string g_cnKey;
Mat cnInverse(const Mat& m) {
    double det = m.a * m.d - m.b * m.c; Mat r;
    if (std::fabs(det) < 1e-12) return r;
    r.a = m.d / det; r.b = -m.b / det; r.c = -m.c / det; r.d = m.a / det;
    r.tx = -(r.a * m.tx + r.c * m.ty); r.ty = -(r.b * m.tx + r.d * m.ty);
    return r;
}
void cnRemove() {
    if (g_cn && !g_cn->removed && g_cn->parent) removeObject(g_cn);
    g_cn = nullptr; g_cnSheet = nullptr; g_cnKey.clear();
}
// the paper the large picture lies on: the smallest clip of the sheet around the picture
DisplayObject* cnPaper(MovieClip* sheet, DisplayObject* itt) {
    RectF ir = stageBounds(itt);   // (empty for the mods' items: their picture is drawn over it; its origin then)
    Mat im = worldMatrix(itt);
    const bool ok = ir.valid() && ir.x1 - ir.x0 > 4;
    const double u = g_stageH / 1080.0, cx = ok ? (ir.x0 + ir.x1) / 2 : im.tx, cy = ok ? (ir.y0 + ir.y1) / 2 : im.ty;
    DisplayObject* best = nullptr; double area = 1e18;
    for (DisplayObject* k : sheet->kids) {
        if (k == itt || k == g_cn || !k->visible || k->kind != OK_CLIP) continue;
        RectF r = stageBounds(k);
        if (!r.valid() || r.x0 > cx || r.x1 < cx || r.y0 > cy || r.y1 < cy) continue;
        double w = r.x1 - r.x0, h = r.y1 - r.y0;
        if (w < 150 * u || w > 520 * u || h < 150 * u || h > 520 * u) continue;
        bool hasItt = false; for (DisplayObject* q : ((MovieClip*)k)->kids) if (q == itt) hasItt = true;
        if (hasItt) continue;
        if (w * h < area * 1.15) { area = std::min(area, w * h); best = k; }   // (the last of a paper and its shadow: the paper)
    }
    if (getenv("ISAAC_ITMLOG")) { static DisplayObject* last = nullptr; if (best != last) { last = best; RectF r = best ? stageBounds(best) : RectF{}; logf("itemnomicon: collection paper %p char %d %.0f,%.0f-%.0f,%.0f (itt %.0f,%.0f-%.0f,%.0f)\n", (void*)best, best ? best->charId : -1, r.x0, r.y0, r.x1, r.y1, ir.x0, ir.y0, ir.x1, ir.y1); } }
    return best;
}
// the description in marker lines at most w wide
std::vector<std::string> cnWrap(const std::string& t, double w, float H) {
    std::vector<std::string> out; std::string line, word;
    auto width = [&](const std::string& s) { float x = 0; synthHandText(s, H, 0xff000000u, &x); return (double)x; };
    size_t p = 0;
    while (p <= t.size()) {
        size_t e = t.find(' ', p); if (e == std::string::npos) e = t.size();
        word = t.substr(p, e - p); p = e + 1;
        if (word.empty()) { if (e >= t.size()) break; continue; }
        std::string tryL = line.empty() ? word : line + " " + word;
        if (!line.empty() && width(tryL) > w) { out.push_back(line); line = word; } else line = tryL;
        if (e >= t.size()) break;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}
}  // namespace
// true while the collection note is handled (the rest of the tick has nothing to do then)
bool itemnomiconCollection(const ModInfo& m) {
    static bool rooted = false;
    if (!rooted) { rooted = true; gcAddRoot((GcObj**)&g_cn); gcAddRoot((GcObj**)&g_cnSheet); }
    Value root((Object*)vm.root);
    Value sheet = V(V(root, "men"), "men"), itt = V(sheet, "itt"), col = V(sheet, "col");
    if (getenv("ISAAC_ITMLOG")) { static int st = -1; int now = sheet.isObj() * 1 + itt.isObj() * 2 + col.isObj() * 4; if (now != st) { st = now; logf("itemnomicon: collection state %d\n", now); } }
    if (m.opt("collection", "1") == "0" || !sheet.isObj() || sheet.o->kind != OK_CLIP || !itt.isObj() || itt.o->kind != OK_CLIP) { if (g_cn) cnRemove(); return false; }   // (col: not in the original game)
    MovieClip* sh = (MovieClip*)sheet.o;
    // what is pointed at: one of the game's items (showoff: its number; 201 an empty slot) or a mod's
    const std::string game = g_game ? g_game->tag : "wotl";
    int nItems = game == "og" ? 132 : 198, id = 0;
    int mod = goneCollectionHover();
    std::string name, desc; bool active = false; int q = 0;
    if (mod > 0) { if (!goneThingInfo(false, mod, name, desc, active, q)) mod = 0; else id = mod; }
    else if (mod == 0) {
        int so = (int)num(V(root, "showoff"));
        if (so >= 1 && so <= nItems && so != 43 && so != 61 && ((MovieClip*)itt.o)->cur == so) { id = so; desc = kItmItems[so].desc; }
    }
    if (!g_cn || g_cn->removed || g_cn->parent != sh || g_cnSheet != (Object*)sh) {
        cnRemove();
        int depth = 0; for (DisplayObject* k : sh->kids) depth = std::max(depth, k->depth);
        g_cn = createEmptyMovieClip(sh, intern("__itmcollection"), depth + 20 - DEPTH_BIAS);
        if (!g_cn) return true;
        g_cnSheet = (Object*)sh;
    }
    if (getenv("ISAAC_ITMLOG")) { static int lid = -9; if (id != lid) { lid = id; logf("itemnomicon: collection id %d (mod %d, showoff %g, itt frame %d)\n", id, mod, num(V(root, "showoff")), ((MovieClip*)itt.o)->cur); } }
    DisplayObject* paperObj = id ? cnPaper(sh, (DisplayObject*)itt.o) : nullptr;
    if (!id || desc.empty() || !paperObj) { g_cn->visible = false; return true; }
    // stage coordinates in the clip (the sheet slides: every tick)
    g_cn->setMatrix(cnInverse(worldMatrix(sh))); g_cn->scriptXform = true;
    RectF pr = stageBounds(paperObj);
    const double u = g_stageH / 1080.0, pw = pr.x1 - pr.x0, ph = pr.y1 - pr.y0;
    // (right of the paper's left edge, under it; as far as the screen shows: WideSaac shows the sheet's sides)
    double right = g_stageW;
    if (modActive("widesaac")) { double asp = g_windowAspect.load(); if (asp * g_stageH > g_stageW) right = g_stageW / 2.0 + asp * g_stageH / 2; }
    const double x0 = pr.x0 + pw * 0.08, w = std::max(200 * u, std::min(pw * 1.12, right - 12 * u - x0)), y0 = pr.y1 + 18 * u, rot = 2.0;
    (void)ph;
    std::string key = std::to_string(id) + "|" + std::to_string((int)std::lround(w)) + "|" + std::to_string((int)std::lround(x0)) + "," + std::to_string((int)std::lround(y0));
    if (key != g_cnKey) {
        g_cnKey = key;
        for (DisplayObject* d : std::vector<DisplayObject*>(g_cn->kids)) removeObject(d);
        const uint32_t ink = 0xff878484u;
        float H = (float)(17 * u);
        std::vector<std::string> lines;
        for (;;) {   // (smaller writing for the long ones)
            lines = cnWrap(desc, w - 30 * u, H);
            if (lines.size() <= 8 || H < 12 * u) break;
            H *= 0.92f;
        }
        const double lh = H * 1.55, h = std::max(115 * u, lines.size() * lh + 30 * u);   // (a note, not a strip)
        // the paper: a copy of the large picture's, its own colour, stretched to the note, turned a little
        int dp = 1;
        {   // an opaque back, a little inside the paper (its torn edges stay the paper's)
            DisplayObject* b = modui::rect(g_cn, dp, 0, 0, 100, 100, 0xffe4dbc6u);
            if (b) {
                const double bw = w * 0.95, bh = h * 0.9, a = rot * M_PI / 180, ca = std::cos(a), sa = std::sin(a), cx = x0 + w / 2, cy = y0 + h / 2;
                Mat mm; mm.a = bw / 100 * ca; mm.b = bw / 100 * sa; mm.c = -bh / 100 * sa; mm.d = bh / 100 * ca;
                mm.tx = cx - (mm.a * 50 + mm.c * 50); mm.ty = cy - (mm.b * 50 + mm.d * 50);
                b->setMatrix(mm); b->scriptXform = true;
            }
        }
        for (int layer = 0; layer < 2; layer++) {   // (twice, as the game lays its papers: one is see-through)
        DisplayObject* d = synthPut(g_cn, paperObj->charId, dp++, 0, 0);
        if (d) {
            if (d->kind == OK_CLIP && paperObj->kind == OK_CLIP) gotoFrame((MovieClip*)d, ((MovieClip*)paperObj)->cur, true);
            RectF lb = stageBounds(d);   // (as placed: g_cn's coordinates are the stage's)
            if (lb.valid()) {
                double sx = w / (lb.x1 - lb.x0), sy = h / (lb.y1 - lb.y0), ox = (lb.x0 + lb.x1) / 2, oy = (lb.y0 + lb.y1) / 2;
                double a = rot * M_PI / 180, ca = std::cos(a), sa = std::sin(a), cx = x0 + w / 2, cy = y0 + h / 2;
                Mat mm; mm.a = sx * ca; mm.b = sx * sa; mm.c = -sy * sa; mm.d = sy * ca;
                mm.tx = cx - (mm.a * ox + mm.c * oy); mm.ty = cy - (mm.b * ox + mm.d * oy);
                d->setMatrix(mm); d->scriptXform = true;
            }
            d->cx = paperObj->cx; d->scriptColor = true;
        }
        }
        // the writing, following the paper's slant
        const double a = rot * M_PI / 180, cx = x0 + w / 2;
        double y = y0 + 15 * u + H * 0.2;
        for (const std::string& l : lines) {
            float lw = 0; uint16_t tid = synthHandText(l, H, ink, &lw);
            double lx = x0 + 16 * u;
            if (DisplayObject* t = synthPut(g_cn, tid, dp++, 0, 0)) {
                Mat mm; mm.a = std::cos(a); mm.b = std::sin(a); mm.c = -mm.b; mm.d = mm.a;
                mm.tx = lx; mm.ty = y + (lx - cx) * std::tan(a);
                t->setMatrix(mm); t->scriptXform = true;
            }
            y += lh;
        }
    }
    g_cn->visible = true;
    return true;
}

float itemnomiconShown() { return g_clip && g_clip->visible ? g_fade : 0.f; }

void itemnomiconTick(const ModInfo& m) {
    static bool rooted = false;
    if (!rooted) { rooted = true; gcAddRoot((GcObj**)&g_clip); gcAddRoot((GcObj**)&g_card); gcAddRoot((GcObj**)&g_ptr); }
    Value root((Object*)vm.root);
    Value a = V(root, "a"), hud = V(root, "hud");
    bool inGame = false, play = recompInGameplay(&inGame);
    if (!inGame) itemnomiconCollection(m); else if (g_cn) cnRemove();
    if (!inGame || !hud.isObj() || hud.o->kind != OK_CLIP || !a.isObj()) { if (g_clip) removeAll(); return; }
    if (!g_clip || g_clip->removed || g_clip->parent != (MovieClip*)hud.o) {
        removeAll();
        g_clip = createEmptyMovieClip((MovieClip*)hud.o, intern("__itemnomicon"), 1047950);
        if (!g_clip) return;
        g_card = createEmptyMovieClip(g_clip, intern("card"), 1);
        if (!g_card) { removeAll(); return; }
    }
    // the nearest thing within reach of the player
    Target best;
    Value player = V(a, "player"), balls = V(a, "ball");
    // range: in tiles (a tile is ~45 units of the 640-wide room), 0.5 to 4
    double range = std::max(0.5, std::min(4.0, atof(m.opt("range", "1").c_str()))) * 45 + 12;
    if (play && player.isObj() && balls.isObj() && balls.o->kind == OK_ARRAY && ((DisplayObject*)hud.o)->visible) {
        double px = num(V(player, "xp")), py = num(V(player, "yp")), bd = range * range;
        const bool trinkets = m.opt("trinkets", "1") != "0", cards = m.opt("cards", "1") != "0";
        g_playerX = px; g_playerY = py;
        for (const Value& b : ((Array*)balls.o)->el) {
            Target t = classify(b);
            if (t.kind == K_NONE || (t.kind == K_TRINKET && !trinkets) || (t.kind == K_CARD && !cards)) continue;
            double dx = t.x - px, dy = t.y - py, d2 = dx * dx + dy * dy;
            if (d2 < bd) { bd = d2; best = t; }
        }
    }
    char key[48]; snprintf(key, sizeof key, "%d:%d:%d", (int)best.kind, best.id, (int)best.shop);
    if (best.kind != K_NONE && g_key != key) {
        if (g_fade > 0.05f && !g_key.empty()) g_fade = 0;   // (another one: start over)
        g_key = key; build(best);
    }
    if (best.kind != K_NONE) { g_shown = best; g_fade = std::min(1.f, g_fade + 0.25f); }
    else g_fade = std::max(0.f, g_fade - 0.2f);
    g_clip->visible = g_fade > 0 && !g_key.empty();
    if (!g_clip->visible) return;
    double op = std::max(0.3, std::min(1.0, atof(m.opt("opacity", "100").c_str()) / 100));
    g_clip->cx.am = (float)(g_fade * op);
    // Over the thing (items float above their pedestal); under it if you stand above it, so it doesn't cover you;
    // beside it when neither fits. The notch points at the thing.
    const double ix = g_shown.x, iy = g_shown.y;
    double above = iy - (g_shown.kind == K_ITEM ? 58 : 28) - g_h, under = iy + 24;
    bool playerAbove = g_playerY < iy - 12;
    int side = 0;   // 0 above, 1 under, 2 beside
    if (playerAbove) side = under + g_h <= 478 ? 1 : 2;
    else if (above < kRoomTop + 4) side = under + g_h <= 478 ? 1 : 2;
    double x, top;
    if (side == 2) {
        bool left = g_playerX >= ix ? ix - 34 - g_w >= 6 : ix + 34 + g_w > 634;   // (the side away from you, if it fits)
        x = left ? ix - 34 - g_w : ix + 34;
        top = iy - 40 - g_h / 2;
    } else {
        x = ix - g_w / 2;
        top = side == 1 ? under : above;
    }
    x = std::max(6.0, std::min(634 - g_w, x));
    top = std::max(kRoomTop + 2, std::min(top, 478 - g_h));
    bool below = side == 1;
    double rise = (1 - g_fade) * 6;   // (it rises a little as it appears)
    g_card->m = Mat(); g_card->m.tx = std::round(x); g_card->m.ty = std::round(top + rise); g_card->scriptXform = true;
    if (g_ptr) g_ptr->visible = side != 2;
    if (g_ptr && side != 2) {   // a small diamond half out of the card's edge, toward the thing (a 100x100 square turned 45 degrees)
        const double k = 9 / 100.0 / std::sqrt(2.0), px = std::max(10.0, std::min(g_w - 10, g_shown.x - std::round(x)));
        Mat r; r.a = k; r.b = k; r.c = -k; r.d = k;
        r.tx = px; r.ty = (below ? 0 : g_h) - 100 * k;   // (the square's corner (0, 0) is the diamond's top; its middle on the edge)
        g_ptr->m = r; g_ptr->scriptXform = true;
    }
}
}  // namespace fl
