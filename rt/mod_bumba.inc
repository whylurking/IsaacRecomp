// Bumba (mods/Bumba.mod): a new character, a bum who shoots coins (included by mod_thegone.cpp, inside its anonymous
// namespace: he shares The Gone's ring places, unlock cards, items' pictures and collection). Wrath of the Lamb and
// Eternal Edition only (the original game has no Bum Friend, no dimes and no ???).
//
// Character select: one more place on the ring after The Gone's (or after the game's last character without The
// Gone's mod), his card in the cards' lettering. Locked until a run (any character) holds 99 coins at once.
// In a run started with him (the game plays Isaac, as for The Gone):
//   - Isaac's base stats, no D6; slower tears, more damage, lower shot speed, less range, a little faster;
//   - one red heart and two soul hearts (the Flash games have no black hearts), 30 coins, no bombs, no keys;
//     Mom's Contact to start with once he has beaten Mom;
//   - no beggars: they never appear in his runs;
//   - his look: the owner's pictures (mod_bumba_art.inc) with a pink bow, drawn over the player;
//   - coin shots (see "the coins"): every shot is a penny, a nickel or a dime, as likely, paid with its value; a kill
//     drops a coin of its value or more, a miss falls where it lands (those coins go after a few seconds); a dime in
//     each floor's first room, nickels in its boss room; treasure rooms' items 25 cents, the shop x5. Out of coins:
//     dry tears (the spectral tears' look), less range and damage, a little more shot speed.
//   Tear modifiers keep working on the coins (they are the game's tears with another picture); what replaces the
//   tears (Brimstone, Technology, Dr. Fetus, Mom's Knife) replaces the coins too.
// His unlocks (saves/bumba_<game>.txt), each with its card: Mom -> Mom's Contact to start with; Isaac -> Bumba
// Friend; Satan -> Piggy Bomb; ??? -> Penny Shot. The items (numbers 233-235, The Gone's way) join the pools once
// unlocked (Piggy Bomb, Bumba Friend: the treasure rooms'; Penny Shot: the devil's and the secret rooms'):
//   Piggy Bomb (active, 6 charges): a piggy bank bomb charges in a straight line at the nearest enemy and explodes
//     (a Mr. Mega size explosion) on it or on the wall, dropping 1 to 6 coins.
//   Penny Shot: +10 coins and the coin shots for anyone (Bumba: +25 coins and 0 to 2 soul hearts).
//   Bumba Friend: a small Bumba with a pink bow follows you and shoots coins with you (a little slower than Brother
//     Bobby), paid by the player one time in two.

bool bumbaAvail() { return modActive("bumba") && game() != "og"; }
bool xAvail(int x) { return x == X_GONE ? modActive("thegone") != nullptr : bumbaAvail(); }
bool xUnlocked(int x) { return x == X_GONE ? unlocked(U_GONE) : bunlocked(B_BUMBA); }

// ============================================================ the game's pictures he uses (found by export name and
// by shape: their character numbers differ between the games)
uint16_t exportId(const char* n) { auto it = g_movie.exports.find(n); return it == g_movie.exports.end() ? 0 : it->second; }
SpriteDef* spriteOf(uint16_t id) { CharDef* c = g_movie.get(id); if (!c || c->type != CH_SPRITE) return nullptr; SpriteDef* s = (SpriteDef*)c; spriteEnsure(s); return s; }
// the characters placed on frame `frame` of sprite `id` (1-based), as they stand on it
std::vector<const PlaceCmd*> placesOn(uint16_t id, int frame) {
    std::vector<const PlaceCmd*> out; SpriteDef* sp = spriteOf(id);
    if (!sp) return out;
    std::map<int, const PlaceCmd*> live;
    for (int i = 0; i < frame && i < (int)sp->frames.size(); i++)
        for (auto& c : sp->frames[i]) {
            if (c.kind == FrameCmd::REMOVE) live.erase(c.depth);
            else if (c.kind == FrameCmd::PLACE && c.place >= 0 && sp->places[c.place].hasId) live[sp->places[c.place].depth] = &sp->places[c.place];
        }
    for (auto& kv : live) out.push_back(kv.second);
    return out;
}
uint16_t g_famSprite = 0;    // the familiars (Bum Friend: frame 134)
uint16_t g_coinSpin = 0;     // a coin turning (30 frames; its child "p": 1 penny, 2 nickel, 3 dime)
uint16_t g_tearSprite = 0;   // the player's tears
void learnBumbaSprites() {
    if (!g_famSprite) g_famSprite = exportId("b3");
    if (!g_tearSprite) g_tearSprite = exportId("b2");
    if (!g_coinSpin) {
        // the pickups (b5), frame 2 (coins): down its clips to the one whose child "p" has the coins' metals
        std::vector<uint16_t> todo; for (auto* p : placesOn(exportId("b5"), 2)) todo.push_back(p->id);
        for (size_t i = 0; i < todo.size() && i < 64 && !g_coinSpin; i++) {
            SpriteDef* sp = spriteOf(todo[i]); if (!sp) continue;
            for (int f = 1; f <= sp->nframes && f <= 40 && !g_coinSpin; f++)
                for (auto* p : placesOn(todo[i], f)) {
                    if (p->hasName && p->name && p->name->s == "p") { SpriteDef* q = spriteOf(p->id); if (q && q->nframes >= 3 && sp->nframes >= 10) { g_coinSpin = todo[i]; break; } }
                    if (std::find(todo.begin(), todo.end(), p->id) == todo.end()) todo.push_back(p->id);
                }
        }
        if (getenv("ISAAC_BUMBALOG")) logf("bumba: sprites: familiars %d, coin %d, tears %d\n", g_famSprite, g_coinSpin, g_tearSprite);
    }
}
// a coin turning, centred on 0, 0, `h` high: col 1 penny, 2 nickel, 3 dime (its frames are stepped by coinStep)
MovieClip* coinClip(MovieClip* into, int depth, int col, double h) {
    learnBumbaSprites();
    if (!g_coinSpin) return nullptr;
    MovieClip* holder = createEmptyMovieClip(into, intern(("__coin" + std::to_string(depth)).c_str()), depth);
    if (!holder) return nullptr;
    DisplayObject* c = synthPut(holder, g_coinSpin, 1, 0, 0);
    if (!c || c->kind != OK_CLIP) return holder;
    gotoFrame((MovieClip*)c, 1, true);
    RectF b; double s = 1;
    if (frameBounds(g_coinSpin, 1, b)) { s = h / std::max(1.0, b.y1 - b.y0); c->m = Mat(); c->m.a = c->m.d = s; c->m.tx = -(b.x0 + b.x1) / 2 * s; c->m.ty = -(b.y0 + b.y1) / 2 * s; c->scriptXform = true; }
    for (DisplayObject* k : ((MovieClip*)c)->kids) if (k->kind == OK_CLIP && k->name && k->name->s == "p") gotoFrame((MovieClip*)k, col, true);
    return holder;
}
void coinStep(MovieClip* holder, int col, uint32_t t) {   // (a detached picture: its frames don't run by themselves)
    if (!holder) return;
    for (DisplayObject* c : holder->kids) if (c->kind == OK_CLIP) {
        MovieClip* m = (MovieClip*)c;
        gotoFrame(m, (int)(t % (uint32_t)std::max(1, m->def->nframes)) + 1, true);
        for (DisplayObject* k : m->kids) if (k->kind == OK_CLIP && k->name && k->name->s == "p") gotoFrame((MovieClip*)k, col, true);
    }
}

// ---- shapes drawn by the mod (unit coordinates, scaled by xf)
std::vector<float> ellipse(double cx, double cy, double rx, double ry, int n = 28) {
    std::vector<float> v;
    for (int i = 0; i < n; i++) { double t = 2 * kPi * i / n; v.push_back((float)(cx + std::cos(t) * rx)); v.push_back((float)(cy + std::sin(t) * ry)); }
    return v;
}
std::vector<float> arcBand(double cx, double cy, double r0, double r1, double a0, double a1, int n = 16) {   // a thick arc
    std::vector<float> v;
    for (int i = 0; i <= n; i++) { double t = a0 + (a1 - a0) * i / n; v.push_back((float)(cx + std::cos(t) * r1)); v.push_back((float)(cy + std::sin(t) * r1)); }
    for (int i = n; i >= 0; i--) { double t = a0 + (a1 - a0) * i / n; v.push_back((float)(cx + std::cos(t) * r0)); v.push_back((float)(cy + std::sin(t) * r0)); }
    return v;
}
std::vector<float> box(double x0, double y0, double x1, double y1) { return {(float)x0, (float)y0, (float)x1, (float)y0, (float)x1, (float)y1, (float)x0, (float)y1}; }
const uint32_t kInk = 0xff58534fu;

// ============================================================ character select
RectF g_bumbaPB{-30, -70, 30, 0};   // his portrait's bounds, in the ring's portrait coordinates
// a drawing filled in: every outline of its shapes filled with one colour (each on its own, so none cancels another),
// for under the drawing itself - the collection's drawings are lines on the paper, the portraits are filled
uint16_t silhouetteOf(uint16_t sprite, int frame, uint32_t fill) {
    auto* out = new ShapeDef(); out->type = CH_SHAPE;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    std::function<void(uint16_t, int, const Mat&, int)> add = [&](uint16_t id, int fr, const Mat& m, int depth) {
        CharDef* c = g_movie.get(id);
        if (!c) return;
        if (c->type == CH_SPRITE && depth < 3) { for (auto* pc : placesOn(id, fr)) add(pc->id, 1, m * pc->m, depth + 1); return; }
        if (c->type != CH_SHAPE) return;
        ShapeDef* sd = (ShapeDef*)c; shapeEnsure(sd);
        for (auto& L : sd->layers) for (auto& fp : L.fillPaths) for (auto& sp : subpaths(fp)) {
            ShapeLayer NL; FillStyle fs; fs.type = 0; fs.argb = fill; NL.fills.push_back(fs);
            Path q = sp.p;
            for (size_t k = 0; k + 1 < q.pts.size(); k += 2) {
                double X, Y; m.apply(q.pts[k], q.pts[k + 1], X, Y); q.pts[k] = (float)X; q.pts[k + 1] = (float)Y;
                bx0 = std::min(bx0, (float)X); by0 = std::min(by0, (float)Y); bx1 = std::max(bx1, (float)X); by1 = std::max(by1, (float)Y);
            }
            NL.fillPaths.push_back(q); out->layers.push_back(NL);
        }
    };
    add(sprite, frame, Mat(), 0);
    out->bounds = {bx0, by0, bx1, by1};
    return synthAddChar(out);
}
uint32_t portraitFill() {   // (the light fill of the game's portraits: the lightest colour of Isaac's)
    static uint32_t c = 0;
    if (c || !g_portraitShape) return c ? c : 0xfff2f0ecu;
    ShapeDef* sd = (ShapeDef*)g_movie.get(g_portraitShape); shapeEnsure(sd);
    int best = -1;
    for (auto& L : sd->layers) for (auto& f : L.fills) if (f.type == 0) { int l = ((f.argb >> 16) & 255) + ((f.argb >> 8) & 255) + (f.argb & 255); if (l > best) { best = l; c = f.argb | 0xff000000u; } }
    return c ? c : 0xfff2f0ecu;
}
// his portrait: the Bum Friend's grey drawing from the collection (item 144), filled in as the other portraits are,
// Isaac's portrait's size and place
void putBow(MovieClip* into, int depth, double h, double top, bool sketch, double lwAbs = 0);
MovieClip* bumbaPortrait(MovieClip* ring, MovieClip* isaac) {
    if (!g_sketchSprite) return nullptr;   // (learnt from the collection's clips while the menus show: next time)
    MovieClip* c = createEmptyMovieClip(ring, intern("__bumba"), 5001);
    if (!c) return nullptr;
    RectF pb, sb;
    if (!frameBounds(isaac->charId, 1, pb)) pb = {-30, -70, 30, 0};
    DisplayObject* bg = synthPut(c, silhouetteOf(g_sketchSprite, 144, portraitFill()), 1, 0, 0);
    // (the drawing's lines as dark as the other portraits': the collection's grey is lighter)
    static std::map<uint16_t, uint16_t> inkIds;
    auto ink = [](uint32_t c) -> uint32_t {
        double l = 0.3 * ((c >> 16) & 255) + 0.59 * ((c >> 8) & 255) + 0.11 * (c & 255);
        if (l > 190) return c;
        auto k = [](uint32_t v) { return (uint32_t)std::lround(v * 0.8); };
        return (c & 0xff000000u) | k((c >> 16) & 255) << 16 | k((c >> 8) & 255) << 8 | k(c & 255);
    };
    uint16_t inked = mapClone(g_sketchSprite, +ink, nullptr, inkIds);
    DisplayObject* d = synthPut(c, inked, 2, 0, 0);
    if (d && d->kind == OK_CLIP) {
        gotoFrame((MovieClip*)d, 144, true);
        if (frameBounds(g_sketchSprite, 144, sb)) {
            double s = (pb.y1 - pb.y0) * 0.95 / std::max(1.0, sb.y1 - sb.y0);
            d->m = Mat(); d->m.a = d->m.d = s;
            d->m.tx = (pb.x0 + pb.x1) / 2 - (sb.x0 + sb.x1) / 2 * s; d->m.ty = pb.y1 - sb.y1 * s; d->scriptXform = true;
            if (bg) { bg->m = d->m; bg->scriptXform = true; }
            // his bow, drawn as the portrait: the paper's light tone, the same dark lines
            if (MovieClip* bc = createEmptyMovieClip(c, intern("bow"), 3)) {
                bc->m = d->m; bc->scriptXform = true;
                if (MovieClip* in = createEmptyMovieClip(bc, intern("b"), 1)) {
                    in->m = Mat(); in->m.tx = (sb.x0 + sb.x1) / 2; in->scriptXform = true;
                    // (its outline as thick as the drawing's lines, and their colour: the sketch draws them in
                    // black at 35%, here the same grey made solid on the paper, so the bow's parts don't darken
                    // where they overlap)
                    const double bh = sb.y1 - sb.y0;
                    putBow(in, 1, bh, sb.y0 - bh * 0.08, true, bh * 0.46 * 0.15);
                    static std::map<uint16_t, uint16_t> bowIds; static uint32_t pf = 0; pf = portraitFill();
                    auto bowInk = [](uint32_t c) -> uint32_t {   // (light: the portraits' fill; the outline: their lines)
                        double l = 0.3 * ((c >> 16) & 255) + 0.59 * ((c >> 8) & 255) + 0.11 * (c & 255);
                        if (l > 190) return (c & 0xff000000u) | (pf & 0xffffffu);
                        if (l > 120) return c;   // (its folds' greys)
                        auto k = [](uint32_t v) { return (uint32_t)std::lround(v * (1 - 0x5a / 255.0)); };
                        return 0xff000000u | k((pf >> 16) & 255) << 16 | k((pf >> 8) & 255) << 8 | k(pf & 255);
                    };
                    for (DisplayObject* q : in->kids) if (q->kind == OK_SHAPE) { uint16_t g = mapClone(q->charId, +bowInk, nullptr, bowIds); q->charId = g; ((ShapeObj*)q)->def = g_movie.get(g); }
                }
            }
            g_bumbaPB = {(pb.x0 + pb.x1) / 2 - (sb.x1 - sb.x0) / 2 * s, pb.y1 - (sb.y1 - sb.y0) * s, (pb.x0 + pb.x1) / 2 + (sb.x1 - sb.x0) / 2 * s, pb.y1};
        }
    }
    return c;
}
bool bumbaPortraitBounds(RectF& r) { r = g_bumbaPB; return true; }
// "UNLOCKED BY" from Magdalene's locked card (the game's own lettering)
uint16_t unlockedByShape(const Value& inc, double* y1out) {
    static uint16_t id = 0; static double y1 = 0;
    if (!id) {
        ShapeDef* sd = cardShape(inc, 2, 2);
        if (sd) {
            FillStyle fill; auto rows = letters(sd, &fill);
            if (rows.size() >= 2) {
                auto* out = new ShapeDef(); out->type = CH_SHAPE; ShapeLayer L; L.fills.push_back(g_kit.fill); Path all;
                double ya = 1e9, yb = -1e9, xa = 1e9, xb = -1e9;
                for (auto& g : rows[1]) { for (auto& p : g.paths) { all.verbs.insert(all.verbs.end(), p.verbs.begin(), p.verbs.end()); all.pts.insert(all.pts.end(), p.pts.begin(), p.pts.end()); }
                    ya = std::min(ya, (double)g.y0); yb = std::max(yb, (double)g.y1); xa = std::min(xa, (double)g.x0); xb = std::max(xb, (double)g.x1); }
                L.fillPaths.push_back(all); out->layers.push_back(L); out->bounds = {xa, ya, xb, yb};
                id = synthAddChar(out); y1 = yb;
            }
        }
    }
    if (y1out) *y1out = y1;
    return id;
}
// tally marks as on the cards: Isaac's own strokes (hearts III, speed II, damage II), with more where Bumba has more
uint16_t bumbaTallies(const Value& inc) {
    static uint16_t id = 0;
    if (id) return id;
    ShapeDef* sd = cardShape(inc, 1);
    if (!sd) return 0;
    auto rows = letters(sd, nullptr);
    if (rows.size() < 2) return 0;
    std::vector<Glyph> row = rows[1];   // (left to right: hearts, speed, damage strokes)
    if (row.size() < 3) return 0;
    // groups: a gap wider than twice the strokes' spacing starts a new one
    std::vector<std::vector<Glyph>> groups(1);
    for (size_t i = 0; i < row.size(); i++) {
        if (i > 0 && row[i].x0 - row[i - 1].x1 > 3 * (row[i - 1].x1 - row[i - 1].x0) + 4) groups.emplace_back();
        groups.back().push_back(row[i]);
    }
    if (groups.size() == 3 && groups[2].size() >= 2) {   // damage: one stroke more
        Glyph g = groups[2].back(); double dx = groups[2][1].x0 - groups[2][0].x0;
        for (Path& p : g.paths) for (size_t k = 0; k < p.pts.size(); k += 2) p.pts[k] += (float)dx;
        g.x0 += dx; g.x1 += dx; groups[2].push_back(g);
    }
    auto* out = new ShapeDef(); out->type = CH_SHAPE; ShapeLayer L; L.fills.push_back(g_kit.fill); Path all;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    for (auto& gr : groups) for (auto& t : gr) {
        for (const Path& p : t.paths) { all.verbs.insert(all.verbs.end(), p.verbs.begin(), p.verbs.end()); all.pts.insert(all.pts.end(), p.pts.begin(), p.pts.end()); }
        bx0 = std::min(bx0, t.x0); by0 = std::min(by0, t.y0); bx1 = std::max(bx1, t.x1); by1 = std::max(by1, t.y1);
    }
    L.fillPaths.push_back(all); out->layers.push_back(L); out->bounds = {bx0, by0, bx1, by1};
    return id = synthAddChar(out);
}
void bumbaBuildCard(MovieClip* cha) {
    XChar& X = g_x[X_BUMBA];
    X.card = createEmptyMovieClip(cha, intern("__bumbacard"), 32);
    if (!X.card) return;
    Value inc = V(Value((Object*)cha), "inc");
    if (inc.isObj() && inc.o->kind == OK_CLIP) {
        X.card->m = ((MovieClip*)inc.o)->m; X.card->scriptXform = true;
        if (!g_kit.ok) buildKit(inc);
    }
    if (!g_kit.ok) return;
    int dp = 1;
    pngChild(X.card, "nm", dp++, PNG(kBumbaCardNamePng), kBumbaNameXY[0], kBumbaNameXY[1], kBumbaNameXY[2] / 3);   // (the author's)
    for (int i = 0; i < 3; i++) synthPut(X.card, g_kit.icons[i].id, dp++, g_kit.icons[i].x, g_kit.icons[i].y);
    if (uint16_t t = bumbaTallies(inc)) synthPut(X.card, t, dp++, 0, 0);
    // the starting item, as the author's card has it: Penny Shot (what he starts with is still Mom's Contact, once
    // unlocked: the card shows what he is about)
    pngChild(X.card, "it", dp++, PNG(kBumbaCardItemPng), kBumbaItemXY[0], kBumbaItemXY[1], 1 / 3.0);
}
void bumbaBuildLockedCard(MovieClip* cha) {
    XChar& X = g_x[X_BUMBA];
    X.cardLocked = createEmptyMovieClip(cha, intern("__bumbalocked"), 33);
    if (!X.cardLocked) return;
    Value inc = V(Value((Object*)cha), "inc");
    if (inc.isObj() && inc.o->kind == OK_CLIP) { X.cardLocked->m = ((MovieClip*)inc.o)->m; X.cardLocked->scriptXform = true; if (!g_kit.ok) buildKit(inc); }
    if (!g_kit.ok) return;
    int dp = 1;
    pngChild(X.cardLocked, "nm", dp++, PNG(kBumbaCardNamePng), kBumbaNameXY[0], kBumbaNameXY[1], kBumbaNameXY[2] / 3);
    double y = 45, y1 = 0;
    if (uint16_t ub = unlockedByShape(inc, &y1)) { synthPut(X.cardLocked, ub, dp++, 0, 0); y = y1 + 13; }
    for (const char* line : {"HOLDING NINETY NINE", "COINS AT ONCE"}) {
        synthPut(X.cardLocked, letteringShape(line, 0.72, 93, y, 184), dp++, 0, 0);
        y += 17;
    }
}

// ============================================================ the items' pictures (stubs filled below)
void bumbaItemArt(int k, MovieClip* c, double cx, double cy, double size, bool sketch);
void bumbaSecretPic(int u, MovieClip* c, int& dp, double cx, double cy, double ph, uint32_t ink);

// ============================================================ the run
bool s_bRunning = false, s_bumbaRun = false;
int s_bFill = 0, s_bSoulWait = 0, s_bTicks = 0;
const double kBDmg = 1.1, kBTears = -0.45, kBSpeed = 0.05, kBRange = -1.5, kBShot = 0.85;   // his stats, from Isaac's
const double kDryDmg = 0.7, kDryRange = -2.2, kDryShot = 1.15;                                // dry tears, from his shots
const double kCoinDmg[4] = {1, 2.2, 3.6, 5.0};       // a coin's damage (penny, nickel, dime), from a tear's: twice the
                                                     // first numbers (1.1, 1.4, 1.8), a nickel and a dime more still
const double kCoinDelay[4] = {1, 1.2, 1.5, 2.0};     // and the time to the next shot, from a tear's (a dime: slower)
const double kFriendDmg = 0.9;                       // Bumba Friend's coins, from a player's coin
const int kCoinCost[4] = {0, 1, 5, 10};
const uint32_t kTempLife = 300, kTempBlink = 150;    // coins dropped by coins: their life (10 s), blinking from 5 s
bool bumbaRunNow() { return s_bumbaRun && s_bRunning; }
bool ownsBumbaItem(int k) { return itemAvail(k) && ownsItem(k); }
bool coinShots() { return bumbaRunNow() || ownsBumbaItem(4); }   // (Penny Shot: anyone)
Value gameA() { return V(root(), "a"); }

// ---- stats: after the game works them out (they are worked out again all the time)
GameHook g_bwCoincol{"coincol"}, g_bwSpid{"spidcol"}, g_bwDmgdo{"dmgdo"}, g_bwFirr{"firr"}, g_bwPlayc{"playc"}, g_bwPlff{"plff"}, g_bwFriends{"friends"}, g_bwCreate{"create"}, g_bwBallhit{"ballhit"};
Value wBDmgdo(Act& ac, Value t, int argc, Value* argv) {
    Value r = callGameOrig(g_bwDmgdo, ac, t, argc, argv);
    if (bumbaRunNow() && r.isNum() && !std::isfinite(genesisOverride(2))) return Value(r.n * kBDmg);
    return r;
}
Value wBFirr(Act& ac, Value t, int argc, Value* argv) {
    Value r = callGameOrig(g_bwFirr, ac, t, argc, argv);
    Value p = V(gameA(), "player");
    if (bumbaRunNow() && !std::isfinite(genesisOverride(1)) && argc > 0 && argv[0].isObj() && p.isObj() && argv[0].o == p.o) {
        double fire = num(V(argv[0], "fire"), 10), tps = 30.0 / (fire + 1) + kBTears;
        double f = std::max(1.0, 30.0 / std::max(0.3, tps) - 1);
        S(argv[0], "fire", Value(f)); S(root(), "firra", Value(f));
    }
    return r;
}
// a coin picked up (coincol: its sound, its value; a nickel's and a dime's name in the corner, st22): while coins are
// shot, every coin is picked up as a penny is - its sound, no name (picking many up, the names came one after another)
Value wBCoincol(Act& ac, Value t, int argc, Value* argv) {
    if (!coinShots() || argc < 1) return callGameOrig(g_bwCoincol, ac, t, argc, argv);
    const int col = (int)num(V(argv[0], "col"));
    call(root(), "soundy", {Value(mkstr("pennypickup.mp"))});
    return Value(col == 1 ? 1.0 : col == 2 ? 5.0 : 10.0);   // (as the game: anything else a dime)
}
// Mom's Contact (spidcol: a tear's hit freezes the enemy 1 time in 5): with his heavy coins, half as often
Value wBSpid(Act& ac, Value t, int argc, Value* argv) {
    if (bumbaRunNow() && rnd(2) == 0) return VUNDEF;
    return callGameOrig(g_bwSpid, ac, t, argc, argv);
}
// the speed: playc works _root.playsp out (its first write: 1 + the items') and moves him with it in the same call:
// its first write of each call gets his difference (the root's write guard is on for the call; Challenge Lab's way)
bool s_bPlaycFirst = false; Str* kBPlaysp = nullptr; WriteGuardFn s_bPrevGuard = nullptr;
bool bumbaGuard(Object* o, Str* k, Value& v) {
    if (s_bPlaycFirst && o == (Object*)vm.root && k == kBPlaysp) { s_bPlaycFirst = false; v = Value(std::max(0.1, num(v, 1) + kBSpeed)); }
    return s_bPrevGuard ? s_bPrevGuard(o, k, v) : true;
}
Value wBPlayc(Act& ac, Value t, int argc, Value* argv) {
    bool on = bumbaRunNow() && !std::isfinite(genesisOverride(0));
    uint8_t g = vm.root->guarded;
    if (on) { s_bPlaycFirst = true; vm.root->guarded = 1; }
    Value r = callGameOrig(g_bwPlayc, ac, t, argc, argv);
    if (on) { s_bPlaycFirst = false; vm.root->guarded = g; }
    return r;
}

// ---- the coins: his shots (plff makes them, with create; the familiars' come from friends)
int s_bInPlff = 0, s_bInFriends = 0; bool s_friendShot = false;
std::vector<Value> s_shot;          // the player's own tears made by this plff call
Object* g_coinTears = nullptr;      // (an Array: the coin tears in flight, kept here until they are gone)
Str* kCoinK = nullptr; Str* kCoinArtK = nullptr; Str* kCoinFr0K = nullptr;
struct Drop { double x, y; int col; bool temp = true; };
std::vector<Drop> s_drops;          // coins to drop after this tick (kills)
// a coin of this value or more (a coin's kill, Piggy Bomb's): a penny 1 in 8 a nickel, a nickel 1 in 10 a dime
int rollDrop(int col) {
    if (col == 1 && rnd(8) == 0) return 2;
    if (col == 2 && rnd(10) == 0) return 3;
    return col;
}
// a coin to shoot: one of those he can pay for, a penny most often, a dime the rarest (none: 0)
const int kCoinOdds[4] = {0, 70, 22, 8};
int pickCoin(double coins) {
    int n = coins >= 10 ? 3 : coins >= 5 ? 2 : coins >= 1 ? 1 : 0, sum = 0;
    for (int c = 1; c <= n; c++) sum += kCoinOdds[c];
    if (!n) return 0;
    int r = (int)rnd(sum);
    for (int c = 1; c <= n; c++) { if (r < kCoinOdds[c]) return c; r -= kCoinOdds[c]; }
    return 1;
}
Value dropCoin(double x, double y, int col) { return call(gameA(), "create", {Value(x), Value(y), Value(0.0), Value(0.0), Value(0.0), Value(0.0), Value(5.02 + col * 1e-9)}); }
// ---- coins dropped by his coins (a miss: where it fell; a kill: where the enemy died): gone after a while if not
// picked up (blinking first), and when he leaves the room (never written into the room's pickups, levit)
Object* g_temp = nullptr;                   // (an Array: those coins, kept here)
std::map<Object*, uint32_t> s_tempBorn;
// the nearest place a coin can lie and he can reach: inside the room, off rocks and pits (ingrid: the room's tile,
// levz: what is on it) and out of the living enemies' touch (a.sizes: the game's touch radius; Gurdy's is big)
void freeSpot(double& x, double& y) {
    Value a = gameA(), lz = V(a, "levz"), sizes = V(a, "sizes"), balls = V(a, "ball");
    struct Body { double x, y, r; };
    std::vector<Body> bodies;
    const double pr = num(arrGet(sizes, 1), 10);
    if (balls.isObj() && balls.o->kind == OK_ARRAY)
        for (const Value& e : ((Array*)balls.o)->el) {
            if (!e.isObj() || truthy(V(e, "done")) || truthy(V(e, "friend"))) continue;
            const double es = num(V(e, "s"), 0);
            if (es < 10 || !(num(V(e, "hp"), 0) > 0)) continue;
            if (e.o->isDisplay() && ((DisplayObject*)e.o)->removed) continue;
            bodies.push_back({num(V(e, "xp")), num(V(e, "yp")), num(arrGet(sizes, (int)std::round(es)), 15) + pr + 12});
        }
    x = std::max(70.0, std::min(570.0, x)); y = std::max(170.0, std::min(410.0, y));
    auto free = [&](double px, double py) {
        if (px < 70 || px > 570 || py < 170 || py > 410) return false;
        for (const Body& b : bodies) if ((px - b.x) * (px - b.x) + (py - b.y) * (py - b.y) < b.r * b.r) return false;
        Value idx = call(a, "ingrid", {Value(px), Value(py)});
        if (!lz.isObj() || !idx.isNum()) return true;
        double v = num(arrGet(lz, (int)idx.n));
        return v == 0;
    };
    if (free(x, y)) return;
    for (int r = 1; r <= 12; r++)
        for (int k = 0; k < 8 * r; k++) {
            double t = 2 * kPi * k / (8 * r), px = x + std::cos(t) * 20 * r, py = y + std::sin(t) * 20 * r;
            if (free(px, py)) { x = px; y = py; return; }
        }
}
void dropTemp(double x, double y, int col) {
    freeSpot(x, y);
    Value b = dropCoin(x, y, col);
    if (!b.isObj()) return;
    if (!g_temp) { g_temp = gcNew<Array>(); g_temp->proto = protos::array; gcAddRoot((GcObj**)&g_temp); }
    ((Array*)g_temp)->el.push_back(b); s_tempBorn[b.o] = g_player.tick;
    if (getenv("ISAAC_BUMBALOG")) logf("bumba: coin %d dropped at %.0f,%.0f (tick %u)\n", col, x, y, g_player.tick);
}
void tempCoinsTick(const Value& a) {
    if (!g_temp) return;
    auto& el = ((Array*)g_temp)->el;
    static Object* room = nullptr; static double lastLev = -1;
    static std::vector<std::pair<double, double>> lastAt;   // (where they lay on the last image)
    const bool newRoom = room && room != a.o; room = a.o;
    auto unsave = [](const Value& lv, double bx, double by) {
        if (!lv.isObj() || lv.o->kind != OK_ARRAY) return;
        auto& L = ((Array*)lv.o)->el;
        for (size_t k = 0; k < L.size();) {
            Value e = L[k];
            if (e.isObj() && std::fabs(num(arrGet(e, 1)) - bx) < 6 && std::fabs(num(arrGet(e, 2)) - by) < 6) L.erase(L.begin() + k); else k++;
        }
    };
    if (newRoom && lastLev >= 0) {   // (left with some still there: the room the game wrote down forgets them)
        Value old = arrGet(V(root(), "levit"), (int)lastLev);
        for (auto& at : lastAt) unsave(old, at.first, at.second);
    }
    lastAt.clear(); lastLev = num(V(root(), "lev"));
    Value levit = arrGet(V(root(), "levit"), (int)lastLev);
    for (size_t i = 0; i < el.size();) {
        Value b = el[i];
        uint32_t born = s_tempBorn.count(b.o) ? s_tempBorn[b.o] : g_player.tick;
        bool gone = newRoom || !b.isObj() || truthy(V(b, "done")) || ((DisplayObject*)b.o)->removed;
        if (!gone && g_player.tick - born >= kTempLife) {   // (not picked up in time: gone)
            S(b, "done", VTRUE); S(b, "s", Value(-20.0)); ((DisplayObject*)b.o)->visible = false; gone = true;   // (s below -10: the game takes it away)
            if (getenv("ISAAC_BUMBALOG")) logf("bumba: a dropped coin gone (tick %u)\n", g_player.tick);
        }
        if (gone) { s_tempBorn.erase(b.o); el.erase(el.begin() + i); continue; }
        i++;
        if (b.o->isDisplay()) ((DisplayObject*)b.o)->visible = g_player.tick - born < kTempLife - kTempBlink || (g_player.tick / 3) % 2 == 0;
        // (not one of the room's pickups to keep: the game writes them all down again every image)
        double bx = num(V(b, "xp")), by = num(V(b, "yp"));
        unsave(levit, bx, by); lastAt.push_back({bx, by});
    }
}
// a tear's range: its height and fall, as the game's "firrr" counts them (Challenge Lab's way)
void tearRange(const Value& t, double delta, bool record) {
    double dm = num(V(t, "dm"), 0), f0 = -dm * 5 - num(V(t, "dy"), 0), f = std::max(4.0, f0 + delta * 23.0 / 6.5);
    S(t, "dy", Value(-f - dm * 5));
    if (record) S(root(), "firrr", Value(f));
}
void tearSpeed(const Value& t, double k) { S(t, "xbew", Value(num(V(t, "xbew")) * k)); S(t, "ybew", Value(num(V(t, "ybew")) * k)); }
void makeCoin(const Value& t, int col, bool free) {
    if (!g_coinTears) { g_coinTears = gcNew<Array>(); g_coinTears->proto = protos::array; gcAddRoot((GcObj**)&g_coinTears); kCoinK = intern("__bcoin"); kCoinArtK = intern("__bcoinart"); kCoinFr0K = intern("__bcoinfr"); }
    setMemK(t, kCoinK, Value((double)(free ? col + 10 : col)));
    if (!free) S(t, "dmg", Value(num(V(t, "dmg")) * kCoinDmg[col]));
    // (it flies off slowly and speeds up: its speed is ramped from 40% to 125% of a tear's - coinsTick)
    setMemK(t, intern("__bvx"), V(t, "xbew")); setMemK(t, intern("__bvy"), V(t, "ybew")); setMemK(t, intern("__bt"), Value(0.0));
    S(t, "xbew", Value(num(V(t, "xbew")) * 0.4)); S(t, "ybew", Value(num(V(t, "ybew")) * 0.4));
    ((Array*)g_coinTears)->el.push_back(t);
}
int coinOf(const Value& t) { if (!kCoinK || !t.isObj()) return 0; double c = num(getMemK(t, kCoinK), 0); return (int)c; }
void dryTear(const Value& t) {
    S(t, "dmg", Value(num(V(t, "dmg")) * kDryDmg));
    tearRange(t, kDryRange, false);
    tearSpeed(t, kDryShot);
    call(gameA(), "colorit", {t, Value(1.5), Value(2.0), Value(2.0), Value(0.0), Value(0.0), Value(0.0)});   // (the spectral tears' look)
}
void friendShoot(const Value& dirTear);
// one shot of his (all the tears plff made at once: Inner Eye's three, 20/20's two, Mom's Eye's...): each tear a
// coin of its own, paid in full; once he can't pay, the rest are dry tears
void processShot() {
    std::vector<Value> tears;
    for (const Value& t : s_shot) {
        if (!t.isObj() || num(V(t, "s")) != 2 || truthy(V(t, "bomb")) || truthy(V(t, "playbomb")) || truthy(V(t, "flir")) || truthy(V(t, "knife")) || truthy(V(t, "done"))) continue;
        if (getenv("ISAAC_BUMBALOG")) { Value d = V(t, "d"); logf("bumba: shot tear laser %d d frame %d\n", (int)truthy(V(t, "laser")), d.isObj() && d.o->kind == OK_CLIP ? ((MovieClip*)d.o)->cur : -1); }
        tears.push_back(t);   // (Dr. Fetus made it a bomb, Bob's Rotten Head a head...: not a tear any more)
    }
    s_shot.clear();
    if (tears.empty()) return;
    if (bumbaRunNow()) for (const Value& t : tears) {
        if (!std::isfinite(genesisOverride(3))) tearRange(t, kBRange, true);
        if (!std::isfinite(genesisOverride(4))) tearSpeed(t, kBShot);
    }
    if (coinShots()) {
        Value R = root();
        double coins = num(V(R, "coins"));
        int first = -1;
        for (const Value& t : tears) {
            if (int col = pickCoin(coins)) {
                coins -= kCoinCost[col];
                makeCoin(t, col, false);
                if (first < 0) first = col;
            } else { dryTear(t); if (first < 0) first = 0; }
        }
        S(R, "coins", Value(coins));
        // (the time to the next shot, by the first tear's coin: a penny's shorter, a dime's longer - firr has just
        // set it, inside plff)
        Value p = V(gameA(), "player");
        if (first > 0 && p.isObj()) S(p, "fire", Value(num(V(p, "fire")) * kCoinDelay[first]));
    }
    friendShoot(tears[0]);
}
Value wBPlff(Act& ac, Value t, int argc, Value* argv) {
    s_bInPlff++;
    bool bomb = truthy(V(root(), "bombnext"));
    if (s_bInPlff == 1) s_shot.clear();
    Value r = callGameOrig(g_bwPlff, ac, t, argc, argv);
    s_bInPlff--;
    if (s_bInPlff == 0 && !bomb) processShot();
    return r;
}
Value wBFriends(Act& ac, Value t, int argc, Value* argv) {
    s_bInFriends++;
    Value r = callGameOrig(g_bwFriends, ac, t, argc, argv);
    s_bInFriends--;
    return r;
}
Value wBCreate(Act& ac, Value t, int argc, Value* argv) {
    Value r = callGameOrig(g_bwCreate, ac, t, argc, argv);
    if (s_bInPlff > 0 && s_bInFriends == 0 && !s_friendShot && argc >= 7 && r.isObj() && std::round(toNum(argv[6])) == 2 && !truthy(V(r, "knife"))) {
        // (plff also makes the shooting familiars' tears, at their own place: his are made right on him)
        Value p = V(gameA(), "player");
        double dx = toNum(argv[0]) - num(V(p, "xp")), dy = toNum(argv[1]) - num(V(p, "yp"));
        if (dx * dx + dy * dy < 18 * 18) s_shot.push_back(r);
    }
    return r;
}
// a coin killing: ballhit(e, a) is the game's touch of ball[e] and ball[a] (a tear and an enemy)
Value wBBallhit(Act& ac, Value t, int argc, Value* argv) {
    Value balls = V(gameA(), "ball");
    Value b1 = argc > 0 ? arrGet(balls, (int)num(argv[0], -1)) : VUNDEF, b2 = argc > 1 ? arrGet(balls, (int)num(argv[1], -1)) : VUNDEF;
    int c1 = coinOf(b1), c2 = coinOf(b2);
    if (!c1 && !c2) return callGameOrig(g_bwBallhit, ac, t, argc, argv);
    Value coin = c1 ? b1 : b2, en = c1 ? b2 : b1; int c = c1 ? c1 : c2;
    bool enemy = en.isObj() && num(V(en, "s")) >= 10 && !truthy(V(en, "friend")) && !truthy(V(en, "done"));
    double hp0 = enemy ? num(V(en, "hp")) : 0;
    Value r = callGameOrig(g_bwBallhit, ac, t, argc, argv);
    // One coin a shot falls again (a paid one: Bumba Friend's free coins drop nothing), the first time one of these
    // happens: it misses (coinsTick: where it landed); it hurts an enemy (the same coin on a free place near the
    // enemy); it kills one (a coin of its value or more where the enemy died - and not the other). Only a hurt counts:
    // the game's touch also comes for tears passing an enemy that takes no damage from them.
    const double hp1 = enemy ? num(V(en, "hp")) : 0;
    const bool hurt = enemy && hp1 < hp0, kill = hurt && hp0 > 0 && hp1 <= 0;
    if (hurt) setMemK(coin, intern("__bhit"), VTRUE);   // (it hit something: nothing falls where it lands)
    static Str* kHitDrop = intern("__bhitdrop");
    if (hurt && c >= 1 && c <= 3 && !truthy(getMemK(coin, kHitDrop))) {
        setMemK(coin, kHitDrop, VTRUE);
        const double ex = num(V(en, "xp")), ey = num(V(en, "yp"));
        if (kill) s_drops.push_back({ex, ey, rollDrop(c)});
        else { const double a = rnd(360) * kPi / 180, d = 24 + rnd(14); s_drops.push_back({ex + std::cos(a) * d, ey + std::sin(a) * d, c}); }
        if (getenv("ISAAC_BUMBALOG")) logf("bumba: a coin (%d) %s an enemy at %.0f,%.0f\n", c, kill ? "killed" : "hurt", ex, ey);
    }
    return r;
}
// the coins' pictures, every tick: a turning coin instead of the tear while it flies (its splash is the game's)
void coinsTick() {
    if (!g_coinTears) return;
    auto& el = ((Array*)g_coinTears)->el;
    Value balls = V(gameA(), "ball");
    std::set<Object*> live;
    if (balls.isObj() && balls.o->kind == OK_ARRAY) for (const Value& b : ((Array*)balls.o)->el) if (b.isObj()) live.insert(b.o);
    // (a paid coin that ends without touching an enemy - on a wall, a rock, the floor - falls where it ended, or on
    // the nearest free place)
    static Str* kHit = intern("__bhit"); static Str* kEnd = intern("__bend"); static Str* kBx = intern("__bx"); static Str* kBy = intern("__by");
    auto ended = [&](const Value& t) {
        if (!t.isObj() || truthy(getMemK(t, kEnd))) return;
        setMemK(t, kEnd, VTRUE);
        int c = coinOf(t);
        if (c >= 1 && c <= 3 && !truthy(getMemK(t, kHit))) {
            double x = num(getMemK(t, kBx), num(V(t, "xp"))), y = num(getMemK(t, kBy), num(V(t, "yp")));
            s_drops.push_back({x, y, c});
        }
    };
    for (size_t i = 0; i < el.size();) {
        Value t = el[i];
        Value d = V(t, "d");
        if (!t.isObj() || !live.count(t.o) || truthy(V(t, "done")) || !d.isObj() || d.o->kind != OK_CLIP) { ended(t); el.erase(el.begin() + i); continue; }
        i++;
        MovieClip* dc = (MovieClip*)d.o;
        double fr0 = num(getMemK(t, kCoinFr0K), -1);
        if (fr0 < 0) { fr0 = dc->cur; setMemK(t, kCoinFr0K, Value(fr0)); }
        if (dc->cur != (int)fr0) { ended(t); continue; }   // (it hit: the game's splash)
        setMemK(t, kBx, V(t, "xp")); setMemK(t, kBy, V(t, "yp"));
        int c = coinOf(t), col = c > 10 ? c - 10 : c;
        // its flight: off slowly, faster and faster (to 125% of a tear's speed), keeping the direction the game gives
        // it (homing tears turn it)
        static Str* kBt = intern("__bt"); static Str* kBvx = intern("__bvx"); static Str* kBvy = intern("__bvy");
        double bt = num(getMemK(t, kBt), 0) + 1; setMemK(t, kBt, Value(bt));
        {
            double v0 = std::hypot(num(getMemK(t, kBvx)), num(getMemK(t, kBvy))), vx = num(V(t, "xbew")), vy = num(V(t, "ybew")), v = std::hypot(vx, vy);
            if (v0 > 0.01 && v > 0.01) { double k = v0 * (0.4 + 0.85 * (1 - std::exp(-bt / 6.0))) / v; S(t, "xbew", Value(vx * k)); S(t, "ybew", Value(vy * k)); }
        }
        Value art = getMemK(t, kCoinArtK);
        MovieClip* holder = art.isObj() && art.o->kind == OK_CLIP ? (MovieClip*)art.o : nullptr;
        if (!holder) {
            MovieClip* box = newArt();
            // its shadow on the floor (placed below, under the height the game gives the tear), the coin, a glint
            static uint16_t shId = 0, glId = 0;
            if (!shId) shId = partsShape({{ellipse(0, 0, 7, 2.6, 18), 0x60000000u}});
            if (!glId) glId = partsShape({{{0, -4.5f, 1.1f, -1.1f, 4.5f, 0, 1.1f, 1.1f, 0, 4.5f, -1.1f, 1.1f, -4.5f, 0, -1.1f, -1.1f}, 0xffffffffu}});
            synthPut(box, shId, 1, 0, 0, "sh");
            MovieClip* w = createEmptyMovieClip(box, intern("c"), 2);
            // (a tear's size: the game's tear drawing is about 16 high before its damage scale)
            if (w) coinClip(w, 1, col, col == 1 ? 15 : col == 2 ? 17 : 19);
            synthPut(box, glId, 3, -4, -4, "gl");
            setMemK(t, kCoinArtK, Value((Object*)box));
            holder = box;
        }
        static Str* kSh = intern("sh"); static Str* kC = intern("c"); static Str* kGl = intern("gl");
        const double ph = (double)((uintptr_t)t.o / 64 % 97);
        for (DisplayObject* k : holder->kids) {
            if (k->name == kSh) {   // (on the ground: the tear's clip is raised by its height, d._y)
                double sy = dc->m.d != 0 ? -dc->m.ty / dc->m.d : 0;
                k->m = Mat(); k->m.ty = sy + 4; k->scriptXform = true;
            } else if (k->name == kC) {   // (wobbling as it flies)
                MovieClip* w = (MovieClip*)k;
                for (DisplayObject* q : w->kids) if (q->kind == OK_CLIP) coinStep((MovieClip*)q, col, g_player.tick + (uint32_t)ph);
                double ang = 0.26 * std::sin(bt * 0.55 + ph), sc = 1 + 0.06 * std::sin(bt * 0.9 + ph);
                w->m = Mat(); w->m.a = std::cos(ang) * sc; w->m.b = std::sin(ang) * sc; w->m.c = -std::sin(ang) * sc; w->m.d = std::cos(ang) * sc;
                w->m.ty = 1.5 * std::sin(bt * 0.7 + ph); w->scriptXform = true;
                // (a coin keeps its metal: the tint the items give the tears - Mom's Contact's red, Chocolate Milk's... -
                // is taken off the tear's clips in the picture drawn, while it flies; its splash keeps it. Undone there
                // rather than by an inverse on the coin: an inverse of a multiplier near 0 overflows when drawn)
                auto undo = [](DisplayObject* o) {
                    const CX& c = o->cx;
                    if (c.identity() || std::fabs(c.rm) < 1e-4f || std::fabs(c.gm) < 1e-4f || std::fabs(c.bm) < 1e-4f) return;
                    CX inv; inv.rm = 1 / c.rm; inv.gm = 1 / c.gm; inv.bm = 1 / c.bm;   // (its transparency stays)
                    inv.ra = -c.ra / c.rm; inv.ga = -c.ga / c.gm; inv.ba = -c.ba / c.bm;
                    SnapOv& ov = g_snapOv[o]; ov.hasCx = true; ov.cx = inv;   // (snapshot: inv * cx = no tint)
                };
                undo((DisplayObject*)t.o); undo(dc);
                w->cx = CX(); w->scriptColor = true;
            } else if (k->name == kGl) {   // (a glint now and then)
                int f = (int)(bt + ph) % 14;
                k->visible = f < 4;
                double gs = f < 4 ? 0.5 + 0.25 * (f < 2 ? f : 4 - f) : 0.5;
                k->m = Mat(); k->m.a = k->m.d = gs; k->m.tx = -4; k->m.ty = -4; k->scriptXform = true;
            }
        }
        SnapOv& o = g_snapOv[dc]; o.hideKids = true; o.extra = holder;
        {   // (near the player, drawn over him: walking the way he shoots, his body would hide it)
            Value pl = V(gameA(), "player");
            if (pl.isObj() && pl.o->isDisplay() && t.o->isDisplay()) {
                DisplayObject* pd = (DisplayObject*)pl.o; DisplayObject* td = (DisplayObject*)t.o;
                double dx = num(V(t, "xp")) - num(V(pl, "xp")), dy = num(V(t, "yp")) - num(V(pl, "yp"));
                if (std::fabs(dx) < 60 && std::fabs(dy) < 60 && td->parent == pd->parent && td->depth <= pd->depth)
                    swapDepths(td, Value((double)(pd->depth - DEPTH_BIAS) + 90));
            }
        }
    }
}

// ---- his look in play (bumbaLookBuild) over the player's own drawing, which is hidden: his head turns where he
// shoots (up or left: to the left, the bow on the left, from behind when up; down or right: to the right), his body
// where he walks, as the game's characters do
void bumbaLookBuild(MovieClip* c);   // (below)
void bumbaLookPose(MovieClip* c, int head, double body, double walk, bool hurt = false);
void bodyTick(const Value& a) {
    Value p = V(a, "player");
    if (!p.isObj() || p.o->kind != OK_CLIP) return;
    MovieClip* pc = (MovieClip*)p.o;
    Value d = V(p, "d");
    static Str* kBody = intern("__bumbabody");
    MovieClip* body = nullptr;
    for (DisplayObject* k : pc->kids) if (k->name == kBody && !k->removed && k->kind == OK_CLIP) body = (MovieClip*)k;
    if (!body) { body = createEmptyMovieClip(pc, kBody, 20000); if (body) bumbaLookBuild(body); }
    if (!body) return;
    // (where he walks)
    static double face = 1, phase = 0;
    double xb = num(V(p, "xbew")), yb = num(V(p, "ybew"));
    if (xb > 0.3) face = 1; else if (xb < -0.3) face = -1;
    const bool moving = std::fabs(xb) + std::fabs(yb) > 0.6;
    if (moving) phase += 0.38; else phase = 0;
    // (where he shoots: the game's head, d.d.d.d, frames 1-4 down / right / up / left, 5-8 the same while shooting)
    static uint32_t shotT = 0; static int shotDir = 0;
    Value hd = V(V(V(d, "d"), "d"), "d");
    int hf = hd.isObj() && hd.o->kind == OK_CLIP ? ((MovieClip*)hd.o)->cur : 1;
    if (hf >= 2 && hf <= 8 && hf != 1) { shotDir = (hf - 1) % 4; shotT = g_player.tick; }
    int head = (int)face;
    if (g_player.tick - shotT < 12) head = shotDir == 2 ? 0 : shotDir == 3 ? -1 : 1;
    body->m = Mat(); body->m.a = body->m.d = 0.8; body->scriptXform = true;   // (80%: and his hitbox, below)
    {   // the game's touch distance is sizes[a's s] + sizes[b's s]: the player's (s 1) at 80% in his runs
        static Object* arr = nullptr; static double base = 0;
        Value sz = V(a, "sizes");
        if (sz.isObj() && sz.o != arr) { arr = sz.o; base = num(arrGet(sz, 1)); }
        if (sz.isObj() && base > 0 && num(arrGet(sz, 1)) != base * 0.8) setMem(sz, Value(1.0), Value(base * 0.8));
    }
    // (hurt: the game blinks the player's clip, _alpha 0 / 100, while he can't be hit again)
    static uint32_t blinkT = 0;
    if (pc->cx.am < 0.99f) blinkT = g_player.tick;
    const bool hurt = blinkT && g_player.tick - blinkT < 12;
    // a charged shot fully charged (Brimstone, Chocolate Milk: the game's chaf, the image the charge began): sad too,
    // without blinking - the game shows it on Isaac's head, his is hidden (Brimstone: let go at round((fra - chaf) / 8)
    // over 4.7; Chocolate Milk: its damage grows until fra - chaf is 40)
    bool charged = false;
    {
        Value ups = V(a, "ups"), chaf = V(a, "chaf");
        const bool brim = num(arrGet(ups, 118)) > 0, milk = num(arrGet(ups, 69)) > 0;
        if ((brim || milk) && chaf.isNum()) charged = num(V(a, "fra")) - chaf.n >= (milk ? 40 : 36);
    }
    bumbaLookPose(body, head, face, moving ? phase : -1, hurt || charged);
    const double k = 0.8, ox = 0, oy = 0;
    // dying (the player's clip on its frame 6): he digs himself into the floor - shaking, sinking from his feet down,
    // clods of earth thrown up where he goes down
    static int dieT = 0;
    const bool dying = d.isObj() && d.o->kind == OK_CLIP && ((MovieClip*)d.o)->cur == 6;
    dieT = dying ? dieT + 1 : 0;
    static Str* kDirt = intern("__bumbadirt");
    DisplayObject* dirt = nullptr;
    for (DisplayObject* q : pc->kids) if (q->name == kDirt && !q->removed) dirt = q;
    if (dieT > 0) {
        const double yF = 3;   // (the floor line: his feet)
        double t = std::min(1.0, std::max(0.0, (dieT - 6) / 34.0)), sy = 1 - t;
        double shake = dieT < 44 ? 1.6 * std::sin(dieT * 2.1) * (1 - t * 0.5) : 0;
        body->m.d = k * sy; body->m.ty = yF - (yF - oy) * sy; body->m.tx = ox + shake;
        body->visible = sy > 0.02;
        if (!dirt) {
            MovieClip* dc = createEmptyMovieClip(pc, kDirt, 20001);
            if (dc) {
                static uint16_t clod = 0;   // (no mound: he sinks into the floor itself; only the clods fly)
                if (!clod) clod = partsShape({{ellipse(0, 0, 1, 0.8, 8), 0xff5b3d2au, 0xff1e140eu, 0.35f}});
                for (int i = 0; i < 4; i++) synthPut(dc, clod, 1 + i, 0, 0, ("c" + std::to_string(i)).c_str());
                dirt = dc;
            }
        }
        if (dirt) {
            MovieClip* dc = (MovieClip*)dirt;
            dc->m = Mat(); dc->m.tx = ox; dc->m.ty = yF; dc->scriptXform = true;
            int i = 0;
            for (DisplayObject* q : dc->kids) {
                // (clods: thrown up and falling back, one after another)
                double ct = (dieT - 6 - i * 6) / 14.0; int dir = (i % 2) ? 1 : -1;
                q->visible = ct > 0 && ct < 1;
                if (q->visible) { q->m = Mat(); q->m.a = q->m.d = 2.6 - i * 0.3; q->m.tx = dir * (6 + i * 3) * ct * 1.6; q->m.ty = -34 * ct * (1 - ct) * (1.2 - i * 0.15); q->scriptXform = true; }
                i++;
            }
        }
        if (d.isObj() && d.o->kind == OK_CLIP) for (DisplayObject* q : ((MovieClip*)d.o)->kids) g_snapOv[q].hide = true;   // (the player's own death: not seen)
        return;
    }
    body->visible = true;
    if (dirt) removeObject(dirt);
    // the player's own drawing: his body (bo) and head (d) hidden; the rest stays - his speech bubbles. Inside them,
    // what isn't his drawing stays too: the item he holds up ("it", its pose a clip of its own), Technology's laser
    // ("l") and Brimstone's beam ("z"), both in the head's eye clip
    if (d.isObj() && d.o->kind == OK_CLIP) {
        static Str* kBo = intern("bo"); static Str* kD = intern("d"); static Str* kIt = intern("it"); static Str* kL = intern("l"); static Str* kZ = intern("z");
        std::set<DisplayObject*> keep;   // (the kept clips and every clip above them)
        std::function<bool(DisplayObject*, int)> find = [&](DisplayObject* o, int depth) {
            bool any = false;
            if (o->name == kIt || ((o->name == kL || o->name == kZ) && depth >= 3)) any = true;
            else if (o->kind == OK_CLIP && depth < 7) for (DisplayObject* k : ((MovieClip*)o)->kids) any |= find(k, depth + 1);
            if (any) keep.insert(o);
            return any;
        };
        std::function<void(DisplayObject*)> hideBut = [&](DisplayObject* o) {
            if (o->name == kIt || o->name == kL || o->name == kZ) return;   // (kept whole)
            if (!keep.count(o)) { g_snapOv[o].hide = true; return; }
            if (o->kind == OK_CLIP) for (DisplayObject* k : ((MovieClip*)o)->kids) hideBut(k);
        };
        for (DisplayObject* k : ((MovieClip*)d.o)->kids) {
            if (find(k, 1)) hideBut(k);   // (a clip with the item or the laser in it: all of it but them)
            else if (k->name == kBo || k->name == kD) g_snapOv[k].hide = true;
        }
    }
}

// ---- the shop's prices x5 while he (or Penny Shot) shoots coins: paid in the balljunk wrapper (mod_thegone.cpp); the
// price shown on each thing for sale is the game's own label redrawn with the new price, in its own digits (taken
// from the labels of the shop's frames: 1 2 3 5 7 and the cent sign; a 0 drawn as a ring of the same stroke)
bool coinPrices() { return coinShots(); }
void hookBalljunk(const Value& a);   // (mod_thegone.cpp)
struct PGlyph { std::vector<Path> paths; float x0 = 0, x1 = 0, y0 = 0, y1 = 0; };
std::map<char, PGlyph> g_pg; FillStyle g_pgFill; uint16_t g_pgFor = 0;
uint16_t labelShapeOn(uint16_t shop, int sub) {   // (the shape at depth 1 of the shop sprite's frame)
    for (auto* p : placesOn(shop, sub)) if (p->depth == 1) { CharDef* c = g_movie.get(p->id); if (c && c->type == CH_SHAPE) return p->id; }
    return 0;
}
void learnPriceGlyphs(uint16_t shop) {
    if (g_pgFor == shop) return;
    g_pgFor = shop; g_pg.clear();
    for (int sub = 1; sub < (int)(sizeof kShopPrice / sizeof kShopPrice[0]); sub++) {
        int price = kShopPrice[sub]; if (price <= 0) continue;
        uint16_t id = labelShapeOn(shop, sub); if (!id) continue;
        ShapeDef* sd = (ShapeDef*)g_movie.get(id); shapeEnsure(sd);
        std::vector<SubP> all;
        for (auto& L : sd->layers) for (size_t f = 0; f < L.fillPaths.size(); f++) {
            if (f < L.fills.size() && sub == 1) g_pgFill = L.fills[f];   // (the labels' white; some are drawn in red)
            for (auto& sp : subpaths(L.fillPaths[f])) all.push_back(sp);
        }
        std::sort(all.begin(), all.end(), [](const SubP& a, const SubP& b) { return a.x0 < b.x0; });
        std::vector<PGlyph> gl;
        for (auto& sp : all) {
            if (!gl.empty() && sp.x0 < gl.back().x1 - 1.5) { PGlyph& g = gl.back(); g.paths.push_back(sp.p); g.x1 = std::max(g.x1, sp.x1); g.y0 = std::min(g.y0, sp.y0); g.y1 = std::max(g.y1, sp.y1); }
            else { PGlyph g; g.paths.push_back(sp.p); g.x0 = sp.x0; g.x1 = sp.x1; g.y0 = sp.y0; g.y1 = sp.y1; gl.push_back(g); }
        }
        std::string chars = std::to_string(price) + "c";
        if (gl.size() != chars.size()) continue;
        for (size_t i = 0; i < chars.size(); i++) if (!g_pg.count(chars[i])) g_pg[chars[i]] = gl[i];
    }
    if (!g_pg.count('0') && g_pg.count('5') && g_pg.count('1')) {   // a 0: a ring, the height of a 5, the stroke of a 1
        const PGlyph& f = g_pg['5']; double st = (g_pg['1'].x1 - g_pg['1'].x0) * 0.8;
        double cx = (f.x0 + f.x1) / 2, cy = (f.y0 + f.y1) / 2, rx = (f.x1 - f.x0) / 2, ry = (f.y1 - f.y0) / 2;
        Path ring; const int n = 24;
        for (int k = 0; k <= n; k++) { double t = 2 * kPi * k / n; ring.verbs.push_back(k ? 1 : 0); ring.pts.push_back((float)(cx + std::cos(t) * rx)); ring.pts.push_back((float)(cy + std::sin(t) * ry)); }
        for (int k = 0; k <= n; k++) { double t = -2 * kPi * k / n; ring.verbs.push_back(k ? 1 : 0); ring.pts.push_back((float)(cx + std::cos(t) * (rx - st))); ring.pts.push_back((float)(cy + std::sin(t) * (ry - st))); }
        PGlyph z; z.paths.push_back(ring); z.x0 = f.x0; z.x1 = f.x1; z.y0 = f.y0; z.y1 = f.y1; g_pg['0'] = z;
    }
    if (getenv("ISAAC_BUMBALOG")) { std::string k; for (auto& kv : g_pg) k += kv.first; logf("bumba: price digits: %s\n", k.c_str()); }
}
// the label for `price`, centred where the game's label `orig` is
uint16_t priceLabel(int price, uint16_t orig) {
    static std::map<std::pair<int, uint16_t>, uint16_t> cache;
    auto key = std::make_pair(price, orig); auto it = cache.find(key); if (it != cache.end()) return it->second;
    std::string chars = std::to_string(price) + "c";
    for (char ch : chars) if (!g_pg.count(ch)) return cache[key] = 0;
    ShapeDef* od = (ShapeDef*)g_movie.get(orig);
    double ocx = (od->bounds.x0 + od->bounds.x1) / 2;
    const double gap = 1.6;
    double w = -gap; for (char ch : chars) w += g_pg[ch].x1 - g_pg[ch].x0 + gap;
    auto* sd = new ShapeDef(); sd->type = CH_SHAPE; ShapeLayer L; L.fills.push_back(g_pgFill); Path out;
    double x = ocx - w / 2; float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    for (char ch : chars) {
        const PGlyph& g = g_pg[ch];
        for (const Path& p : g.paths) {
            out.verbs.insert(out.verbs.end(), p.verbs.begin(), p.verbs.end());
            for (size_t k = 0; k < p.pts.size(); k += 2) {
                float X = (float)(p.pts[k] - g.x0 + x), Y = p.pts[k + 1];
                out.pts.push_back(X); out.pts.push_back(Y);
                bx0 = std::min(bx0, X); by0 = std::min(by0, Y); bx1 = std::max(bx1, X); by1 = std::max(by1, Y);
            }
        }
        x += g.x1 - g.x0 + gap;
    }
    L.fillPaths.push_back(out); sd->layers.push_back(L); sd->bounds = {bx0, by0, bx1, by1};
    return cache[key] = synthAddChar(sd);
}
std::map<uint16_t, MovieClip*> g_labelArt;   // (one picture per label shape, kept)
void shopTick(const Value& a) {
    if (!coinPrices() || truthy(V(a, "satan"))) return;
    hookBalljunk(a);
    Value balls = V(a, "ball");
    if (!balls.isObj() || balls.o->kind != OK_ARRAY) return;
    for (const Value& b : ((Array*)balls.o)->el) {
        if (!b.isObj() || num(V(b, "s")) != 5 || truthy(V(b, "done"))) continue;
        Value d = V(b, "d"), dd = V(d, "d");
        if (!d.isObj() || d.o->kind != OK_CLIP || ((MovieClip*)d.o)->cur != 15 || !dd.isObj() || dd.o->kind != OK_CLIP) continue;
        MovieClip* sc = (MovieClip*)dd.o;
        int sub = sc->cur;
        if (sub < 0 || sub >= (int)(sizeof kShopPrice / sizeof kShopPrice[0]) || kShopPrice[sub] <= 0) continue;
        learnPriceGlyphs(sc->charId);
        uint16_t orig = labelShapeOn(sc->charId, sub), lab = orig ? priceLabel(kShopPrice[sub] * 5, orig) : 0;
        if (!lab) continue;
        MovieClip*& art = g_labelArt[lab];
        if (!art) { art = newArt(); hold(art); synthPut(art, lab, 1, 0, 0); }
        for (DisplayObject* k : sc->kids) if (k->kind == OK_SHAPE && k->charId == orig) g_snapOv[k].hide = true;
        g_snapOv[sc].extra = art;
    }
}

// ---- the treasure rooms' items cost 25 cents while he (or Penny Shot) shoots coins: paid in the balljunk wrapper
// (mod_thegone.cpp; once paid, a pedestal's items - an active item swapped there - are free), the price drawn under
// each pedestal as the shop draws its own (its label for 15 cents, redrawn with 25)
const int kTreasurePrice = 25;
bool treasureRoom() { Value R = root(); double lev = num(V(R, "lev"), -1); return lev == num(V(R, "boner"), -99) || lev == num(V(R, "boner2"), -99); }
bool treasureForSale(const Value& b) {
    if (!coinPrices() || !treasureRoom() || !b.isObj() || num(V(b, "s")) != 5 || truthy(V(b, "done")) || truthy(V(b, "empty")) || truthy(getMemK(b, intern("__bpaid")))) return false;
    Value d = V(b, "d");
    return d.isObj() && d.o->kind == OK_CLIP && ((MovieClip*)d.o)->cur == 10 && num(V(b, "it")) > 0;
}
void treasureTick(const Value& a) {
    if (!coinPrices() || !treasureRoom()) return;
    hookBalljunk(a);
    Value balls = V(a, "ball");
    if (!balls.isObj() || balls.o->kind != OK_ARRAY) return;
    for (const Value& b : ((Array*)balls.o)->el) {
        if (!treasureForSale(b)) continue;
        MovieClip* dc = (MovieClip*)V(b, "d").o;
        // (the shop's label clip: the one named d on the pedestal's frame 15)
        const PlaceCmd* shopPl = nullptr;
        for (auto* pl : placesOn(dc->charId, 15)) if (pl->hasId && pl->name && pl->name->s == "d") shopPl = pl;
        if (!shopPl) continue;
        learnPriceGlyphs(shopPl->id);
        uint16_t orig = labelShapeOn(shopPl->id, 4), lab = orig ? priceLabel(kTreasurePrice, orig) : 0;
        if (!lab) continue;
        static std::map<uint16_t, MovieClip*> arts;
        MovieClip*& art = arts[lab];
        if (!art) {
            art = newArt(); hold(art);
            MovieClip* in = createEmptyMovieClip(art, intern("l"), 1);
            if (in) { in->m = shopPl->hasMatrix ? shopPl->m : Mat(); in->scriptXform = true; synthPut(in, lab, 1, 0, 0); }
        }
        g_snapOv[dc].extra = art;
    }
}

// ---- no beggars in his runs (pickups of frame 8: the beggar, col 2, the shell game one, 10, the devil beggar, 31)
void beggarsTick(const Value& a) {
    Value balls = V(a, "ball");
    if (!balls.isObj() || balls.o->kind != OK_ARRAY) return;
    for (const Value& b : ((Array*)balls.o)->el) {
        if (!b.isObj() || num(V(b, "s")) != 5 || truthy(V(b, "done"))) continue;
        Value d = V(b, "d");
        if (!d.isObj() || d.o->kind != OK_CLIP || ((MovieClip*)d.o)->cur != 8) continue;
        double col = num(V(b, "col"));
        if (col == 2 || col == 10 || col == 31) {
            S(b, "done", VTRUE);
            if (b.o->isDisplay()) ((DisplayObject*)b.o)->visible = false;
            if (getenv("ISAAC_BUMBALOG")) logf("bumba: a beggar (%g) taken away\n", col);
        }
    }
}

// ---- the start of his run: Isaac without the D6, one red heart and two soul hearts, 20 coins
void bumbaStartRun(const Value& a) {
    Value R = root(), p = V(a, "player");
    if (!p.isObj()) return;
    S(R, "it", Value(0.0)); S(R, "itc", Value(1.0));
    S(R, "wtfuuz", VTRUE);   // (the game's "already given" mark for Isaac's D6)
    for (const Value& u : {V(R, "ups"), V(a, "ups")}) if (u.isObj() && num(arrGet(u, 105)) > 0) setMem(u, Value(105.0), Value(0.0));
    { Value c = V(R, "cols"); if (c.isObj() && c.o->kind == OK_ARRAY) { auto& el = ((Array*)c.o)->el; for (size_t i = 0; i < el.size();) if (num(el[i]) == 105) el.erase(el.begin() + i); else i++; } }
    // heart containers: the game works them out every image from the character's own (Isaac 3) and the items'
    // (ups[22] Lunch...): the difference goes into ups[22], they are filled after that (Challenge Lab's way)
    {
        Value u1 = V(R, "ups"), u2 = V(a, "ups");
        if (u1.isObj()) setMem(u1, Value(22.0), Value(num(arrGet(u1, 22)) - 2));
        if (u2.isObj() && u2.o != u1.o) setMem(u2, Value(22.0), Value(num(arrGet(u2, 22)) - 2));
        s_bFill = 3; s_bSoulWait = 4;
    }
    S(R, "coins", Value(5.0)); S(R, "bombs", Value(0.0)); S(R, "keys", Value(0.0));
    if (bunlocked(B_CONTACT) || clabCharacter() == 8) {   // (a Daily Run: always, the same run for everyone) Mom's Contact, as the game gives a character's starting items
        giveStartItem(a, 110);
    }
    logf("bumba: a run as Bumba\n");
}
void bumbaFillTick(const Value& a) {
    if (s_bSoulWait > 0 && --s_bSoulWait == 0) S(root(), "armor", Value(2.0));
    if (s_bFill <= 0 || --s_bFill > 0) return;
    Value p = V(a, "player");
    double m = num(V(p, "mhp"), 0);
    if (p.isObj() && m > 0) { S(p, "hp", Value(m)); S(root(), "hp", Value(m)); }
}

// ---- his unlocks: 99 coins at once (any run), and the endings of his runs
uint32_t s_bTrackSerial = 0xffffffffu; bool s_bEnded = false;
void bumbaTrack(const Value& a, bool inGame, int rootFrame) {
    Value R = root();
    if (s_bTrackSerial != modsRunSerial()) { s_bTrackSerial = modsRunSerial(); s_bEnded = false; }
    if (inGame && num(V(R, "coins")) >= 99 && clabCharacter() < 0) bunlock(B_BUMBA);
    bool ending = rootFrame >= 9 && rootFrame <= 40;
    if (!ending) { s_bEnded = false; return; }
    if (s_bEnded || !bumbaRunNow()) return;
    s_bEnded = true;
    int chaps = (int)num(V(R, "chaps")), e = chaps >= 11 ? 5 : chaps >= 9 ? (truthy(V(R, "altchap")) ? 3 : 4) : chaps >= 7 ? 2 : 1;
    if (e == 1) bunlock(B_CONTACT);     // Mom
    if (e == 3) bunlock(B_FRIEND);      // Isaac
    if (e == 4) bunlock(B_PIGGY);       // Satan
    if (e == 5) bunlock(B_PENNY);       // ???
}

void bumbaItemsTick(const Value& a, bool play);   // (below: Piggy Bomb, Penny Shot, Bumba Friend)
void bumbaTickImpl(const ModInfo&) {
    if (game() == "og") return;
    extrasTick();
    { static bool chained = false; if (!chained) { chained = true; kBPlaysp = intern("playsp"); s_bPrevGuard = g_writeGuard; g_writeGuard = bumbaGuard; } }   // (once: the guards are a chain)
    Value R = root();
    int frame = vm.root->kind == OK_CLIP ? ((MovieClip*)vm.root)->cur : 0;
    Value a = V(R, "a");
    bool inGame = false, play = recompInGameplay(&inGame);
    bool newRun = truthy(V(R, "newstartt"));
    static uint32_t serial = 0; bool restarted = modsRunSerial() != serial; serial = modsRunSerial();
    if (s_bRunning && (frame == 5 || newRun || restarted)) { s_bRunning = false; s_bumbaRun = false; }
    if (!s_bRunning && play && !newRun && frame != 5 && !continuumResuming()) {   // (a run Continuum brings back: bumbaResume)
        s_bRunning = true;
        { int lab = clabCharacter(); s_bumbaRun = lab >= 0 ? lab == 8 : s_selX == X_BUMBA && bunlocked(B_BUMBA); }   // (a Challenge Lab / Daily Run: its own character)
        if (s_bumbaRun) bumbaStartRun(a);
        s_bTicks = 0;
    }
    bumbaTrack(a, inGame, frame);
    if (!inGame || !a.isObj()) return;
    hookGameFn(g_bwPlff, a, wBPlff); hookGameFn(g_bwCoincol, a, wBCoincol); hookGameFn(g_bwFriends, a, wBFriends); hookGameFn(g_bwCreate, a, wBCreate); hookGameFn(g_bwBallhit, a, wBBallhit);
    if (bumbaRunNow()) {
        bool fresh = g_bwFirr.a != a.o;
        hookGameFn(g_bwDmgdo, a, wBDmgdo); hookGameFn(g_bwSpid, a, wBSpid); hookGameFn(g_bwFirr, a, wBFirr); hookGameFn(g_bwPlayc, a, wBPlayc);
        // (a new room, or his run just started: the tears' delay worked out again, with the wrapper there)
        if (fresh && g_bwFirr.a == a.o) { Value p = V(a, "player"); if (p.isObj()) call(a, "firr", {p}); }
    }
    for (const Drop& d : s_drops) { if (d.temp) dropTemp(d.x, d.y, d.col); else dropCoin(d.x, d.y, d.col); }
    s_drops.clear();
    coinsTick();
    shopTick(a);
    treasureTick(a);
    bumbaItemsTick(a, play);
    if (!bumbaRunNow()) return;
    stripD6(a, ++s_bTicks < 450);
    bumbaFillTick(a);
    beggarsTick(a);
    bodyTick(a);
}

// ============================================================ his items
// ---- pictures: coloured (pedestals, the HUD) and as the collection's grey drawings (sketch); unit size, centred
// Piggy Bomb: the owner's own picture, pixel for pixel (32 x 32, the pig in x 5-27, y 9-25), each run of pixels of a
// colour a rectangle (a hair larger, so no seams show between them)
const char* const kPiggyPx[] = {
    "...........kkkkkkkk.k....k......",
    ".........kkkkkkkkkkkkkk.kkk.....",
    "........kkkpppppppmkmkkkkdkk....",
    ".......kkppmdkkkdmkmpkmkddkk....",
    "......kkppppppppppkppmppkkk.....",
    "......kkppppppppppmpppppmkk.....",
    ".....kkppppppppppppppppppmkk....",
    ".....kkpppppppppppwkpppppwkk....",
    ".....kkpppppppppppkkppddpkkk....",
    ".....kkmpppppppppppppddddmkk....",
    "......kkpppppppppppppdkdkmkk....",
    "......kkmkmmmmpppmmmmddddkk.....",
    ".....kkmppkmmmmppmmmmmmkkk......",
    ".....kkmppmkkkkmppkkkkkdkk......",
    "......kkmpmkdddkmpmkkddddkk.....",
    ".......kkkkkkkkkkkkkkkkkkk......",
    "........kkk.kkk.kkkk.kkkk.......",
};
uint16_t piggyShape(double size, bool sketch) {   // size: the pig's width; centred on 0, 0
    static std::map<std::pair<int, bool>, uint16_t> cache;
    auto key = std::make_pair((int)std::lround(size * 100), sketch);
    if (cache.count(key)) return cache[key];
    auto col = [](char ch) -> uint32_t {
        switch (ch) { case 'k': return 0xff030100u; case 'p': return 0xffc0703cu; case 'm': return 0xffc75a15u; case 'd': return 0xffae4b0du; case 'w': return 0xff919191u; }
        return 0;
    };
    const int rows = sizeof kPiggyPx / sizeof kPiggyPx[0];
    const double px = size / 23.0, x0 = -(5 + 23 / 2.0) * px, y0 = -(rows / 2.0) * px, eps = px * 0.04;
    std::vector<Part> parts;
    for (int y = 0; y < rows; y++) {
        const char* r = kPiggyPx[y];
        for (int x = 0; r[x];) {
            char ch = r[x]; int e = x; while (r[e] == ch) e++;
            if (ch != '.') {
                uint32_t c = col(ch); if (sketch) c = greyArgb(c);
                double ax = x0 + x * px - eps, bx = x0 + e * px + eps, ay = y0 + y * px - eps, by = y0 + (y + 1) * px + eps;
                parts.push_back({{(float)ax, (float)ay, (float)bx, (float)ay, (float)bx, (float)by, (float)ax, (float)by}, c});
            }
            x = e;
        }
    }
    return cache[key] = partsShape(parts);
}
// Penny Shot as a grey drawing: a coin in the floor coins' perspective with its cent sign
uint16_t pennySketch(double size) {
    auto P = [&](const std::vector<float>& v) { return xf(v, size, 0, 0); };
    float lw = (float)(size * 0.05);
    std::vector<Part> p;
    p.push_back({P(ellipse(0, 0.08, 0.42, 0.24)), 0xffb4afa8u, kInk, lw});   // its edge
    p.push_back({P(ellipse(0, 0.0, 0.42, 0.24)), 0xffcfcac3u, kInk, lw});    // its face
    p.push_back({P(arcBand(0, 0, 0.07, 0.12, 0.9, 5.4)), kInk});             // the cent sign
    p.push_back({P(box(-0.012, -0.17, 0.022, 0.17)), kInk});
    return partsShape(p);
}
// a pink bow (Bumba Friend's), w wide, centred on its knot, in the game's way of drawing: thick black outline, a
// darker fold and a light spot on each loop, two short tails
std::vector<float> lobe(double side) {   // a loop: an oval pinched towards the knot (side -1 left, 1 right)
    std::vector<float> v; const double cx = 0.27 * side, cy = -0.03, rx = 0.25, ry = 0.21;
    for (int i = 0; i < 26; i++) {
        double t = 2 * kPi * i / 26, x = std::cos(t), y = std::sin(t);
        double inner = std::max(0.0, -x * side);   // (towards the knot: narrower)
        v.push_back((float)(cx + x * rx)); v.push_back((float)(cy + y * ry * (1 - 0.62 * inner)));
    }
    return v;
}
uint16_t bowShape(double w, bool sketch, double lwAbs = 0) {   // (lwAbs: the outline's width, when it must match)
    auto P = [&](const std::vector<float>& v) { return xf(v, w, 0, 0); };
    const uint32_t line = sketch ? kInk : 0xff000000u;
    const uint32_t fill = sketch ? 0xffd6d2cbu : 0xffff6fb4u, shade = sketch ? 0xffb8b3acu : 0xffd04b8eu, light = sketch ? 0xffe8e4dfu : 0xffffb6dbu, knot = sketch ? 0xffc4bfb8u : 0xffe4569du;
    const float lw = (float)(lwAbs > 0 ? lwAbs : w * (sketch ? 0.07 : 0.16));
    std::vector<std::vector<float>> parts = {
        P({-0.04f, 0.04f, -0.2f, 0.36f, -0.09f, 0.33f, 0.0f, 0.1f}), P({0.04f, 0.04f, 0.2f, 0.36f, 0.09f, 0.33f, 0.0f, 0.1f}),   // tails
        P(lobe(-1)), P(lobe(1)), P(ellipse(0, 0, 0.1, 0.11, 14))};
    std::vector<Part> p;
    for (auto& v : parts) p.push_back({v, line, line, lw});   // (the outline, under all of it)
    p.push_back({parts[0], shade}); p.push_back({parts[1], shade});
    p.push_back({parts[2], fill}); p.push_back({parts[3], fill});
    p.push_back({P(ellipse(-0.17, 0.0, 0.07, 0.09, 12)), shade}); p.push_back({P(ellipse(0.17, 0.0, 0.07, 0.09, 12)), shade});   // the folds
    p.push_back({P(ellipse(-0.33, -0.1, 0.06, 0.04, 10)), light}); p.push_back({P(ellipse(0.31, -0.1, 0.06, 0.04, 10)), light});
    p.push_back({parts[4], knot});
    return partsShape(p);
}
// the bow on a Bum Friend drawing `h` high whose top is at `top`: tied on the top of his head, a little to the side
// and tilted, as part of him
void putBow(MovieClip* into, int depth, double h, double top, bool sketch, double lwAbs) {
    DisplayObject* b = synthPut(into, bowShape(h * 0.46, sketch, lwAbs), depth, 0, 0);
    if (!b) return;
    const double a = 0.2;   // (radians: tilted a little; the bow mirrored, as on his head in play)
    b->m = Mat(); b->m.a = -std::cos(a); b->m.b = -std::sin(a); b->m.c = -std::sin(a); b->m.d = std::cos(a);
    b->m.tx = h * 0.17; b->m.ty = top + h * 0.1; b->scriptXform = true;
}
// ---- Bumba's look (and his friend's): the owner's own pictures (mod_bumba_art.inc: facing right, mirrored for left,
// and from behind), with the pink bow tied on his head, and his own shadow. In the player's units, his feet (the
// hitbox) at 0, 0, as tall as Isaac. Clips: "sh" the shadow, "v" the picture: "r" facing right / "k" from behind,
// with their bows "br" / "bk".
#include "mod_bumba_art.inc"
const double kPicS = 0.5;   // (108 pixels high: 54 units, -49 to +5)
uint16_t bumbaPicShape(const BPixRun* runs, size_t n) {   // (pixels of 1 unit; opaque runs a hair wider: no seams)
    std::vector<Part> parts; parts.reserve(n);
    for (size_t i = 0; i < n; i++) {
        const BPixRun& r = runs[i]; const float e = (r.argb >> 24) == 255 ? 0.04f : 0;
        float x0 = r.x - e, x1 = r.x + r.n + e, y0 = r.y - e, y1 = r.y + 1 + e;
        parts.push_back({{x0, y0, x1, y0, x1, y1, x0, y1}, r.argb});
    }
    return partsShape(parts);
}
void bumbaLookBuild(MovieClip* c) {
    static uint16_t shSh = 0, picR = 0, picB = 0, picH = 0, bow = 0;
    if (!shSh) {
        shSh = partsShape({{ellipse(0, 3, 14, 4.8), 0x55000000u}});
        picR = bumbaPicShape(kBumbaPicR, sizeof kBumbaPicR / sizeof kBumbaPicR[0]);
        picB = bumbaPicShape(kBumbaPicB, sizeof kBumbaPicB / sizeof kBumbaPicB[0]);
        picH = bumbaPicShape(kBumbaPicH, sizeof kBumbaPicH / sizeof kBumbaPicH[0]);
        bow = bowShape(24, false);
    }
    synthPut(c, shSh, 1, 0, 0, "sh");
    MovieClip* v = createEmptyMovieClip(c, intern("v"), 2);
    if (!v) return;
    auto pic = [&](uint16_t id, int depth, double cx, const char* name) {   // (cx: the head's middle in the picture)
        if (DisplayObject* q = synthPut(v, id, depth, 0, 0, name)) { q->m = Mat(); q->m.a = q->m.d = kPicS; q->m.tx = -cx * kPicS; q->m.ty = -49; q->scriptXform = true; }
    };
    pic(picR, 1, 49.5, "r"); pic(picB, 2, 43.5, "k"); pic(picH, 5, 49.5, "s");
    auto putB = [&](int depth, double side, const char* name) {   // (on top of his head, to one side, tilted)
        if (DisplayObject* b = synthPut(v, bow, depth, 0, 0, name)) {
            const double a = 0.45 * side;   // (the bow mirrored: its loops rise toward the middle of his head)
            b->m = Mat(); b->m.a = -std::cos(a) * side; b->m.b = -std::sin(a) * side; b->m.c = -std::sin(a); b->m.d = std::cos(a);
            b->m.tx = 6.5 * side; b->m.ty = -46; b->scriptXform = true;
        }
    };
    putB(6, 1, "br"); putB(7, -1, "bk");
}
// head: 1 facing right, -1 facing left, 0 seen from behind (shooting up: his bow on the left); body: unused (the
// pictures are whole); walk: the step's phase (moving: a little bob) or < 0 (standing)
void bumbaLookPose(MovieClip* c, int head, double body, double walk, bool hurt) {
    (void)body;
    static Str* kS = intern("s");
    static Str* kV = intern("v"); static Str* kR = intern("r"); static Str* kK = intern("k"); static Str* kBR = intern("br"); static Str* kBK = intern("bk");
    double bob = walk >= 0 ? std::fabs(std::sin(walk)) * 1.3 : 0;
    for (DisplayObject* k : c->kids) if (k->name == kV && k->kind == OK_CLIP) {
        k->m = Mat(); k->m.a = head < 0 ? -1 : 1; k->m.ty = -bob; k->scriptXform = true;
        for (DisplayObject* q : ((MovieClip*)k)->kids) {
            if (q->name == kR) q->visible = head != 0 && !hurt;
            if (q->name == kS) q->visible = head != 0 && hurt;   // (sad while he blinks after a hit)
            if (q->name == kBR) q->visible = head != 0;
            if (q->name == kK || q->name == kBK) q->visible = head == 0;
        }
    }
}
void bumbaItemArt(int k, MovieClip* c, double cx, double cy, double size, bool sketch) {
    if (k == 3) synthPut(c, piggyShape(size * 0.92, sketch), 1, cx, cy);
    else if (k == 4) {
        if (sketch) synthPut(c, pennySketch(size * 0.9), 1, cx, cy);
        else if (MovieClip* h = coinClip(c, 1, 1, size * 0.56)) { h->m = Mat(); h->m.tx = cx; h->m.ty = cy; h->scriptXform = true; }
    } else if (k == 5) {
        MovieClip* h = createEmptyMovieClip(c, intern("__friend"), 1);
        if (!h) return;
        const double sc = size * 1.0 / 64;   // (his look: from the bow's top, -58, to the shadow's bottom, 7)
        h->m = Mat(); h->m.a = h->m.d = sc; h->m.tx = cx; h->m.ty = cy + 25.5 * sc; h->scriptXform = true;
        bumbaLookBuild(h); bumbaLookPose(h, 1, 1, -1);
        if (sketch) greyify(h);
    }
}
// (a card's picture as the others' are drawn: its pictures' grey made a pencil drawing - the black outline the
// card's ink, the rest pale, toward the paper)
void cardPencil(DisplayObject* h, uint32_t ink) {
    const float k = (float)(((ink >> 16) & 255) * 0.3 + ((ink >> 8) & 255) * 0.59 + (ink & 255) * 0.11);
    const float m = (238 - k) / 140.0f, a = k - 98 * m;   // (greyify's greys run 98 - black - to 238 - white)
    h->cx = CX(); h->cx.rm = h->cx.gm = h->cx.bm = m; h->cx.ra = h->cx.ga = h->cx.ba = a; h->scriptColor = true;
}
void bumbaSecretPic(int u, MovieClip* c, int& dp, double cx, double cy, double ph, uint32_t ink) {
    if (u == B_BUMBA) {   // himself: the Bum Friend's grey drawing, large
        MovieClip* h = createEmptyMovieClip(c, intern("__pic"), dp++);
        if (h) { const double sc = ph * 0.9 / 64; h->m = Mat(); h->m.a = h->m.d = sc; h->m.tx = cx; h->m.ty = cy + 25.5 * sc; h->scriptXform = true; bumbaLookBuild(h); bumbaLookPose(h, 1, 1, -1); greyify(h); cardPencil(h, ink); }
    } else if (u == B_CONTACT) {   // Mom's Contact: the collection's drawing of it (item 110)
        if (!g_sketchSprite) return;
        RectF r; double s = 1, ox = 0, oy = 0;
        if (frameBounds(g_sketchSprite, 110, r)) { s = ph * 0.8 / std::max(1.0, std::max(r.y1 - r.y0, r.x1 - r.x0)); ox = cx - (r.x0 + r.x1) / 2 * s; oy = cy - (r.y0 + r.y1) / 2 * s; }
        DisplayObject* m = synthPut(c, g_sketchSprite, dp++, 0, 0);
        if (m) { if (m->kind == OK_CLIP) gotoFrame((MovieClip*)m, 110, true); m->m = Mat(); m->m.a = m->m.d = s; m->m.tx = ox; m->m.ty = oy; m->scriptXform = true; }
    } else {   // the items: their grey drawings
        int k = u == B_FRIEND ? 5 : u == B_PIGGY ? 3 : 4;
        MovieClip* h = createEmptyMovieClip(c, intern("__pic"), dp++);
        if (h) { bumbaItemArt(k, h, cx, cy, ph * 0.95, false); greyify(h); cardPencil(h, ink); }   // (the grey of its coloured picture, as in the collection)
    }
}

// ---- the items in a run
bool s_hadPenny = false, s_hadFriend = false; uint32_t s_itemsSerial = 0xffffffffu;
double s_prevIt = 0, s_prevItc = 0;
// Bumba Friend: a small Bumba with a pink bow, following where the player was a moment ago; he shoots a free coin
// (a Brother Bobby tear) when the player shoots, a little less often than Brother Bobby
MovieClip* g_friend = nullptr; Object* g_friendA = nullptr; uint32_t s_friendNext = 0;
std::vector<std::pair<double, double>> s_trail;
uint32_t s_friendShotT = 0; int s_friendShotDir = 1;
void friendShoot(const Value& dirTear) {
    if (!g_friend || g_friend->removed || g_player.tick < s_friendNext) return;
    Value a = gameA();
    if (!a.isObj() || a.o != g_friendA) return;
    double vx = num(V(dirTear, "xbew")), vy = num(V(dirTear, "ybew")), l = std::sqrt(vx * vx + vy * vy);
    if (l < 0.01) return;
    vx = vx / l * 10; vy = vy / l * 10;
    s_friendShotT = g_player.tick; s_friendShotDir = std::fabs(vy) > std::fabs(vx) ? (vy < 0 ? 0 : 1) : (vx < 0 ? -1 : 1);
    // (his coin: as the player's, one he can pay for - paid by the player one time in two; with none, a free penny)
    Value R = root();
    double coins = num(V(R, "coins"));
    int col = pickCoin(coins); bool paid = col > 0 && rnd(2) == 0;
    if (!col) col = 1;
    if (paid) S(R, "coins", Value(coins - kCoinCost[col]));
    s_friendNext = g_player.tick + (uint32_t)std::lround(22 * kCoinDelay[col] / kCoinDelay[2]);   // (a little quicker than before; a penny sooner, a dime later)
    S(a, "babymode", Value(1.0));   // (create makes it a familiar's tear: 3.5 damage, its own look)
    s_friendShot = true;
    Value t = call(a, "create", {Value(g_friend->m.tx), Value(g_friend->m.ty), Value(0.0), Value(vx), Value(vy), Value(0.0), Value(2.0)});
    s_friendShot = false;
    S(a, "babymode", VUNDEF);
    // (0.9 times a player's coin of the same kind)
    if (t.isObj()) { S(t, "dmg", Value(num(call(a, "dmgdo", {}), 3.5) * kCoinDmg[col] * kFriendDmg)); makeCoin(t, col, !paid); }
}
void friendTick(const Value& a) {
    Value p = V(a, "player");
    if (!p.isObj()) return;
    double px = num(V(p, "xp")), py = num(V(p, "yp"));
    if (!g_friend || g_friend->removed || g_friendA != a.o) {
        if (!g_friend) gcAddRoot((GcObj**)&g_friend), gcAddRoot((GcObj**)&g_friendA);
        g_friend = a.o->kind == OK_CLIP ? createEmptyMovieClip((MovieClip*)a.o, intern("__bumbafriend"), 99000) : nullptr;
        g_friendA = a.o; s_trail.clear();
        if (!g_friend) return;
        MovieClip* h = createEmptyMovieClip(g_friend, intern("b"), 1);   // (Bumba's look, smaller)
        if (h) { h->m = Mat(); h->m.a = h->m.d = 0.62; h->scriptXform = true; bumbaLookBuild(h); }
        g_friend->m = Mat(); g_friend->m.tx = px; g_friend->m.ty = py + 30; g_friend->scriptXform = true;
    }
    s_trail.push_back({px, py});
    if (s_trail.size() > 14) s_trail.erase(s_trail.begin());
    // (towards where the player was a moment ago; he can walk through him, as through the game's familiars)
    double tx = s_trail.front().first, ty = s_trail.front().second;
    double fx = g_friend->m.tx, fy = g_friend->m.ty, dx = tx - fx, dy = ty - fy, d = std::sqrt(dx * dx + dy * dy);
    if (d > 20) { fx += dx * (1 - 20 / d) * 0.3; fy += dy * (1 - 20 / d) * 0.3; }
    static double face = 1, phase = 0; if (dx > 0.5) face = 1; else if (dx < -0.5) face = -1;
    const bool moving = d > 22; if (moving) phase += 0.4; else phase = 0;
    int head = (int)face;   // (his head where he shoots, as Bumba's)
    if (g_player.tick - s_friendShotT < 14) head = s_friendShotDir;
    if (MovieClip* h = (MovieClip*)g_friend->childByName(intern("b"))) bumbaLookPose(h, head, face, moving ? phase : -1);
    g_friend->m = Mat(); g_friend->m.tx = fx; g_friend->m.ty = fy; g_friend->scriptXform = true;
    // (in front of or behind the player and the rest as the game sorts them: by how low they stand - its depth
    // round(yp) * 100 + 10030 + the ball's number; 99 for him, past the room's balls)
    static Object* sortedIn = nullptr; static double lastDepth = -1;
    double want = std::round(fy) * 100 + 10030 + 99;
    if (want != lastDepth || sortedIn != a.o) { lastDepth = want; sortedIn = a.o; swapDepths(g_friend, Value(want)); }
}
// Piggy Bomb: when used (its charge spent), a Dr. Fetus bomb with Mr. Mega's size and damage charges in a straight
// line at the nearest enemy; it explodes on what it hits (the game's own bomb), and 1 to 6 coins fall where it did
Object* g_piggies = nullptr;   // (an Array: the piggy bombs on their way)
Str* kPigArtK = nullptr; Str* kPigXK = nullptr; Str* kPigYK = nullptr; Str* kPigVXK = nullptr; Str* kPigVYK = nullptr; Str* kPigTK = nullptr;
void piggyLaunch(const Value& a) {
    Value p = V(a, "player");
    if (!p.isObj()) return;
    double px = num(V(p, "xp")), py = num(V(p, "yp")), vx = 0, vy = 1, best = 1e18;
    for (const Value& e : enemies(a)) {
        double dx = num(V(e, "xp")) - px, dy = num(V(e, "yp")) - py, d = dx * dx + dy * dy;
        if (d < best && d > 1) { best = d; vx = dx; vy = dy; }
    }
    if (best == 1e18) { double xb = num(V(p, "xbew")), yb = num(V(p, "ybew")); if (std::fabs(xb) + std::fabs(yb) > 0.5) { vx = xb; vy = yb; } }
    double l = std::sqrt(vx * vx + vy * vy); vx = vx / l * 9; vy = vy / l * 9;
    Value b = call(a, "create", {Value(px + vx * 2), Value(py + vy * 2), Value(0.0), Value(vx), Value(vy), Value(0.0), Value(2.0)});
    if (!b.isObj()) return;
    // (plff's Dr. Fetus bomb, with Mr. Mega)
    double dmg = num(call(a, "dmgdo", {}), 3.5);
    S(b, "s", Value(4.0)); call(a, "attach", {b, Value(4.0)});
    Value dd = V(V(b, "d"), "d"); if (dd.isObj()) call(dd, "gotoAndPlay", {Value(30.0)});
    S(b, "lfra", V(a, "fra")); S(b, "spl", Value(-10.0)); S(b, "flyby", VFALSE);
    S(b, "dmg", Value(dmg * 4 + 50)); S(b, "playbomb", VTRUE);
    call(a, "colorit", {b, Value(1.0), Value(1.0), Value(1.0), Value(0.0), Value(0.0), Value(0.0)});   // (a tear's tint: none)
    S(b, "_xscale", Value(123.0)); S(b, "_yscale", Value(123.0));
    S(b, "xbew", Value(vx)); S(b, "ybew", Value(vy));
    if (!g_piggies) { g_piggies = gcNew<Array>(); g_piggies->proto = protos::array; gcAddRoot((GcObj**)&g_piggies); kPigArtK = intern("__pigart"); kPigXK = intern("__pigx"); kPigYK = intern("__pigy"); kPigVXK = intern("__pigvx"); kPigVYK = intern("__pigvy"); kPigTK = intern("__pigt"); }
    setMemK(b, kPigVXK, Value(vx)); setMemK(b, kPigVYK, Value(vy)); setMemK(b, kPigTK, Value((double)g_player.tick));
    ((Array*)g_piggies)->el.push_back(b);
    call(root(), "soundy", {Value(mkstr("Fetus_Land_0.wav")), Value(100.0)});
    if (getenv("ISAAC_BUMBALOG")) { Value d0 = V(b, "d"); logf("bumba: Piggy Bomb launched (%.1f, %.1f) frame %d\n", vx, vy, d0.isObj() && d0.o->kind == OK_CLIP ? ((MovieClip*)d0.o)->cur : -1); }
}
void piggiesTick(const Value& a) {
    if (!g_piggies) return;
    auto& el = ((Array*)g_piggies)->el;
    Value balls = V(a, "ball");
    std::set<Object*> live;
    if (balls.isObj() && balls.o->kind == OK_ARRAY) for (const Value& b : ((Array*)balls.o)->el) if (b.isObj()) live.insert(b.o);
    for (size_t i = 0; i < el.size();) {
        Value b = el[i];
        Value d = V(b, "d");
        bool gone = !live.count(b.o) || truthy(V(b, "done")) || num(V(b, "s")) != 4 || !d.isObj();
        int fr = d.isObj() && d.o->kind == OK_CLIP ? ((MovieClip*)d.o)->cur : 0;
        // (its clip: frame 1 while it flies - the fuse burning in its own clip - then the explosion)
        bool boom = gone || fr != 1;
        if (boom) {
            double x = num(getMemK(b, kPigXK), num(V(b, "xp"))), y = num(getMemK(b, kPigYK), num(V(b, "yp")));
            int n = 1 + (int)rnd(6);
            for (int k = 0; k < n; k++) s_drops.push_back({x + (k % 3 - 1) * 14.0, y + (k / 3) * 12.0 - 6, rollDrop(1), false});
            if (getenv("ISAAC_BUMBALOG")) logf("bumba: Piggy Bomb exploded at %.0f,%.0f: %d coins\n", x, y, n);
            el.erase(el.begin() + i);
            continue;
        }
        i++;
        // charging: its speed kept (a thrown bomb slows down) and its fuse held, until it touches an enemy or can't go
        // on (a wall, a rock): then the fuse runs out at once - the game's own explosion
        double x = num(V(b, "xp")), y = num(V(b, "yp")), lx = num(getMemK(b, kPigXK), x), ly = num(getMemK(b, kPigYK), y);
        double vx = num(getMemK(b, kPigVXK)), vy = num(getMemK(b, kPigVYK));
        // (the first thing in its way, the player aside: an enemy or boss - its drawing's bounds -, a rock or anything
        // on the room's grid, a wall)
        bool hit = false;
        RectF me = stageBounds((DisplayObject*)d.o);
        for (const Value& e : enemies(a)) {
            double dx = num(V(e, "xp")) - x, dy = num(V(e, "yp")) - y;
            if (dx * dx + dy * dy < 28 * 28) { hit = true; break; }
            if (e.o->isDisplay() && me.valid()) {
                RectF r = stageBounds((DisplayObject*)e.o);
                double mx = (me.x0 + me.x1) / 2, my = (me.y0 * 0.3 + me.y1 * 0.7), sh = (me.x1 - me.x0) * 0.3;   // (its body, not its shadow's edges)
                if (r.valid() && mx > r.x0 - sh && mx < r.x1 + sh && my > r.y0 && my < r.y1 + sh * 0.5) { hit = true; break; }
            }
        }
        {
            double nx = x + vx * 1.3, ny = y + vy * 1.3;
            int cx = (int)std::lround(nx / 40), cy = (int)std::lround(ny / 40);
            if (cx < 2 || cx > 14 || cy < 4 || cy > 10) hit = true;
            else {
                Value lz = V(a, "levz");
                if (lz.isObj() && lz.o->kind == OK_ARRAY) { Value t = arrGet(lz, cx + 16 * cy); if (!t.isUndef() && num(t) != 0) hit = true; }
            }
        }
        double moved = std::sqrt((x - lx) * (x - lx) + (y - ly) * (y - ly)), age = g_player.tick - num(getMemK(b, kPigTK), g_player.tick);
        if (age > 3 && moved < 2.5) hit = true;   // (stopped)
        Value fuse = V(d, "d");
        if (fuse.isObj() && fuse.o->kind == OK_CLIP) {
            MovieClip* f = (MovieClip*)fuse.o;
            if (hit) { if (f->cur < f->def->nframes - 1) gotoFrame(f, f->def->nframes - 1, false); S(b, "xbew", Value(0.0)); S(b, "ybew", Value(0.0)); }
            else { if (f->cur > 40) gotoFrame(f, 30, false); S(b, "xbew", Value(vx)); S(b, "ybew", Value(vy)); }
        }
        setMemK(b, kPigXK, Value(x)); setMemK(b, kPigYK, Value(y));
        Value art = getMemK(b, kPigArtK);
        if (!art.isObj()) {
            MovieClip* c = newArt();
            synthPut(c, partsShape({{ellipse(0, 0, 14, 4.5), 0x55000000u}}), 1, 0, 1);   // (its shadow)
            MovieClip* w = createEmptyMovieClip(c, intern("w"), 2);   // (its feet at 0, 0: it squashes and stretches)
            if (w) synthPut(w, piggyShape(30, false), 1, 0, -11);
            art = Value((Object*)c); setMemK(b, kPigArtK, art);
        }
        {   // (charging: stretched forwards and squashed, in turn)
            MovieClip* c = (MovieClip*)art.o; static Str* kW = intern("w");
            for (DisplayObject* k : c->kids) if (k->name == kW) {
                double ph = age * 0.75, sx = 1 + 0.1 * std::sin(ph), sy = 1 - 0.09 * std::sin(ph);
                k->m = Mat(); k->m.a = sx; k->m.d = sy; k->scriptXform = true;
            }
        }
        SnapOv& o = g_snapOv[(DisplayObject*)d.o]; o.hideKids = true; o.extra = (DisplayObject*)art.o;
        { DisplayObject* ad = (DisplayObject*)art.o; ad->m = Mat(); ad->m.a = vx < 0 ? -1 : 1; ad->scriptXform = true; }
    }
}
// with his coins (Bumba or Penny Shot): a dime the first time in a floor's first room (it stays), two or three nickels
// the first time in its boss room (gone after 12 s, as the coins dropped by coins), on free places at random (marked in _root.levsav[900] / [901]: the game makes levsav again for every floor, and
// Continuum keeps it with a saved run - coming back to a run in its first room gives nothing again)
void floorCoinsTick(const Value& a) {
    static Object* room = nullptr; static double roomLev = -1;   // (a new room's clip can come at the old one's address)
    const double lev = num(V(root(), "lev"), -1);
    if ((room == a.o && roomLev == lev) || num(V(a, "fra")) < 3) return;
    room = a.o; roomLev = lev;
    if (!coinShots()) return;
    Value R = root(), sav = V(R, "levsav");
    if (!sav.isObj() || sav.o->kind != OK_ARRAY) return;
    // (a free place at random in the room)
    auto anywhere = [](double& x, double& y) { x = 90 + rnd(461); y = 185 + rnd(211); freeSpot(x, y); };
    const double coins = num(V(R, "coins"));
    if (!truthy(arrGet(sav, 900))) {   // the floor's first room, by his coins (it stays): under 20 a dime, 20 to 40 a
        setMem(sav, Value(900.0), VTRUE);   // nickel, more a penny half the time
        int col = coins < 20 ? 3 : coins <= 40 ? 2 : rnd(2) == 0 ? 1 : 0;
        if (col) { double x, y; anywhere(x, y); dropCoin(x, y, col); }
        if (getenv("ISAAC_BUMBALOG")) logf("bumba: the floor's coin: %d (he has %.0f)\n", col, coins);
    }
    if (num(V(R, "lev")) == num(V(R, "bossl"), -99) && !truthy(arrGet(sav, 901))) {   // the boss room (those go after a
        setMem(sav, Value(901.0), VTRUE);   // while): under 25 three nickels, 25 to 50 one, more a penny (1 in 8 a dime)
        int n = coins < 25 ? 3 : 1, col = coins <= 50 ? 2 : rnd(8) == 0 ? 3 : 1;
        for (int i = 0; i < n; i++) { double x, y; anywhere(x, y); s_drops.push_back({x, y, col}); }
        if (getenv("ISAAC_BUMBALOG")) logf("bumba: the boss room's coins: %d x %d (he has %.0f)\n", n, col, coins);
    }
}
void bumbaItemsTick(const Value& a, bool play) {
    Value R = root();
    if (s_itemsSerial != modsRunSerial()) { s_itemsSerial = modsRunSerial(); s_hadPenny = ownsBumbaItem(4); s_hadFriend = false; s_prevIt = num(V(R, "it")); s_prevItc = num(V(R, "itc")); }
    if (!play) return;
    floorCoinsTick(a);
    tempCoinsTick(a);
    // Penny Shot picked up: 10 coins (Bumba: 25, and up to two soul hearts)
    bool penny = ownsBumbaItem(4);
    if (penny && !s_hadPenny) {
        S(R, "coins", Value(std::min(99.0, num(V(R, "coins")) + (bumbaRunNow() ? 25 : 10))));
        if (bumbaRunNow()) {
            Value p = V(a, "player"); int n = (int)rnd(3);
            for (int k = 0; k < n; k++) call(a, "create", {Value(num(V(p, "xp")) + (k ? 30.0 : -30.0)), Value(num(V(p, "yp")) - 20), Value(0.0), Value(0.0), Value(0.0), Value(0.0), Value(5.01 + 3e-9)});
        }
        call(R, "soundy", {Value(mkstr("pennypickup.mp")), Value(100.0)});
    }
    s_hadPenny = penny;
    // Bumba Friend
    if (ownsBumbaItem(5)) friendTick(a);
    else if (g_friend && !g_friend->removed && g_friend->parent) { removeObject(g_friend); g_friend = nullptr; }
    // Piggy Bomb used: its charge spent
    double it = num(V(R, "it")), itc = num(V(R, "itc"));
    if (itemAvail(3) && s_prevIt == kPiggyShort && it == kPiggyShort && s_prevItc >= 1 && itc < 1) piggyLaunch(a);
    s_prevIt = it; s_prevItc = itc;
    piggiesTick(a);
}
