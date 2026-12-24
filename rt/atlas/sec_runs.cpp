// The Atlas inside the game: Basementory (tools/atlas.html's MODULES.runs). The same overview, run list with its
// filters and history card; the game reads saves/basementory.txt itself, and "Clear history" writes it at once.
#include "app.h"
#include <algorithm>
#include <cmath>

namespace atlas {

namespace {

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string mmss(double sd) {
    long s = std::max(0L, (long)sd); long h = s / 3600, m = (s / 60) % 60, x = s % 60;
    char b[32];
    if (h) snprintf(b, sizeof b, "%ld:%02ld:%02ld", h, m, x); else snprintf(b, sizeof b, "%ld:%02ld", m, x);
    return b;
}
bool hasFlag(const J& r, const char* f) { const J& a = r["flags"]; for (size_t i = 0; i < a.size(); i++) if (a[i].str() == f) return true; return false; }
std::string numStr(const J& v) {
    if (v.t == J::STR) return v.str();
    if (v.t == J::NUM) { char b[40]; double d = v.num(); if (d == std::floor(d) && std::fabs(d) < 1e15) snprintf(b, sizeof b, "%.0f", d); else snprintf(b, sizeof b, "%g", d); return b; }
    return "";
}

class Runs : public Section {
public:
    std::vector<J> runs; int max = -1; int shown = 60; bool loaded = false, found = false;
    std::string tab = "overview";
    int fGame = 0, fResult = 0, fChar = 0, fFlag = 0; std::string fText;
    Scroller body; float headerH = 120;
    std::map<int, std::string> itemNames;

    const J& D() { return data()["runs"]; }
    std::string itemName(int id) {
        if (itemNames.empty()) { const J& it = data()["global"]["ITEMS"]; for (size_t i = 0; i < it.size(); i++) itemNames[it[i][(size_t)0].i()] = it[i][1].str(); }
        auto f = itemNames.find(id); return f != itemNames.end() ? f->second : "Item " + std::to_string(id);
    }
    std::string floorOf(const J& r) {
        int c = r["chaps"].i();
        const J& F = D()["FLOOR"]; const J& F2 = D()["FLOOR2"];
        std::string a = c >= 0 && c < (int)F.size() ? F[c].str() : "", b = c >= 0 && c < (int)F2.size() ? F2[c].str() : "";
        if (r["game"].str() == "og" || !r["alt"].truthy()) return a.empty() ? "Floor " + std::to_string(c) : a;
        return !b.empty() ? b : !a.empty() ? a : "Floor " + std::to_string(c);
    }
    std::string gameName(const std::string& g) { const J& G = D()["GAME"]; return G.has(g) ? G[g].str() : g; }

    void load(App& a) {
        runs.clear(); max = -1; loaded = false; found = false; shown = 60;
        std::string t;
        if (!a.readFile(a.env.savesDir + "basementory.txt", t)) return;
        found = true;
        if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) t = t.substr(3);
        std::vector<J> list; int bad = 0; bool head = false;
        size_t p = 0;
        while (p < t.size()) {
            size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
            std::string l = t.substr(p, e - p); p = e + 1;
            while (!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
            size_t s = l.find_first_not_of(" \t"); if (s == std::string::npos) continue; l = l.substr(s);
            J o = J::parse(l);
            if (o.t != J::OBJ) { bad++; continue; }
            if (o.has("basementory")) { head = true; if (o["max"].num() >= 1) max = o["max"].i(); continue; }
            if (o.has("result")) list.push_back(o);
        }
        (void)head;
        std::reverse(list.begin(), list.end());
        runs = list; loaded = true;
        if (bad) a.toast(2, std::to_string(bad) + " line(s) of <b>basementory.txt</b> could not be read and were skipped.");
    }
    std::string fileText(int m) { return std::string("{\"basementory\":1,\"max\":") + std::to_string(m >= 1 ? m : -1) + "}\n"; }

    // ---- filters
    std::vector<std::string> charOpts;   // ("Any character" + the characters that have runs)
    bool matches(const J& r) {
        static const char* games[] = {"", "og", "wotl", "eternal"}, *res[] = {"", "win", "death", "quit"},
                           *flags[] = {"", "normal", "daily", "clab", "challenge", "seed", "hard", "genesis", "continued"};
        if (fGame && r["game"].str() != games[fGame]) return false;
        if (fResult && r["result"].str() != res[fResult]) return false;
        if (fChar > 0 && fChar < (int)charOpts.size() && r["char"].str() != charOpts[fChar]) return false;
        if (fFlag == 1) { const J& f = r["flags"]; for (size_t i = 0; i < f.size(); i++) if (f[i].str() != "continued") return false; }
        else if (fFlag > 1 && !hasFlag(r, flags[fFlag])) return false;
        std::string q = lower(fText); while (!q.empty() && q.back() == ' ') q.pop_back(); while (!q.empty() && q[0] == ' ') q.erase(0, 1);
        if (!q.empty()) {
            std::string hay = r["char"].str() + " " + r["ending"].str() + " " + floorOf(r) + " " + r["seed"].str() + " " + r["clab"].str() + " " + numStr(r["daily"]) + " " +
                              r["theme"].str() + " " + r["trinket"].str() + " " + r["start"].str();
            const J& it = r["items"]; for (size_t i = 0; i < it.size(); i++) hay += " " + itemName(it[i].i());
            if (lower(hay).find(q) == std::string::npos) return false;
        }
        return true;
    }
    struct Chip { std::string kind, text; };
    std::vector<Chip> chips(const J& r) {
        std::vector<Chip> out;
        bool daily = hasFlag(r, "daily"), clab = hasFlag(r, "clab");
        if (daily) out.push_back({"daily", "Daily Run " + numStr(r["daily"]) + (r["theme"].str().empty() ? "" : " \xC2\xB7 " + r["theme"].str())});
        if (clab) out.push_back({"clab", "Challenge Lab: " + (r["clab"].str().empty() ? std::string("?") : r["clab"].str())});
        if (!r["goal"].str().empty() && (daily || clab)) out.push_back({"clab", "Goal: " + r["goal"].str()});
        if (hasFlag(r, "challenge")) out.push_back({"challenge", "Challenge #" + (numStr(r["challenge"]).empty() ? std::string("?") : numStr(r["challenge"]))});
        if (hasFlag(r, "seed")) out.push_back({"seed", "Chosen seed"});
        if (hasFlag(r, "hard")) out.push_back({"hard", "Hard"});
        if (hasFlag(r, "genesis")) out.push_back({"genesis", "GenesisConsole"});
        if (hasFlag(r, "continued")) out.push_back({"", "Continued"});
        std::string sd = r["seed"].str(); if (!sd.empty()) out.push_back({"", "Seed " + sd.substr(0, 4) + " " + (sd.size() > 4 ? sd.substr(4) : "")});
        return out;
    }

    void enter(App& a) override { load(a); enteredT = a.now; listKey.clear(); tab = "overview"; body = Scroller(); fGame = fResult = fChar = fFlag = 0; fText.clear(); }

    // ---- the run list: one row (.run)
    float runRow(App& a, const J& r, float x, float y, float w, bool draw) {
        Gfx& g = a.g;
        std::string res = r["result"].str() == "win" ? "win" : r["result"].str() == "death" ? "death" : "quit";
        std::string where = res == "win" ? (r["ending"].str().empty() ? std::string("an ending") : r["ending"].str()) : floorOf(r);
        bool narrow = g.W <= 560;
        float sw = narrow ? 64 : 84, tx = x + sw + 14, tw = w - sw - 14;
        float yy = y + 12;
        // h4
        std::string ch = r["char"].str();
        if (draw) {
            g.text(HAND_B, 19, tx, yy + (1.2f - 1.4f) * 19 / 2, ch, C::ink);
            g.text(HAND, 16, tx + g.textW(HAND_B, 19, ch + " "), yy + (1.2f - 1.4f) * 19 / 2 + 2, "\xC2\xB7 " + where, C::inkSoft);
        }
        yy += 19 * 1.2f + 2;
        std::string meta = r["start"].str() + " \xC2\xB7 " + gameName(r["game"].str()) + " \xC2\xB7 " + mmss(r["time"].num()) +
                           (res == "win" ? " \xC2\xB7 last floor " + floorOf(r) : "") + " \xC2\xB7 " + std::to_string(r["coins"].i()) + " coins";
        yy += para(g, tx, yy, tw, meta, HAND, 14, C::inkSoft, 1.4f, 0, 0, draw);
        auto cs = chips(r);
        if (!cs.empty()) {
            yy += 6; float cx = tx, chH = 13 + 9;
            for (auto& c : cs) {
                float cw = g.textW(HAND, 13, c.text) + 14 + 4;
                if (cx > tx && cx + cw > tx + tw) { cx = tx; yy += chH + 5; }
                if (draw) {
                    Col fg = C::ink, bg = C::paper3, bd = C::ink;
                    if (c.kind == "daily") { fg = bd = C::gold; bg = hex(0xf3ead0); }
                    else if (c.kind == "clab" || c.kind == "challenge") { bd = hex(0x3f5c7a); fg = C::blue; bg = hex(0xe3e8ee); }
                    else if (c.kind == "seed") { fg = bd = C::blood; }
                    else if (c.kind == "hard") { bg = bd = C::black; fg = C::paper2; }
                    if (c.kind == "genesis") {
                        float ww = g.textW(HAND, 13, c.text) + 14 + 4, hh = chH;
                        g.rrect(Rect(cx, yy, ww, hh), R4(12), bg, bd, 2, 4, 3);
                        g.text(HAND, 13, cx + 9, yy + 4.5f + 1 - 13 * 0.2f, c.text, fg);
                    } else chip(g, cx, yy, c.text, fg, bg, bd, HAND, 13);
                }
                cx += cw + 5;
            }
            yy += chH;
        }
        // items (· trinket)
        yy += 6;
        std::string items; const J& it = r["items"];
        for (size_t i = 0; i < it.size(); i++) items += (i ? ", " : "") + itemName(it[i].i());
        std::string line = items.empty() ? "no items" : items;
        if (!r["trinket"].str().empty()) line += " \xC2\xB7 trinket: " + r["trinket"].str();
        yy += para(g, tx, yy, tw, line, HAND, 14, items.empty() ? C::inkSoft : C::ink, 1.4f, 0, 0, draw);
        float h = std::max(yy - y + 12, 12 + 4 + 16 + 12.f + 8 + 12);
        if (draw) {
            // the stamp
            Col sc = res == "win" ? C::ok : res == "death" ? C::blood : C::inkSoft;
            float fs = narrow ? 13 : 16;
            Rect st(x, y + 12 + 4, sw, fs + 12 + 6);
            g.save(); g.rotate(-4, st.cx(), st.cy());
            g.rrect(st, R4(9, 6, 10, 7), C::none, sc, 3);
            std::string up = res; for (auto& c : up) c = (char)toupper((unsigned char)c);
            g.text(HAND_B, fs, st.cx(), st.y + 3 + 7 - fs * 0.2f, up, sc, 1);
            g.restore();
            g.line(x, y + h - 1, x + w, y + h - 1, C::line, 2, false, 6, 4);
        }
        return h;
    }
    std::vector<int> list; std::string listKey; std::vector<float> rowH; float rowsW = -1;

    void frame(App& a) override {
        Gfx& g = a.g; Ui& u = a.ui;
        // characters for the filter
        std::map<std::string, std::pair<int, int>> per;
        int w = 0, d = 0, q = 0, daily = 0; double t = 0; const J* best = nullptr;
        for (auto& r : runs) {
            std::string res = r["result"].str();
            if (res == "win") w++; else if (res == "death") d++; else q++;
            t += r["time"].num();
            if (hasFlag(r, "daily") && res == "win") daily++;
            if (res == "win" && (!best || r["time"].num() < (*best)["time"].num())) best = &r;
            auto& c = per[r["char"].str()]; c.first++; if (res == "win") c.second++;
        }
        std::string curChar = fChar > 0 && fChar < (int)charOpts.size() ? charOpts[fChar] : "";
        charOpts = {"Any character"};
        const J& CH = D()["CHARS"]; for (size_t i = 0; i < CH.size(); i++) if (per.count(CH[i].str())) charOpts.push_back(CH[i].str());
        fChar = 0; for (size_t i = 1; i < charOpts.size(); i++) if (charOpts[i] == curChar) fChar = (int)i;

        // the list that matches
        std::string key = std::to_string(fGame) + "|" + std::to_string(fResult) + "|" + curChar + "|" + std::to_string(fFlag) + "|" + fText + "|" + std::to_string(runs.size());
        if (key != listKey) { list.clear(); for (size_t i = 0; i < runs.size(); i++) if (matches(runs[i])) list.push_back((int)i); listKey = key; rowsW = -1; }

        g.fill(Rect(0, 0, g.W, g.H), C::paper);
        std::vector<std::pair<std::string, std::string>> tabs = {{"overview", "Overview"}, {"list", "Runs"}, {"file", "History"}};
        std::vector<std::string> counts = {"", std::to_string(list.size()), ""};
        std::string before = tab;
        float top = headerH;
        Rect view(0, top, g.W, g.H - top);
        u.beginScroll(body, view);
        Rect wr = a.wrap(top + 18, 0);
        float y = wr.y;
        if (a.helpOpen) y += a.helpBox("runs", wr.x, y, wr.w);
        if (!loaded) {
            std::string sub = found ? "It has no runs." : "Turn on Basementory in Mods: each run that ends is written into saves/basementory.txt, and shows here.";
            float h = dropzoneH(g, wr.w, sub);
            if (dropzone(u, hid("bt.empty"), Rect(wr.x, y, wr.w, h), "grave", "No runs yet", sub)) a.go("mods", "basementory");
            y += h;
        } else if (tab == "overview") {
            std::vector<std::pair<std::string, std::string>> tl = {
                {std::to_string(w + d + q), "runs"}, {std::to_string(w), "wins"}, {std::to_string(d), "deaths"}, {std::to_string(q), "quit"},
                {w + d + q ? std::to_string((int)std::lround(100.0 * w / (w + d + q))) + "%" : "-", "win rate"}, {mmss(t), "time played"},
                {best ? mmss((*best)["time"].num()) : "-", best ? "fastest win (" + (*best)["char"].str() + ")" : "fastest win"}, {std::to_string(daily), "Daily Runs won"}};
            y += statTiles(g, wr.x, y, wr.w, tl);
            y += secHead(g, wr.x, y, wr.w, "Characters", "", false);
            std::vector<std::string> names; for (auto& p : per) names.push_back(p.first);
            std::stable_sort(names.begin(), names.end(), [&](const std::string& x, const std::string& z) { return per[x].first > per[z].first; });
            int topN = names.empty() ? 1 : per[names[0]].first;
            if (names.empty()) { g.text(HAND, 16, wr.x, y, "No runs yet.", C::inkSoft); y += 16 * 1.4f; }
            bool narrow = g.W <= 560;
            float vmax = 0;   // (the grid's last column: as wide as its widest)
            for (auto& n : names) vmax = std::max(vmax, g.textW(HAND, 15, std::to_string(per[n].first) + " run" + (per[n].first > 1 ? "s" : "") + " \xC2\xB7 " + std::to_string(per[n].second) + " won"));
            for (auto& n : names) {
                float lw = narrow ? 90 : 120, rh = 16 * 1.4f;
                std::string v = std::to_string(per[n].first) + " run" + (per[n].first > 1 ? "s" : "") + " \xC2\xB7 " + std::to_string(per[n].second) + " won";
                float vw = g.textW(HAND, 15, v);
                g.text(HAND_B, 16, wr.x, y, n, C::ink);
                float bx = wr.x + lw + 10, bw = narrow ? wr.r() - bx : wr.r() - bx - 10 - vmax;
                Rect tr(bx, y + rh / 2 - 9, bw, 18);
                float grow = std::min(1.0, std::max(0.0, (a.now - enteredT - 0.1) / 0.7)); if (grow < 1) u.anim();
                float gk = 1 - std::pow(1 - grow, 3);
                g.rrect(tr, R4(9, 7, 10, 6), C::paper3);
                g.save(); g.clip(tr.inset(2));
                g.fill(Rect(tr.x, tr.y, tr.w * per[n].first / topN * gk, tr.h), hex(0xcfc6b8));
                g.fill(Rect(tr.x, tr.y, tr.w * per[n].second / topN * gk, tr.h), C::ok);
                g.restore();
                g.rrect(tr, R4(9, 7, 10, 6), C::none, C::black, 2);
                if (narrow) { y += rh + 2; g.text(HAND, 13, bx, y - 6, v, C::inkSoft); y += 13 * 1.4f - 6; }
                else g.text(HAND, 15, wr.r() - vmax, y + 1, v, C::inkSoft);
                y += rh + 8;
            }
        } else if (tab == "list") {
            // .filters
            static const std::vector<std::string> games = {"All games", "Original", "Wrath of the Lamb", "Eternal Edition"},
                res = {"Any result", "Wins", "Deaths", "Quit"},
                flags = {"Any run", "Normal runs", "Daily Runs", "Challenge Lab", "The game's challenges", "Chosen seed", "Hard mode", "GenesisConsole", "Continued"};
            struct F { const std::vector<std::string>* o; int* v; const char* id; };
            F fs[] = {{&games, &fGame, "bt.fg"}, {&res, &fResult, "bt.fr"}, {&charOpts, &fChar, "bt.fc"}, {&flags, &fFlag, "bt.ff"}};
            float fx = wr.x, fh = 15 * 1.4f + 10;
            for (auto& f : fs) {
                float fw = textsW(g, *f.o, HAND, 16) + 12 + 34;
                if (fx > wr.x && fx + fw > wr.r()) { fx = wr.x; y += fh + 8; }
                if (selectBox(u, a, hid(f.id), Rect(fx, y, fw, fh), *f.v, *f.o)) { shown = 60; }
                fx += fw + 10;
            }
            float sw = std::min(320.f, std::max(180.f, wr.r() - fx));
            if (fx > wr.x && fx + 180 > wr.r()) { fx = wr.x; y += fh + 8; sw = std::min(320.f, wr.w); }
            Rect sr(fx, y, sw, fh);
            if (field(u, hid("bt.ft"), sr, fText, 60, false, "Search: items, seeds, names...", HAND, 16)) shown = 60;
            if (fText.empty() && u.editId != hid("bt.ft")) g.text(HAND, 16, sr.x + 9, sr.cy() - 16 * 0.7f, "Items, seeds, names...", hex(0x9e9586));
            y += fh + 4 + 8;
            // the runs (heights measured once per list and width)
            int n = std::min((int)list.size(), shown);
            if (rowsW != wr.w || (int)rowH.size() != n) { rowH.resize(n); for (int i = 0; i < n; i++) rowH[i] = runRow(a, runs[list[i]], wr.x, 0, wr.w, false); rowsW = wr.w; }
            for (int i = 0; i < n; i++) {
                if (g.visible(Rect(wr.x, y, wr.w, rowH[i]))) runRow(a, runs[list[i]], wr.x, y, wr.w, true);
                y += rowH[i];
            }
            if (list.empty()) { g.text(HAND, 14, wr.x + 98, y + 12, "No runs match.", C::inkSoft); y += 12 + 14 * 1.4f + 12; }
            if ((int)list.size() > shown) {
                y += 12;
                float bw = btnW(g, "Show more", B_GHOST);
                if (btn(u, hid("bt.more"), Rect(wr.x, y, bw, btnH(B_GHOST)), "Show more", B_GHOST)) shown += 100;
                y += btnH(B_GHOST);
            }
        } else {   // History
            std::string keep = max >= 1 ? "the newest " + std::to_string(max) : "all of them";
            float iw = wr.w - 28;
            float b1 = btnW(g, "Change it", B_GHOST), b2 = btnW(g, "Clear history", B_DANGER);
            float lw = g.textW(HAND_B, 16, "Runs kept: ") + g.textW(HAND, 16, keep);
            bool oneRow = lw + 14 + b1 + 14 + b2 <= iw;
            std::string note = "How many runs are kept is Basementory's option Max runs, in Mods: a number keeps the newest that many, -1 keeps every run. "
                               "Clear history empties saves/basementory.txt at once.";
            float nh = para(g, 0, 0, iw, note, HAND, 14, C::ink, 1.4f, 0, 0, false);
            float rowH2 = oneRow ? btnH(0) : btnH(0) * 2 + 10 + 16 * 1.4f + 10;
            float ch = 14 + rowH2 + 10 + nh + 14;
            Rect cr(wr.x, y, wr.w, ch);
            card(g, cr);
            float cy = cr.y + 14;
            float ly = oneRow ? cy + btnH(0) / 2 - 16 * 0.7f : cy;
            g.text(HAND_B, 16, cr.x + 14, ly, "Runs kept: ", C::ink);
            g.text(HAND, 16, cr.x + 14 + g.textW(HAND_B, 16, "Runs kept: "), ly, keep, C::ink);
            float bx = oneRow ? cr.x + 14 + lw + 14 : cr.x + 14, by = oneRow ? cy : cy + 16 * 1.4f + 10;
            if (btn(u, hid("bt.change"), Rect(bx, by, b1, btnH(B_GHOST)), "Change it", B_GHOST)) a.go("mods", "basementory");
            if (oneRow) bx += b1 + 14; else by += btnH(0) + 10;
            if (btn(u, hid("bt.clear"), Rect(bx, by, b2, btnH(B_DANGER)), "Clear history", B_DANGER))
                a.ask("Clear the whole history? The file is left with no runs.", "Clear", true, [this, &a](bool ok) {
                    if (!ok) return;
                    if (!a.writeFile(a.env.savesDir + "basementory.txt", fileText(max))) { a.toast(2, "Couldn't write <b>basementory.txt</b> in the <code>saves</code> folder."); return; }
                    load(a); listKey.clear();
                    a.toast(1, "History cleared: <b>basementory.txt</b> has no runs now.");
                });
            para(g, cr.x + 14, cr.y + 14 + rowH2 + 10, iw, note, HAND, 14, C::inkSoft);
            y += ch;
        }
        y += 70;
        u.endScroll(body, y - top);
        int clicked = -1;
        std::vector<App::Act> acts = {{"?", B_GHOST | B_ROUND}, {"Turn it on", B_GHOST}};
        std::string badge = !loaded ? "" : std::to_string(runs.size()) + " run" + (runs.size() == 1 ? "" : "s") + (max >= 1 ? " \xC2\xB7 keeps " + std::to_string(max) : "");
        float hh = a.header("runs", "Basementory", "grave", badge, acts, clicked, loaded ? &tabs : nullptr, loaded ? &counts : nullptr, loaded ? &tab : nullptr);
        if (std::fabs(hh - headerH) > 0.5f) { headerH = hh; u.anim(); }
        if (tab != before) u.scrollTo(body, 0);
        if (clicked == 0) { a.helpOpen = !a.helpOpen; u.anim(); }
        if (clicked == 1) a.go("mods", "basementory");
        if (loaded && u.topLayer == 0) {   // (L / R: the tabs)
            int dir = u.takeNav(N_TABL) ? -1 : u.takeNav(N_TABR) ? 1 : 0;
            if (dir) { int k = 0; for (size_t j = 0; j < tabs.size(); j++) if (tabs[j].first == tab) k = (int)j; tab = tabs[(k + dir + 3) % 3].first; u.scrollTo(body, 0); }
        }
    }
    double enteredT = 0;
};

}  // namespace

Section* makeRuns() { return new Runs(); }

}  // namespace atlas
