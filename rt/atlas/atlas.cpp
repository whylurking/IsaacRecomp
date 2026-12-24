// The Atlas inside the game: the room, sections, and the shared helpers. See app.h.
#include "app.h"
#include "../platform.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace atlas {
#include "atlas_data.inc"

const J& data() {
    static J d;
    static bool done = false;
    if (!done) { std::string s; for (auto* p : kAtlasDataParts) s += p; d = J::parse(s); done = true; }
    return d;
}
std::string sh(const std::string& s) {
    std::string o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else o += c; } return o;
}
// (the sections: sec_*.cpp)
Section* makeMods(); Section* makeChallenges(); Section* makeRuns(); Section* makeGenesis(); Section* makeSaves();

App::App(const Env& e) : env(e) {
    secs["mods"].reset(makeMods());
    if (Section* s = makeChallenges()) secs["challenges"].reset(s);
    if (Section* s = makeRuns()) secs["runs"].reset(s);
    if (Section* s = makeGenesis()) secs["genesis"].reset(s);
    if (Section* s = makeSaves()) secs["saves"].reset(s);
}

// ---- files
bool App::readFile(const std::string& path, std::string& out) const {
    FILE* f = fl::platformFopen(path, "rb"); if (!f) return false;
    out.clear(); char b[8192]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f); return true;
}
bool App::writeFile(const std::string& path, const std::string& d) const {
    std::string tmp = path + ".tmp";
    FILE* f = fl::platformFopen(tmp, "wb"); if (!f) return false;
    bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
    ok = fclose(f) == 0 && ok;
    if (!ok) { fl::platformRemove(tmp); return false; }
    return fl::platformReplaceFile(tmp, path);
}
std::vector<std::string> App::listDir(const std::string& dir) const { std::vector<std::string> v; fl::platformListDir(dir, v); std::sort(v.begin(), v.end()); return v; }

// ---- the page's helpers
void App::toast(int kind, const std::string& html, double secs) {
    if (toasts.size() >= 3) toasts.erase(toasts.begin());
    toasts.push_back({html, kind, now, secs});
    ui.anim();
}
void App::ask(const std::string& text, const std::string& ok, bool danger, std::function<void(bool)> cb) {
    askS = Ask(); askS.open = true; askS.text = text; askS.ok = ok; askS.danger = danger; askS.t0 = now;
    askS.cb = [cb](int r) { if (cb) cb(r == 1); };
    ui.setFocus(hid("ask.ok")); ui.anim();
}
void App::ask3(const std::string& text, const std::string& ok, const std::string& no, std::function<void(int)> cb) {
    askS = Ask(); askS.open = true; askS.text = text; askS.ok = ok; askS.no = no; askS.t0 = now; askS.cb = cb;
    ui.setFocus(hid("ask.ok")); ui.anim();
}
void App::openList(uint32_t owner, const std::vector<std::string>& opts, int sel, const Rect& at) {
    list.open = true; list.owner = owner; list.opts = opts; list.sel = sel; list.at = at; list.sc = Scroller(); list.t0 = now; list.result = -1;
    ui.setFocus(hid("list.opt", std::max(0, sel))); ui.anim();
}
int App::listResult(uint32_t owner) {
    if (list.resultOwner == owner && list.result >= 0) { int r = list.result; list.result = -1; list.resultOwner = 0; return r; }
    return -1;
}

Rect App::wrap(float y, float h) const {
    float W = std::min(g.W, 1020.f), x = (g.W - W) / 2 + 16;
    return Rect(x, y, W - 32, h);
}

// ---- sections
void App::go(const std::string& id, const std::string& reveal) {
    auto it = secs.find(id);
    if (it == secs.end()) { toast(0, "This part of the Atlas comes in the game soon: for now, open <b>tools/atlas.html</b>.", 3.4); return; }
    bool fromRoom = current.empty();
    current = id; helpOpen = false; openT = fromRoom ? now : -1;
    if (!it->second->ready) it->second->ready = true;
    it->second->enter(*this);
    if (!reveal.empty()) it->second->reveal(*this, reveal);
    ui.setFocus(hid(id + ".back")); ui.anim();
}
void App::close(bool force) {
    if (current.empty()) return;
    if (!force && !secs[current]->leave(*this)) return;
    closing = current; closeT = now; current.clear();
    ui.setFocus(hid("room.obj." + closing)); ui.anim();
}

// what the page's help says about files the browser downloads, said for the game (which reads and writes them itself)
static const std::map<std::string, std::string>& gameHelp() {
    static const std::map<std::string, std::string> m = {
        {"mods", "<h4>Saving</h4><p><b>Save</b> writes your changes into the game's <code>mods</code> folder at once: "
                 "the game uses them when you open a game from the list.</p>"
                 "<h4>Adding or removing mods</h4><p>Put a <code>.mod</code> file in the <code>mods</code> folder: the game adds it (off). Delete it to remove that mod.</p>"},
        {"saves", "<h4>The saves here</h4><p>The ones in the game's <code>saves</code> folder: <code>isaac_og_save.sol</code> original, "
                  "<code>isaac_save.sol</code> Wrath of the Lamb, <code>isaac_eternal_save.sol</code> Eternal Edition. With more than one, it asks which.</p>"
                  "<h4>Saving</h4><p><b>Save</b> writes it into the <code>saves</code> folder for the game chosen on Overview; the one it replaces "
                  "is kept as <code>.bak</code>. <b>Save for Flash</b> writes <code>so.sol</code> there: copy it in place of the Flash game's.</p>"
                  "<h4>Flash game (Steam)</h4><p>Its save: <code>%APPDATA%\\Macromedia\\Flash Player\\#SharedObjects\\&lt;random name&gt;\\localhost\\so.sol</code>. "
                  "Put a copy in the <code>saves</code> folder to open it here.</p>"
                  "<h4>How it works</h4><p>Change what you like, then save. Secrets you turn on are added to the list of found secrets without their pop-up. "
                  "Everything in the save is kept, apart from the Flash game's own display settings when saving for IsaacRecomp.</p>"
                  "<p>Based on the converter made by g333nza for the IsaacRecomp project. Names as the games show them.</p>"},
        {"runs", "<h4>Where it comes from</h4><p>The game's <code>saves/basementory.txt</code>, read each time this opens. "
                 "It appears once the Basementory mod is on and a run has ended.</p>"
                 "<h4>The marks</h4><p><b>Win</b>: reached an ending (the furthest one). <b>Death</b>: died. <b>Quit</b>: left from the pause screen or restarted. "
                 "<b>Daily Run</b>: Flash Seed's run of the day. <b>Challenge Lab</b>: one of your challenges. <b>Challenge</b>: one of the game's. "
                 "<b>Chosen seed</b>: picked at the character select. <b>Hard</b>: Eternal Edition's hard mode. <b>GenesisConsole</b>: the console was on. "
                 "<b>Continued</b>: saved by Continuum and played later. Time is game time.</p>"},
    };
    return m;
}
float App::helpBox(const std::string& id, float x, float y, float w) {
    static std::map<std::string, std::vector<Block>> cache;
    auto it = cache.find(id);
    if (it == cache.end()) {
        auto o = gameHelp().find(id);
        it = cache.emplace(id, parseHtml(o != gameHelp().end() ? o->second : data()["html"][id + ".help"].str())).first;
    }
    float h = drawBlocks(g, it->second, x + 16, y + 12, w - 32, 15, C::ink, false) + 24;
    g.rrect(Rect(x, y, w, h), R4(10), C::paper3, hex(0x8d8780), 2, 6, 4);
    drawBlocks(g, it->second, x + 16, y + 12, w - 32, 15, C::ink, true);
    return h + 18;
}

float App::header(const std::string& id, const std::string& title, const std::string& icon, const std::string& badge, const std::vector<Act>& acts,
                  int& clicked, std::vector<std::pair<std::string, std::string>>* tabs, std::vector<std::string>* counts, std::string* tabSel) {
    clicked = -1;
    Rect w = wrap(0, 0);
    // (measure: the buttons on the right; when they don't fit beside the title they go to a row of their own)
    float actsW = 0; for (auto& a : acts) if (!a.hidden) actsW += btnW(g, a.label, a.kind) + 8;
    float titleFs = std::max(23.f, std::min(31.f, g.W * 0.036f));
    float titleW = g.textW(HAND_B, titleFs, title) + 10 + g.textW(HAND, 15, badge);
    bool actsBelow = 46 + 10 + 46 + 10 + titleW + actsW > w.w;
    float rowH = 46, y = 10;
    float total = y + rowH + 10 + (actsBelow ? btnH(0) + 8 : 0);
    float tabsH = 0;
    if (tabs) tabsH = tabRow(ui, id + ".tab.", w.x, 0, w.w, *tabs, counts ? *counts : std::vector<std::string>(), *tabSel, false) + 10;
    total += tabsH + 3;   // (the border under it)
    g.fill(Rect(0, 0, g.W, total), C::paper);
    g.fill(Rect(0, total - 3, g.W, 3), C::black);
    float x = w.x;
    if (backBtn(ui, hid(id + ".back"), Rect(x, y, 46, 46))) close();
    x += 56;
    g.iconNamed(icon, Rect(x, y, 46, 46)); x += 56;
    g.text(HAND_B, titleFs, x, y + 23 - titleFs * 0.7f, title, C::ink);
    if (!badge.empty()) g.text(HAND, 15, x + g.textW(HAND_B, titleFs, title) + 10, y + 23 - titleFs * 0.7f + titleFs * 1.4f - 15 * 1.4f - titleFs * 0.08f, badge, C::inkSoft);
    float ax = actsBelow ? w.x : w.r(), ay = actsBelow ? y + rowH + 10 : y + (46 - btnH(0)) / 2;
    if (!actsBelow) {
        for (int i = (int)acts.size() - 1; i >= 0; i--) {
            if (acts[i].hidden) continue;
            float bw = btnW(g, acts[i].label, acts[i].kind), bh = btnH(acts[i].kind);
            ax -= bw;
            if (btn(ui, hid(id + ".act", i), Rect(ax, y + (46 - bh) / 2, bw, bh), acts[i].label, acts[i].kind)) clicked = i;
            ax -= 8;
        }
    } else {
        for (int i = 0; i < (int)acts.size(); i++) {
            if (acts[i].hidden) continue;
            float bw = btnW(g, acts[i].label, acts[i].kind), bh = btnH(acts[i].kind);
            if (btn(ui, hid(id + ".act", i), Rect(ax, ay + (btnH(0) - bh) / 2, bw, bh), acts[i].label, acts[i].kind)) clicked = i;
            ax += bw + 8;
        }
    }
    if (tabs) {
        std::string before = *tabSel;
        tabRow(ui, id + ".tab.", w.x, total - 3 - tabsH, w.w, *tabs, counts ? *counts : std::vector<std::string>(), *tabSel, true);
        (void)before;
    }
    return total;
}

// ---- the room (#home)
void App::drawRoom() {
    float vmin = std::min(g.W, g.H);
    // (geometry)
    float lfs = std::max(40.f, std::min(66.f, vmin * 0.08f));
    float ly = 12 + 4;
    float sy = ly + lfs + 4 - 4;
    float top = sy + 15 * 1.4f + 10, bottom = g.H - 12 - 30;
    float rw = std::min(g.W - 24, 1120.f), rh = std::max(std::min(bottom - top, 780.f), 200.f), rx = (g.W - rw) / 2, ry = top;
    Rect room(rx, ry, rw, rh);
    float wv = std::max(26.f, std::min(60.f, vmin * 0.06f));
    Rect fl = room.inset(wv);
    g.backdrop("room", [&]() {
    g.fill(Rect(0, 0, g.W, g.H), C::night);
    // the logo
    g.save(); g.rotate(-2, g.W / 2, ly + lfs / 2);
    g.text(HAND_B, lfs, g.W / 2 + 3, ly + 4 - lfs * 0.2f, "Atlas", C::blood, 1);
    g.text(HAND_B, lfs, g.W / 2, ly - lfs * 0.2f, "Atlas", C::paper, 1);
    g.restore();
    g.text(HAND, 15, g.W / 2, sy, "IsaacRecomp tools", hex(0xa59b8d), 1);
    // the room
    g.rrect(Rect(rx - 4, ry - 4, rw + 8, rh + 8), R4(24), C::black);
    g.rrect(room, R4(20), C::wall);
    g.save(); g.clip(room.inset(2));
    for (int row = 0; row * 22 < rh + 44; row++)
        for (int col = -1; col * 70 < rw + 70; col++) {
            float cx = rx + col * 70 + (row % 2 ? 35 : 0) + 35, cy = ry + row * 22 + 22;
            g.ellipse(cx, cy, 70 * 0.46f * 0.72f, 44 * 0.40f * 0.72f, row % 2 ? hex(0x3a2d25) : hex(0x42332a));
        }
    g.restore();
    // doors
    auto door = [&](const Rect& d, R4 rr) {
        g.rrect(Rect(d.x - 4, d.y - 4, d.w + 8, d.h + 8), R4(rr.tl + 4, rr.tr + 4, rr.br + 4, rr.bl + 4), hex(0x5e4634));
        g.rrect(d, rr, C::black, hex(0x1b120c), 5);
    };
    float dw = wv * 2.1f, dh = wv * 0.9f;
    door(Rect(rx + rw / 2 - dw / 2, ry + wv * 0.1f, dw, dh), R4(40, 40, 4, 4));
    door(Rect(rx + rw / 2 - dw / 2, ry + rh - wv * 0.1f - dh, dw, dh), R4(4, 4, 40, 40));
    door(Rect(rx + wv * 0.1f, ry + rh / 2 - dw / 2, dh, dw), R4(40, 4, 4, 40));
    door(Rect(rx + rw - wv * 0.1f - dh, ry + rh / 2 - dw / 2, dh, dw), R4(4, 40, 40, 4));
    // the floor
    g.save(); g.clip(fl);
    g.fill(fl, C::floor);
    for (float x = fl.x; x < fl.r(); x += 64) g.fill(Rect(x, fl.y, 2, fl.h), C::black.alpha(0.14f));
    for (float y = fl.y; y < fl.b(); y += 64) g.fill(Rect(fl.x, y, fl.w, 2), C::black.alpha(0.14f));
    g.radial(fl, fl.cx(), fl.y + fl.h * 0.45f, fl.w * 0.72f, fl.h * 0.72f, Col(1, 0.886f, 0.745f, 0.14f), Col(0, 0, 0, 0.6f), 1);
    float fk = 0.9f;
    g.radial(fl, fl.cx(), fl.y + fl.h * 0.4f, fl.w * 0.5f, fl.h * 0.5f, Col(1, 0.78f, 0.55f, 0.10f * fk), Col(1, 0.78f, 0.55f, 0), 1);
    g.vgrad(Rect(fl.x, fl.y, fl.w, 26), C::black.alpha(0.55f), C::black.alpha(0));
    // decorations
    float rk = std::max(34.f, std::min(60.f, vmin * 0.06f)), wb = std::max(50.f, std::min(100.f, vmin * 0.1f));
    g.iconNamed("rock", Rect(fl.x + fl.w * 0.025f, fl.y + fl.h * 0.05f, rk, rk * 44 / 60));
    g.save(); g.translate(fl.r() - fl.w * 0.03f, fl.y + fl.h * 0.08f); g.scaleAt(1, 0, 0); g.iconNamed("rock", Rect(-rk, 0, rk, rk * 44 / 60)); g.restore();
    g.iconNamed("rock", Rect(fl.x + fl.w * 0.04f, fl.b() - fl.h * 0.06f - rk * 0.8f * 44 / 60, rk * 0.8f, rk * 0.8f * 44 / 60));
    g.iconNamed("rock", Rect(fl.r() - fl.w * 0.02f - rk, fl.b() - fl.h * 0.04f - rk * 44 / 60, rk, rk * 44 / 60));
    g.iconNamed("web", Rect(fl.x, fl.y, wb, wb), IconOpt{false, 0.5f});
    g.save(); g.rotate(180, fl.r() - wb / 2, fl.b() - wb / 2); g.iconNamed("web", Rect(fl.r() - wb, fl.b() - wb, wb, wb), IconOpt{false, 0.5f}); g.restore();
    g.ellipse(fl.x + fl.w * 0.3f + fl.w * 0.045f, fl.y + fl.h * 0.58f + fl.h * 0.03f, fl.w * 0.045f, fl.h * 0.03f, Col(60 / 255.f, 10 / 255.f, 10 / 255.f, 0.35f));
    g.ellipse(fl.r() - fl.w * 0.24f - fl.w * 0.03f, fl.y + fl.h * 0.2f + fl.h * 0.02f, fl.w * 0.03f, fl.h * 0.02f, Col(60 / 255.f, 10 / 255.f, 10 / 255.f, 0.35f));
    // the inset edge
    g.rrect(fl, R4(6), C::none, C::black, 4);
    g.restore();
    });
    // the objects: a 3 x 2 grid (2 x 3 when tall)
    const J& S = data()["global"]["SECTIONS"];
    bool tall = g.W / g.H < 0.8f; int cols = tall ? 2 : 3, rows = tall ? 3 : 2;
    // (.objs: over the floor; its padding's percentages are of the floor's width)
    float px = fl.w * (tall ? 0.03f : 0.05f), py = fl.w * (tall ? 0.04f : 0.03f), gapX = (fl.w - 2 * px) * 0.02f, gapY = (fl.h - 2 * py) * 0.02f;
    float cw = (fl.w - 2 * px - (cols - 1) * gapX) / cols, ch = (fl.h - 2 * py - (rows - 1) * gapY) / rows;
    float sz = tall ? std::max(72.f, std::min(150.f, vmin * 0.24f)) : std::max(70.f, std::min(140.f, vmin * 0.15f));
    sz = std::min(sz, ch - 50);
    for (size_t i = 0; i < S.size(); i++) {
        const J& s = S[i]; std::string id = s["id"].str(); bool fl8 = s["float"].truthy(), soon = s["soon"].truthy();
        Rect cell(fl.x + px + (i % cols) * (cw + gapX), fl.y + py + (i / cols) * (ch + gapY), cw, ch);
        std::string title = s["title"].str();
        float tagFs = std::max(15.f, std::min(22.f, vmin * 0.014f + 9));
        float tagW = g.textW(HAND_B, tagFs, title) + 26 + 6, tagH = tagFs * 1.05f + 11 + 6 + (soon ? tagFs * 0.62f * 1.2f + 2 : 0);
        float totalH = sz + 6 + tagH;
        Rect art(cell.cx() - sz / 2, cell.cy() - totalH / 2, sz, sz);
        Rect tagR(cell.cx() - tagW / 2, art.b() + 6, tagW, tagH);
        uint32_t oid = hid("room.obj." + id);
        Rect hit(std::min(art.x, tagR.x), art.y, std::max(art.w, tagR.w), totalH);
        ui.item(oid, hit);
        bool hv = (ui.hovered(oid) || (ui.focused(oid) && ui.in.pad)) && current.empty();
        float t = ease(ui, oid, hv && !soon ? 1.f : 0.f, 16);
        float drop = std::max(0.f, std::min(1.f, (float)((now - 0.15 - i * 0.08) / 0.7)));   // (they drop in)
        float dk = drop < 1 ? 1 - std::pow(1 - drop, 3) : 1;
        if (drop < 1) ui.anim();
        g.save(); g.opacity(dk); g.translate(0, -40 * (1 - dk));
        if (fl8) {
            Rect ped(art.x + art.w * 0.2f, art.b() - art.h * 0.02f - art.h * 0.27f, art.w * 0.6f, art.h * 0.27f);
            g.rrect(Rect(ped.x, ped.y + 6, ped.w, ped.h), R4(8, 8, 4, 4), C::black.alpha(0.35f));
            g.save(); g.clip(ped);
            g.rrect(ped, R4(8, 8, 4, 4), hex(0x7f776d)); g.fill(Rect(ped.x, ped.y, ped.w, ped.h * 0.38f), hex(0xa79f94)); g.restore();
            g.rrect(ped, R4(8, 8, 4, 4), C::none, C::black, 4);
            float bob = (float)std::sin((now + i * 0.7) * 2 * 3.14159 / 2.8);
            g.ellipse(ped.cx(), ped.y + 2 + ped.h * 0.17f, ped.w * 0.34f * (0.875f - 0.125f * bob), ped.h * 0.17f, C::black.alpha(0.35f * (0.8f - 0.2f * bob)));
            Rect ico(art.x + art.w * 0.12f, art.y + art.h * 0.02f, art.w * 0.76f, art.h * 0.73f);
            g.save(); g.translate(0, ico.h * -0.09f * (0.5f - 0.5f * (float)std::cos((now + i * 0.7) * 2 * 3.14159 / 2.8)));
            g.rotate(-4 * t, ico.cx(), ico.cy()); g.scaleAt(1 + 0.12f * t, ico.cx(), ico.cy());
            g.iconNamed(s["icon"].str(), ico);
            g.restore();
            ui.anim();
        } else {
            g.ellipse(art.cx(), art.b() - art.h * 0.01f - art.h * 0.065f, art.w * 0.36f, art.h * 0.065f, C::black.alpha(0.45f));
            Rect ico(art.x, art.y, art.w, art.h * 0.94f);
            g.save(); if (soon) { float sk = flash(ui, oid, 0.45); if (sk > 0) g.translate((float)std::sin((1 - sk) * 25) * 7 * sk, 0); }
            g.rotate(-4 * t, ico.cx(), ico.cy()); g.scaleAt(1 + 0.12f * t, ico.cx(), ico.cy());
            g.iconNamed(s["icon"].str(), ico, IconOpt{false, 1});
            g.restore();
        }
        // the tag
        float rot = (i % 2) ? 1.6f : -2.f;
        g.save(); g.rotate(rot * (1 - t), tagR.cx(), tagR.cy()); g.scaleAt(1 + 0.07f * t, tagR.cx(), tagR.cy());
        g.shadow(tagR, R4(4, 10, 5, 9), 3, 4, C::black.alpha(0.45f));
        g.rrect(tagR, R4(4, 10, 5, 9), t > 0.5f ? C::white : C::paper, C::black, 3);
        g.text(HAND_B, tagFs, tagR.cx(), tagR.y + 3 + 6 - tagFs * 0.2f + 1, title, hex(0x111111), 1);
        if (soon) g.text(HAND, tagFs * 0.62f, tagR.cx(), tagR.y + 9 + tagFs * 1.05f, "Available soon...", C::blood, 1);
        g.restore();
        g.restore();
        if (current.empty() && ui.clicked(oid)) {
            if (soon) { trigger(ui, oid); toast(0, "<b>" + sh(title) + "</b>: available soon...", 2.4); }
            else go(id);
        }
    }
    // the hint under the room (a controller: the buttons)
    if (ui.in.pad) g.text(HAND, 14, g.W / 2, g.H - 12 - 22, "A: open    B: back to the games", hex(0x8a8073), 1);
}

// ---- toasts, the question, the list
void App::drawToasts() {
    float w = std::min(g.W * 0.92f, 520.f), y = g.H - 16;
    for (int i = (int)toasts.size() - 1; i >= 0; i--) {
        auto& t = toasts[i];
        double age = now - t.t0;
        if (age > t.dur + 0.4) { toasts.erase(toasts.begin() + i); continue; }
        float in = (float)std::min(1.0, age / 0.3), out = age > t.dur ? (float)(1 - (age - t.dur) / 0.4) : 1;
        float k = in * out; ui.anim();
        float tw = std::min(w, drawRich(g, t.html, 0, 0, 10000, 16, C::ink, false) > 16 * 1.5f ? w : g.textW(HAND, 16, stripTags(t.html)) + 40);
        float th = drawRich(g, t.html, 0, 0, tw - 24 - 10, 16, C::ink, false) + 17 + 6;
        Rect r(g.W / 2 - tw / 2, y - th, tw, th);
        g.save(); g.opacity(k); g.translate(0, 18 * (1 - in)); g.rotate(-1 * (1 - in), r.cx(), r.cy());
        g.shadow(r, kR, 4, 5, C::black.alpha(0.3f));
        g.rrect(r, kR, C::paper3, C::black, 3);
        g.rrect(Rect(r.x, r.y, 10, r.h), R4(8, 0, 0, 12), t.kind == 1 ? C::ok : t.kind == 2 ? C::blood : C::black);
        drawRich(g, t.html, r.x + 10 + 14, r.y + 9, tw - 24 - 10, 16, C::ink, true);
        g.restore();
        y -= th + 8;
    }
}
void App::drawAsk() {
    if (!askS.open) return;
    ui.layer = layerAsk;
    float k = (float)std::min(1.0, (now - askS.t0) / 0.25); if (k < 1) ui.anim();
    g.fill(Rect(0, 0, g.W, g.H), C::black.alpha(0.55f * k));
    float w = std::min(420.f, g.W - 32);
    float th = para(g, 0, 0, w - 40, askS.text, HAND, 18, C::ink, 1.4f, 0, 0, false);
    float h = 20 + th + 16 + btnH(0) + 20;
    Rect b(g.W / 2 - w / 2, g.H / 2 - h / 2, w, h);
    g.save(); g.rotate(-2 + 1.5f * k, b.cx(), b.cy()); g.scaleAt(0.85f + 0.15f * k, b.cx(), b.cy());
    g.shadow(b, R4(10, 16, 12, 18), 6, 8, C::black.alpha(0.4f));
    g.rrect(b, R4(10, 16, 12, 18), C::paper, C::black, 4);
    para(g, b.x + 20, b.y + 20, w - 40, askS.text, HAND, 18, C::ink);
    float okW = btnW(g, askS.ok, askS.danger ? B_DANGER : B_DARK), noW = btnW(g, askS.no, B_GHOST), by = b.b() - 20 - btnH(0);
    bool ok = btn(ui, hid("ask.ok"), Rect(b.r() - 20 - okW, by, okW, btnH(0)), askS.ok, askS.danger ? B_DANGER : B_DARK);
    bool no = btn(ui, hid("ask.no"), Rect(b.r() - 20 - okW - 8 - noW, by, noW, btnH(0)), askS.no, B_GHOST);
    bool dismiss = false;
    g.restore();
    // (a click outside the box: no)
    if (!no && ui.in.released && !b.in(ui.in.mx, ui.in.my) && ui.hot == 0 && !ui.dragging && ui.in.mx >= 0 && now - askS.t0 > 0.2) dismiss = true;
    if (ui.takeNav(N_BACK)) dismiss = true;
    if (ok || no || dismiss) {
        auto cb = askS.cb; askS = Ask(); ui.anim();
        if (cb) cb(ok ? 1 : no ? 0 : -1);
    }
    ui.layer = 0;
}
void App::drawList() {
    if (!list.open) return;
    ui.layer = layerList;
    float rowH = 34, w = std::max(list.at.w, 180.f), maxH = std::min(320.f, g.H - 40);
    float h = std::min(maxH, list.opts.size() * rowH + 8);
    float y = list.at.b() + 4; if (y + h > g.H - 10) y = std::max(10.f, list.at.y - 4 - h);
    float x = std::min(list.at.x, g.W - w - 10);
    Rect r(x, y, w, h);
    g.shadow(r, R4(8), 4, 5, C::black.alpha(0.3f));
    g.rrect(r, R4(8), C::paper3, C::black, 3);
    ui.beginScroll(list.sc, r.inset(3, 4));
    for (size_t i = 0; i < list.opts.size(); i++) {
        Rect it(r.x + 3, r.y + 4 + i * rowH, r.w - 6, rowH);
        uint32_t id = hid("list.opt", (int)i);
        ui.item(id, it);
        bool hv = ui.hovered(id) || (ui.focused(id) && ui.in.pad);
        if ((int)i == list.sel) g.fill(it, C::flesh.alpha(0.35f));
        if (hv) g.fill(it, C::black.alpha(0.08f));
        g.text((int)i == list.sel ? HAND_B : HAND, 16, it.x + 10, it.cy() - 16 * 0.7f, list.opts[i], C::ink);
        if (ui.clicked(id)) { list.result = (int)i; list.resultOwner = list.owner; list.open = false; ui.setFocus(list.owner); ui.anim(); }
    }
    ui.endScroll(list.sc, list.opts.size() * rowH + 8);
    if (list.open) {
        bool shut = ui.takeNav(N_BACK) || (ui.in.released && !r.in(ui.in.mx, ui.in.my) && ui.hot == 0 && ui.in.mx >= 0 && now - list.t0 > 0.15);
        if (shut) { list.open = false; ui.setFocus(list.owner); ui.anim(); }
    }
    ui.layer = 0;
}

bool App::frame(const Input& in0) {
    Input in = in0;
    if (in.pad && !lastPad) {   // (the outline appears where it is: the first move only shows it)
        std::vector<int> keep; for (int n : in.nav) if (n != N_UP && n != N_DOWN && n != N_LEFT && n != N_RIGHT) keep.push_back(n);
        if (keep.size() != in.nav.size()) { in.nav = keep; ui.anim(); }
    }
    lastPad = in.pad;
    if (ui.focus == 0 && current.empty()) ui.setFocus(hid("room.obj.mods"));
    now = in.now;
    Section* sec = current.empty() ? nullptr : secs[current].get();
    ui.topLayer = askS.open ? layerAsk : list.open ? layerList : 0;
    if (!askS.open && !list.open && sec) ui.topLayer = sec->topLayer();
    ui.begin(in);
    // the room, and over it the open sheet (opening: a circle from its object)
    double k = openT >= 0 ? std::min(1.0, (now - openT) / 0.56) : 1;
    double kc = closeT >= 0 ? std::min(1.0, (now - closeT) / 0.42) : 1;
    auto ez = [](double t) { return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2; };
    if (k < 1 || kc < 1 || (askS.open && now - askS.t0 < 0.25)) ui.hideFocus = true;   // (sections and questions opening or closing)
    if (!sec || k < 1) { ui.layer = sec ? 99 : 0; drawRoom(); ui.layer = 0; }
    if (!sec && kc < 1 && secs.count(closing)) {   // (closing: the sheet shrinks into its object)
        float r = (float)(1 - ez(kc)) * std::hypot(g.W, g.H);
        g.save(); g.clipCircle(g.W / 2, g.H / 2, r); ui.layer = 98; secs[closing]->frame(*this); ui.layer = 0; g.restore(); ui.anim();
    } else if (kc >= 1) closeT = -1;
    if (sec) {
        if (k < 1) {
            float r = (float)ez(k) * std::hypot(g.W, g.H);
            g.save(); g.clipCircle(g.W / 2, g.H / 2, r); sec->frame(*this); g.restore(); ui.anim();
        } else { openT = -1; sec->frame(*this); }
    }
    drawList();
    drawAsk();
    drawToasts();
    // B / Esc: what's open closes, one at a time
    if (ui.takeNav(N_BACK)) {
        if (sec) { if (!sec->back(*this)) close(); }
        else leaving = 1;
    }
    ui.end();
    return leaving == 0;
}

}  // namespace atlas
