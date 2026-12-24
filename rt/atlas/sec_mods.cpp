// The Atlas inside the game: Mods (tools/atlas.html's MODULES.mods). The same tiles, loadout, presets and drawer;
// what's different: it starts from the game's own mods/mods.txt and the .mod files in its mods folder, and "Save
// mods.txt" writes the file there at once.
#include "app.h"
#include <algorithm>
#include <cmath>
#include <regex>

namespace atlas {

namespace {

std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::vector<std::string> lines(const std::string& t) {
    std::vector<std::string> v; size_t p = 0, n = t.size();
    if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) p = 3;
    while (p <= n) { size_t e = t.find('\n', p); if (e == std::string::npos) e = n; v.push_back(t.substr(p, e - p)); p = e + 1; }
    return v;
}

struct Opt { std::string key, value, note; };
struct Mod {
    std::string id, name, version, category = "Other", summary, description, warning, help;
    bool on = false;
    std::vector<Opt> options;
};
struct TxtSec { std::string id, title; int on = -1; std::vector<Opt> options; };

std::vector<TxtSec> parseTxt(const std::string& text) {   // (the page's parseTxt)
    std::vector<TxtSec> secs; TxtSec* cur = nullptr; std::string note; bool first = false;
    for (auto& raw : lines(text)) {
        std::string line = trim(raw);
        if (line.empty()) { note.clear(); continue; }
        if (line[0] == ';' || line[0] == '#') {
            std::string c = trim(line.substr(1));
            if (cur && first) { cur->title = c; first = false; } else note = c;
            continue;
        }
        if (line[0] == '[') {
            size_t e = line.find(']');
            if (e != std::string::npos) { secs.push_back(TxtSec()); cur = &secs.back(); cur->id = lower(trim(line.substr(1, e - 1))); first = true; note.clear(); continue; }
        }
        first = false;
        size_t eq = line.find('='); if (eq == std::string::npos || !cur) continue;
        std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
        if (k == "on") { std::string l = lower(v); cur->on = (l == "1" || l == "yes" || l == "true" || l == "on"); }
        else cur->options.push_back({k, v, note});
        note.clear();
    }
    return secs;
}
bool parseMod(const std::string& text, Mod& m) {   // (tools/embed_mods.py)
    std::string note;
    for (auto& raw : lines(text)) {
        std::string line = trim(raw);
        if (line.empty()) { note.clear(); continue; }
        if (line[0] == ';' || line[0] == '#') { note = trim(line.substr(1)); continue; }
        size_t eq = line.find('='); if (eq == std::string::npos) continue;
        std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
        if (k == "id") m.id = lower(v);
        else if (k == "engine" || k == "author") {}
        else if (k == "name") m.name = v; else if (k == "version") m.version = v; else if (k == "description") m.description = v;
        else if (k == "warning") m.warning = v; else if (k == "help") m.help = v; else if (k == "category") m.category = v; else if (k == "summary") m.summary = v;
        else m.options.push_back({k, v, note});
        note.clear();
    }
    if (m.name.empty()) m.name = m.id;
    if (m.category.empty()) m.category = "Other";
    return !m.id.empty();
}
std::string firstSentence(const std::string& s) {
    for (size_t i = 0; i < s.size(); i++)
        if ((s[i] == '.' || s[i] == '!' || s[i] == '?') && (i + 1 == s.size() || isspace((unsigned char)s[i + 1]))) return s.substr(0, i + 1);
    return s;
}

// one option's control, from its note (the page's control())
struct Ctl {
    enum Kind { PICK, RNG, TICK, NUM, TXT } kind = TXT;
    std::string name, hint, unit; std::vector<std::string> choices; double lo = 0, hi = 0, step = 1;
};
Ctl control(const Opt& o) {
    Ctl c;
    static const std::regex keyRe("^[\\w-]+\\s*=\\s*"), listRe("^([^:]+?)\\s*:\\s*(.*)$"),
        rangeRe("^(-?\\d+(?:\\.\\d+)?)\\s*-\\s*(-?\\d+(?:\\.\\d+)?)\\s*(?:\\(([^)]*)\\))?\\s*:?\\s*(.*)$"), intRe("^-?\\d+$"), tickRe("^1\\s*:?\\s*"), toColon("^[^:]*:\\s*");
    std::string rest = std::regex_replace(o.note, keyRe, "", std::regex_constants::format_first_only);
    std::smatch lm, rm;
    bool isList = std::regex_match(rest, lm, listRe) && lm[1].str().find('|') != std::string::npos;
    bool isRange = std::regex_match(rest, rm, rangeRe);
    char* end = nullptr; double fv = strtod(o.value.c_str(), &end); bool num = end != o.value.c_str();
    if (isList) {
        c.kind = Ctl::PICK; std::string a = lm[1].str(); size_t p = 0;
        while (true) { size_t e = a.find('|', p); c.choices.push_back(trim(a.substr(p, e == std::string::npos ? std::string::npos : e - p))); if (e == std::string::npos) break; p = e + 1; }
        if (std::find(c.choices.begin(), c.choices.end(), o.value) == c.choices.end()) c.choices.push_back(o.value);
        c.hint = lm[2].str();
    } else if (isRange && num) {
        c.kind = Ctl::RNG; c.lo = atof(rm[1].str().c_str()); c.hi = atof(rm[2].str().c_str()); c.unit = rm[3].str() == "%" ? "%" : "";
        c.step = (rm[1].str() + rm[2].str()).find('.') != std::string::npos ? 0.1 : c.hi - c.lo > 20 ? 5 : 1;
        c.hint = rm[4].str(); (void)fv;
    } else if (o.value == "0" || o.value == "1") {
        c.kind = Ctl::TICK; c.hint = std::regex_replace(rest, tickRe, "", std::regex_constants::format_first_only);
    } else if (std::regex_match(o.value, intRe)) {
        c.kind = Ctl::NUM; c.hint = std::regex_replace(rest, toColon, "", std::regex_constants::format_first_only);
    } else {
        c.kind = Ctl::TXT; c.hint = std::regex_replace(rest, toColon, "", std::regex_constants::format_first_only);
    }
    c.name = o.key; for (auto& ch : c.name) if (ch == '_') ch = ' ';
    if (!c.name.empty()) c.name[0] = (char)toupper((unsigned char)c.name[0]);
    return c;
}
std::string fmtNum(double v, double step) {
    char b[32];
    if (step < 1) snprintf(b, sizeof b, "%.1f", v); else snprintf(b, sizeof b, "%.0f", v);
    std::string s = b;
    if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    if (s == "-0") s = "0";
    return s;
}

class Mods : public Section {
public:
    std::vector<Mod> mods, builtin;
    std::vector<TxtSec> orphans;   // mods.txt's sections of mods that aren't in the folder (kept as they are)
    std::string cat = "all";
    int open = -1, base = 0;       // base: the preset the settings started from (-1: a mods.txt of no preset)
    int closingIdx = -1; double openT = 0, closeT = -1;
    bool dirty = false, moreOpen = false;
    std::string savedSig;
    Scroller body, drawerSc;
    std::vector<std::pair<int, double>> pops;   // (tiles whose icon pops: turned on)
    double switchFlashT = -1;

    // ---- data
    const J& D() { return data()["mods"]; }
    std::string iconOf(const Mod& m) {
        const J& mi = D()["MOD_ICON"]; std::string n = mi.has(m.id) ? mi[m.id].str() : "";
        return n.empty() || !data()["global"]["ICON"].has(n) ? "puzzle" : n;
    }
    std::string catName(const std::string& c) { const J& n = D()["CAT_NAMES"]; return n.has(c) ? n[c].str() : c; }
    std::string sumOf(const Mod& m) { return m.summary.empty() ? firstSentence(m.description) : m.summary; }
    int find(const std::string& id) { for (size_t i = 0; i < mods.size(); i++) if (mods[i].id == id) return (int)i; return -1; }
    std::vector<std::string> cats() {
        std::vector<std::string> o; const J& C = D()["CATS"];
        for (size_t i = 0; i < C.size(); i++) o.push_back(C[i].str());
        for (auto& m : mods) if (std::find(o.begin(), o.end(), m.category) == o.end() && m.category != "Other") o.push_back(m.category);
        o.push_back("Other");
        std::vector<std::string> r;
        for (auto& c : o) for (auto& m : mods) if (m.category == c) { r.push_back(c); break; }
        return r;
    }
    std::vector<int> visible() {
        std::vector<int> v;
        if (cat == "all") { for (auto& c : cats()) for (size_t i = 0; i < mods.size(); i++) if (mods[i].category == c) v.push_back((int)i); }
        else for (size_t i = 0; i < mods.size(); i++) if (cat == "on" ? mods[i].on : mods[i].category == cat) v.push_back((int)i);
        return v;
    }
    static std::string sig(const std::vector<Mod>& l) {
        std::string s; for (auto& m : l) { s += m.id + (m.on ? "+" : "-"); for (auto& o : m.options) s += o.key + "=" + o.value + ","; s += ";"; } return s;
    }
    std::vector<Mod> stateFor(int k) {
        const J& p = D()["PRESETS"][k];
        std::vector<Mod> out = builtin;
        for (auto& m : mods) { bool in = false; for (auto& x : out) in |= x.id == m.id; if (!in) { Mod c = m; c.on = false; out.push_back(c); } }
        for (auto& m : out) {
            const J& want = p["mods"][m.id]; if (!p["mods"].has(m.id)) continue;
            m.on = want["on"].truthy();
            for (auto& o : m.options) if (want.has(o.key) && o.key != "on") {
                const J& v = want[o.key];
                o.value = v.t == J::STR ? v.str() : v.t == J::BOOL ? (v.truthy() ? "true" : "false") : fmtNum(v.num(), 0.1);
            }
        }
        return out;
    }
    int presetCount() { return (int)D()["PRESETS"].size(); }
    int same = -1;   // (the preset the settings match now, -1 none)
    void presetState() {
        std::string now = sig(mods); same = -1;
        for (int k = 0; k < presetCount(); k++) if (sig(stateFor(k)) == now) { same = k; break; }
        if (same >= 0) base = same;
        dirty = now != savedSig;
    }
    void usePreset(App& a, int k, bool quiet) {
        base = k; mods = stateFor(k); presetState();
        if (quiet) return;
        int n = 0; for (size_t i = 0; i < mods.size(); i++) if (mods[i].on) { pops.push_back({(int)i, a.now + n * 0.045}); n++; }
        a.toast(1, "Preset <b>" + sh(D()["PRESETS"][k]["name"].str()) + "</b>: " + std::to_string(n) + " mod" + (n == 1 ? "" : "s") + " on. Change anything, then save.");
        a.ui.anim();
    }
    void pickPreset(App& a, int k) {
        std::string now = sig(mods); bool fresh = false;
        for (int j = 0; j < presetCount(); j++) fresh |= sig(stateFor(j)) == now;
        if (fresh) { usePreset(a, k, false); return; }
        a.ask("Start from \"" + D()["PRESETS"][k]["name"].str() + "\"? Your current settings go.", "Use it", false, [this, &a, k](bool ok) { if (ok) usePreset(a, k, false); });
    }
    void setOn(App& a, int i, bool v) {
        mods[i].on = v;
        if (v) pops.push_back({i, a.now});
        presetState();
    }

    // ---- the game's files
    void loadAll(App& a) {
        mods.clear(); builtin.clear(); orphans.clear();
        for (auto& n : a.listDir(a.env.modsDir)) {
            if (n.size() < 5 || lower(n.substr(n.size() - 4)) != ".mod") continue;
            std::string t; if (!a.readFile(a.env.modsDir + n, t)) continue;
            Mod m; if (!parseMod(t, m)) continue;
            bool dup = false; for (auto& o : builtin) dup |= o.id == m.id;
            if (!dup) builtin.push_back(m);
        }
        mods = builtin;
        std::string txt; bool have = a.readFile(a.env.modsDir + "mods.txt", txt);
        int n = 0;
        if (have) for (auto& s : parseTxt(txt)) {
            int i = find(s.id);
            if (i < 0) { orphans.push_back(s); continue; }
            Mod& m = mods[i];
            if (s.on >= 0) m.on = s.on == 1;
            for (auto& o : s.options) {
                bool f = false; for (auto& mo : m.options) if (mo.key == o.key) { mo.value = o.value; f = true; }
                if (!f) m.options.push_back(o);
            }
            n++;
        }
        base = n ? -1 : 0;
        if (!have) mods = stateFor(0);
        savedSig = sig(mods);   // (what's in the folder now: nothing to save yet)
        presetState(); dirty = false;
        if (!have) savedSig.clear(), dirty = true;
    }
    std::string makeTxt() {
        std::string out =
            "; IsaacRecomp - mods.txt: which mods are on, and their options.\n"
            "; Change it with any text editor: \"on = 1\" turns a mod on, \"on = 0\" turns it off; the lines under it are\n"
            "; its options, each one explained just above it. The Atlas (in the game, or tools/atlas.html) can also make this file for you.\n"
            "; The game reads it when it starts. A new mod put in this folder is added here by itself (off).\n";
        for (auto& m : mods) {
            out += "\n[" + m.id + "]\n; " + m.name + (m.version.empty() ? "" : " " + m.version) + (m.description.empty() ? "" : " - " + m.description) + "\n";
            out += std::string("on = ") + (m.on ? "1" : "0") + "\n";
            for (auto& o : m.options) {
                if (!o.note.empty()) out += "; " + o.note + "\n";
                std::string v = o.value; for (auto& c : v) if (c == '\r' || c == '\n') c = ' ';
                out += o.key + " = " + trim(v) + "\n";
            }
        }
        for (auto& t : orphans) {
            out += "\n[" + t.id + "]\n; (no such mod in the mods folder now)\n";
            if (t.on >= 0) out += std::string("on = ") + (t.on ? "1" : "0") + "\n";
            for (auto& o : t.options) out += o.key + " = " + o.value + "\n";
        }
        return out;
    }
    bool save(App& a) {
        if (!a.writeFile(a.env.modsDir + "mods.txt", makeTxt())) {
            a.toast(2, "Couldn't write <b>mods.txt</b> in the game's <code>mods</code> folder.");
            return false;
        }
        savedSig = sig(mods); dirty = false;
        a.toast(1, App::savedIn("mods.txt", a.env.modsDir));
        return true;
    }

    // ---- Section
    void enter(App& a) override {
        loadAll(a);
        cat = "all"; open = -1; closingIdx = -1; closeT = -1; body = Scroller(); pops.clear();
    }
    int topLayer() const override { return open >= 0 ? 1 : 0; }
    bool back(App& a) override { if (open >= 0) { closeSheet(a); return true; } return false; }
    bool leave(App& a) override {
        if (!dirty) return true;
        a.ask3("Your changes aren't saved yet. Save them to mods.txt before leaving?", "Save", "Don't save", [this, &a](int r) {
            if (r < 0) return;   // (stays)
            if (r == 1 && !save(a)) return;
            dirty = false; a.close(true);
        });
        return false;
    }
    void reveal(App& a, const std::string& id) override {
        int i = find(id); if (i < 0) return;
        openSheet(a, i); switchFlashT = a.now + 0.35;
    }
    void openSheet(App& a, int i) {
        bool first = open < 0;
        open = i; moreOpen = false; drawerSc = Scroller();
        if (first) { openT = a.now; closeT = -1; } a.ui.setFocus(hid("md.d.on"));
        a.ui.anim();
    }
    void closeSheet(App& a) {
        if (open < 0) return;
        closingIdx = open; open = -1; closeT = a.now;
        a.ui.setFocus(hid("md.tile", closingIdx)); a.ui.anim();
    }
    void step(App& a, int dir) {
        auto v = visible(); if (v.empty()) return;
        int k = (int)(std::find(v.begin(), v.end(), open) - v.begin());
        k = k >= (int)v.size() ? 0 : (k + dir + (int)v.size()) % (int)v.size();
        openSheet(a, v[k]);
    }

    float iconPop(App& a, int i) {   // (the page's "pickup" animation: the icon jumps)
        for (size_t k = 0; k < pops.size(); k++) {
            if (pops[k].first != i) continue;
            double t = (a.now - pops[k].second) / 0.7;
            if (t < 0) { a.ui.anim(); return 1; }
            if (t >= 1) { pops.erase(pops.begin() + k); return 1; }
            a.ui.anim();
            return 1 + 0.28f * (float)std::sin(t * 3.14159) * (float)(1 - t) * 1.6f;
        }
        return 1;
    }

    // ---- a tile (.mt)
    void tile(App& a, int i, const Rect& r, int k) {
        Gfx& g = a.g; Ui& u = a.ui; Mod& m = mods[i];
        uint32_t id = hid("md.tile", i), sid = hid("md.sw", i);
        // (the switch goes first: it's over the tile)
        Rect sw(r.r() - 3 - 8 - 48, r.y + 3 + 8, 48, 26);
        u.item(id, r);
        bool hv = (u.hovered(id) && u.hot != sid) || (u.focused(id) && u.in.pad);
        float t = ease(u, id, hv ? 1.f : 0.f, 14);
        g.save(); g.translate(0, -3 * t); g.rotate(-0.5f * t, r.cx(), r.cy());
        if (m.on) { g.shadow(r, kR, 4 + 2 * t, 5 + 3 * t, C::black.alpha(0.14f + 0.02f * t)); g.rrect(r, kR, C::paper2, C::black, 3); }
        else g.rrect(r, kR, C::none, hex(0x9e9586), 3, 9, 5);
        float pk = iconPop(a, i);
        Rect ico(r.cx() - 35, r.y + 3 + 30, 70, 70);
        g.save(); g.scaleAt(pk, ico.cx(), ico.cy());
        g.iconNamed(iconOf(m), ico, m.on ? IconOpt() : IconOpt{true, 0.42f});
        g.restore();
        float y = ico.b() + 4 + 4;
        para(g, r.x + 10, y, r.w - 20, m.name, HAND_B, 18, m.on ? C::ink : C::inkSoft, 1.1f, 1);
        y += para(g, 0, 0, r.w - 20, m.name, HAND_B, 18, C::ink, 1.1f, 1, 0, false) + 4;
        para(g, r.x + 10, y, r.w - 20, sumOf(m), HAND, 13, C::inkSoft, 1.25f, 1, 2);
        if (m.on) {   // .stampon
            std::string st = m.warning.empty() ? "ON" : "NOT SAVED";
            Col sc = m.warning.empty() ? C::ok : C::blood;
            float w = g.textW(HAND_B, 11, st) + 10 + 4, h = 11 + 5 + 4;
            Rect sr(r.x + 3 + 10, r.y + 3 + 11, w, h);
            g.save(); g.rotate(-8, sr.cx(), sr.cy());
            g.rrect(sr, R4(6, 4, 7, 5), C::none, sc, 2);
            g.text(HAND_B, 11, sr.x + 7, sr.y + 2 + 3 - 2.2f, st, sc);
            g.restore();
        }
        g.restore();
        bool on = m.on;
        if (switchW(u, sid, sw, on, true, false)) setOn(a, i, on);   // (a controller picks the tile and switches it in its drawer)
        else if (u.clicked(id)) openSheet(a, i);
        (void)k;
    }
    float tileH(Gfx& g, const Mod& m, float w) {
        return 6 + 30 + 70 + 8 + para(g, 0, 0, w - 20, m.name, HAND_B, 18, C::ink, 1.1f, 1, 0, false) + 4 + para(g, 0, 0, w - 20, sumOf(m), HAND, 13, C::ink, 1.25f, 1, 2, false) + 14;
    }
    float grid(App& a, const std::vector<int>& v, float x, float y, float w, int& k) {
        Gfx& g = a.g;
        float gap = a.g.W <= 420 ? 10 : 14;
        int cols = a.g.W <= 420 ? 2 : std::max(1, (int)((w + gap) / (185 + gap)));
        float cw = (w - (cols - 1) * gap) / cols, y0 = y;
        for (size_t r0 = 0; r0 < v.size(); r0 += cols) {
            float rh = 0;
            for (size_t j = r0; j < std::min(v.size(), r0 + cols); j++) rh = std::max(rh, tileH(g, mods[v[j]], cw));
            Rect row(x, y, w, rh);
            if (g.visible(Rect(x, y - 10, w, rh + 20)))
                for (size_t j = r0; j < std::min(v.size(), r0 + cols); j++) tile(a, v[j], Rect(x + (j - r0) * (cw + gap), y, cw, rh), k++);
            else for (size_t j = r0; j < std::min(v.size(), r0 + cols); j++) { a.ui.item(hid("md.tile", v[j]), Rect(x + (j - r0) * (cw + gap), y, cw, rh)); k++; }
            (void)row;
            y += rh + gap;
        }
        return y - gap - y0;
    }

    // ---- the loadout bar (.loadout) with the preset
    float loadout(App& a, float x, float y, float w, bool draw) {
        Gfx& g = a.g; Ui& u = a.ui;
        std::vector<int> on; for (size_t i = 0; i < mods.size(); i++) if (mods[i].on) on.push_back((int)i);
        // the preset part (on the right; under the icons when it doesn't fit)
        std::vector<std::string> names; for (int k = 0; k < presetCount(); k++) names.push_back(D()["PRESETS"][k]["name"].str());
        bool custom = base < 0; if (custom) names.push_back("Your mods.txt");
        int sel = custom ? presetCount() : base;
        bool changed = same < 0;
        std::string st = base < 0 ? "your own" : changed ? "changed" : "";
        float selW = 0; for (auto& n : names) selW = std::max(selW, g.textW(HAND_B, 16, n));
        selW = std::min(selW + 12 + 34 + 6, g.W * 0.62f);
        bool resetShown = changed && base >= 0;
        float kW = std::max(g.textW(HAND_B, 17, "Preset"), st.empty() ? 0.f : g.textW(HAND, 12, st));
        float preW = kW + 8 + selW + (resetShown ? 8 + 36 : 0);
        float loKW = std::max(g.textW(HAND_B, 17, "Loadout"), g.textW(HAND, 12, std::to_string(on.size()) + " of " + std::to_string(mods.size())));
        float inner = w - 28 - 6;
        float iconsW = inner - loKW - 14;
        bool presetBelow = iconsW - preW - 14 < 44 * 3;
        float iconsAvail = presetBelow ? iconsW : iconsW - preW - 14;
        int perRow = std::max(1, (int)((iconsAvail + 6) / 50));
        int rowsN = on.empty() ? 1 : (int)((on.size() + perRow - 1) / perRow);
        float iconsH = std::max(44.f, rowsN * 50.f - 6);
        float h = 6 + 10 + iconsH + 10 + (presetBelow ? 10 + 40 : 0);
        if (!draw) return h;
        Rect r(x, y, w, h);
        g.shadow(r, R4(10, 14, 9, 13), 4, 5, C::black.alpha(0.18f));
        g.rrect(r, R4(10, 14, 9, 13), hex(0x2b211b), C::black, 3);
        float cy = y + 3 + 10 + iconsH / 2;
        float kx = x + 3 + 14;
        g.text(HAND_B, 17, kx, cy - (17 * 1.1f + 12 * 1.4f) / 2 - 17 * 0.2f + 1, "Loadout", C::paper);
        g.text(HAND, 12, kx, cy - (17 * 1.1f + 12 * 1.4f) / 2 + 17 * 1.1f - 12 * 0.2f, std::to_string(on.size()) + " of " + std::to_string(mods.size()), hex(0xa59b8d));
        float ix = kx + loKW + 14, iy = y + 3 + 10;
        if (on.empty()) g.text(HAND, 15, ix, cy - 15 * 0.7f, "Nothing picked up yet: flip a switch.", hex(0xa59b8d));
        for (size_t j = 0; j < on.size(); j++) {
            Rect b(ix + (j % perRow) * 50, iy + (j / perRow) * 50, 44, 44);
            uint32_t id = hid("md.lo", on[j]);
            u.item(id, b);
            float t = ease(u, id, u.hovered(id) || (u.focused(id) && u.in.pad) ? 1.f : 0.f, 16);
            g.save(); g.translate(0, -3 * t); g.rotate(-4 * t, b.cx(), b.cy());
            g.rrect(b, R4(10), Col(1, 1, 1, 0.07f + 0.1f * t), Col(1, 1, 1, 0.16f), 2);
            g.iconNamed(iconOf(mods[on[j]]), b.inset(5));
            g.restore();
            if (u.clicked(id)) openSheet(a, on[j]);
        }
        float px = presetBelow ? kx : r.r() - 3 - 14 - preW, py = presetBelow ? y + 3 + 10 + iconsH + 10 : cy - 20;
        float pcy = py + 20;
        if (!st.empty()) {
            g.text(HAND_B, 17, px, pcy - (17 * 1.1f + 12 * 1.4f) / 2 - 17 * 0.2f + 1, "Preset", C::paper);
            g.text(HAND, 12, px, pcy - (17 * 1.1f + 12 * 1.4f) / 2 + 17 * 1.1f - 12 * 0.2f, st, C::flesh);
        } else g.text(HAND_B, 17, px, pcy - 17 * 0.7f, "Preset", C::paper);
        int s2 = sel;
        Rect sr(px + kW + 8, pcy - 19, selW, 38);
        if (selectBox(u, a, hid("md.preset"), sr, s2, names, true) && s2 < presetCount()) pickPreset(a, s2);
        if (resetShown) {
            Rect rb(sr.r() + 8, pcy - 18, 36, 36);
            uint32_t id = hid("md.reset"); u.item(id, rb);
            float t = ease(u, id, u.hovered(id) || (u.focused(id) && u.in.pad) ? 1.f : 0.f, 14);
            g.save(); g.rotate(-30 * t, rb.cx(), rb.cy());
            g.rrect(rb, R4(18), Col(1, 1, 1, 0.08f + 0.12f * t), Col(1, 1, 1, 0.35f), 2);
            // ↺ drawn: an open circle with an arrowhead
            float R = 8.5f, ccx = rb.cx(), ccy = rb.cy() + 0.5f;
            std::string d; char buf[160];
            snprintf(buf, sizeof buf, "M%.2f %.2f A%.2f %.2f 0 1 0 %.2f %.2f", ccx - R * 0.17f, ccy - R * 0.98f, R, R, ccx - R * 0.87f, ccy - R * 0.5f); d = buf;
            g.path(d, C::none, C::paper, 2.4f);
            snprintf(buf, sizeof buf, "M%.2f %.2f L%.2f %.2f L%.2f %.2f Z", ccx - R * 0.17f - 5, ccy - R * 0.98f - 4.5f, ccx - R * 0.17f + 2.5f, ccy - R * 0.98f, ccx - R * 0.17f - 4.5f, ccy - R * 0.98f + 4.5f);
            g.path(buf, C::paper);
            g.restore();
            if (u.clicked(id))
                a.ask("Back to \"" + D()["PRESETS"][base]["name"].str() + "\" as it comes? Your changes go.", "Reset", false, [this, &a](bool ok) { if (ok && base >= 0) usePreset(a, base, false); });
        }
        return h;
    }

    // ---- the drawer
    void drawer(App& a, int i, float k) {
        Gfx& g = a.g; Ui& u = a.ui; Mod& m = mods[i];
        bool bottom = g.W <= 700;
        float sw = bottom ? g.W : std::min(480.f, g.W), sh_ = bottom ? g.H * 0.9f : g.H;
        // the scrim
        g.fill(Rect(0, 0, g.W, g.H), C::black.alpha(0.45f * k));
        u.item(hid("md.scrim"), Rect(0, 0, g.W, g.H), false);
        // (ease: the page's --ease)
        float e = 1 - std::pow(1 - k, 3);
        Rect d = bottom ? Rect(0, g.H - sh_ * e * 1.05f + sh_ * 0.05f * e, sw, sh_) : Rect(g.W - sw * 1.05f * e + sw * 0.05f * e, 0, sw, sh_);
        // (its content's height decides a bottom sheet's height)
        if (bottom) {
            float ch = drawerBody(a, i, 0, 0, sw - 36, false) + 12 + 40 + 28;
            float hh = std::min(sh_, ch);
            d = Rect(0, g.H - hh * (e * 1.05f - 0.05f * e), sw, hh);
            if (k >= 1) d.y = g.H - hh;
        }
        if (bottom) { g.rrect(Rect(d.x, d.y - 6, d.w, d.h + 30), R4(20, 24, 0, 0), C::black.alpha(0.15f)); g.rrect(Rect(d.x, d.y, d.w, d.h + 30), R4(20, 24, 0, 0), C::paper); g.fill(Rect(d.x, d.y, d.w, 4), C::none); g.rrect(Rect(d.x, d.y, d.w, d.h + 30), R4(20, 24, 0, 0), C::none, C::black, 4); }
        else { g.fill(Rect(d.x - 8, 0, 8, g.H), C::black.alpha(0.15f)); g.fill(d, C::paper); g.fill(Rect(d.x, 0, 4, g.H), C::black); }
        u.item(hid("md.drawer"), d, false);
        Rect view = bottom ? Rect(d.x, d.y + 4, d.w, d.h - 4) : d;
        u.beginScroll(drawerSc, view);
        float x = d.x + (bottom ? 0 : 4) + 18, y = view.y + 12, w = d.w - (bottom ? 0 : 4) - 36;
        // .dr-bar (sticky: drawn at the end, over the content)
        float barY = y; y += 40 + 0;
        float h = drawerBody(a, i, x, y, w, true);
        y += h + 28;
        u.endScroll(drawerSc, y - view.y);
        // the bar stays at the top
        float bx = d.r() - 18 - 40;
        if (btn(u, hid("md.d.close"), Rect(bx, barY, 40, 40), "\xC3\x97", B_DARK | B_ROUND)) closeSheet(a);
        if (btn(u, hid("md.d.next"), Rect(bx - 46, barY, 40, 40), "\xE2\x80\xBA", B_GHOST | B_ROUND)) step(a, 1);
        if (btn(u, hid("md.d.prev"), Rect(bx - 92, barY, 40, 40), "\xE2\x80\xB9", B_GHOST | B_ROUND)) step(a, -1);
        (void)m;
    }
    float drawerBody(App& a, int i, float x, float y0, float w, bool draw) {
        Gfx& g = a.g; Ui& u = a.ui; Mod& m = mods[i];
        float y = y0;
        std::string sum = sumOf(m), more = !m.description.empty() && m.description != sum ? m.description : "";
        // .dr-hero: the item on its pedestal, its tag, version and category
        float S = 140;
        if (draw) {
            Rect art(x + w / 2 - S / 2, y, S, S);
            Rect ped(art.x + S * 0.2f, art.b() - S * 0.02f - S * 0.27f, S * 0.6f, S * 0.27f);
            g.rrect(Rect(ped.x, ped.y + 6, ped.w, ped.h), R4(8, 8, 4, 4), C::black.alpha(0.35f));
            g.save(); g.clip(ped); g.rrect(ped, R4(8, 8, 4, 4), hex(0x7f776d)); g.fill(Rect(ped.x, ped.y, ped.w, ped.h * 0.38f), hex(0xa79f94)); g.restore();
            g.rrect(ped, R4(8, 8, 4, 4), C::none, C::black, 4);
            float bob = (float)std::sin(a.now * 2 * 3.14159 / 2.8);
            g.ellipse(ped.cx(), ped.y + 2 + ped.h * 0.17f, ped.w * 0.34f * (0.875f - 0.125f * bob), ped.h * 0.17f, C::black.alpha(0.35f * (0.8f - 0.2f * bob)));
            Rect ico(art.x + S * 0.12f, art.y + S * 0.02f, S * 0.76f, S * 0.73f);
            g.save(); g.translate(0, ico.h * -0.09f * (0.5f - 0.5f * (float)std::cos(a.now * 2 * 3.14159 / 2.8)));
            g.iconNamed(iconOf(m), ico, m.on ? IconOpt() : IconOpt{true, 0.5f});
            g.restore(); u.anim();
        }
        y += S + 8;
        float tagFs = 25, tagW = std::min(w, g.textW(HAND_B, tagFs, m.name) + 26 + 6), tagH = tagFs * 1.05f + 11 + 6;
        if (draw) {
            Rect tr(x + w / 2 - tagW / 2, y, tagW, tagH);
            g.save(); g.rotate(-2, tr.cx(), tr.cy());
            g.shadow(tr, R4(4, 10, 5, 9), 3, 4, C::black.alpha(0.45f));
            g.rrect(tr, R4(4, 10, 5, 9), C::paper, C::black, 3);
            g.text(HAND_B, tagFs, tr.cx(), tr.y + 3 + 6 - tagFs * 0.2f + 1, m.name, hex(0x111111), 1);
            g.restore();
        }
        y += tagH + 8;
        std::string meta = (m.version.empty() ? "" : "v" + m.version + " \xC2\xB7 ") + catName(m.category);
        if (draw) g.text(HAND, 14, x + w / 2, y - 14 * 0.2f, meta, C::inkSoft, 1);
        y += 14 * 1.4f + 8 + 4;
        // .bigswitch
        {
            std::string st = m.on ? "On" : "Off";
            float bw = 60 + 12 + g.textW(HAND_B, 21, "Off") + 28, bh = 32 + 8;
            Rect bs(x + w / 2 - bw / 2, y, bw, bh);
            if (draw) {
                float fk = switchFlashT >= 0 && a.now >= switchFlashT ? (float)(1 - (a.now - switchFlashT) / 1.4) : 0;
                if (switchFlashT >= 0 && a.now < switchFlashT + 1.4) u.anim(); else switchFlashT = -1;
                if (fk > 0) g.rrect(bs.inset(-4), R4(30), C::flesh.alpha(0.6f * std::sin(fk * 3.14159f)));
                bool on = m.on;
                if (switchW(u, hid("md.d.on"), Rect(bs.x + 14, bs.y + 4, 60, 32), on, false)) setOn(a, i, on);
                g.text(HAND_B, 21, bs.x + 14 + 60 + 12, bs.cy() - 21 * 0.7f, st, C::ink);
            }
            y += bh + 14;
        }
        if (!sum.empty()) { y += para(g, x, y, w, sum, HAND, 17, C::ink, 1.4f, 1, 0, draw) + 14; }
        if (!m.warning.empty()) {
            float th = para(g, 0, 0, w - 8 - 28, m.warning, HAND, 16, C::ink, 1.4f, 0, 0, false);
            if (draw) {
                Rect wr(x, y, w, th + 24);
                g.rrect(wr, R4(0, 8, 8, 0), Col(140 / 255.f, 42 / 255.f, 42 / 255.f, 0.11f));
                g.fill(Rect(x, y, 8, wr.h), C::blood);
                para(g, x + 8 + 14, y + 12, w - 8 - 28, m.warning, HAND, 16, hex(0x5a1a1a));
            }
            y += th + 24 + 16;
        }
        if (!m.options.empty()) {
            if (draw) secHead(g, x, y, w, "Options", "", false);
            y += 26 + 21 * 1.1f + 10;
            float oh = options(a, i, x, y, w, false);
            if (draw) { g.rrect(Rect(x, y, w, oh), R4(6, 10, 7, 9), C::paper3, hex(0xb9b0a2), 2); options(a, i, x, y, w, true); }
            y += oh;
            if (draw) g.text(HAND, 13, x, y + 6 - 13 * 0.2f, "Saved with the file, on or off.", C::inkSoft);
            y += 6 + 13 * 1.4f;
        }
        if (!more.empty()) {   // <details class="more">
            y += 4;
            float sh2 = 15 * 1.4f;
            Rect sr(x, y, g.textW(HAND, 15, "Everything it does") + 18, sh2);
            if (draw) {
                uint32_t id = hid("md.more"); u.item(id, sr);
                bool hv = u.hovered(id);
                float ax = x + 5, ay = sr.cy();
                if (moreOpen) g.path("M" + std::to_string(ax - 4.5f) + " " + std::to_string(ay - 3) + "L" + std::to_string(ax + 4.5f) + " " + std::to_string(ay - 3) + "L" + std::to_string(ax) + " " + std::to_string(ay + 4) + "Z", C::ink);
                else g.path("M" + std::to_string(ax - 3) + " " + std::to_string(ay - 4.5f) + "L" + std::to_string(ax + 4) + " " + std::to_string(ay) + "L" + std::to_string(ax - 3) + " " + std::to_string(ay + 4.5f) + "Z", C::ink);
                g.text(HAND, 15, x + 16, sr.y, "Everything it does", hv ? C::blood : C::ink);
                if (u.clicked(id)) { moreOpen = !moreOpen; u.anim(); }
            }
            y += sh2;
            if (moreOpen) y += para(g, x, y + 4, std::min(w, 15 * 0.5f * 72), more, HAND, 15, C::inkSoft, 1.4f, 0, 0, draw) + 4;
        }
        const J& ia = D()["IN_ATLAS"];
        if (ia.has(m.id) && !ia[m.id].str().empty()) {
            y += 16;
            if (draw && btn(u, hid("md.d.go"), Rect(x, y, w, btnH(0)), "Open in Atlas", B_DARK)) {
                std::string to = ia[m.id].str();
                if (a.secs.count(to)) { open = -1; a.close(true); a.go(to); }
                else a.toast(0, "This part of the Atlas comes in the game soon: for now, open <b>tools/atlas.html</b>.", 3.4);
            }
            y += btnH(0);
        }
        return y - y0;
    }
    // .opts: label (with its hint) | control
    float options(App& a, int i, float x, float y0, float w, bool draw) {
        Gfx& g = a.g; Ui& u = a.ui; Mod& m = mods[i];
        float inX = x + 14, inW = w - 28, y = y0 + 2;
        std::vector<float> rowY;
        for (size_t j = 0; j < m.options.size(); j++) {
            Opt& o = m.options[j]; Ctl c = control(o);
            float cw = c.kind == Ctl::RNG ? 188 : c.kind == Ctl::PICK ? 186 : c.kind == Ctl::TXT ? 146 : c.kind == Ctl::NUM ? 110 : 24;
            if (c.kind == Ctl::PICK) { float mw = 0; for (auto& ch : c.choices) mw = std::max(mw, g.textW(HAND, 16, ch)); cw = std::min(186.f, mw + 12 + 34); }
            cw = std::min(cw, inW * 0.55f);
            float lw = inW - cw - 16;
            float lh = para(g, 0, 0, lw, c.name, HAND_B, 16, C::ink, 1.4f, 0, 0, false);
            float hh = c.hint.empty() ? 0 : 2 + para(g, 0, 0, lw, c.hint, HAND, 13, C::ink, 1.25f, 0, 0, false);
            float ch = c.kind == Ctl::TICK ? 24 : 38;
            float rh = std::max(lh + hh, ch) + 22;
            rowY.push_back(y);
            if (draw && g.visible(Rect(x, y, w, rh))) {
                if (j > 0) g.line(inX, y, inX + inW, y, hex(0xd8cfc2), 2, false, 6, 4);
                para(g, inX, y + 11, lw, c.name, HAND_B, 16, C::ink);
                if (!c.hint.empty()) para(g, inX, y + 11 + lh + 2, lw, c.hint, HAND, 13, C::inkSoft, 1.25f);
                float cx = inX + inW - cw, cy = y + rh / 2;
                uint32_t id = hid("md.o" + std::to_string(i) + "." + std::to_string(j));
                switch (c.kind) {
                case Ctl::PICK: {
                    int idx = (int)(std::find(c.choices.begin(), c.choices.end(), o.value) - c.choices.begin());
                    if (selectBox(u, a, id, Rect(cx, cy - 19, cw, 38), idx, c.choices)) { o.value = c.choices[idx]; presetState(); }
                    break;
                }
                case Ctl::RNG: {
                    float ow = g.textW(HAND_B, 16, "0") * 3.3f * 1.15f;
                    double v = atof(o.value.c_str());
                    if (slider(u, id, Rect(cx, cy - 12, cw - ow - 8, 24), v, c.lo, c.hi, c.step)) { o.value = fmtNum(v, c.step); presetState(); }
                    g.text(HAND_B, 16, cx + cw, cy - 16 * 0.7f, o.value + c.unit, C::ink, 2);
                    break;
                }
                case Ctl::TICK: {
                    bool on = o.value == "1";
                    if (tick(u, id, Rect(cx, cy - 12, 24, 24), on)) { o.value = on ? "1" : "0"; presetState(); }
                    break;
                }
                case Ctl::NUM: case Ctl::TXT: {
                    std::string v = o.value;
                    if (field(u, id, Rect(cx, cy - 19, cw, 38), v, c.kind == Ctl::NUM ? 12 : 200, c.kind == Ctl::NUM, c.name, HAND, 16, c.kind == Ctl::NUM ? 2 : 0)) {
                        if (c.kind == Ctl::NUM) { std::string f; for (char ch2 : v) if (isdigit((unsigned char)ch2) || (ch2 == '-' && f.empty())) f += ch2; v = f; }
                        o.value = v; presetState();
                    }
                    break;
                }
                }
            }
            y += rh;
        }
        y += 2;
        return y - y0;
    }

    // ---- the sheet
    void frame(App& a) override {
        Gfx& g = a.g; Ui& u = a.ui;
        int nOn = 0; for (auto& m : mods) nOn += m.on;
        std::vector<std::pair<std::string, std::string>> tabs = {{"all", "All"}, {"on", "On"}};
        auto cs = cats();
        for (auto& c : cs) tabs.push_back({c, catName(c)});
        std::vector<std::string> counts;
        for (auto& t : tabs) {
            int n = 0;
            if (t.first == "all") n = (int)mods.size(); else if (t.first == "on") n = nOn;
            else for (auto& m : mods) n += m.category == t.first;
            counts.push_back(std::to_string(n));
        }
        if (cat != "all" && cat != "on" && std::find(cs.begin(), cs.end(), cat) == cs.end()) cat = "all";
        // (L / R: the categories)
        if (open < 0 && u.topLayer == 0) {
            int dir = u.takeNav(N_TABL) ? -1 : u.takeNav(N_TABR) ? 1 : 0;
            if (dir) {
                int k = 0; for (size_t j = 0; j < tabs.size(); j++) if (tabs[j].first == cat) k = (int)j;
                k = (k + dir + (int)tabs.size()) % (int)tabs.size(); cat = tabs[k].first; u.scrollTo(body, 0);
            }
        } else if (open >= 0) {
            if (u.takeNav(N_TABL)) step(a, -1); else if (u.takeNav(N_TABR)) step(a, 1);
        }
        g.fill(Rect(0, 0, g.W, g.H), C::paper);
        std::string before = cat;
        // the page under the header
        float hh;
        int clicked = -1;
        std::vector<App::Act> acts = {{"?", B_GHOST | B_ROUND}, {"Save", B_DARK}};
        // draw the page first (clipped under the header), then the header over it: the header's height comes from the frame before
        float top = headerH;
        Rect view(0, top, g.W, g.H - top);
        u.beginScroll(body, view);
        Rect w = a.wrap(top + 18, 0);
        float y = w.y;
        if (!a.env.modsForced.empty()) {
            std::string t = "isaac.ini's \"mods = " + a.env.modsForced + "\" decides which mods are on: the \"on\" lines of mods.txt aren't used while it's there.";
            float th = para(g, 0, 0, w.w - 8 - 28, t, HAND, 16, C::ink, 1.4f, 0, 0, false);
            g.rrect(Rect(w.x, y, w.w, th + 24), R4(0, 8, 8, 0), Col(140 / 255.f, 42 / 255.f, 42 / 255.f, 0.11f));
            g.fill(Rect(w.x, y, 8, th + 24), C::blood);
            para(g, w.x + 22, y + 12, w.w - 36, t, HAND, 16, hex(0x5a1a1a));
            y += th + 24 + 16;
        }
        if (a.helpOpen) y += a.helpBox("mods", w.x, y, w.w);
        y += loadout(a, w.x, y, w.w, true) + 8;
        int k = 0;
        if (cat == "all") {
            bool first = true;
            for (auto& c : cs) {
                std::vector<int> v; for (size_t i = 0; i < mods.size(); i++) if (mods[i].category == c) v.push_back((int)i);
                y += secHead(g, w.x, y, w.w, catName(c), "", first);
                y += grid(a, v, w.x, y, w.w, k);
                first = false;
            }
        } else {
            auto v = visible();
            if (v.empty()) { g.text(HAND, 16, w.cx(), y + 30 - 16 * 0.2f, "Nothing on yet: flip a switch in All.", C::inkSoft, 1); y += 30 + 16 * 1.4f + 30; }
            else y += grid(a, v, w.x, y, w.w, k);
        }
        y += 70;
        u.endScroll(body, y - top);
        // the header over it
        hh = a.header("mods", "Mods", "pill", std::to_string(nOn) + " of " + std::to_string(mods.size()) + " on", acts, clicked, &tabs, &counts, &cat);
        if (std::fabs(hh - headerH) > 0.5f) { headerH = hh; u.anim(); }
        if (cat != before) u.scrollTo(body, 0);
        if (clicked == 0) { a.helpOpen = !a.helpOpen; u.anim(); }
        if (clicked == 1) save(a);
        // the drawer
        if (open >= 0 || (closingIdx >= 0 && closeT >= 0)) {
            double kk;
            int idx;
            if (open >= 0) { kk = std::min(1.0, (a.now - openT) / 0.4); idx = open; u.layer = 1; }
            else { kk = 1 - std::min(1.0, (a.now - closeT) / 0.42); idx = closingIdx; u.layer = 98; if (kk <= 0) { closingIdx = -1; closeT = -1; } }
            if (kk < 1) { u.anim(); u.hideFocus = true; }   // (the drawer sliding)
            if (idx >= 0 && idx < (int)mods.size()) drawer(a, idx, (float)std::max(0.0, kk));
            if (open >= 0) {
                // a click on the scrim closes it
                if (u.clicked(hid("md.scrim"))) closeSheet(a);
            }
            u.layer = 0;
        }
    }
    float headerH = 120;
};

}  // namespace

Section* makeMods() { return new Mods(); }

}  // namespace atlas
