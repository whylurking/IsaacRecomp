// The Atlas inside the game: Save Converter (tools/atlas.html's MODULES.saves). The same editor; the game lists the
// saves in its saves folder (asking which one when there are several), and writes them back there itself.
#include "app.h"
#include "saveconv.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace atlas {

namespace {
using conv::V;

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

class Saves : public Section {
public:
    // ---- the open save
    V props; bool loaded = false; std::string fmt, file, path, ver = "wotl", why; bool dirty = false;
    // ---- the saves in the folder
    struct Cand { std::string name, path, fmt, game; int secrets = 0, items = 0; };
    std::vector<Cand> cands; bool choosing = false;
    std::string tab = "overview", qSecrets, qItems;
    Scroller body; float headerH = 120;
    std::map<int, double> popT;   // (characters just unlocked: their faces jump)
    // ---- the mods' characters (The Gone, Bumba): their unlocks live in files of their own next to the save
    // (saves/thegone_<game>.txt, saves/bumba_<game>.txt, as the game writes them); shown here with the mod on or off
    std::map<std::string, std::map<std::string, bool>> modU; std::map<std::string, bool> modDirty;

    const J& D() { return data()["saves"]; }
    const J& G() { return D()["GAMES"][ver]; }
    int gi(const char* k) { return G()[k].i(); }

    // ---- reading the save (holes, numbers and flags as either game writes them)
    V& arr(const std::string& k) {
        V* a = props.get(k);
        if (!a || a->t != V::ARR) { props.put(k, V::arr(0)); a = props.get(k); }
        return *a;
    }
    static bool on(const V* v) { return v && ((v->t == V::BOOL && v->b) || (v->t == V::NUM && v->n > 0) || (v->t == V::STR && v->s == "true")); }
    bool flag(const std::string& k, int i) { const V* a = props.get(k); return a && a->t == V::ARR && on(a->at(i)); }
    void setFlag(const std::string& k, int i, bool v) {
        V& a = arr(k);
        if (v) { a.set(i, V::boolean(true)); if (a.len <= i) a.len = i + 1; }
        else if (k == "mwin") a.set(i, V::num(0));   // (the game fills these with 0)
        else a.del(i);
    }
    double num(const std::string& k) { const V* v = props.get(k); return v && v->t == V::NUM && std::isfinite(v->n) ? v->n : 0; }
    bool secretOn(int n) { return flag("lock", n); }
    void setSecret(int n, bool v) {
        setFlag("lock", n, v); setFlag("ulock", n, v);
        V& lo = arr("lockor");
        std::vector<V> list; for (int i = 0; i < lo.len; i++) if (lo.has(i)) list.push_back(lo.slots[i]);
        std::vector<V> next;
        if (v) next.push_back(V::str(std::to_string(n)));
        for (auto& x : list) { int id = x.t == V::NUM ? (int)x.n : atoi(x.s.c_str()); if (id != n) next.push_back(x); }
        lo.slots.clear(); for (size_t i = 0; i < next.size(); i++) lo.set((int)i, next[i]); lo.len = (int)next.size();
        int min = gi("lockLen"); if (min) { V& l = arr("lock"); if (l.len < min) l.len = min; }
    }
    std::pair<std::string, std::string> guess(const std::string& name) {
        std::string byName = fmt == "recomp" ? conv::versionFromName(name) : "";
        if (!byName.empty()) return {byName, "from the file name"};
        const V* lock = props.get("lock"); const V* cols = props.get("cols");
        auto any = [&](int a, int b) { for (int i = a; i <= b; i++) if (flag("lock", i)) return true; return false; };
        if ((lock && lock->t == V::ARR && lock->len >= 200) || props.get("hard") || any(99, 199)) return {"eternal", "guessed from what it holds"};
        if (props.get("rox") || props.get("icer") || (lock && lock->t == V::ARR && lock->len == 100) || any(65, 98) || (cols && cols->t == V::ARR && cols->len > 133))
            return {"wotl", "guessed from what it holds"};
        return {"og", "guessed from what it holds"};
    }

    // ---- what this game has
    struct Secret { int n; std::string name, kind, desc; };
    std::vector<Secret> secretsHere() {
        std::vector<Secret> o; const J& S = D()["SECRETS"]; int max = gi("secrets");
        for (size_t i = 0; i < S.size(); i++) if (S[i][(size_t)0].i() <= max) o.push_back({S[i][(size_t)0].i(), S[i][1].str(), S[i][2].str(), S[i][3].str()});
        return o;
    }
    struct Item { int id; std::string name; bool active; };
    std::vector<Item> itemsHere() {
        std::vector<Item> o; const J& I = data()["global"]["ITEMS"]; int max = gi("items");
        for (size_t i = 0; i < I.size(); i++) if (I[i][(size_t)0].i() <= max && !I[i][3].truthy()) o.push_back({I[i][(size_t)0].i(), I[i][1].str(), I[i][2].truthy()});
        return o;
    }
    struct Char { int secret; std::string name, face; };
    std::vector<Char> charsHere() {
        std::vector<Char> o; const J& C = D()["CHARS"];
        for (size_t i = 0; i < C.size(); i++) if (C[i][(size_t)0].i() <= gi("secrets")) o.push_back({C[i][(size_t)0].i(), C[i][1].str(), C[i][2].str()});
        return o;
    }
    // the mods here (Bumba is not in the original game)
    std::vector<const J*> modsHere() {
        std::vector<const J*> o; const J& M = D()["MOD_UNL"];
        for (size_t i = 0; i < M.size(); i++) if (M[i]["og"].truthy() || ver != "og") o.push_back(&M[i]);
        return o;
    }
    bool modOn(const J& m, const std::string& k) { auto it = modU.find(m["set"].str()); if (it == modU.end()) return false; auto f = it->second.find(k); return f != it->second.end() && f->second; }
    void setMod(const J& m, const std::string& k, bool v) { modU[m["set"].str()][k] = v; modDirty[m["set"].str()] = true; }
    std::string modFile(const J& m) { return m["file"].str() + ver + ".txt"; }
    struct ModItem { int id; std::string name, key, who; const J* m; bool active; };
    std::vector<ModItem> modItems() {
        std::vector<ModItem> o; const J& I = data()["global"]["ITEMS"];
        for (const J* m : modsHere()) {
            const J& its = (*m)["items"];
            for (size_t k = 0; k < its.size(); k++) {
                int id = its[k][(size_t)0].i();
                for (size_t i = 0; i < I.size(); i++) if (I[i][(size_t)0].i() == id) o.push_back({id, I[i][1].str(), "collected_" + its[k][1].str(), (*m)["title"].str(), m, I[i][2].truthy()});
            }
        }
        return o;
    }
    void loadMods(App& a, bool keepChanged) {   // (the files for this game; ones changed here and not saved are kept)
        for (const J* m : modsHere()) {
            std::string set = (*m)["set"].str();
            if (keepChanged && modDirty[set]) continue;
            modU[set].clear(); modDirty[set] = false;
            std::string t; if (!a.readFile(a.env.savesDir + modFile(*m), t)) continue;
            size_t p = 0;
            while (p < t.size()) {
                size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
                std::string l = t.substr(p, e - p); p = e + 1;
                size_t q = l.find('=');
                if (l.empty() || l[0] == ';' || q == std::string::npos) continue;
                std::string k = l.substr(0, q); while (!k.empty() && isspace((unsigned char)k.back())) k.pop_back(); while (!k.empty() && isspace((unsigned char)k[0])) k.erase(0, 1);
                modU[set][k] = atoi(l.c_str() + q + 1) != 0;
            }
        }
    }
    std::string modText(const J& m) {   // (as the game writes it)
        std::string o = "; " + m["title"].str() + " (mod): what is unlocked in this game. 1 = unlocked / collected\n";
        const J& K = m["keys"]; for (size_t i = 0; i < K.size(); i++) o += K[i][(size_t)0].str() + " = " + (modOn(m, K[i][(size_t)0].str()) ? "1" : "0") + "\n";
        const J& I = m["items"]; for (size_t i = 0; i < I.size(); i++) o += "collected_" + I[i][1].str() + " = " + (modOn(m, "collected_" + I[i][1].str()) ? "1" : "0") + "\n";
        return o;
    }
    std::vector<std::string> saveMods(App& a) {   // the changed ones, with the save; returns their names
        std::vector<std::string> o;
        for (const J* m : modsHere()) {
            std::string set = (*m)["set"].str();
            if (!modDirty[set]) continue;
            if (writeWithBackup(a, a.env.savesDir + modFile(*m), modText(*m))) { modDirty[set] = false; o.push_back(modFile(*m)); }
        }
        return o;
    }
    struct Counts { int ch, chN, sec, secN, it, itN, boss, bossN; };
    Counts counts() {
        Counts c{};
        auto s = secretsHere(); c.secN = (int)s.size(); for (auto& x : s) c.sec += secretOn(x.n);
        auto it = itemsHere(); c.itN = (int)it.size(); for (auto& x : it) c.it += flag("cols", x.id);
        c.bossN = gi("bosses"); for (int b = 1; b <= c.bossN; b++) c.boss += flag("boss", b);
        auto ch = charsHere(); c.chN = (int)ch.size(); for (auto& x : ch) c.ch += !x.secret || secretOn(x.secret);
        for (const J* m : modsHere()) {
            const J& K = (*m)["keys"]; c.chN++; c.ch += modOn(*m, K[(size_t)0][(size_t)0].str());
            for (size_t i = 0; i < K.size(); i++) { c.secN++; c.sec += modOn(*m, K[i][(size_t)0].str()); }
        }
        for (auto& x : modItems()) { c.itN++; c.it += modOn(*x.m, x.key); }
        return c;
    }

    // ---- the folder
    void scan(App& a) {
        cands.clear();
        for (auto& n : a.listDir(a.env.savesDir)) {
            std::string l = lower(n);
            if (l.size() < 5 || l.compare(l.size() - 4, 4, ".sol") != 0) continue;
            std::string b; if (!a.readFile(a.env.savesDir + n, b)) continue;
            conv::Kind k = conv::detect(b); if (k == conv::K_UNKNOWN) continue;
            V p; std::string err;
            if (!(k == conv::K_FLASH ? conv::readFlash(b, p, err) : conv::readRecomp(b, p, err))) continue;
            Cand c; c.name = n; c.path = a.env.savesDir + n; c.fmt = k == conv::K_FLASH ? "flash" : "recomp";
            V keep = props; std::string kf = fmt; props = p; fmt = c.fmt;
            c.game = guess(n).first;
            std::string kv = ver; ver = c.game;
            c.secrets = counts().sec; c.items = counts().it;
            ver = kv; props = keep; fmt = kf;
            cands.push_back(c);
        }
        // (the games' own order)
        auto rank = [](const Cand& c) { return c.fmt == "flash" ? 3 : c.game == "og" ? 0 : c.game == "wotl" ? 1 : 2; };
        std::stable_sort(cands.begin(), cands.end(), [&](const Cand& x, const Cand& y) { return rank(x) < rank(y); });
    }
    bool open(App& a, const Cand& c) {
        std::string b, err;
        if (!a.readFile(c.path, b)) { a.toast(2, "Couldn't read \"" + sh(c.name) + "\"."); return false; }
        conv::Kind k = conv::detect(b); V p;
        if (k == conv::K_UNKNOWN || !(k == conv::K_FLASH ? conv::readFlash(b, p, err) : conv::readRecomp(b, p, err))) { a.toast(2, "Couldn't read \"" + sh(c.name) + "\": " + sh(err)); return false; }
        props = p; fmt = c.fmt; file = c.name; path = c.path; dirty = false; loaded = true; choosing = false;
        auto g = guess(c.name); ver = g.first; why = g.second;
        tab = "overview"; body = Scroller(); qSecrets.clear(); qItems.clear(); layouts.clear();
        modU.clear(); modDirty.clear(); loadMods(a, false);
        return true;
    }
    void enter(App& a) override {
        loaded = false; props = V(); dirty = false; body = Scroller(); layouts.clear();
        scan(a);
        choosing = true;
        if (cands.size() == 1) open(a, cands[0]);
    }
    bool writeWithBackup(App& a, const std::string& target, const std::string& data) {
        std::string old;
        if (a.readFile(target, old) && old != data) a.writeFile(target + ".bak", old);   // (the one it replaces, kept)
        return a.writeFile(target, data);
    }
    bool saveRecomp(App& a) {
        std::string name = conv::recompFile(ver), target = a.env.savesDir + name;
        if (!writeWithBackup(a, target, conv::writeRecomp(props))) { a.toast(2, "Couldn't write <b>" + name + "</b> in the <code>saves</code> folder."); return false; }
        dirty = false; file = name; path = target; fmt = "recomp"; why = "from the file name";
        std::string more; for (auto& f : saveMods(a)) more += ", <b>" + f + "</b>";
        a.toast(1, App::savedIn(name, a.env.savesDir, more.empty() ? "" : " (with" + more.substr(1) + ")"));
        return true;
    }
    void save(App& a, bool flash) {
        if (!loaded) return;
        if (flash) {
            std::string target = a.env.savesDir + "so.sol";
            if (!writeWithBackup(a, target, conv::writeFlash(props))) { a.toast(2, "Couldn't write <b>so.sol</b> in the <code>saves</code> folder."); return; }
            dirty = false;
            a.toast(1, App::savedIn("so.sol", a.env.savesDir, ": put it in place of the Flash game's <code>so.sol</code>, with the game closed."), 5);
            return;
        }
        std::string name = conv::recompFile(ver), target = a.env.savesDir + name;
        std::string tmp;
        if (target != path && a.readFile(target, tmp))
            a.ask("Replace the " + D()["GAMES"][ver]["short"].str() + " save (" + name + ")? The one there now is kept as " + name + ".bak.", "Replace it", true, [this, &a](bool ok) { if (ok) saveRecomp(a); });
        else saveRecomp(a);
    }
    bool leave(App& a) override {
        if (!loaded || !dirty) return true;
        a.ask3("Your changes to the save aren't saved yet. Save them (" + std::string(conv::recompFile(ver)) + ") before leaving?", "Save", "Don't save", [this, &a](int r) {
            if (r < 0) return;
            if (r == 1 && !saveRecomp(a)) return;
            dirty = false; a.close(true);
        });
        return false;
    }
    void changed() { dirty = true; }
    void everything(bool v) {
        for (auto& s : secretsHere()) setSecret(s.n, v);
        for (auto& i : itemsHere()) setFlag("cols", i.id, v);
        for (int b = 1; b <= gi("bosses"); b++) setFlag("boss", b, v);
        for (int i = 0; i < 7; i++) setFlag("mwin", i, v);
        for (const J* m : modsHere()) { const J& K = (*m)["keys"]; for (size_t i = 0; i < K.size(); i++) setMod(*m, K[i][(size_t)0].str(), v); }
        for (auto& x : modItems()) setMod(*x.m, x.key, v);
        if (v) { if (num("wins") < 10) props.put("wins", V::num(10)); if (ver != "og" && num("icer") < 1) props.put("icer", V::num(1)); }
        changed();
    }

    // ---- grids of tick cards: rows measured once per list, width and search
    struct Layout { int cols = 1; float colW = 0; std::vector<float> rowH; };
    std::map<std::string, Layout> layouts;
    template <class H> const Layout& layout(const std::string& key, float w, float minW, float gap, int n, H height) {
        char k[64]; snprintf(k, sizeof k, "|%.1f|%d", w, n);
        auto it = layouts.find(key + k);
        if (it != layouts.end()) return it->second;
        Layout L; L.cols = std::max(1, (int)((w + gap) / (minW + gap))); L.colW = (w - (L.cols - 1) * gap) / L.cols;
        for (int i = 0; i < n; i += L.cols) { float m = 0; for (int j = i; j < std::min(n, i + L.cols); j++) m = std::max(m, height(j, L.colW)); L.rowH.push_back(m); }
        return layouts[key + k] = L;
    }
    float layoutH(const Layout& L, float gap) { float h = 0; for (float r : L.rowH) h += r + gap; return L.rowH.empty() ? 0 : h - gap; }

    // ---- the parts
    float bar(App& a, float x, float y, float w, std::string* q, const std::string& hint, const char* id, int& bulk) {
        Gfx& g = a.g; Ui& u = a.ui;
        float bA = btnW(g, "All", B_GHOST | B_SM), bN = btnW(g, "None", B_GHOST | B_SM), h = 36;
        float fw = w - bA - bN - 16;
        if (q) {
            uint32_t fid = hid(std::string(id) + ".q");
            if (field(u, fid, Rect(x, y, fw, h), *q, 40, false, hint, HAND, 16)) { u.anim(); }
            if (q->empty() && u.editId != fid) g.text(HAND, 16, x + 9, y + h / 2 - 16 * 0.7f, hint, hex(0x9e9586));
        } else g.text(HAND, 14, x, y + h / 2 - 14 * 0.7f, hint, C::inkSoft);
        float bx = x + w - bA - bN - 8, by = y + (h - btnH(B_SM)) / 2;
        bulk = 0;
        if (btn(u, hid(std::string(id) + ".all"), Rect(bx, by, bA, btnH(B_SM)), "All", B_GHOST | B_SM)) bulk = 1;
        if (btn(u, hid(std::string(id) + ".none"), Rect(bx + bA + 8, by, bN, btnH(B_SM)), "None", B_GHOST | B_SM)) bulk = -1;
        return h + 12;
    }
    struct NumBox { std::string label, small; double v; uint32_t id; };
    float nums(App& a, float x, float y, float w, std::vector<NumBox>& boxes, std::vector<double>& out) {
        Gfx& g = a.g; Ui& u = a.ui;
        out.assign(boxes.size(), -1);
        const float gap = 8;
        int cols = std::max(1, (int)((w + gap) / (220 + gap))); float cw = (w - (cols - 1) * gap) / cols;
        float y0 = y;
        for (size_t r0 = 0; r0 < boxes.size(); r0 += cols) {
            float rh = 0;
            for (size_t i = r0; i < std::min(boxes.size(), r0 + cols); i++) {
                float lw = cw - 20 - 96 - 10;
                rh = std::max(rh, std::max(36.f, para(g, 0, 0, lw, boxes[i].label, HAND_B, 16, C::ink, 1.4f, 0, 0, false) + (boxes[i].small.empty() ? 0 : para(g, 0, 0, lw, boxes[i].small, HAND, 12, C::ink, 1.2f, 0, 0, false))) + 16 + 4);
            }
            for (size_t i = r0; i < std::min(boxes.size(), r0 + cols); i++) {
                Rect r(x + (i - r0) * (cw + gap), y, cw, rh);
                g.rrect(r, R4(6, 9, 7, 8), C::paper3, hex(0xb9b0a2), 2);
                float lw = cw - 20 - 96 - 10;
                float th = para(g, 0, 0, lw, boxes[i].label, HAND_B, 16, C::ink, 1.4f, 0, 0, false) + (boxes[i].small.empty() ? 0 : para(g, 0, 0, lw, boxes[i].small, HAND, 12, C::ink, 1.2f, 0, 0, false));
                float ly = r.cy() - th / 2;
                ly += para(g, r.x + 10, ly, lw, boxes[i].label, HAND_B, 16, C::ink);
                if (!boxes[i].small.empty()) para(g, r.x + 10, ly, lw, boxes[i].small, HAND, 12, C::inkSoft, 1.2f);
                char b[32]; snprintf(b, sizeof b, "%.0f", boxes[i].v); std::string v = b;
                if (field(u, boxes[i].id, Rect(r.r() - 10 - 96, r.cy() - 17, 96, 34), v, 10, true, boxes[i].label, HAND, 16, 2)) {
                    double n = std::max(0.0, std::min(1e9, std::floor(atof(v.c_str()))));
                    out[i] = n;
                }
            }
            y += rh + gap;
        }
        return y - gap - y0;
    }

    void frame(App& a) override {
        Gfx& g = a.g; Ui& u = a.ui;
        g.fill(Rect(0, 0, g.W, g.H), C::paper);
        Counts cn = loaded ? counts() : Counts{};
        std::vector<std::pair<std::string, std::string>> tabs = {{"overview", "Overview"}, {"chars", "Characters"}, {"secrets", "Secrets"}, {"items", "Items"}, {"bosses", "Bosses"}, {"stats", "Stats"}, {"settings", "Settings"}};
        std::vector<std::string> tcounts = {"", std::to_string(cn.ch) + "/" + std::to_string(cn.chN), std::to_string(cn.sec) + "/" + std::to_string(cn.secN),
                                            std::to_string(cn.it) + "/" + std::to_string(cn.itN), std::to_string(cn.boss) + "/" + std::to_string(cn.bossN), "", ""};
        std::string before = tab;
        float top = headerH;
        Rect view(0, top, g.W, g.H - top);
        u.beginScroll(body, view);
        Rect wr = a.wrap(top + 18, 0);
        float y = wr.y;
        if (a.helpOpen) y += a.helpBox("saves", wr.x, y, wr.w);
        if (!loaded) {
            if (cands.empty()) {
                std::string sub = "Play a game first: its save appears in the saves folder. A Flash game's so.sol put in the saves folder shows here too.";
                float h = dropzoneH(g, wr.w, sub);
                if (dropzone(u, hid("sv.empty"), Rect(wr.x, y, wr.w, h), "chest", "No saves yet", sub)) { scan(a); if (cands.size() == 1) open(a, cands[0]); }
                y += h;
            } else {
                y += secHead(g, wr.x, y, wr.w, "Which save?", std::to_string(cands.size()), true);
                const float gap = 12; int cols = std::max(1, std::min((int)cands.size(), (int)((wr.w + gap) / (300 + gap))));
                float cw = (wr.w - (cols - 1) * gap) / cols;
                float rh = 0;
                std::vector<std::string> subs;
                for (auto& c : cands) {
                    subs.push_back(c.name + " \xC2\xB7 " + (c.fmt == "flash" ? "Flash save" : "IsaacRecomp save") + " \xC2\xB7 " + std::to_string(c.secrets) + " secrets, " + std::to_string(c.items) + " items");
                    rh = std::max(rh, dropzoneH(g, cw, subs.back(), true));
                }
                for (size_t i = 0; i < cands.size(); i++) {
                    Rect r(wr.x + (i % cols) * (cw + gap), y + (i / cols) * (rh + gap), cw, rh);
                    if (dropzone(u, hid("sv.cand", (int)i), r, "chest", D()["GAMES"][cands[i].game]["short"].str(), subs[i], true)) { open(a, cands[i]); u.setFocus(hid("saves.back")); }
                }
                y += ((cands.size() + cols - 1) / cols) * (rh + gap) - gap;
            }
        } else if (tab == "overview") {
            // .sv-file
            float selW = textsW(g, {"The Binding of Isaac (original)", "Wrath of the Lamb", "Eternal Edition"}) + 12 + 34;
            std::string fm = fmt == "flash" ? "Flash save" : "IsaacRecomp save", w2 = why.empty() ? "" : "(" + why + ")";
            float leftW = g.textW(HAND_B, 14, fm) + 18 + 10 + g.textW(HAND_B, 17, file);
            float rightW = g.textW(HAND_B, 16, "Game") + 10 + selW + 10 + g.textW(HAND, 14, w2);
            bool oneRow = 14 + 3 + leftW + 18 + rightW + 3 + 14 <= wr.w;
            float ch = 3 + 14 + (oneRow ? 38 : 38 + 10 + 38) + 14 + 3;
            Rect cr(wr.x, y, wr.w, ch);
            card(g, cr);
            float cy = cr.y + 17 + 19;
            float cw2 = chip(g, cr.x + 17, cy - (14 + 9) / 2, fm, C::paper2, C::black, C::black, HAND_B, 14);
            g.save(); g.clip(Rect(cr.x + 17 + cw2 + 10, cr.y, cr.w - 34 - cw2 - 10, cr.h));
            g.text(HAND_B, 17, cr.x + 17 + cw2 + 10, cy - 17 * 0.7f, file, C::ink);
            g.restore();
            float gx = oneRow ? cr.r() - 17 - rightW : cr.x + 17, gy = oneRow ? cy : cy + 38 + 10;
            g.text(HAND_B, 16, gx, gy - 16 * 0.7f, "Game", C::ink);
            static const std::vector<std::string> gk = {"og", "wotl", "eternal"}, gn = {"The Binding of Isaac (original)", "Wrath of the Lamb", "Eternal Edition"};
            int idx = (int)(std::find(gk.begin(), gk.end(), ver) - gk.begin());
            if (selectBox(u, a, hid("sv.ver"), Rect(gx + g.textW(HAND_B, 16, "Game") + 10, gy - 18, selW, 36), idx, gn)) { ver = gk[idx]; why = "chosen"; layouts.clear(); loadMods(a, true); }
            g.text(HAND, 14, gx + g.textW(HAND_B, 16, "Game") + 10 + selW + 10, gy - 14 * 0.7f, w2, C::inkSoft);
            y += ch + 14;
            char b1[64];
            auto frac = [&](int n, int d) { snprintf(b1, sizeof b1, "%d\x01/%d", n, d); return std::string(b1); };
            std::vector<std::pair<std::string, std::string>> tl = {{frac(cn.ch, cn.chN), "characters"}, {frac(cn.sec, cn.secN), "secrets"}, {frac(cn.it, cn.itN), "items found"},
                                                                   {frac(cn.boss, cn.bossN), "bosses beaten"}, {std::to_string((long long)num("deads")), "deaths"}, {std::to_string((long long)num("wins")), "Mom's Heart kills"}};
            y += statTiles(g, wr.x, y, wr.w, tl, true, 140);
            y += secHead(g, wr.x, y, wr.w, "All at once", "", false);
            float b1w = btnW(g, "Unlock everything", B_DARK), b2w = btnW(g, "Lock everything", B_DANGER);
            if (btn(u, hid("sv.all"), Rect(wr.x, y, b1w, btnH(0)), "Unlock everything", B_DARK)) everything(true);
            if (btn(u, hid("sv.none"), Rect(wr.x + b1w + 8, y, b2w, btnH(0)), "Lock everything", B_DANGER))
                a.ask("Lock everything? Characters, secrets, items, bosses and sins all go back to locked (stats stay).", "Lock it all", true, [this](bool ok) { if (ok) everything(false); });
            y += btnH(0) + 8;
            y += para(g, wr.x, y, wr.w, "Everything: characters, secrets, items, bosses and sins (and enough Mom's Heart kills for every ending). Stats are left as they are.", HAND, 14, C::inkSoft);
        } else if (tab == "chars") {
            auto chars = charsHere();
            auto mods = modsHere();
            for (const J* m : mods) { const J& k = (*m)["keys"][(size_t)0]; chars.push_back({-1, k[1].str(), k[3].str()}); }
            const float gap = 12; int cols = std::max(1, (int)((wr.w + gap) / (150 + gap))); float cw = (wr.w - (cols - 1) * gap) / cols;
            float rh = 16 + 64 + 6 + 19 * 1.1f + 6 + 13 * 1.4f + 12 + 6;
            for (size_t i = 0; i < chars.size(); i++) {
                const Char& c = chars[i];
                Rect r(wr.x + (i % cols) * (cw + gap), y + (i / cols) * (rh + gap), cw, rh);
                const J* mod = c.secret < 0 ? mods[i - (chars.size() - mods.size())] : nullptr;
                std::string mkey = mod ? (*mod)["keys"][(size_t)0][(size_t)0].str() : "";
                bool got = mod ? modOn(*mod, mkey) : !c.secret || secretOn(c.secret);
                int popK = mod ? -1000 - (int)i : c.secret;
                uint32_t id = hid("sv.char", (int)i);
                u.item(id, r, c.secret != 0);
                bool hv = c.secret && (u.hovered(id) || (u.focused(id) && u.in.pad));
                float t = ease(u, id, hv ? 1.f : 0.f, 14);
                g.save(); g.translate(0, -3 * t); g.rotate(-0.6f * t, r.cx(), r.cy());
                if (got) { g.shadow(r, R4(6, 12, 8, 14), 4, 5, C::black.alpha(0.14f)); g.rrect(r, R4(6, 12, 8, 14), C::paper2, C::black, 3); }
                else g.rrect(r, R4(6, 12, 8, 14), C::none, hex(0x9e9586), 3, 7, 5);
                Rect face(r.cx() - 32, r.y + 3 + 16, 64, 64);
                float pk = 1;
                auto pt = popT.find(popK);
                if (pt != popT.end()) { double k = (a.now - pt->second) / 0.7; if (k >= 1) popT.erase(pt); else { pk = 1 + 0.28f * (float)std::sin(k * 3.14159) * (float)(1 - k) * 1.6f; u.anim(); } }
                g.save(); g.scaleAt(pk, face.cx(), face.cy());
                g.icon(D()["FACE"][c.face].str(), face, got ? IconOpt() : IconOpt{true, 0.45f});
                g.restore();
                float ty = face.b() + 6;
                g.text(HAND_B, 19, r.cx(), ty + (1.1f - 1.4f) * 19 / 2, c.name, C::ink, 1); ty += 19 * 1.1f + 6;
                std::string st = mod ? std::string(got ? "Unlocked" : "Locked") + " \xC2\xB7 his mod"
                               : c.secret ? std::string(got ? "Unlocked" : "Locked") + " \xC2\xB7 secret " + std::to_string(c.secret) : "Always there";
                g.text(got && c.secret ? HAND_B : HAND, 13, r.cx(), ty, st, got && c.secret ? C::ok : C::inkSoft, 1);
                g.restore();
                if (c.secret && u.clicked(id)) {
                    if (mod) setMod(*mod, mkey, !got); else setSecret(c.secret, !got);
                    if (!got) popT[popK] = a.now; changed();
                }
            }
            y += ((chars.size() + cols - 1) / cols) * (rh + gap) - gap;
        } else if (tab == "secrets") {
            int bulk; y += bar(a, wr.x, y, wr.w, &qSecrets, "Search secrets...", "sv.s", bulk);
            std::string q = lower(qSecrets);
            auto all = secretsHere();
            const J& K = D()["KINDS"];
            std::vector<int> shownAll;
            bool first = true;
            for (size_t k = 0; k < K.size(); k++) {
                std::vector<Secret> xs, vis;
                for (auto& s : all) if (s.kind == K[k][(size_t)0].str()) { xs.push_back(s); if (q.empty() || lower(s.name + " " + s.desc + " " + std::to_string(s.n)).find(q) != std::string::npos) vis.push_back(s); }
                if (xs.empty() || vis.empty()) continue;
                for (auto& s : vis) shownAll.push_back(s.n);
                y += secHead(g, wr.x, y, wr.w, K[k][1].str(), std::to_string(xs.size()), first); first = false;
                const Layout& L = layout("sec" + K[k][(size_t)0].str() + "|" + q + "|" + ver, wr.w, 190, 6, (int)vis.size(), [&](int j, float cw) { return togBH(g, cw, vis[j].name, "#" + std::to_string(vis[j].n), vis[j].desc.empty() ? "" : " \xC2\xB7 " + vis[j].desc); });
                float yy = y;
                for (size_t j = 0; j < vis.size(); j++) {
                    int row = (int)j / L.cols; if (j % L.cols == 0 && j) yy += L.rowH[row - 1] + 6;
                    Rect r(wr.x + (j % L.cols) * (L.colW + 6), yy, L.colW, L.rowH[row]);
                    bool v = secretOn(vis[j].n);
                    if (togB(u, hid("sv.sec", vis[j].n), r, v, vis[j].name, "#" + std::to_string(vis[j].n), vis[j].desc.empty() ? "" : " \xC2\xB7 " + vis[j].desc)) { setSecret(vis[j].n, v); changed(); }
                }
                y += layoutH(L, 6) + 4;
            }
            for (const J* m : modsHere()) {
                const J& K = (*m)["keys"]; int s0 = (*m)["secret0"].i();
                std::vector<int> vis;
                for (size_t i = 0; i < K.size(); i++)
                    if (q.empty() || lower(K[i][1].str() + " " + K[i][2].str() + " " + std::to_string(s0 + i) + " " + (*m)["title"].str() + " mod").find(q) != std::string::npos) vis.push_back((int)i);
                if (vis.empty()) continue;
                y += secHead(g, wr.x, y, wr.w, (*m)["title"].str() + " (mod)", std::to_string(K.size()), first); first = false;
                y += para(g, wr.x, y, wr.w, "Kept in " + modFile(*m) + " in the saves folder; the game shows them with his mod on.", HAND, 14, C::inkSoft) + 8;
                auto sub = [&](int i) { return " \xC2\xB7 " + K[(size_t)i][2].str(); };
                const Layout& L = layout("msec" + (*m)["set"].str() + "|" + q + "|" + ver, wr.w, 190, 6, (int)vis.size(), [&](int j, float cw) { return togBH(g, cw, K[(size_t)vis[j]][1].str(), "#" + std::to_string(s0 + vis[j]), sub(vis[j])); });
                float yy = y;
                for (size_t j = 0; j < vis.size(); j++) {
                    int row = (int)j / L.cols; if (j % L.cols == 0 && j) yy += L.rowH[row - 1] + 6;
                    Rect r(wr.x + (j % L.cols) * (L.colW + 6), yy, L.colW, L.rowH[row]);
                    std::string k = K[(size_t)vis[j]][(size_t)0].str();
                    bool v = modOn(*m, k);
                    if (togB(u, hid("sv.msec", s0 + vis[j]), r, v, K[(size_t)vis[j]][1].str(), "#" + std::to_string(s0 + vis[j]), sub(vis[j]))) { setMod(*m, k, v); changed(); }
                    if (bulk) setMod(*m, k, bulk > 0);
                }
                y += layoutH(L, 6) + 4;
            }
            if (bulk) { for (int n : shownAll) setSecret(n, bulk > 0); changed(); }
        } else if (tab == "items") {
            int bulk; y += bar(a, wr.x, y, wr.w, &qItems, "Search items...", "sv.i", bulk);
            y += para(g, wr.x, y, wr.w, "The collection (\"Stuff I found\"): the items picked up at least once.", HAND, 14, C::inkSoft) + 8;
            std::string q = lower(qItems);
            std::vector<Item> vis; for (auto& i : itemsHere()) if (q.empty() || lower(i.name + " " + std::to_string(i.id)).find(q) != std::string::npos) vis.push_back(i);
            std::vector<ModItem> mvis; for (auto& i : modItems()) if (q.empty() || lower(i.name + " " + std::to_string(i.id) + " " + i.who + " mod").find(q) != std::string::npos) mvis.push_back(i);
            size_t nPlain = vis.size();
            for (auto& i : mvis) vis.push_back({i.id, i.name, i.active});
            auto sub = [&](size_t j) { return std::string(vis[j].active ? " \xC2\xB7 active" : "") + (j >= nPlain ? " \xC2\xB7 " + mvis[j - nPlain].who + "'s mod" : ""); };
            const Layout& L = layout("items|" + q + "|" + ver, wr.w, 190, 6, (int)vis.size(), [&](int j, float cw) { return togBH(g, cw, vis[j].name, "#" + std::to_string(vis[j].id), sub(j)); });
            float yy = y;
            for (size_t j = 0; j < vis.size(); j++) {
                int row = (int)j / L.cols; if (j % L.cols == 0 && j) yy += L.rowH[row - 1] + 6;
                Rect r(wr.x + (j % L.cols) * (L.colW + 6), yy, L.colW, L.rowH[row]);
                if (!g.visible(r)) { u.item(hid("sv.it", vis[j].id), r); continue; }
                const ModItem* mi = j >= nPlain ? &mvis[j - nPlain] : nullptr;
                bool v = mi ? modOn(*mi->m, mi->key) : flag("cols", vis[j].id);
                if (togB(u, hid("sv.it", vis[j].id), r, v, vis[j].name, "#" + std::to_string(vis[j].id), sub(j))) { if (mi) setMod(*mi->m, mi->key, v); else setFlag("cols", vis[j].id, v); changed(); }
            }
            y += layoutH(L, 6);
            if (bulk) { for (size_t j = 0; j < nPlain; j++) setFlag("cols", vis[j].id, bulk > 0); for (auto& i : mvis) setMod(*i.m, i.key, bulk > 0); changed(); }
        } else if (tab == "bosses") {
            int bulk; y += bar(a, wr.x, y, wr.w, nullptr, "Bosses beaten at least once.", "sv.b", bulk);
            const J& B = D()["BOSSES"]; int nb = gi("bosses");
            const Layout& L = layout("boss|" + ver, wr.w, 190, 6, nb, [&](int j, float cw) { return togBH(g, cw, B[(size_t)j + 1].str(), "#" + std::to_string(j + 1), ""); });
            float yy = y;
            for (int j = 0; j < nb; j++) {
                int row = j / L.cols; if (j % L.cols == 0 && j) yy += L.rowH[row - 1] + 6;
                Rect r(wr.x + (j % L.cols) * (L.colW + 6), yy, L.colW, L.rowH[row]);
                bool v = flag("boss", j + 1);
                if (togB(u, hid("sv.boss", j + 1), r, v, B[(size_t)j + 1].str(), "#" + std::to_string(j + 1), "")) { setFlag("boss", j + 1, v); changed(); }
            }
            y += layoutH(L, 6);
            if (bulk) { for (int b = 1; b <= nb; b++) setFlag("boss", b, bulk > 0); changed(); }
            y += secHead(g, wr.x, y, wr.w, "The Seven Deadly Sins", "", false);
            const J& S = D()["SINS"];
            const Layout& L2 = layout("sins", wr.w, 190, 6, 7, [&](int j, float cw) { return togBH(g, cw, S[(size_t)j].str(), "", "all seven: The Book of Sins"); });
            yy = y;
            for (int j = 0; j < 7; j++) {
                int row = j / L2.cols; if (j % L2.cols == 0 && j) yy += L2.rowH[row - 1] + 6;
                Rect r(wr.x + (j % L2.cols) * (L2.colW + 6), yy, L2.colW, L2.rowH[row]);
                bool v = flag("mwin", j);
                if (togB(u, hid("sv.sin", j), r, v, S[(size_t)j].str(), "", "all seven: The Book of Sins")) { setFlag("mwin", j, v); changed(); }
            }
            y += layoutH(L2, 6);
            y += secHead(g, wr.x, y, wr.w, "Floor bosses beaten", "times, by floor", false);
            std::vector<NumBox> boxes; const J& F = D()["FLOORS"]; const J& SE = D()["SECRETS"];
            const V* lc = props.get("lcomp");
            for (int i = 1; i <= gi("floors"); i++) {
                const V* x = lc && lc->t == V::ARR ? lc->at(i) : nullptr;
                double v = x && x->t == V::NUM ? x->n : 0;
                std::string sm;
                if (i == 2) sm = "at 25: " + SE[21][1].str(); else if (i == 4) sm = "at 20: " + SE[22][1].str(); else if (i == 6) sm = "at 15: " + SE[23][1].str();
                boxes.push_back({F[(size_t)i].str(), sm, v, hid("sv.fl", i)});
            }
            std::vector<double> out;
            y += nums(a, wr.x, y, wr.w, boxes, out);
            for (size_t i = 0; i < out.size(); i++) if (out[i] >= 0) { V& l = arr("lcomp"); if (l.len < 10) l.len = 10; l.set((int)i + 1, V::num(out[i])); changed(); }
        } else if (tab == "stats") {
            y += para(g, wr.x, y, wr.w, "The game unlocks some secrets when a count reaches a number (shown under it); changing the number here doesn't, so turn the secret on in Secrets.", HAND, 14, C::inkSoft) + 10;
            const J& ST = D()["STATS"]; const J& SE = D()["SECRETS"];
            std::vector<NumBox> boxes; std::vector<std::string> keys;
            for (size_t i = 0; i < ST.size(); i++) {
                std::string from = ST[i][4].str();
                if (!from.empty() && !((from == "wotl" && ver != "og") || from == ver)) continue;
                std::string sm = ST[i][2].str();
                const J& at = ST[i][3];
                bool showAt = at.size() == 2 && at[1].i() <= gi("secrets");
                if (!sm.empty() && showAt) sm += " \xC2\xB7 ";
                if (showAt) sm += "at " + std::to_string(at[(size_t)0].i()) + ": " + SE[(size_t)at[1].i() - 1][1].str();
                boxes.push_back({ST[i][1].str(), sm, num(ST[i][(size_t)0].str()), hid("sv.st." + ST[i][(size_t)0].str())});
                keys.push_back(ST[i][(size_t)0].str());
            }
            std::vector<double> out;
            y += nums(a, wr.x, y, wr.w, boxes, out);
            for (size_t i = 0; i < out.size(); i++) if (out[i] >= 0) { props.put(keys[i], V::num(out[i])); changed(); }
        } else {   // settings
            const J& SS = D()["SETTINGS"];
            std::vector<int> idx;
            for (size_t i = 0; i < SS.size(); i++) { std::string from = SS[i][3].str(); if (from.empty() || from == ver) idx.push_back((int)i); }
            const Layout& L = layout("set|" + ver, wr.w, 300, 6, (int)idx.size(), [&](int j, float cw) { return togBH(g, cw, SS[(size_t)idx[j]][1].str(), "", SS[(size_t)idx[j]][2].str()); });
            float yy = y;
            for (size_t j = 0; j < idx.size(); j++) {
                int row = (int)j / L.cols; if (j % L.cols == 0 && j) yy += L.rowH[row - 1] + 6;
                Rect r(wr.x + (j % L.cols) * (L.colW + 6), yy, L.colW, L.rowH[row]);
                const J& s = SS[(size_t)idx[j]];
                bool v = on(props.get(s[(size_t)0].str()));
                if (togB(u, hid("sv.set", idx[j]), r, v, s[1].str(), "", s[2].str())) { props.put(s[(size_t)0].str(), V::boolean(v)); changed(); }
            }
            y += layoutH(L, 6);
        }
        y += 70;
        u.endScroll(body, y - top);
        int clicked = -1;
        std::string saveLabel = "Save";
        std::vector<App::Act> acts = {{"?", B_GHOST | B_ROUND}, {"Open", B_GHOST, !(loaded && cands.size() >= 2)}, {"Save for Flash", B_GHOST, !loaded}, {saveLabel, B_DARK, !loaded}};
        std::string badge = loaded ? D()["GAMES"][ver]["short"].str() + (dirty ? " \xC2\xB7 changed" : "") : "";
        float hh = a.header("saves", "Save Converter", "chest", badge, acts, clicked, loaded ? &tabs : nullptr, loaded ? &tcounts : nullptr, loaded ? &tab : nullptr);
        if (std::fabs(hh - headerH) > 0.5f) { headerH = hh; u.anim(); }
        if (tab != before) u.scrollTo(body, 0);
        if (clicked == 0) { a.helpOpen = !a.helpOpen; u.anim(); }
        if (clicked == 1) {
            auto back = [this, &a]() { loaded = false; dirty = false; scan(a); choosing = true; body = Scroller(); };
            if (loaded && dirty) a.ask("Open another save? The changes to this one are lost unless you saved them.", "Open another", true, [back](bool ok) { if (ok) back(); });
            else back();
        }
        if (clicked == 2) save(a, true);
        if (clicked == 3) save(a, false);
        if (loaded && u.topLayer == 0) {
            int dir = u.takeNav(N_TABL) ? -1 : u.takeNav(N_TABR) ? 1 : 0;
            if (dir) { int k = 0; for (size_t j = 0; j < tabs.size(); j++) if (tabs[j].first == tab) k = (int)j; tab = tabs[(k + dir + tabs.size()) % tabs.size()].first; u.scrollTo(body, 0); }
        }
    }
};

}  // namespace

Section* makeSaves() { return new Saves(); }

}  // namespace atlas
