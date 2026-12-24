// The Atlas inside the game: Challenge Lab (tools/atlas.html's MODULES.challenges). The same To Do List and editor;
// the game reads mods/customchallenges.txt when it opens, and "Save" writes it there at once.
#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace atlas {

namespace {

std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string jsNum(double v) {   // (as JavaScript writes a number)
    char b[40]; snprintf(b, sizeof b, "%.10g", v); std::string s = b;
    if (s == "-0") s = "0";
    return s;
}

struct Stat { std::string key, label, hint; double lo, hi, step; };
struct Chal {
    std::string name = "Challenge", goal = "mom", character = "isaac", treasure = "normal";
    std::vector<int> items; int trinket = 0;
    bool dark = false, maze = false, lost = false, blind = false, bad_luck = false, hard = false, complete = false;
    std::vector<std::pair<std::string, double>> stats;   // (in STATS' order)
    bool hasStat(const std::string& k) const { for (auto& s : stats) if (s.first == k) return true; return false; }
    double stat(const std::string& k) const { for (auto& s : stats) if (s.first == k) return s.second; return 0; }
    void setStat(const std::string& k, double v, const std::vector<Stat>& order) {
        for (auto& s : stats) if (s.first == k) { s.second = v; return; }
        stats.push_back({k, v});
        std::stable_sort(stats.begin(), stats.end(), [&](const std::pair<std::string, double>& a, const std::pair<std::string, double>& b) {
            int ia = 0, ib = 0; for (size_t i = 0; i < order.size(); i++) { if (order[i].key == a.first) ia = (int)i; if (order[i].key == b.first) ib = (int)i; }
            return ia < ib;
        });
    }
    void delStat(const std::string& k) { for (size_t i = 0; i < stats.size(); i++) if (stats[i].first == k) { stats.erase(stats.begin() + i); return; } }
};

class Challenges : public Section {
public:
    std::vector<Chal> list; int sel = -1;
    bool advOpen = false;
    std::string itemText, savedSig;
    Scroller body; float headerH = 120;
    int MAX = 8, MAXNAME = 20;
    std::vector<Stat> STATS;
    std::vector<std::pair<std::string, std::string>> GOALS, CHARS;   // (key, name), in order
    struct Item { int id; std::string name; bool active; int who; };   // who: 1 The Gone's, 2 Bumba's
    std::vector<Item> ITEMS;
    std::vector<std::string> TRINKETS;

    const J& D() { return data()["challenges"]; }
    void init() {
        if (!STATS.empty()) return;
        MAX = D()["MAX"].i() ? D()["MAX"].i() : 8; MAXNAME = D()["MAXNAME"].i() ? D()["MAXNAME"].i() : 20;
        const J& st = D()["STATS"];
        for (size_t i = 0; i < st.size(); i++) STATS.push_back({st[i][(size_t)0].str(), st[i][1].str(), st[i][2].str(), st[i][3].num(), st[i][4].num(), st[i][5].num()});
        const J& go = D()["GOALS"]; for (size_t i = 0; i < go.size(); i++) GOALS.push_back({go.key(i), go[i].str()});
        const J& ch = D()["CHARS"]; for (size_t i = 0; i < ch.size(); i++) CHARS.push_back({ch.key(i), ch[i].str()});
        const J& it = D()["CL_ITEMS"];
        for (size_t i = 0; i < it.size(); i++) ITEMS.push_back({it[i][(size_t)0].i(), it[i][1].str(), it[i][2].truthy(), it[i][3].i()});
        const J& tr = data()["global"]["TRINKETS"]; for (size_t i = 0; i < tr.size(); i++) TRINKETS.push_back(tr[i].str());
    }
    const Item* item(int id) { for (auto& i : ITEMS) if (i.id == id) return &i; return nullptr; }
    std::string goalName(const std::string& k) { for (auto& g : GOALS) if (g.first == k) return g.second; return k; }
    std::string charName(const std::string& k) { for (auto& g : CHARS) if (g.first == k) return g.second; return k; }
    bool isGoal(const std::string& k) { for (auto& g : GOALS) if (g.first == k) return true; return false; }
    bool isChar(const std::string& k) { for (auto& g : CHARS) if (g.first == k) return true; return false; }
    std::string cleanName(const std::string& s) {
        std::string o;
        for (char c : s) if (isalnum((unsigned char)c) || strchr(" :.-!?/()", c)) o += c;
        size_t a = o.find_first_not_of(' '); o = a == std::string::npos ? "" : o.substr(a);
        return o.substr(0, MAXNAME);
    }
    bool statNum(const Stat& st, std::string v, double& out) {
        v = trim(v); if (!v.empty() && (v[0] == 'x' || v[0] == 'X')) v = v.substr(1);
        if (v.empty()) return false;
        char* e; double n = strtod(v.c_str(), &e); if (e == v.c_str() || !std::isfinite(n)) return false;
        out = std::max(st.lo, std::min(st.hi, n)); return true;
    }

    // ---- the file (the page's parse / serialize)
    std::vector<Chal> parse(const std::string& text0) {
        std::vector<Chal> out; Chal* cur = nullptr; std::string text = text0;
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text = text.substr(3);
        size_t p = 0;
        while (p <= text.size()) {
            size_t e = text.find('\n', p); if (e == std::string::npos) e = text.size();
            std::string line = trim(text.substr(p, e - p)); p = e + 1;
            if (line.empty() || line[0] == ';' || line[0] == '#') { if (e >= text.size()) break; continue; }
            if (lower(line) == "[challenge]") { out.push_back(Chal()); cur = &out.back(); cur->name = ""; continue; }
            size_t eq = line.find('='); if (!cur || eq == std::string::npos) continue;
            std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
            if (k != "name") { size_t sc = v.find(';'); if (sc != std::string::npos) v = trim(v.substr(0, sc)); }
            std::string lv = lower(v);
            if (k == "name") cur->name = cleanName(v);
            else if (k == "goal") cur->goal = isGoal(lv) ? lv : lv == "chest" ? "the_chest" : "mom";
            else if (k == "character") cur->character = isChar(lv) ? lv : (lv == "???" || lv == "blue_baby") ? "bluebaby" : lv == "the_gone" ? "thegone" : "isaac";
            else if (k == "curse" || k == "curses") { cur->dark = lv.find("darkness") != std::string::npos; cur->maze = lv.find("labyrinth") != std::string::npos; cur->lost = lv.find("lost") != std::string::npos; cur->blind = lv.find("blind") != std::string::npos; }
            else if (k == "treasure_rooms" || k == "treasure") cur->treasure = lv == "fewer" || lv == "none" ? lv : "normal";
            else if (k == "bad_luck") cur->bad_luck = atoi(v.c_str()) > 0;
            else if (k == "hard_mode") cur->hard = atoi(v.c_str()) > 0;
            else if (k == "complete") cur->complete = atoi(v.c_str()) > 0;
            else if (k == "trinket") { int t = atoi(v.c_str()); cur->trinket = t >= 1 && t <= 34 ? t : 0; }
            else if (k == "items") {
                cur->items.clear(); size_t q = 0;
                while (q < v.size() && cur->items.size() < 20) {
                    while (q < v.size() && !isdigit((unsigned char)v[q])) q++;
                    if (q >= v.size()) break;
                    int n = 0; while (q < v.size() && isdigit((unsigned char)v[q])) n = n * 10 + (v[q++] - '0');
                    if (item(n)) cur->items.push_back(n);
                }
            } else for (auto& st : STATS) if (st.key == k) { double n; if (statNum(st, v, n)) cur->setStat(k, n, STATS); }
            if (e >= text.size()) break;
        }
        for (auto& c : out) if (c.name.empty()) c.name = "Challenge";
        return out;
    }
    std::string serialize() {
        std::string s = "; IsaacRecomp - Challenge Lab: your own challenges, in the order the game shows them (at most " + std::to_string(MAX) + ").\n"
                        "; Made with the Atlas (Challenge Lab: in the game, or tools/atlas.html). It goes in the game's \"mods\" folder.\n"
                        ";   goal = mom | moms_heart | isaac | satan | the_chest\n"
                        ";   character = isaac | magdalene | cain | judas | bluebaby | eve | samson | thegone | bumba (their mod turns on for the challenge; Bumba: not in the original game)\n"
                        ";   items = item numbers, separated by commas (the same one can go more than once; only these are given)\n"
                        ";   (230-232: The Gone's items, 233-235: Bumba's: their mod turns on for the challenge)      trinket = its number (0: none)\n"
                        ";   curse = any of darkness, labyrinth, lost, blind (can't shoot)      treasure_rooms = normal | fewer | none      bad_luck = 0 | 1\n"
                        ";   hard_mode = 0 | 1 (Eternal Edition's hard mode)\n"
                        ";   (advanced, optional) speed, tears, range, luck: + or -; damage, shot_speed: times; hearts, soul_hearts,\n"
                        ";   coins, bombs, keys: how many. Left out: as the character has them.\n"
                        ";   complete = 1 once you have finished it (crossed out in the game; the game sets it)\n";
        for (size_t i = 0; i < list.size(); i++) {
            const Chal& c = list[i];
            std::string curse;
            for (auto p : {std::make_pair(c.dark, "darkness"), std::make_pair(c.maze, "labyrinth"), std::make_pair(c.lost, "lost"), std::make_pair(c.blind, "blind")})
                if (p.first) curse += (curse.empty() ? "" : ", ") + std::string(p.second);
            if (curse.empty()) curse = "none";
            std::string ids, names;
            for (size_t j = 0; j < c.items.size(); j++) { ids += (j ? ", " : "") + std::to_string(c.items[j]); names += (j ? ", " : "") + (item(c.items[j]) ? item(c.items[j])->name : ""); }
            s += "\n[challenge]\n; " + std::to_string(i + 1) + "\nname = " + c.name + "\ngoal = " + c.goal + "\ncharacter = " + c.character +
                 "\nitems = " + ids + (c.items.empty() ? "" : "   ; " + names) +
                 "\ntrinket = " + std::to_string(c.trinket) + (c.trinket && c.trinket <= (int)TRINKETS.size() ? "   ; " + TRINKETS[c.trinket - 1] : "") +
                 "\ncurse = " + curse + "\ntreasure_rooms = " + c.treasure + "\nbad_luck = " + (c.bad_luck ? "1" : "0") + "\nhard_mode = " + (c.hard ? "1" : "0") + "\n";
            for (auto& st : c.stats) s += st.first + " = " + jsNum(st.second) + "\n";
            s += std::string("complete = ") + (c.complete ? "1" : "0") + "\n";
        }
        return s;
    }
    std::string summary(const Chal& c) {
        std::vector<std::string> w = {charName(c.character), "to " + goalName(c.goal)};
        if (!c.items.empty()) w.push_back(std::to_string(c.items.size()) + (c.items.size() == 1 ? " item" : " items"));
        if (c.trinket && c.trinket <= (int)TRINKETS.size()) w.push_back(TRINKETS[c.trinket - 1]);
        if (c.dark) w.push_back("darkness"); if (c.maze) w.push_back("XL floors"); if (c.lost) w.push_back("lost"); if (c.blind) w.push_back("can't shoot");
        if (c.treasure == "fewer") w.push_back("fewer treasure"); else if (c.treasure == "none") w.push_back("no treasure");
        if (c.bad_luck) w.push_back("bad luck");
        if (c.hard) w.push_back("hard mode");
        if (!c.stats.empty()) w.push_back("own stats");
        if (c.complete) w.push_back("finished");
        std::string o; for (size_t i = 0; i < w.size(); i++) o += (i ? ", " : "") + w[i];
        return o;
    }
    int findItem(std::string s) {
        s = lower(trim(s)); if (s.empty()) return 0;
        std::string t = s;
        for (const std::string suf : {" - the gone", " - bumba"}) if (t.size() > suf.size() && t.compare(t.size() - suf.size(), suf.size(), suf) == 0) t = trim(t.substr(0, t.size() - suf.size()));
        if (!t.empty() && t.back() == ')') { size_t o = t.rfind('('); if (o != std::string::npos) { int n = atoi(t.c_str() + o + 1); if (item(n)) return n; } }
        bool digits = !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return isdigit((unsigned char)c); });
        if (digits && item(atoi(s.c_str()))) return atoi(s.c_str());
        for (auto& i : ITEMS) if (lower(i.name) == s) return i.id;
        int found = 0, n = 0; for (auto& i : ITEMS) if (lower(i.name).find(s) != std::string::npos) { found = i.id; n++; }
        return n == 1 ? found : 0;
    }
    std::string sig() { return serialize(); }
    bool dirty() { return sig() != savedSig; }

    // ---- Section
    void enter(App& a) override {
        init();
        list.clear(); sel = -1; itemText.clear(); body = Scroller();
        std::string t;
        if (a.readFile(a.env.modsDir + "customchallenges.txt", t)) {
            auto got = parse(t);
            if ((int)got.size() > MAX) got.resize(MAX);
            list = got;
            if (!list.empty()) sel = 0;
        }
        advOpen = sel >= 0 && !list[sel].stats.empty();
        savedSig = sig();
    }
    bool save(App& a) {
        if (!a.writeFile(a.env.modsDir + "customchallenges.txt", serialize())) { a.toast(2, "Couldn't write <b>customchallenges.txt</b> in the game's <code>mods</code> folder."); return false; }
        savedSig = sig();
        a.toast(1, App::savedIn("customchallenges.txt", a.env.modsDir));
        return true;
    }
    bool leave(App& a) override {
        if (!dirty()) return true;
        a.ask3("Your changes aren't saved yet. Save them to customchallenges.txt before leaving?", "Save", "Don't save", [this, &a](int r) {
            if (r < 0) return;
            if (r == 1 && !save(a)) return;
            savedSig = sig(); a.close(true);
        });
        return false;
    }
    void select(App& a, int i) { sel = i; advOpen = !list[sel].stats.empty(); itemText.clear(); a.ui.anim(); }

    // ---- the To Do List (.sheet)
    float sheet(App& a, float x, float y, float w, bool draw) {
        Gfx& g = a.g; Ui& u = a.ui;
        float iy = y + 3 + 12 + 2;
        float ttlH = 22 + 8 + 4;
        float nW = 2.1f * 16;
        std::vector<float> rowH;
        float mvW = 3 * btnW(g, "\xE2\x86\x91", B_SM | B_GHOST) + 6;
        const float mvW2 = 3 * 26 + 6;
        mvW = mvW2;
        for (auto& c : list) {
            float rowW = w - 6 - 24 + 8, tw = rowW - 4 - mvW - 6 - (4 + nW + 6);
            rowH.push_back(6 + para(g, 0, 0, tw, c.name, HAND_B, 19, C::ink, 1.15f, 0, 0, false) + para(g, 0, 0, tw, summary(c), HAND, 13, C::ink, 1.15f, 0, 0, false) + 6);
        }
        float listH = 0; for (float h : rowH) listH += h;
        if (list.empty()) listH = 8 + 16 * 1.4f + 8;
        float h = 3 + 12 + 2 + ttlH + listH + 10 + 3;
        if (!draw) return h;
        Rect r(x, y, w, h);
        g.save(); g.rotate(-0.4f, r.cx(), r.cy());
        g.shadow(r, R4(6, 12, 8, 14), 5, 6, C::black.alpha(0.18f));
        g.rrect(r, R4(6, 12, 8, 14), C::paper3, C::black, 3);
        g.restore();
        // the title, wavy underline
        float tw = g.textW(HAND_B, 22, "To Do List");
        g.text(HAND_B, 22, r.cx(), iy - 0.2f * 22, "To Do List", C::ink, 1);
        {
            std::string d; float ux = r.cx() - tw / 2, uy = iy + 22 + 5;
            char b[64]; snprintf(b, sizeof b, "M%.2f %.2f", ux, uy); d = b;
            for (float px = ux; px < ux + tw; px += 6) { snprintf(b, sizeof b, " Q%.2f %.2f %.2f %.2f", px + 1.5f, uy - 2.2f, px + 3, uy); d += b; snprintf(b, sizeof b, " Q%.2f %.2f %.2f %.2f", px + 4.5f, uy + 2.2f, px + 6, uy); d += b; }
            g.path(d, C::none, C::blood, 2);
        }
        float ly = iy + ttlH;
        if (list.empty()) g.text(HAND, 16, r.cx(), ly + 8, "No challenges yet", C::inkSoft, 1);
        for (size_t i = 0; i < list.size(); i++) {
            Chal& c = list[i];
            Rect row(x + 3 + 12 - 4, ly, w - 6 - 24 + 8, rowH[i]);
            if ((int)i == sel) g.rrect(row, R4(4), Col(201 / 255.f, 150 / 255.f, 148 / 255.f, 0.35f));
            if (i + 1 < list.size()) g.line(row.x, row.b() - 1, row.r(), row.b() - 1, C::line, 2, false, 6, 4);
            float cx = row.x + 4;
            g.text(HAND_B, 20, cx, row.cy() - 20 * 0.7f, std::to_string(i + 1) + ".", C::inkSoft);
            float px = cx + nW + 6, pw = row.r() - 4 - mvW - 6 - px;
            Rect pick(px, row.y + 6, pw, row.h - 12);
            uint32_t pid = hid("cl.pick", (int)i);
            u.item(pid, pick);
            float nh = para(g, px, pick.y, pw, c.name, HAND_B, 19, C::ink, 1.15f);
            if (c.complete) {   // (crossed out)
                auto ls = g.wrap(HAND_B, 19, c.name, pw);
                for (size_t l = 0; l < ls.size(); l++) { float lw = g.textW(HAND_B, 19, ls[l]), yy = pick.y + l * 19 * 1.15f + 19 * 0.62f; g.line(px, yy, px + lw, yy, C::blood, 3, false); }
            }
            para(g, px, pick.y + nh, pw, summary(c), HAND, 13, C::inkSoft, 1.15f);
            if (u.clicked(pid)) select(a, (int)i);
            // the moves
            float bx = row.r() - 4 - mvW, bh = 24, by = row.cy() - bh / 2;
            const char* lab[3] = {"\xE2\x86\x91", "\xE2\x86\x93", "\xC3\x97"};
            for (int k = 0; k < 3; k++) {
                float bw = 26;
                bool dis = (k == 0 && i == 0) || (k == 1 && i + 1 == list.size());
                if (btn(u, hid("cl.mv" + std::to_string(k), (int)i), Rect(bx, by, bw, bh), lab[k], B_SM | B_GHOST, dis)) {
                    if (k == 0) { std::swap(list[i - 1], list[i]); sel = (int)i - 1; }
                    else if (k == 1) { std::swap(list[i + 1], list[i]); sel = (int)i + 1; }
                    else { list.erase(list.begin() + i); if (sel >= (int)list.size()) sel = (int)list.size() - 1; }
                    u.anim();
                    return h;
                }
                bx += bw + 3;
            }
            ly += rowH[i];
        }
        return h;
    }

    // ---- the editor (.ed): label | control rows
    struct Row { float y, h; };
    float editor(App& a, float x, float y, float w) {
        Gfx& g = a.g; Ui& u = a.ui;
        static Chal blank; blank = Chal();
        bool on = sel >= 0 && sel < (int)list.size();
        Chal& c = on ? list[sel] : blank;
        bool narrow = g.W <= 560;
        x += 3; w -= 6;   // (inside the card's border)
        float lw = narrow ? w - 28 : 9.5f * 16, cx = narrow ? x + 14 : x + 14 + lw + 14, cw = narrow ? w - 28 : w - 28 - lw - 14;
        float fh = 36, yy = y + 3 + 14;
        float selW = std::min(cw, 420.f);
        auto label = [&](float ry, float rh, const std::string& t, const std::string& hint) -> float {
            float th = 16 * 1.4f + (hint.empty() ? 0 : 13 * 1.2f);
            float ty = narrow ? ry : ry + rh / 2 - th / 2;
            g.text(HAND_B, 16, x + 14, ty, t, C::ink);
            if (!hint.empty()) g.text(HAND, 13, x + 14, ty + 16 * 1.4f - 2, hint, C::inkSoft);
            return narrow ? th + 2 : 0;
        };
        auto selectRow = [&](const char* id, const std::string& lab, const std::string& hint, std::vector<std::string> opts, int& idx) -> bool {
            yy += label(yy, fh, lab, hint);
            bool ch = false;
            if (on) ch = selectBox(u, a, hid(id), Rect(cx, yy, selW, fh), idx, opts);
            else { int d = idx; g.save(); g.opacity(0.6f); selectBox(u, a, hid(std::string(id) + ".off"), Rect(cx, yy, selW, fh), d, opts); g.restore(); }
            yy += fh + (narrow ? 10 : 10);
            return ch && on;
        };
        // Name
        {
            yy += label(yy, fh, "Name", "");
            float ncw = g.textW(HAND, 14, "20 / 20") + 8;
            std::string v = on ? c.name : "";
            float nw = std::min(cw - ncw - 8, 420.f);
            if (field(u, hid(on ? "cl.name" : "cl.name.off"), Rect(cx, yy, nw, fh), v, MAXNAME, false, "Name", HAND, 16) && on) {
                std::string cl = cleanName(v); c.name = trim(cl).empty() ? "Challenge" : trim(cl);
            }
            if (on) g.text(HAND, 14, cx + nw + 8, yy + fh / 2 - 14 * 0.7f, std::to_string(u.editId == hid("cl.name") ? cleanName(u.editText).size() : c.name.size()) + " / " + std::to_string(MAXNAME), C::inkSoft);
            yy += fh + 10;
        }
        // Ends at / Character
        {
            std::vector<std::string> o; int idx = 0;
            for (size_t i = 0; i < GOALS.size(); i++) { o.push_back(GOALS[i].second); if (GOALS[i].first == c.goal) idx = (int)i; }
            if (selectRow("cl.goal", "Ends at", "", o, idx)) c.goal = GOALS[idx].first;
            o.clear(); idx = 0;
            for (size_t i = 0; i < CHARS.size(); i++) { o.push_back(CHARS[i].second + (CHARS[i].first == "thegone" || CHARS[i].first == "bumba" ? " (mod)" : "")); if (CHARS[i].first == c.character) idx = (int)i; }
            if (selectRow("cl.char", "Character", "", o, idx)) c.character = CHARS[idx].first;
        }
        // Items: a field + Add; the chips under it
        {
            float ry = yy;
            if (narrow) yy += label(yy, fh, "Items", "Only these");
            float aw = btnW(g, "Add", B_SM), fw = std::min(cw - aw - 8, 420.f);
            std::string before = itemText;
            field(u, hid(on ? "cl.item" : "cl.item.off"), Rect(cx, yy, fw, fh), itemText, 40, false, "Item name or number", HAND, 16);
            if (itemText.empty() && u.editId != hid("cl.item")) g.text(HAND, 16, cx + 9, yy + fh / 2 - 16 * 0.7f, "Item name or number", hex(0x9e9586));
            lastAddRect = Rect(cx, yy, fw + 8 + aw, fh);
            bool add = btn(u, hid("cl.add"), Rect(cx + fw + 8, yy + (fh - btnH(B_SM)) / 2, aw, btnH(B_SM)), "Add", B_SM, !on);
            if (on && u.submitted == hid("cl.item")) add = true;
            if (add && on) addItem(a, c);
            int res = a.listResult(hid("cl.add"));
            if (res >= 0 && on && res < (int)pickIds.size()) {
                if (c.items.size() >= 20) a.toast(2, "At most 20 starting items.");
                else { c.items.push_back(pickIds[res]); itemText.clear(); }
            }
            yy += fh;
            if (on && !c.items.empty()) {   // .ichips
                yy += 8; float px = cx, chH = 15 * 1.4f + 2 + 4;
                for (size_t j = 0; j < c.items.size(); j++) {
                    const Item* it = item(c.items[j]); if (!it) continue;
                    std::string t = it->name + (it->active ? " (active)" : "") + (it->who == 1 ? " (The Gone)" : it->who == 2 ? " (Bumba)" : "");
                    float tw = g.textW(HAND, 15, t), bw = g.textW(HAND_B, 16, "\xC3\x97") + 10, ww = 10 + tw + 4 + bw + 3 + 4;
                    if (px > cx && px + ww > cx + cw) { px = cx; yy += chH + 6; }
                    Rect cr(px, yy, ww, chH);
                    g.rrect(cr, R4(14, 11, 13, 12), C::paper3, it->active ? C::blood : C::black, 2);
                    g.text(HAND, 15, px + 2 + 10, yy + 2 + 1, t, C::ink);
                    Rect xb(cr.r() - 2 - 3 - bw, cr.y + 2, bw, chH - 4);
                    uint32_t xid = hid("cl.rm", (int)j); u.item(xid, xb);
                    g.text(HAND_B, 16, xb.cx(), xb.cy() - 16 * 0.7f, "\xC3\x97", u.hovered(xid) ? C::black : C::blood, 1);
                    if (u.clicked(xid)) { c.items.erase(c.items.begin() + j); u.anim(); break; }
                    px += ww + 6;
                }
                yy += chH;
            }
            if (!narrow) label(ry, yy - ry, "Items", "Only these");
            yy += 10;
            (void)before;
        }
        // Trinket
        {
            std::vector<std::string> o = {"None"};
            for (size_t i = 0; i < TRINKETS.size(); i++) o.push_back(TRINKETS[i] + (i == 33 ? " (Eternal Edition)" : ""));
            int idx = c.trinket;
            if (selectRow("cl.trinket", "Trinket", "", o, idx)) c.trinket = idx;
        }
        // tick cards in two columns (.checks)
        auto checks = [&](const char* id, const std::string& lab, const std::string& hint, std::vector<std::tuple<std::string, std::string, bool*>> t) {
            float gw = std::min(cw, 440.f), colW = (gw - 6) / 2;
            float h = 0; std::vector<float> rh;
            for (size_t i = 0; i < t.size(); i += 2) {
                float m = 0; for (size_t j = i; j < std::min(t.size(), i + 2); j++) m = std::max(m, togH(g, colW, std::get<0>(t[j]), std::get<1>(t[j])));
                rh.push_back(m); h += m + (i ? 6 : 0);
            }
            yy += label(yy, h, lab, hint);
            float ry = yy;
            for (size_t i = 0; i < t.size(); i++) {
                float rowY = ry; for (size_t k = 0; k < i / 2; k++) rowY += rh[k] + 6;
                Rect r(cx + (i % 2) * (colW + 6), rowY, colW, rh[i / 2]);
                bool v = *std::get<2>(t[i]);
                if (tog(u, hid(std::string(id) + std::to_string(i)), r, v, std::get<0>(t[i]), std::get<1>(t[i]), !on) && on) *std::get<2>(t[i]) = v;
            }
            yy += h + 10;
        };
        checks("cl.curse", "Curses", "Every floor", {{"Darkness", "", &c.dark}, {"Labyrinth", "XL floors", &c.maze}, {"Lost", "bigger floors", &c.lost}, {"Blind", "no tears", &c.blind}});
        {
            std::vector<std::string> o = {"As usual", "Fewer", "None"}, k = {"normal", "fewer", "none"};
            int idx = 0; for (int i = 0; i < 3; i++) if (k[i] == c.treasure) idx = i;
            if (selectRow("cl.treasure", "Treasure rooms", "", o, idx)) c.treasure = k[idx];
        }
        checks("cl.rule", "Rules", "", {{"Bad luck", "-2 luck", &c.bad_luck}, {"Hard mode", "Eternal Edition", &c.hard}});
        // Base stats (details)
        {
            g.line(x + 14, yy, x + w - 14, yy, C::line, 2, false, 6, 4);
            yy += 8;
            float sw = g.textW(HAND_B, 16, "Base stats") + 18;
            Rect sr(x + 14, yy, sw, 16 * 1.4f);
            uint32_t sid = hid("cl.adv"); u.item(sid, sr, on);
            float ax = sr.x + 5, ay = sr.cy();
            char b[200];
            if (advOpen) snprintf(b, sizeof b, "M%.1f %.1f L%.1f %.1f L%.1f %.1f Z", ax - 4.5f, ay - 3, ax + 4.5f, ay - 3, ax, ay + 4);
            else snprintf(b, sizeof b, "M%.1f %.1f L%.1f %.1f L%.1f %.1f Z", ax - 3, ay - 4.5f, ax + 4, ay, ax - 3, ay + 4.5f);
            g.path(b, C::ink);
            g.text(HAND_B, 16, sr.x + 18, sr.y, "Base stats", u.hovered(sid) ? C::blood : C::ink);
            if (on && u.clicked(sid)) { advOpen = !advOpen; u.anim(); }
            yy += 16 * 1.4f;
            if (advOpen) {
                yy += 6;
                g.text(HAND, 13, x + 14, yy, "Empty: the character's own.", C::inkSoft); yy += 13 * 1.4f + 8;
                float gwid = w - 28; int cols = std::max(1, (int)((gwid + 12) / (140 + 12)));
                float colW = (gwid - (cols - 1) * 12) / cols, rowH = 15 * 1.4f + 2 + 32;
                for (size_t i = 0; i < STATS.size(); i++) {
                    const Stat& st = STATS[i];
                    float sx = x + 14 + (i % cols) * (colW + 12), sy = yy + (i / cols) * (rowH + 8);
                    g.text(HAND, 15, sx, sy, st.label, C::ink);
                    if (!st.hint.empty()) g.text(HAND, 12, sx + g.textW(HAND, 15, st.label) + 4, sy + 3, st.hint, C::inkSoft);
                    std::string v = c.hasStat(st.key) ? jsNum(c.stat(st.key)) : "";
                    uint32_t fid = hid("cl.s." + st.key);
                    Rect fr(sx, sy + 15 * 1.4f + 2, colW, 32);
                    if (field(u, fid, fr, v, 12, true, st.label, HAND, 15) && on) {
                        double n; if (statNum(st, v, n)) c.setStat(st.key, n, STATS); else c.delStat(st.key);
                    }
                    if (v.empty() && u.editId != fid) g.text(HAND, 15, fr.x + 9, fr.cy() - 15 * 0.7f, "-", hex(0x9e9586));
                }
                yy += ((STATS.size() + cols - 1) / cols) * (rowH + 8) - 8;
            }
            yy += 10;
        }
        checks("cl.done", "Done", "", {{"Crossed out", "", &c.complete}});
        // the notes
        {
            std::vector<std::string> notes;
            if (!on) notes.push_back("Choose a challenge in the list, or add one.");
            else {
                bool gone = c.character == "thegone", bumba = c.character == "bumba";
                for (int n : c.items) if (item(n)) { gone |= item(n)->who == 1; bumba |= item(n)->who == 2; }
                if (gone) notes.push_back("The Gone's mod turns on by itself for this challenge, even when it is off.");
                if (bumba) notes.push_back("Bumba's mod too (not in the original game: there Isaac, without his items).");
                if (c.trinket == 34) notes.push_back("Game Squid: Eternal Edition only.");
                std::vector<int> act; for (int n : c.items) if (item(n) && item(n)->active) act.push_back(n);
                if (act.size() > 1) notes.push_back("One active item: " + item(act.back())->name + " stays.");
            }
            std::string t; for (auto& n : notes) t += (t.empty() ? "" : " ") + n;
            if (!t.empty()) yy += para(g, x + 14, yy, w - 28, t, HAND, 14, on ? C::blood : C::inkSoft);
        }
        return yy + 14 + 3 - y;
    }
    std::vector<int> pickIds;
    void addItem(App& a, Chal& c) {
        int id = findItem(itemText);
        if (id) {
            if (c.items.size() >= 20) { a.toast(2, "At most 20 starting items."); return; }
            c.items.push_back(id); itemText.clear(); a.ui.anim(); return;
        }
        // (no single match: the items that match, to choose from - all of them when nothing is typed)
        std::string q = lower(trim(itemText));
        std::vector<std::string> opts; pickIds.clear();
        for (auto& i : ITEMS) if (q.empty() || lower(i.name).find(q) != std::string::npos || std::to_string(i.id) == q) {
            opts.push_back(i.name + " (" + std::to_string(i.id) + ")" + (i.who == 1 ? " - The Gone" : i.who == 2 ? " - Bumba" : "")); pickIds.push_back(i.id);
        }
        if (opts.empty()) { a.toast(2, "No item called \"" + sh(itemText) + "\": try another name or number."); return; }
        a.openList(hid("cl.add"), opts, -1, a.ui.screen(lastAddRect));
    }
    Rect lastAddRect;

    void frame(App& a) override {
        init();
        Gfx& g = a.g; Ui& u = a.ui;
        g.fill(Rect(0, 0, g.W, g.H), C::paper);
        float top = headerH;
        Rect view(0, top, g.W, g.H - top);
        u.beginScroll(body, view);
        Rect wr = a.wrap(top + 18, 0);
        float y = wr.y;
        if (a.helpOpen) y += a.helpBox("challenges", wr.x, y, wr.w);
        bool one = g.W <= 760;
        float lw = one ? wr.w : std::max(260.f, std::min(360.f, wr.w * 0.36f)), rx = one ? wr.x : wr.x + lw + 28, rw = one ? wr.w : wr.w - lw - 28;
        float ly = y;
        float sh_ = sheet(a, wr.x, ly, lw, false);
        sheet(a, wr.x, ly, lw, true);
        ly += sh_ + 14;
        float nb = btnW(g, "+ New challenge", B_SM);
        if (btn(u, hid("cl.new1"), Rect(wr.x, ly, nb, btnH(B_SM)), "+ New challenge", B_SM, (int)list.size() >= MAX) && (int)list.size() < MAX) {
            Chal c; c.name = "Challenge " + std::to_string(list.size() + 1); list.push_back(c); select(a, (int)list.size() - 1);
        }
        ly += btnH(B_SM) + 18;
        float ry = one ? ly : y;
        std::string num = sel >= 0 ? " " + std::to_string(sel + 1) : "";
        ry += secHead(g, rx, ry, rw, "Challenge" + num, "", true);
        card(g, Rect(rx, ry, rw, edH));   // (the card under the editor: its height from the frame before)
        float eh = editor(a, rx, ry, rw);
        if (std::fabs(eh - edH) > 0.5f) { edH = eh; u.anim(); }
        ry += edH;
        float bottom = std::max(ly, ry);
        bottom += 70;
        u.endScroll(body, bottom - top);
        int clicked = -1;
        std::vector<App::Act> acts = {{"?", B_GHOST | B_ROUND}, {"Turn it on", B_GHOST}, {"New list", B_GHOST}, {"Save", B_DARK}};
        float hh = a.header("challenges", "Challenge Lab", "flask", std::to_string(list.size()) + " / " + std::to_string(MAX), acts, clicked);
        if (std::fabs(hh - headerH) > 0.5f) { headerH = hh; u.anim(); }
        if (clicked == 0) { a.helpOpen = !a.helpOpen; u.anim(); }
        if (clicked == 1) a.go("mods", "challengelab");
        if (clicked == 2) {
            if (list.empty()) { sel = -1; }
            else a.ask("Start a new, empty list? The current one is lost unless you saved it.", "New list", true, [this](bool ok) { if (ok) { list.clear(); sel = -1; } });
        }
        if (clicked == 3) save(a);
    }
    float edH = 600;
};

}  // namespace

Section* makeChallenges() { return new Challenges(); }

}  // namespace atlas
