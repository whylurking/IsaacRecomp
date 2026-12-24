// The Atlas inside the game: GenesisConsole (tools/atlas.html's MODULES.genesis): the practice console - the game's
// command table, lookups and messages on a practice run of its own - and the wiki around it. Keep it in step with
// the page (and both with rt/mod_genesis.cpp).
#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>

namespace atlas {

namespace {

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
std::string norm(const std::string& s) { std::string o; for (char c : s) { char l = (char)tolower((unsigned char)c); if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9')) o += l; } return o; }
bool isNumber(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0; if (s[i] == '+' || s[i] == '-') i++;
    bool dig = false; while (i < s.size() && isdigit((unsigned char)s[i])) { i++; dig = true; }
    if (i < s.size() && s[i] == '.') { i++; while (i < s.size() && isdigit((unsigned char)s[i])) { i++; dig = true; } }
    if (!dig) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) { i++; if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++; bool d2 = false; while (i < s.size() && isdigit((unsigned char)s[i])) { i++; d2 = true; } if (!d2) return false; }
    return i == s.size() && std::isfinite(atof(s.c_str()));
}
std::string fnum(double v) {   // (the page's fnum: 2 decimals at most, no trailing zeros)
    char b[64]; snprintf(b, sizeof b, "%.2f", std::round(v * 100) / 100); std::string s = b;
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}
std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> w; size_t p = 0;
    while (p < line.size()) { while (p < line.size() && isspace((unsigned char)line[p])) p++; size_t e = p; while (e < line.size() && !isspace((unsigned char)line[e])) e++; if (e > p) w.push_back(line.substr(p, e - p)); p = e; }
    return w;
}
std::string join(const std::vector<std::string>& w, size_t from, const char* sep = " ") { std::string s; for (size_t i = from; i < w.size(); i++) s += (i > from ? sep : "") + w[i]; return s; }

struct Named { int id; std::string name; };
struct Cmd { std::string k; std::vector<std::string> al; std::string use, d; bool run; };
struct ModE { std::string id, name, engine; bool on; struct O { std::string k, v, note; }; std::vector<O> opts; };
struct Line { std::string cls, text; bool copy = false; float h = -1, hw = 0; std::vector<std::string> ls; };   // (h, ls: wrapped for width hw)

class Genesis : public Section {
public:
    // ---- the page's tables
    std::vector<Cmd> CMDS; std::vector<std::string> GN, TRK, TAROT, PLAY;
    struct En { int n; std::string name; bool boss, wotl; }; std::vector<En> EN;
    struct Pick { std::string k; bool wotl; std::string what; }; std::vector<Pick> PICK;
    struct Room { std::string k; bool wotl; std::string what; }; std::vector<Room> ROOMS;
    struct Fl { std::string k; int n, alt; }; std::vector<Fl> FLOORS;
    struct Item { int id; std::string name; int active, mod; }; std::vector<Item> ITEMS;
    std::vector<ModE> MODS;
    const char* STATN[6] = {"speed", "tears", "damage", "range", "shotspeed", "luck"};
    double BASE[6] = {1, 2.73, 3.5, 6.5, 1, 0}, LO[6] = {0.1, 0.1, 0.1, 1, 0.1, -99}, HI[6] = {5, 30, 999, 100, 10, 99};
    bool inited = false;
    void init(App& a) {
        if (inited) return; inited = true;
        const J& D = data()["genesis"];
        const J& c = D["CMDS"];
        for (size_t i = 0; i < c.size(); i++) {
            Cmd m; m.k = c[i]["k"].str(); const J& al = c[i]["al"];   // (the page's CMDS, as objects)
            for (size_t j = 0; j < al.size(); j++) m.al.push_back(al[j].str());
            m.use = c[i]["use"].str(); m.d = c[i]["d"].str(); m.run = c[i]["run"].truthy(); CMDS.push_back(m);
        }
        auto strs = [](const J& j, std::vector<std::string>& o) { for (size_t i = 0; i < j.size(); i++) o.push_back(j[i].str()); };
        strs(D["GN"], GN); strs(D["TRK"], TRK); strs(D["TAROT"], TAROT); strs(D["PLAY"], PLAY);
        const J& e = D["EN"]; for (size_t i = 0; i < e.size(); i++) EN.push_back({e[i][(size_t)0].i(), e[i][1].str(), e[i][2].truthy(), e[i][3].truthy()});
        const J& pk = D["PICK"]; for (size_t i = 0; i < pk.size(); i++) PICK.push_back({pk[i][(size_t)0].str(), pk[i][1].truthy(), pk[i][2].str()});
        const J& rm = D["ROOMS"]; for (size_t i = 0; i < rm.size(); i++) ROOMS.push_back({rm[i][(size_t)0].str(), rm[i][1].truthy(), rm[i][2].str()});
        const J& fl = D["FLOORS"]; for (size_t i = 0; i < fl.size(); i++) FLOORS.push_back({fl[i][(size_t)0].str(), fl[i][1].i(), fl[i][2].i()});
        const J& it = data()["global"]["ITEMS"]; for (size_t i = 0; i < it.size(); i++) ITEMS.push_back({it[i][(size_t)0].i(), it[i][1].str(), it[i][2].i(), it[i][3].i()});
        loadMods(a);
    }
    // the mods: the .mod files of the game's folder (the page: the mods it comes with)
    void loadMods(App& a) {
        MODS.clear();
        for (auto& n : a.listDir(a.env.modsDir)) {
            if (n.size() < 5 || lower(n.substr(n.size() - 4)) != ".mod") continue;
            std::string t; if (!a.readFile(a.env.modsDir + n, t)) continue;
            ModE m; std::string note; size_t p = 0;
            while (p < t.size()) {
                size_t e2 = t.find('\n', p); if (e2 == std::string::npos) e2 = t.size();
                std::string line = trim(t.substr(p, e2 - p)); p = e2 + 1;
                if (line.empty()) { note.clear(); continue; }
                if (line[0] == ';' || line[0] == '#') { note = trim(line.substr(1)); continue; }
                size_t eq = line.find('='); if (eq == std::string::npos) continue;
                std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
                if (k == "id") m.id = lower(v); else if (k == "name") m.name = v; else if (k == "engine") m.engine = v;
                else if (k == "author" || k == "version" || k == "description" || k == "warning" || k == "help" || k == "category" || k == "summary") {}
                else m.opts.push_back({k, v, note});
                note.clear();
            }
            if (m.id.empty()) continue;
            bool dup = false; for (auto& x : MODS) dup |= x.id == m.id; if (dup) continue;
            if (m.name.empty()) m.name = m.id;
            if (m.engine.empty()) m.engine = m.id;
            m.on = m.id == "genesis" || m.id == "thegone" || m.id == "bumba";
            MODS.push_back(m);
        }
    }

    // ---- the practice run
    struct Run { bool god = false, doors = false, always = false, unlocked = false; double ovr[6]; double mhpOvr = NAN, hp = 3, mhp = 3, armor = 0, coins = 0, bombs = 1, keys = 0, luck = 0;
                 std::map<int, int> ups; int active = 0, chaps = 1, enemies = 0; } R;
    void fresh() { R = Run(); for (double& v : R.ovr) v = NAN; }
    std::string GAME = "eternal";
    bool og() const { return GAME == "og"; }
    bool modOn(const std::string& id) { for (auto& m : MODS) if (m.id == id && m.on) return true; return false; }
    std::vector<Named> itemNames() {
        std::vector<Named> o;
        for (auto& i : ITEMS) {
            bool ok = i.mod == 1 ? modOn("thegone") : i.mod == 2 ? modOn("bumba") && !og() : i.id <= (og() ? 132 : 198);
            if (ok) o.push_back({i.id, i.id < (int)GN.size() && !GN[i.id].empty() ? GN[i.id] : i.name});
        }
        return o;
    }
    std::vector<Named> trinketNames() { std::vector<Named> o; if (og()) return o; for (int i = 0; i < (GAME == "eternal" ? 34 : 33) && i < (int)TRK.size(); i++) o.push_back({i + 1, TRK[i]}); return o; }
    std::vector<Named> cardNames() {
        std::vector<Named> v; for (size_t i = 0; i < TAROT.size(); i++) v.push_back({7 + (int)i, TAROT[i]});
        if (!og()) for (size_t i = 0; i < PLAY.size(); i++) v.push_back({70 + (int)i, PLAY[i]});
        if (modOn("thegone")) v.push_back({120, "Negative Isaac"});
        return v;
    }
    std::vector<Named> enemyNames(bool boss) { std::vector<Named> o; for (auto& e : EN) if (e.boss == boss && !(e.wotl && og())) o.push_back({e.n, e.name}); return o; }
    int findNamed(const std::vector<Named>& v, const std::string& q, std::vector<Named>& many) {
        many.clear();
        if (isNumber(q)) { double d = atof(q.c_str()); for (auto& n : v) if (n.id == (int)std::trunc(d) && d == std::trunc(d)) return n.id; return -1; }
        std::string k = norm(q); if (k.empty()) return -1;
        for (auto& n : v) if (norm(n.name) == k) return n.id;
        for (auto& n : v) if (norm(n.name).compare(0, k.size(), k) == 0) many.push_back(n);
        if (many.size() == 1) return many[0].id;
        if (many.empty()) for (auto& n : v) if (norm(n.name).find(k) != std::string::npos) many.push_back(n);
        if (many.size() == 1) return many[0].id;
        return -1;
    }
    std::string lookupError(const std::string& what, const std::string& q, const std::vector<Named>& many) {
        if (many.empty()) return "No " + what + " called \"" + q + "\" (try: find " + q + ")";
        std::string s = "\"" + q + "\" could be:";
        size_t n = std::min<size_t>(many.size(), 6);
        for (size_t i = 0; i < n; i++) s += " " + many[i].name + " (" + std::to_string(many[i].id) + ")" + (i + 1 < n ? "," : "");
        if (many.size() > 6) s += " and " + std::to_string(many.size() - 6) + " more";
        return s;
    }
    std::string nameOf(const std::vector<Named>& v, int id) { for (auto& n : v) if (n.id == id) return n.name; return ""; }

    // ---- the log
    std::vector<Line> out; bool toBottom = false;
    void put(const std::string& cls, const std::string& t) { out.push_back({cls, t}); toBottom = true; if (out.size() > 400) out.erase(out.begin(), out.begin() + 100); }
    void say(const std::string& t) { put("t", t); } void ok(const std::string& t) { put("ok", t); } void err(const std::string& t) { put("err", t); }
    void dim(const std::string& t) { put("dim", t); } void head(const std::string& t) { put("head", t); } void note(const std::string& t) { put("note", t); }
    void wrapList(const std::vector<std::string>& items, size_t width, const std::string& sep) {
        std::string line; for (auto& n : items) { if (!line.empty() && line.size() + n.size() + sep.size() > width) { say(line); line.clear(); } line += (line.empty() ? "" : sep) + n; }
        if (!line.empty()) say(line);
    }
    const Cmd* findCmd(const std::string& q) { for (auto& c : CMDS) { if (c.k == q) return &c; for (auto& a : c.al) if (a == q) return &c; } return nullptr; }
    void stats(double st[6]) { for (int i = 0; i < 6; i++) st[i] = std::isfinite(R.ovr[i]) ? R.ovr[i] : BASE[i]; st[5] = og() ? NAN : R.luck; }

    void run(const std::string& raw) {
        std::string line = trim(raw); if (line.empty()) return;
        put("echo", "> " + line); out.back().copy = true;
        std::vector<std::string> w = words(line); std::string cmd = lower(w[0]);
        const Cmd* c = findCmd(cmd);
        if (!c) { err("Unknown command \"" + w[0] + "\" (help: the list)"); return; }
        doCmd(c->k, w, cmd);
    }
    void setNum(double& field, const std::string& name, bool half, const std::vector<std::string>& w, const std::string& cmd) {
        if (w.size() < 2 || !isNumber(w[1])) { err(cmd + " <number>"); return; }
        double d = std::max(0.0, std::min(999.0, atof(w[1].c_str()))); d = half ? std::round(d * 2) / 2 : std::round(d);
        field = d; ok(name + ": " + fnum(d));
    }
    void doCmd(const std::string& k, const std::vector<std::string>& w, const std::string& cmd) {
        std::vector<Named> many;
        if (k == "help") {
            if (w.size() > 1) {
                const Cmd* c = findCmd(lower(w[1]));
                if (!c) { err("No command \"" + w[1] + "\""); return; }
                head(c->k + " " + c->use); say(c->d); if (!c->al.empty()) dim("Also: " + join(c->al, 0, ","));
                return;
            }
            head("Commands (help <command> for details):");
            std::vector<std::string> ks; for (auto& c : CMDS) ks.push_back(c.k); wrapList(ks, 64, "  ");
            dim("Tab completes names, Up/Down recall commands. Nothing is saved while this mod is on.");
        } else if (k == "clear") { out.clear(); }
        else if (k == "close") { note("(In the game this closes the console.)"); }
        else if (k == "give") {
            if (w.size() < 2) { err("give <item>: an item number or name"); return; }
            std::string q = join(w, 1); auto items = itemNames(); int id = findNamed(items, q, many);
            if (id < 0) { err(lookupError("item", q, many)); return; }
            bool active = false; for (auto& i : ITEMS) if (i.id == id && i.active == 1) active = true;
            if (active) R.active = id; else R.ups[id]++;
            ok("Given: " + nameOf(items, id) + " (" + std::to_string(id) + ")");
        } else if (k == "remove") {
            if (w.size() < 2) { err("remove <item>"); return; }
            std::string q = join(w, 1); auto items = itemNames(); int id = findNamed(items, q, many);
            if (id < 0) { err(lookupError("item", q, many)); return; }
            if (!(R.ups[id] > 0)) { err("You don't have " + q); return; }
            R.ups[id]--;
            ok("Removed: " + nameOf(items, id) + " (" + std::to_string(id) + "). Effects the item had when it was picked up (hearts, pickups) stay.");
        } else if (k == "spawn") spawn(w);
        else if (k == "unlock") {
            if (R.unlocked) { ok("Everything is already unlocked"); return; }
            R.unlocked = true;
            ok("Everything unlocked (\xE2\x80\xA6) until you close the game: not saved. Back to the main menu to see it.");
            note("(The game says how many of them were new.)");
        } else if (k == "kill") { ok("Killed " + std::to_string(R.enemies)); R.enemies = 0; }
        else if (k == "god") {
            std::string v = w.size() > 1 ? lower(w[1]) : ""; R.god = v == "on" ? true : v == "off" ? false : !R.god;
            ok(R.god ? "God mode on: nothing hurts you (devil deals still cost hearts)" : "God mode off");
        } else if (k == "doors") {
            std::string v = w.size() > 1 ? lower(w[1]) : "";
            if (v == "on") { R.doors = true; ok("Doors on: every room's doors open by themselves (as with Dad's Key)"); }
            else if (v == "off") { R.doors = false; ok("Doors off"); } else ok("Doors opened (doors on: in every room)");
        } else if (k == "goto") {
            std::vector<std::string> here; for (auto& r : ROOMS) if (!(r.wotl && og())) here.push_back(r.k);
            if (w.size() < 2) { err("goto <room>: " + join(here, 0, ", ")); return; }
            std::string q = lower(w[1]);
            if (std::find(here.begin(), here.end(), q) == here.end()) { err("No room \"" + w[1] + "\" (goto: list)"); return; }
            R.enemies = 0; ok("Going to the " + q + " room");
            if (q != "start" && q != "devil" && q != "angel" && q != "error") note("(If this floor has none, the game says \"This floor has no " + q + " room\".)");
        } else if (k == "stage") {
            std::string usage = "stage <1-9 | 11> [alt]: 1-2 basement, 3-4 caves, 5-6 depths, 7-8 womb, 9 sheol, 11 the chest; or a name (cellar, catacombs, necropolis, utero, cathedral, chest...) and 1 or 2";
            if (w.size() < 2) { err(usage); return; }
            int n = 0, want = -1; std::string kk = norm(w[1]);
            if (isNumber(w[1])) n = (int)std::trunc(atof(w[1].c_str()));
            else for (auto& f : FLOORS) { if (norm(f.k) != kk) continue; n = f.n; want = og() ? -1 : f.alt; if (n < 9 && w.size() > 2 && isNumber(w[2]) && atof(w[2].c_str()) == 2) n++; }
            for (size_t i = 2; i < w.size(); i++) { std::string x = lower(w[i]); if (x == "alt") want = 1; else if (x == "normal") want = 0; }
            if (n == 10) n = 9;
            if (n < 1 || n > 11 || n == 10) { err(usage); return; }
            if (og() && want == 1) { err("The original game has no alternative floors"); return; }
            if (og() && n == 11) { err("The original game has no Chest floor"); return; }
            if (n == 11) want = -1;
            R.chaps = n; R.enemies = 0;
            ok("Floor " + std::to_string(n) + (want == 1 ? " (alternative)" : want == 0 ? " (normal)" : ""));
        } else if (k == "next") {
            int c = R.chaps; if (c >= 11 || (c == 9 && og())) { err("This is the last floor"); return; }
            R.chaps = c == 9 ? 11 : c + 1; R.enemies = 0; ok("Next floor");
        } else if (k == "map") ok("Map, compass and secret rooms shown for this floor");
        else if (k == "hp") {
            if (w.size() < 2 || !isNumber(w[1])) { err("hp <hearts> (halves: 2.5)"); return; }
            double m = std::isfinite(R.mhpOvr) ? std::max(R.mhp, R.mhpOvr) : R.mhp, d = std::max(0.5, std::min(m, std::round(atof(w[1].c_str()) * 2) / 2));
            R.hp = d; ok("Red hearts: " + fnum(d) + " of " + fnum(m));
        } else if (k == "maxhp") {
            if (w.size() < 2 || !isNumber(w[1])) { err("maxhp <heart containers> (0-999)"); return; }
            double d = std::max(0.0, std::min(999.0, std::round(atof(w[1].c_str())))); R.mhpOvr = d > 12 ? d : NAN; R.mhp = d; if (R.hp > d) R.hp = d;
            ok(d > 12 ? "Heart containers: " + fnum(d) + " (the HUD shows 12)" : "Heart containers: " + fnum(d));
        } else if (k == "heal") { R.hp = R.mhp; ok("Healed"); }
        else if (k == "charge") {
            std::string v = w.size() > 1 ? lower(w[1]) : "";
            if (v == "always" || v == "on" || v == "infinite") { R.always = true; ok("Active item: always charged (charge normal to stop)"); return; }
            if (v == "normal" || v == "off" || v == "reset") { R.always = false; ok("Active item: charges as usual"); return; }
            if (!v.empty()) { err("charge [always|normal]"); return; }
            ok("Active item charged");
        } else if (k == "stats") {
            double st[6]; stats(st); std::string s;
            for (int i = 0; i < 6; i++) if (std::isfinite(st[i])) s += (s.empty() ? "" : "   ") + std::string(STATN[i]) + " " + fnum(st[i]) + (std::isfinite(R.ovr[i]) ? "*" : "");
            say(s);
            char b[64]; snprintf(b, sizeof b, "%.0f", R.coins); std::string coins = b; snprintf(b, sizeof b, "%.0f", R.bombs); std::string bombs = b; snprintf(b, sizeof b, "%.0f", R.keys);
            say("hearts " + fnum(R.hp) + "/" + fnum(R.mhp) + "   soul " + fnum(R.armor) + "   coins " + coins + "   bombs " + bombs + "   keys " + b + (R.god ? "   GOD" : "") + (R.doors ? "   DOORS" : ""));
            bool anyOvr = false; for (double v : R.ovr) anyOvr |= std::isfinite(v); if (anyOvr) dim("* fixed by the console");
        } else if (k == "items") {
            auto names = itemNames(); std::vector<std::string> list;
            for (auto& it : names) { int c = R.ups.count(it.id) ? R.ups[it.id] : 0; if (c > 0) list.push_back(c > 1 ? it.name + " x" + std::to_string(c) + " (" + std::to_string(it.id) + ")" : it.name + " (" + std::to_string(it.id) + ")"); }
            std::string s; for (auto& e : list) { if (s.size() + e.size() > 70) { say(s); s.clear(); } s += (s.empty() ? "" : ", ") + e; }
            if (!s.empty()) say(s);
            if (list.empty()) say("No items yet");
            if (R.active) dim("Active item: " + nameOf(names, R.active) + " (" + std::to_string(R.active) + ")");
        } else if (k == "find") {
            if (w.size() < 2) { err("find <text>"); return; }
            std::string kk = norm(join(w, 1)); int shown = 0;
            auto list = [&](const std::string& what, const std::vector<Named>& v) {
                std::string s; for (auto& n : v) if (norm(n.name).find(kk) != std::string::npos) { if (shown++ >= 40) break; s += (s.empty() ? "" : ", ") + n.name + " " + std::to_string(n.id); }
                if (!s.empty()) say(what + ": " + s);
            };
            list("items", itemNames()); list("trinkets", trinketNames()); list("cards", cardNames()); list("enemies", enemyNames(false)); list("bosses", enemyNames(true));
            std::string p; for (auto& x : PICK) if (x.k.find(kk) != std::string::npos && !(x.wotl && og())) p += (p.empty() ? "" : ", ") + x.k;
            if (!p.empty()) say("pickups: " + p);
            if (!shown && p.empty()) err("Nothing called \"" + join(w, 1) + "\"");
        } else if (k == "mod") modCmd(w);
        else if (k == "enemylist") { std::vector<std::string> l; for (auto& e : EN) l.push_back(std::to_string(e.n) + " " + e.name + (e.boss ? "*" : "")); wrapList(l, 70, ", "); }
        else if (k == "coins") setNum(R.coins, "Coins", false, w, cmd);
        else if (k == "bombs") setNum(R.bombs, "Bombs", false, w, cmd);
        else if (k == "keys") setNum(R.keys, "Keys", false, w, cmd);
        else if (k == "soul") setNum(R.armor, "Soul hearts", true, w, cmd);
        else for (int i = 0; i < 6; i++) if (k == STATN[i]) {
            std::string s = STATN[i];
            if (w.size() < 2) { double st[6]; stats(st); say(s + ": " + (std::isfinite(st[i]) ? fnum(st[i]) : "-") + (std::isfinite(R.ovr[i]) ? " (fixed by the console)" : "")); return; }
            std::string v = lower(w[1]);
            if (v == "reset" || v == "off") { R.ovr[i] = NAN; ok(s + ": back to the game's"); return; }
            if (!isNumber(v)) { err(s + " <number> | reset"); return; }
            double d = std::max(LO[i], std::min(HI[i], atof(v.c_str())));
            if (i == 5) { if (og()) { err("The original game has no luck"); return; } R.luck = d; ok("Luck: " + fnum(d)); return; }
            R.ovr[i] = d; ok(s + ": " + fnum(d) + " (until \"" + s + " reset\")");
        }
    }
    void spawn(std::vector<std::string> w) {
        if (w.size() < 2) { err("spawn <what> [count]: an enemy, a boss, a pickup, or item / trinket / card / pill <name>"); return; }
        int count = 1; std::string kind = lower(w[1]);
        auto isNamed = [](const std::string& k) { return k == "item" || k == "pedestal" || k == "trinket" || k == "card" || k == "pill" || k == "enemy" || k == "boss"; };
        bool named = isNamed(kind); std::string last = w.back();
        auto isInt = [](const std::string& s) { double d = atof(s.c_str()); return isNumber(s) && d == std::trunc(d); };
        if (w.size() > (named ? 3u : 2u) && isInt(last) && atof(last.c_str()) >= 1) { count = (int)std::min(20.0, atof(last.c_str())); w.pop_back(); }
        else if (w.size() > 2 && isInt(w[1]) && atof(w[1].c_str()) >= 1 && atof(w[1].c_str()) <= 20 && !named) { count = atoi(w[1].c_str()); w.erase(w.begin() + 1); kind = lower(w[1]); named = isNamed(kind); }
        std::string q = join(w, 2); std::vector<Named> many;
        auto done = [&](const std::string& what, bool enemies) { if (enemies) R.enemies += count; ok(count > 1 ? "Spawned " + std::to_string(count) + " x " + what : "Spawned " + what); };
        if (kind == "item" || kind == "pedestal") {
            auto items = itemNames(); int id = findNamed(items, q, many); if (id < 0) { err(lookupError("item", q, many)); return; }
            std::string n = nameOf(items, id); ok(count > 1 ? "Spawned " + std::to_string(count) + " x " + n + " (on a pedestal)" : "Spawned " + n + " (on a pedestal)"); return;
        }
        if (kind == "trinket") {
            if (og()) { err("The original game has no trinkets"); return; }
            auto v = trinketNames(); int id = findNamed(v, q, many); if (id < 0) { err(lookupError("trinket", q, many)); return; }
            done(v[id - 1].name, false); return;
        }
        if (kind == "card") { auto v = cardNames(); int id = findNamed(v, q, many); if (id < 0) { err(lookupError("card", q, many)); return; } done(nameOf(v, id), false); return; }
        if (kind == "pill") {
            int c = q.empty() ? 0 : atoi(q.c_str());
            if (!q.empty() && (c < 1 || c > 6)) { err("pill [1-6]: the pill's colour (what it does changes every run)"); return; }
            done("a pill", false); return;
        }
        std::string kk; for (size_t i = 1; i < w.size(); i++) kk += norm(w[i]);
        auto single = [](const std::string& x) { if (x.size() > 3 && x.compare(x.size() - 3, 3, "ies") == 0) return x.substr(0, x.size() - 3) + "y"; if (x.size() > 1 && x.back() == 's') return x.substr(0, x.size() - 1); return x; };
        for (auto& p : PICK) if (kk == p.k || single(kk) == p.k || (p.k == "coin" && (kk == "money" || kk == "cent"))) {
            if (p.wotl && og()) { err("The original game has no " + p.k); return; }
            done(p.what, false); return;
        }
        std::string eq = q.empty() ? w[1] : w[1] + " " + q; if (kind == "enemy" || kind == "boss") eq = q;
        if (isNumber(eq)) {
            int t = (int)std::floor(atof(eq.c_str())), max = og() ? 84 : 102;
            if (t < 10 || t > max || t == 33 || t == 37 || t == 70) { err("No enemy type " + eq + " in this version (10-" + std::to_string(max) + ")"); return; }
            std::string nm; for (auto& e : EN) if (e.n == t) nm = e.name;
            done(!nm.empty() ? nm + " (" + eq + ")" : eq, true); return;
        }
        std::vector<Named> all = enemyNames(false), b = enemyNames(true);
        if (kind != "enemy" && kind != "boss") all.insert(all.end(), b.begin(), b.end()); else if (kind == "boss") all = b;
        int id = findNamed(all, eq, many); if (id < 0) { err(lookupError("enemy, boss or pickup", eq, many)); return; }
        for (auto& e : EN) if (e.n == id) { done(e.name, true); return; }
    }
    void modCmd(const std::vector<std::string>& w) {
        if (w.size() < 2) { head("Mods (mod <mod> for its options, mod <mod> on|off, mod <mod> <option> <value>):"); std::vector<std::string> l; for (auto& m : MODS) l.push_back(m.id + " " + (m.on ? "on" : "off")); wrapList(l, 64, "   "); return; }
        std::string k = norm(w[1]); ModE* m = nullptr;
        for (auto& x : MODS) if (norm(x.id) == k || norm(x.name) == k) { m = &x; break; }
        if (!m) { std::vector<ModE*> p; for (auto& x : MODS) if (!k.empty() && (norm(x.id).compare(0, k.size(), k) == 0 || norm(x.name).compare(0, k.size(), k) == 0)) p.push_back(&x); m = p.size() == 1 ? p[0] : nullptr; }
        if (!m) { err("No mod \"" + w[1] + "\" (mod: the list)"); return; }
        auto showOpt = [&](const ModE::O& o) {
            std::string n = o.note;
            if (n.compare(0, o.k.size(), o.k) == 0) {
                size_t from = std::min(n.size(), o.k.size() + 3);
                size_t e = n.find_first_of(" :", from); size_t eq = n.find('='); size_t q0 = eq == std::string::npos ? std::string::npos : n.find(' ', eq + 2);
                size_t ee = e == std::string::npos ? n.size() : e, qq = q0 == std::string::npos ? n.size() : q0;
                n = n.substr(std::min(n.size(), std::min(ee, qq) + 1)); if (!n.empty() && n[0] == ' ') n = n.substr(1);
            }
            if (n.size() > 70) n = n.substr(0, 67) + "...";
            say("  " + o.k + " = " + o.v); if (!n.empty()) dim("    " + n);
        };
        if (w.size() == 2) { head(m->name + " (" + m->id + "): " + (m->on ? "on" : "off")); if (m->opts.empty()) dim("No options"); for (auto& o : m->opts) showOpt(o); return; }
        std::string w2 = lower(w[2]);
        if (w.size() == 3 && (w2 == "on" || w2 == "off" || w2 == "enable" || w2 == "disable")) {
            if (m->engine == "genesis") { err("GenesisConsole stays on while you use it"); return; }
            m->on = w2 == "on" || w2 == "enable"; ok(m->name + " " + (m->on ? "on" : "off") + " for this session (not saved)"); return;
        }
        ModE::O* o = nullptr;
        for (auto& x : m->opts) if (lower(x.k) == w2) { o = &x; break; }
        if (!o) { std::vector<ModE::O*> p; for (auto& x : m->opts) if (norm(x.k).compare(0, norm(w2).size(), norm(w2)) == 0) p.push_back(&x); o = p.size() == 1 ? p[0] : nullptr; }
        if (!o) { std::string ks; for (auto& x : m->opts) ks += (ks.empty() ? "" : ", ") + x.k; err(m->name + " has no option \"" + w[2] + "\"" + (ks.empty() ? "" : " (" + ks + ")")); return; }
        if (w.size() == 3) { showOpt(*o); return; }
        std::string v = join(w, 3), lv = lower(v);
        if ((o->v == "0" || o->v == "1") && (lv == "on" || lv == "yes" || lv == "true")) v = "1";
        if ((o->v == "0" || o->v == "1") && (lv == "off" || lv == "no" || lv == "false")) v = "0";
        o->v = v; ok(m->name + ": " + o->k + " = " + v + " for this session (not saved)");
    }

    // ---- Tab and the hint line
    struct Cand { std::string head; std::vector<std::string> list; };
    Cand candidates(const std::string& line) {
        Cand r;
        size_t sp = line.find(' ');
        if (sp == std::string::npos) { std::string k = lower(line); for (auto& c : CMDS) if (c.k.compare(0, k.size(), k) == 0) r.list.push_back(c.k); return r; }
        const Cmd* c0 = findCmd(lower(line.substr(0, sp))); std::string cmd = c0 ? c0->k : lower(line.substr(0, sp));
        std::string rest = line.substr(sp + 1); r.head = line.substr(0, sp + 1);
        std::vector<std::string> pool;
        auto add = [&](const std::vector<Named>& v) { for (auto& n : v) pool.push_back(n.name); };
        if (cmd == "give" || cmd == "remove") add(itemNames());
        else if (cmd == "spawn") {
            size_t sp2 = rest.find(' '); std::string kind = lower(sp2 == std::string::npos ? rest : rest.substr(0, sp2));
            if (sp2 != std::string::npos && (kind == "item" || kind == "trinket" || kind == "card" || kind == "enemy" || kind == "boss")) {
                r.head += rest.substr(0, sp2 + 1); rest = rest.substr(sp2 + 1);
                add(kind == "item" ? itemNames() : kind == "trinket" ? trinketNames() : kind == "card" ? cardNames() : enemyNames(kind == "boss"));
            } else { pool = {"item", "trinket", "card", "pill"}; for (auto& p : PICK) if (!(p.wotl && og())) pool.push_back(p.k); add(enemyNames(false)); add(enemyNames(true)); }
        } else if (cmd == "goto") { for (auto& x : ROOMS) if (!(x.wotl && og())) pool.push_back(x.k); }
        else if (cmd == "help") { for (auto& x : CMDS) pool.push_back(x.k); }
        else if (cmd == "god" || cmd == "doors") pool = {"on", "off"};
        else if (cmd == "charge") pool = {"always", "normal"};
        else if (cmd == "stage") { for (auto& f : FLOORS) if (!(og() && (f.alt || f.n == 11))) pool.push_back(f.k); }
        else if (cmd == "mod") {
            size_t sp2 = rest.find(' ');
            if (sp2 == std::string::npos) { for (auto& m : MODS) pool.push_back(m.id); }
            else {
                std::string q = norm(rest.substr(0, sp2)); ModE* m = nullptr; for (auto& x : MODS) if (norm(x.id) == q || norm(x.name) == q) { m = &x; break; }
                if (m) { r.head += rest.substr(0, sp2 + 1); rest = rest.substr(sp2 + 1); if (rest.find(' ') == std::string::npos) { pool = {"on", "off"}; for (auto& o : m->opts) pool.push_back(o.k); } }
            }
        } else if (cmd == "speed" || cmd == "tears" || cmd == "damage" || cmd == "range" || cmd == "shotspeed") pool = {"reset"};
        std::string k = norm(rest); std::vector<std::string> starts, parts;
        for (auto& n : pool) { std::string nn = norm(n); if (nn.compare(0, k.size(), k) == 0) starts.push_back(n); else if (!k.empty() && nn.find(k) != std::string::npos) parts.push_back(n); }
        for (auto& x : starts) if (std::find(r.list.begin(), r.list.end(), x) == r.list.end()) r.list.push_back(x);
        for (auto& x : parts) if (std::find(r.list.begin(), r.list.end(), x) == r.list.end()) r.list.push_back(x);
        return r;
    }
    std::string hintText(const std::string& line) {
        if (line.empty()) return "help: commands   Tab: complete   Up/Down: earlier commands   Esc: close   (pad: A keyboard, X run, Y complete, B close)";
        auto c = candidates(line).list;
        if (c.empty()) { auto w = words(line); const Cmd* cm = w.empty() ? nullptr : findCmd(lower(w[0])); return cm ? cm->k + " " + cm->use : ""; }
        std::string s; for (size_t i = 0; i < c.size() && s.size() < 110; i++) s += (s.empty() ? "" : "   ") + c[i];
        if (s.size() >= 110 && c.size() > 1) s += "  ...";
        return "Tab: " + s;
    }
    std::string input; std::vector<std::string> hist; int hi = -1; std::string draft;
    struct Compl { std::string head, line; std::vector<std::string> list; size_t i = 0; bool on = false; } compl_;
    void complete() {
        if (compl_.on && input == compl_.line && !compl_.list.empty()) compl_.i = (compl_.i + 1) % compl_.list.size();
        else { Cand c = candidates(input); if (c.list.empty()) return; compl_.on = true; compl_.head = c.head; compl_.list = c.list; compl_.i = 0; }
        std::string v = compl_.head + compl_.list[compl_.i]; if (compl_.list.size() == 1 && compl_.head.empty()) v += " ";
        input = v; compl_.line = v;
    }
    void enter() {
        std::string l = trim(input); input.clear(); hi = -1; compl_.on = false;
        if (!l.empty()) { if (hist.empty() || hist.back() != l) hist.push_back(l); if (hist.size() > 100) hist.erase(hist.begin()); run(l); }
    }
    void intro() {
        out.clear();
        head("GenesisConsole - help: the commands. Nothing is saved while this mod is on.");
        note("Practice run: Isaac on floor 1, with The Gone's and Bumba's mods on (mod to change them). It answers as the game does; what it would do in the game doesn't happen here.");
    }

    // ---- the section
    std::string tab = "console", qCmds, qLk, lk = "item";
    Scroller body, outSc; float headerH = 120;
    void enter(App& a) override { init(a); if (out.empty()) { fresh(); intro(); } tab = "console"; body = Scroller(); }
    App* app = nullptr;
    void tryCmd(const std::string& t) { tab = "console"; input = t; enter(); if (app) app->ui.scrollTo(body, 0); }
    bool back(App& a) override { (void)a; return false; }

    // a ".try" chip (mono 14, a green triangle before it); returns its width
    float tryW(Gfx& g, const std::string& t) { return g.textW(MONO, 14, t) + 7 + 7 + 6 + 9 + 4; }
    bool tryChip(App& a, uint32_t id, float x, float y, const std::string& t) {
        Gfx& g = a.g; Ui& u = a.ui;
        float w = tryW(g, t), h = 14 * 1.2f + 8 + 4;
        Rect r(x, y, w, h); u.item(id, r);
        bool hv = u.hovered(id) || (u.focused(id) && u.in.pad);
        g.save(); if (hv) g.translate(0, -1);
        g.rrect(r, R4(8, 6, 9, 7), hv ? C::white : C::paper3, C::black, 2);
        float tx = r.x + 2 + 7, cy = r.cy();
        char p[120]; snprintf(p, sizeof p, "M%.1f %.1f L%.1f %.1f L%.1f %.1f Z", tx, cy - 5, tx + 7, cy, tx, cy + 5); g.path(p, C::ok);
        g.text(MONO, 14, tx + 7 + 6, cy - 14 * 0.7f, t, C::ink);
        g.restore();
        return u.clicked(id);
    }
    float tries(App& a, const std::string& idBase, float x, float y, float w, const std::vector<std::string>& ts, bool draw = true) {
        Gfx& g = a.g; float cx = x, h = 14 * 1.2f + 12, yy = y;
        for (size_t i = 0; i < ts.size(); i++) {
            float tw = tryW(g, ts[i]);
            if (cx > x && cx + tw > x + w) { cx = x; yy += h + 6; }
            if (draw && tryChip(a, hid(idBase, (int)i), cx, yy, ts[i])) tryCmd(ts[i]);
            cx += tw + 6;
        }
        return yy + h - y;
    }
    // a card with rich text in it (the wiki's), measured or drawn
    float richCard(Gfx& g, float x, float y, float w, const std::string& html, float size, bool draw) {
        static std::map<std::string, std::vector<Block>> cache;
        auto it = cache.find(html); if (it == cache.end()) it = cache.emplace(html, parseHtml(html)).first;
        float h = drawBlocks(g, it->second, x, y, w, size, C::ink, false);
        if (draw) drawBlocks(g, it->second, x, y, w, size, C::ink, true);
        return h;
    }

    void console(App& a, float x, float& y, float w) {
        Gfx& g = a.g; Ui& u = a.ui;
        // the terminal
        float topH = 30, outH = 250, inH = 9 + 34 + 4, hintW = w - 8 - 44;
        std::string hint = hintText(u.editId == hid("gc.in") ? u.editText : input);
        float hintH = std::max(2 * 13.f, para(g, 0, 0, hintW, hint, MONO, 13, C::ink, 1.45f, 0, 0, false)) + 2 + 10;
        float th = 4 + topH + 2 + outH + 2 + inH + hintH + 4;
        Rect t(x, y, w, th);
        g.shadow(t, R4(12, 16, 10, 14), 5, 6, C::black.alpha(0.25f));
        g.rrect(t, R4(12, 16, 10, 14), hex(0x151110));
        g.save(); g.clip(t.inset(4));
        // top bar
        Rect tb(t.x + 4, t.y + 4, t.w - 8, topH);
        g.fill(tb, hex(0x231b17)); g.fill(Rect(tb.x, tb.b(), tb.w, 2), C::black);
        float cx = tb.x + 12;
        for (int i = 0; i < 3; i++) { g.ellipse(cx + 5, tb.cy(), 5, 5, hex(0x5b4a3e)); cx += 17; }
        g.text(MONO, 12, cx, tb.cy() - 12 * 0.7f, "practice console", hex(0xa59b8d)); cx += g.textW(MONO, 12, "practice console") + 7 + 10;
        static const std::vector<std::string> gk = {"og", "wotl", "eternal"}, gn = {"Original", "Wrath of the Lamb", "Eternal Edition"};
        int gi = (int)(std::find(gk.begin(), gk.end(), GAME) - gk.begin());
        Rect sr(cx, tb.cy() - 10, g.textW(MONO, 12, "Wrath of the Lamb") + 30, 20);
        uint32_t sid = hid("gc.game"); u.item(sid, sr);
        g.rrect(sr, R4(4), hex(0x2e2420), u.hovered(sid) ? hex(0x8a8073) : hex(0x4a3b32), 1);
        g.text(MONO, 12, sr.x + 6, sr.cy() - 12 * 0.7f, gn[gi], hex(0xe8e0d2));
        { float ax = sr.r() - 10, ay = sr.cy() - 1; char p[120]; snprintf(p, sizeof p, "M%.1f %.1f L%.1f %.1f L%.1f %.1f", ax - 4, ay - 2, ax, ay + 2, ax + 4, ay - 2); g.path(p, C::none, hex(0xe8e0d2), 1.5f); }
        if (u.clicked(sid)) a.openList(sid, gn, gi, u.screen(sr));
        int r = a.listResult(sid);
        if (r >= 0 && r != gi) { GAME = gk[r]; fresh(); intro(); note("Game: " + gn[r] + ". A new practice run."); }
        g.text(MONO_B, 12, tb.r() - 12, tb.cy() - 12 * 0.7f, "GENESIS - NOT SAVED", hex(0xff8a7a), 2);
        // the log
        Rect ov(t.x + 4, tb.b() + 2, t.w - 8, outH);
        float lw = ov.w - 28;
        // (heights: wrapped lines)
        std::vector<float> lh(out.size()); float total = 10;
        for (size_t i = 0; i < out.size(); i++) {
            Line& L = out[i];
            if (L.hw != lw) {   // (wrapped once per width)
                Font f = L.cls == "note" ? HAND : L.cls == "head" ? MONO_B : MONO;
                L.ls = g.wrap(f, 15, L.text, lw);
                L.h = (float)g.wrap(f, 15, L.text + std::string(L.copy ? 6 : 0, ' '), lw).size() * 15 * 1.45f;
                L.hw = lw;
            }
            lh[i] = L.h + (i > 0 && L.cls == "echo" ? 8 : 0);
            total += lh[i];
        }
        total += 10;
        if (toBottom) { outSc.pos = std::max(0.f, total - outH); outSc.target = -1; outSc.vel = 0; toBottom = false; }
        u.beginScroll(outSc, ov);
        float ly = ov.y + 10;
        for (size_t i = 0; i < out.size(); i++) {
            const Line& l = out[i];
            float yy = ly + (i > 0 && l.cls == "echo" ? 8 : 0);
            if (g.visible(Rect(ov.x, yy, ov.w, lh[i]))) {
                Font f = l.cls == "note" ? HAND : l.cls == "head" ? MONO_B : MONO;
                Col c = l.cls == "echo" ? hex(0xf0c674) : l.cls == "ok" ? hex(0x8fe08f) : l.cls == "err" ? hex(0xff7b6b) : l.cls == "dim" ? hex(0x9a948a) : l.cls == "head" ? hex(0xf4f0e8) : l.cls == "note" ? hex(0x8a8073) : hex(0xe8e2d6);
                const auto& ls = l.ls;
                for (size_t k = 0; k < ls.size(); k++) g.text(f, 15, ov.x + 14, yy + k * 15 * 1.45f + (1.45f - 1.4f) * 15 / 2, ls[k], c);
                if (l.copy) {
                    float lx = ov.x + 14 + g.textW(f, 15, ls.back()) + 8, cw = g.textW(MONO, 11, "copy") + 12;
                    Rect cr(lx, yy + (ls.size() - 1) * 15 * 1.45f + 4, cw, 15);
                    uint32_t cid = hid("gc.cpy", (int)i); u.item(cid, cr);
                    g.rrect(cr, R4(4), C::none, u.hovered(cid) ? hex(0x8a8073) : hex(0x4a3b32), 1);
                    g.text(MONO, 11, cr.x + 6, cr.cy() - 11 * 0.7f, "copy", u.hovered(cid) ? C::white : hex(0xa59b8d));
                    if (u.clicked(cid)) copy(a, l.text.substr(2));
                }
            }
            ly += lh[i];
        }
        u.endScroll(outSc, total);
        // the line
        float iy = ov.b();
        g.line(t.x + 4, iy + 1, t.r() - 4, iy + 1, hex(0x3a2e27), 2, false, 6, 4);
        float rowY = iy + 2 + 9, rowH = 34;
        g.text(MONO_B, 16, t.x + 4 + 12, rowY + rowH / 2 - 16 * 0.7f, ">", hex(0xf0cf74));
        float bw1 = g.textW(MONO_B, 13, "Tab") + 18 + 4, bw2 = g.textW(MONO_B, 13, "Enter") + 18 + 4, bh = 13 * 1.2f + 10 + 4;
        float fx = t.x + 4 + 12 + g.textW(MONO_B, 16, ">") + 8, fw = t.r() - 4 - 12 - bw2 - 8 - bw1 - 8 - fx;
        Rect fr(fx, rowY, fw, rowH);
        uint32_t fid = hid("gc.in");
        u.stayId = fid;
        bool editing = u.editId == fid;
        // (keys the line's owner answers: Tab, Up / Down, Ctrl+U)
        if (editing) {
            for (int k : u.in.keys) {
                if (k == EK_TAB) { input = u.editText; complete(); u.editText = input; u.caret = input.size(); }
                else if (k == EK_UP || k == EK_DOWN) {
                    if (hist.empty()) continue;
                    if (hi < 0) { if (k == EK_DOWN) continue; draft = u.editText; hi = (int)hist.size() - 1; }
                    else if (k == EK_UP) hi = std::max(0, hi - 1);
                    else if (++hi >= (int)hist.size()) { hi = -1; u.editText = draft; u.caret = draft.size(); compl_.on = false; continue; }
                    u.editText = hist[hi]; u.caret = u.editText.size(); compl_.on = false;
                } else if (k == EK_CLEAR) { u.editText.clear(); u.caret = 0; compl_.on = false; }
            }
        }
        std::string before = input;
        u.editField(fid, input, fr, 200, false, "Command");
        if (input != before && !(u.submitted == fid)) compl_.on = false;
        bool run1 = u.submitted == fid;
        editing = u.editId == fid;
        const std::string& shown = editing ? u.editText : input;
        g.save(); g.clip(fr);
        if (shown.empty() && !editing) g.text(MONO, 16, fr.x, fr.cy() - 16 * 0.7f, "help", hex(0x6b6159));
        else g.text(MONO, 16, fr.x, fr.cy() - 16 * 0.7f, shown, C::white);
        if (editing && std::fmod(u.in.now - u.caretT, 1.0) < 0.55) g.fill(Rect(fr.x + g.textW(MONO, 16, shown.substr(0, u.caret)), fr.y + 7, 2, fr.h - 14), hex(0x9be07f));
        g.restore();
        auto termBtn = [&](const char* id, float bx, float bwid, const char* lab) {
            Rect br(bx, rowY + rowH / 2 - bh / 2, bwid, bh); uint32_t bid = hid(id); u.item(bid, br);
            g.rrect(br, R4(6), u.hovered(bid) ? hex(0x3d3029) : hex(0x2e2420), hex(0x4a3b32), 2);
            g.text(MONO_B, 13, br.cx(), br.cy() - 13 * 0.7f, lab, hex(0xe8e0d2), 1);
            return u.clicked(bid);
        };
        if (termBtn("gc.tab", fr.r() + 8, bw1, "Tab")) { if (editing) input = u.editText; complete(); if (editing) { u.editText = input; u.caret = input.size(); } }
        if (termBtn("gc.run", fr.r() + 8 + bw1 + 8, bw2, "Enter")) { if (editing) input = u.editText; run1 = true; }
        if (run1) { if (editing) input = u.editText; enter(); if (u.editId == fid) { u.editText.clear(); u.caret = 0; } }
        para(g, t.x + 4 + 32, rowY + rowH + 4 + 2, hintW, hint, MONO, 13, hex(0x8a8073), 1.45f);
        g.restore();
        g.rrect(t, R4(12, 16, 10, 14), C::none, C::black, 4);
        y += th;
        y += 12;
        y += tries(a, "gc.try", x, y, w, {"help", "give brimstone", "items", "spawn 3 pennies", "spawn monstro", "kill", "god", "goto devil", "stage cathedral", "damage 50", "stats", "find heart", "mod staton off"});
        y += 6;
        // Open it: three cards
        y += secHead(g, x, y, w, "Open it", "during a run \xC2\xB7 the game pauses", false);
        const J& how = data()["html"]["genesis.how"];
        bool one = g.W <= 760; int cols = one ? 1 : 3; float gap = 14, cw = (w - (cols - 1) * gap) / cols;
        float rh = 0;
        std::vector<float> hs;
        for (size_t i = 0; i < how.size(); i++) { float h = 3 + 14 + 44 + 6 + 18 * 1.4f + 6 + richCard(g, 0, 0, cw - 34, how[i]["body"].str(), 15, false) + 14 + 3; hs.push_back(h); }
        for (size_t i = 0; i < how.size(); i++) {
            if (i % cols == 0) { rh = 0; for (size_t j = i; j < std::min(how.size(), i + cols); j++) rh = std::max(rh, hs[j]); }
            Rect c(x + (i % cols) * (cw + gap), y, cw, rh);
            card(g, c);
            g.iconNamed(how[i]["icon"].str(), Rect(c.cx() - 32, c.y + 17, 64, 44));
            g.text(HAND_B, 18, c.cx(), c.y + 17 + 44 + 6, how[i]["title"].str(), C::ink, 1);
            richCard(g, c.x + 17, c.y + 17 + 44 + 6 + 18 * 1.4f + 6, cw - 34, how[i]["body"].str(), 15, true);
            if (i % cols == cols - 1 || i + 1 == how.size()) y += rh + (i + 1 < how.size() ? gap : 0);
        }
        y += 12;
        // the tip
        std::string tip = data()["html"]["genesis.tip"].str();
        float tph = drawRich(g, tip, 0, 0, w - 6 - 28, 16, C::ink, false) + 20;
        g.rrect(Rect(x, y, w, tph), R4(0, 8, 8, 0), Col(61 / 255.f, 107 / 255.f, 58 / 255.f, 0.1f));
        g.fill(Rect(x, y, 6, tph), C::ok);
        drawRich(g, tip, x + 6 + 14, y + 10, w - 6 - 28, 16, C::ink);
        y += tph + 12;
    }
    void copy(App& a, const std::string& t) {
        if (a.env.platform == "switch") { tryCmd(t); return; }   // (no clipboard there: tried in the console instead)
        if (a.ui.plat.setClipboard) a.ui.plat.setClipboard(t);
        a.toast(1, "Copied <code>" + sh(t) + "</code>", 2.2);
    }

    void commands(App& a, float x, float& y, float w) {
        Gfx& g = a.g; Ui& u = a.ui;
        std::string q = lower(trim(qCmds));
        // .filterbar
        float fw = std::min(300.f, w);
        uint32_t fid = hid("gc.q");
        field(u, fid, Rect(x, y, fw, 34), qCmds, 40, false, "Filter commands", MONO, 15);
        if (qCmds.empty() && u.editId != fid) g.text(MONO, 15, x + 9, y + 17 - 15 * 0.7f, "spawn, hp, god...", hex(0x9e9586));
        int n = 0;
        const J& G = data()["genesis"]["GROUPS"]; const J& EX = data()["genesis"]["EX"];
        std::vector<std::vector<const Cmd*>> per(G.size());
        for (size_t gi = 0; gi < G.size(); gi++) {
            const J& ks = G[gi][3];
            for (size_t k = 0; k < ks.size(); k++) { const Cmd* c = findCmd(ks[k].str()); if (!c) continue;
                std::string hay = lower(c->k + " " + c->use + " " + join(c->al, 0) + " " + c->d);
                if (q.empty() || hay.find(q) != std::string::npos) per[gi].push_back(c); }
            n += (int)per[gi].size();
        }
        std::string badge = std::to_string(n) + " of " + std::to_string(CMDS.size());
        g.text(HAND, 15, x + fw + 8, y + 17 - 15 * 0.7f, badge, C::inkSoft);
        y += 34 + 10;
        y += drawRich(g, data()["html"]["genesis.cmdnote"].str(), x, y, w, 14, C::inkSoft) + 4;
        bool first = true;
        for (size_t gi = 0; gi < G.size(); gi++) {
            if (per[gi].empty()) continue;
            y += secHead(g, x, y, w, G[gi][2].str(), "", first, G[gi][1].str()); first = false;
            const float gap = 12; int cols = std::max(1, (int)((w + gap) / (300 + gap))); float cw = (w - (cols - 1) * gap) / cols;
            std::vector<float> hs;
            auto cardH = [&](const Cmd* c, float cw2, bool draw, float cx, float cy) {
                float iw = cw2 - 6 - 28, yy = cy + 3 + 12;
                yy += para(g, cx + 17, yy, iw, c->k + (c->use.empty() ? "" : " " + c->use), MONO_B, 15, C::black, 1.3f, 0, 0, draw);
                yy += 2 + para(g, cx + 17, yy, iw, join(c->al, 0, ", "), MONO, 12, C::inkSoft, 1.4f, 0, 0, draw) + 6;
                yy += para(g, cx + 17, yy, iw, c->d, HAND, 15, C::ink, 1.4f, 0, 0, draw);
                if (!c->run) yy += para(g, cx + 17, yy, iw, "Also outside a run.", HAND, 14, C::inkSoft, 1.4f, 0, 0, draw) + 6;
                std::vector<std::string> ex; const J& e = EX[c->k]; for (size_t i = 0; i < e.size(); i++) ex.push_back(e[i].str());
                if (!ex.empty()) yy += 8 + tries(a, "gc.ex." + c->k, cx + 17, yy + 8, iw, ex, draw);
                return yy + 12 + 3 - cy;
            };
            for (auto* c : per[gi]) hs.push_back(cardH(c, cw, false, 0, 0));
            for (size_t i = 0; i < per[gi].size(); i += cols) {
                float rh = 0; for (size_t j = i; j < std::min(per[gi].size(), i + cols); j++) rh = std::max(rh, hs[j]);
                for (size_t j = i; j < std::min(per[gi].size(), i + cols); j++) {
                    Rect c(x + (j - i) * (cw + gap), y, cw, rh);
                    if (g.visible(c)) { card(g, c); cardH(per[gi][j], cw, true, c.x, c.y); }
                }
                y += rh + gap;
            }
            y -= gap;
        }
        if (!n) { g.text(HAND, 16, x, y + 8, "No command matches.", C::inkSoft); y += 30; }
    }

    struct LkE { int n; bool hasN; std::string name, cmd, tag; bool boss; };
    std::vector<LkE> lkList(const std::string& k) {
        std::vector<LkE> v;
        if (k == "item") for (auto& i : ITEMS) v.push_back({i.id, true, i.id < (int)GN.size() && !GN[i.id].empty() ? GN[i.id] : i.name, "", i.mod == 1 ? "The Gone's mod" : i.mod == 2 ? "Bumba's mod" : i.id > 132 ? "WotL+" : "", false});
        else if (k == "enemy") for (auto& e : EN) v.push_back({e.n, true, e.name, "", e.wotl ? "WotL+" : "", e.boss});
        else if (k == "pickup") for (auto& p : PICK) v.push_back({0, false, p.what, p.k, p.wotl ? "WotL+" : "", false});
        else if (k == "trinket") for (size_t i = 0; i < TRK.size(); i++) v.push_back({(int)i + 1, true, TRK[i], "", i == 33 ? "Eternal Edition" : "WotL+", false});
        else { for (size_t i = 0; i < TAROT.size(); i++) v.push_back({7 + (int)i, true, TAROT[i], "", "", false}); for (size_t i = 0; i < PLAY.size(); i++) v.push_back({70 + (int)i, true, PLAY[i], "", "WotL+", false}); v.push_back({120, true, "Negative Isaac", "", "The Gone's mod", false}); }
        return v;
    }
    std::string cmdFor(const LkE& x) {
        std::string k = norm(x.name);
        return lk == "item" ? "give " + std::to_string(x.n) : lk == "enemy" ? "spawn " + k : lk == "pickup" ? "spawn " + x.cmd : lk == "trinket" ? "spawn trinket " + k : "spawn card " + k;
    }
    void lookup(App& a, float x, float& y, float w) {
        Gfx& g = a.g; Ui& u = a.ui;
        float fw = std::min(300.f, w); uint32_t fid = hid("gc.lkq");
        field(u, fid, Rect(x, y, fw, 34), qLk, 40, false, "Search", MONO, 15);
        if (qLk.empty() && u.editId != fid) g.text(MONO, 15, x + 9, y + 17 - 15 * 0.7f, "name or number", hex(0x9e9586));
        std::string q = norm(qLk);
        auto list = lkList(lk);
        std::vector<LkE> rows; for (auto& e : list) if (q.empty() || norm(e.name).find(q) != std::string::npos || (!e.cmd.empty() && e.cmd.find(q) != std::string::npos) || (e.hasN && std::to_string(e.n) == q)) rows.push_back(e);
        g.text(HAND, 15, x + fw + 8, y + 17 - 15 * 0.7f, q.empty() ? std::to_string(list.size()) : std::to_string(rows.size()) + " of " + std::to_string(list.size()), C::inkSoft);
        y += 34 + 10;
        std::vector<std::pair<std::string, std::string>> tabs = {{"item", "Items"}, {"enemy", "Enemies"}, {"pickup", "Pickups"}, {"trinket", "Trinkets"}, {"card", "Cards"}};
        std::vector<std::string> counts; for (auto& t : tabs) counts.push_back(std::to_string(lkList(t.first).size()));
        y += tabRow(u, "gc.lk.", x, y, w, tabs, counts, lk) + 12;
        const float gap = 6; int cols = std::max(1, (int)((w + gap) / (165 + gap))); float cw = (w - (cols - 1) * gap) / cols;
        float nW = 12 * 0.6f * 2.2f * 1.5f;
        auto entryH = [&](const LkE& e) {
            std::string t = (e.cmd.empty() ? "" : e.cmd + " ") + e.name;
            float tw = cw - 4 - 16 - (e.hasN ? nW + 6 : 0);
            float extra = (e.boss ? g.textW(MONO, 11, "boss") + 14 : 0) + (e.tag.empty() ? 0 : g.textW(MONO, 11, e.tag) + 14);
            return std::max(15 * 1.4f, para(g, 0, 0, tw, t + std::string((size_t)(extra / 6), ' '), HAND, 15, C::ink, 1.4f, 0, 0, false)) + 10 + 4;
        };
        for (size_t i = 0; i < rows.size(); i += cols) {
            float rh = 0; for (size_t j = i; j < std::min(rows.size(), i + cols); j++) rh = std::max(rh, entryH(rows[j]));
            for (size_t j = i; j < std::min(rows.size(), i + cols); j++) {
                const LkE& e = rows[j];
                Rect r(x + (j - i) * (cw + gap), y, cw, rh);
                uint32_t id = hid("gc.en." + lk, (int)(e.hasN ? e.n : 1000 + (int)j));
                u.item(id, r);
                if (!g.visible(r)) continue;
                bool hv = u.hovered(id) || (u.focused(id) && u.in.pad);
                g.save(); if (hv) g.translate(0, -1);
                g.rrect(r, R4(8, 6, 9, 7), C::paper3, hv ? C::black : hex(0xb9b0a2), 2);
                float tx = r.x + 2 + 8;
                if (e.hasN) { g.text(MONO, 12, tx, r.cy() - 12 * 0.7f, std::to_string(e.n), C::inkSoft); tx += nW + 6; }
                float tw = r.r() - 2 - 8 - tx;
                std::string t = (e.cmd.empty() ? "" : e.cmd + " ") + e.name;
                auto ls = g.wrap(HAND, 15, t, tw);
                float ty = r.cy() - ls.size() * 15 * 1.4f / 2;
                for (size_t k = 0; k < ls.size(); k++) g.text(HAND, 15, tx, ty + k * 15 * 1.4f, ls[k], C::ink);
                float px = tx + g.textW(HAND, 15, ls.back()) + 5, py = ty + (ls.size() - 1) * 15 * 1.4f + 3;
                auto tag = [&](const std::string& s, Col bg, Col fg) { float tw2 = g.textW(MONO, 11, s) + 10; if (px + tw2 > r.r() - 4) { px = tx; py += 15 * 1.2f; } g.rrect(Rect(px, py, tw2, 15), R4(4), bg); g.text(MONO, 11, px + 5, py + 7.5f - 11 * 0.7f, s, fg); px += tw2 + 4; };
                if (e.boss) tag("boss", C::blood, C::white);
                if (!e.tag.empty()) tag(e.tag, hex(0xd3cbbd), C::ink);
                g.restore();
                if (u.clicked(id)) copy(a, cmdFor(e));
            }
            y += rh + gap;
        }
        if (rows.empty()) { g.text(HAND, 16, x, y + 4, "Nothing matches.", C::inkSoft); y += 30; }
        y += 12;
        std::string nt = a.env.platform == "switch" ? "Tap one to try its command in the console." : stripTags(data()["html"]["genesis.lknote"].str());
        g.text(HAND, 14, x, y, nt, C::inkSoft); y += 14 * 1.4f;
    }
    void world(App& a, float x, float& y, float w) {
        Gfx& g = a.g; Ui& u = a.ui;
        y += secHead(g, x, y, w, "goto <room>", "this floor", true);
        const float gap = 10; int cols = std::max(1, (int)((w + gap) / (150 + gap))); float cw = (w - (cols - 1) * gap) / cols;
        float rh = 0;
        for (auto& r : ROOMS) rh = std::max(rh, 3 + 12 + 42 + 4 + 14 * 1.3f + 4 + para(g, 0, 0, cw - 22, r.what + (r.wotl ? "  WotL+ " : ""), HAND, 14, C::ink, 1.4f, 1, 0, false) + 10 + 3);
        for (size_t i = 0; i < ROOMS.size(); i++) {
            const Room& rm = ROOMS[i];
            Rect r(x + (i % cols) * (cw + gap), y + (i / cols) * (rh + gap), cw, rh);
            uint32_t id = hid("gc.rm", (int)i); u.item(id, r);
            bool hv = u.hovered(id) || (u.focused(id) && u.in.pad);
            float t = ease(u, id, hv ? 1.f : 0.f, 14);
            g.save(); g.translate(0, -3 * t); g.rotate(-1 * t, r.cx(), r.cy());
            g.rrect(r, R4(8, 12, 9, 13), t > 0.5f ? C::white : C::paper2, C::black, 3);
            g.iconNamed("door", Rect(r.cx() - 21, r.y + 15, 42, 42));
            g.text(MONO_B, 14, r.cx(), r.y + 15 + 42 + 4, rm.k, C::black, 1);
            para(g, r.x + 11, r.y + 15 + 42 + 4 + 14 * 1.3f + 4, cw - 22, rm.what + (rm.wotl ? " (WotL+)" : ""), HAND, 14, C::ink, 1.4f, 1);
            g.restore();
            if (u.clicked(id)) tryCmd("goto " + rm.k);
        }
        y += ((ROOMS.size() + cols - 1) / cols) * (rh + gap) - gap + 10;
        const J& notes = data()["html"]["genesis.world"];
        y += drawRich(g, notes[(size_t)0].str(), x, y, w, 14, C::inkSoft) + 4;
        y += secHead(g, x, y, w, "stage <floor>", "", false);
        struct F { int n; std::vector<std::string> names; };
        std::vector<F> fl = {{1, {"Basement", "Cellar"}}, {3, {"Caves", "Catacombs"}}, {5, {"Depths", "Necropolis"}}, {7, {"Womb", "Utero"}}, {9, {"Sheol", "Cathedral"}}, {11, {"The Chest"}}};
        float dw = std::min(620.f, w);
        for (size_t i = 0; i < fl.size(); i++) {
            const F& f = fl[i];
            std::vector<std::string> ts;
            if (f.n == 11) ts = {"stage 11", "stage chest"};
            else { ts.push_back("stage " + std::to_string(f.n)); for (auto& nm : f.names) ts.push_back("stage " + lower(nm)); if (f.n < 9) ts.push_back("stage " + lower(f.names[0]) + " 2"); }
            float iw = dw - 6 - 24 - 56 - 12;
            float h = std::max(50.f, 18 * 1.4f + 6 + tries(a, "gc.fl" + std::to_string(f.n), 0, 0, iw, ts, false)) + 20 + 6;
            Rect c(x, y, dw, h);
            if (i > 0) g.line(x + 39 + 2, y - 33, x + 39 + 2, y - 3, C::black, 4, false, 8, 6);
            card(g, c);
            float cx = c.x + 3 + 12, cy = c.cy();
            g.ellipse(cx + 25, cy, 25, 25, C::black);
            g.text(HAND_B, 18, cx + 25, cy - 18 * 0.7f, f.n < 9 ? std::to_string(f.n) + "\xC2\xB7" + std::to_string(f.n + 1) : std::to_string(f.n), C::paper, 1);
            float tx = cx + 56 + 12, ty = c.y + 3 + 10;
            std::string h4 = f.names[0] + (f.names.size() > 1 ? " / " + f.names[1] : "");
            g.text(HAND_B, 18, tx, ty, h4, C::ink);
            if (f.n == 11) { float tw = g.textW(MONO, 11, "WotL+") + 10; g.rrect(Rect(tx + g.textW(HAND_B, 18, h4) + 6, ty + 6, tw, 15), R4(4), hex(0xd3cbbd)); g.text(MONO, 11, tx + g.textW(HAND_B, 18, h4) + 11, ty + 6 + 7.5f - 11 * 0.7f, "WotL+", C::ink); }
            tries(a, "gc.fl" + std::to_string(f.n), tx, ty + 18 * 1.4f + 6, iw, ts, true);
            y += h + (i + 1 < fl.size() ? 30 : 0);
        }
        y += 12;
        y += drawRich(g, notes[1].str(), x, y, w, 14, C::inkSoft);
        (void)u;
    }
    void settings(App& a, float x, float& y, float w) {
        Gfx& g = a.g;
        y += secHead(g, x, y, w, "Fixed stats", "", true);
        y += drawRich(g, data()["html"]["genesis.fixed"].str(), x, y, w, 16, C::ink) + 4;
        y += tries(a, "gc.reset", x, y, w, {"damage reset"}) + 12;
        const J& fc = data()["html"]["genesis.fixedcards"];
        bool one = g.W <= 760; int cols = one ? 1 : 3; float gap = 14, cw = (w - (cols - 1) * gap) / cols;
        std::vector<float> hs;
        for (size_t i = 0; i < fc.size(); i++) hs.push_back(3 + 14 + 16 * 1.4f + 4 + drawRich(g, fc[i]["body"].str(), 0, 0, cw - 34, 14, C::ink, false) + 14 + 3);
        for (size_t i = 0; i < fc.size(); i += cols) {
            float rh = 0; for (size_t j = i; j < std::min(fc.size(), i + cols); j++) rh = std::max(rh, hs[j]);
            for (size_t j = i; j < std::min(fc.size(), i + cols); j++) {
                Rect c(x + (j - i) * (cw + gap), y, cw, rh); card(g, c);
                g.text(HAND_B, 16, c.x + 17, c.y + 17, decodeEntities(fc[j]["title"].str()), C::ink);
                drawRich(g, fc[j]["body"].str(), c.x + 17, c.y + 17 + 16 * 1.4f + 4, cw - 34, 14, C::ink);
            }
            y += rh + gap;
        }
        y -= gap;
        y += secHead(g, x, y, w, "Options", "in Mods", false);
        const J& OP = data()["genesis"]["OPTS"];
        int c2 = one ? 1 : 2; float g2 = 18, cw2 = (w - (c2 - 1) * g2) / c2;
        for (size_t i = 0; i < OP.size(); i += c2) {
            float rh = 0;
            for (size_t j = i; j < std::min(OP.size(), i + c2); j++) rh = std::max(rh, 3 + 14 + 16 * 1.4f + 4 + drawRich(g, OP[j][2].str(), 0, 0, cw2 - 34, 14, C::ink, false) + 14 + 3);
            for (size_t j = i; j < std::min(OP.size(), i + c2); j++) {
                Rect c(x + (j - i) * (cw2 + g2), y, cw2, rh); card(g, c);
                float kx = c.x + 17;
                g.rrect(Rect(kx - 2, c.y + 17 + 2, g.textW(MONO_B, 14, OP[j][(size_t)0].str()) + 8, 14 * 1.3f + 2), R4(3), C::black.alpha(0.07f));
                g.text(MONO_B, 14, kx + 2, c.y + 17 + 3, OP[j][(size_t)0].str(), C::ink);
                g.text(HAND, 14, kx + g.textW(MONO_B, 14, OP[j][(size_t)0].str()) + 14, c.y + 17 + 2, "default " + OP[j][1].str(), C::inkSoft);
                drawRich(g, OP[j][2].str(), c.x + 17, c.y + 17 + 16 * 1.4f + 4, cw2 - 34, 14, C::ink);
            }
            y += rh + g2;
        }
        y -= g2;
        y += secHead(g, x, y, w, "Good to know", "", false);
        y += richCard(g, x, y, w, "<ul>" + data()["html"]["genesis.know"].str() + "</ul>", 14, true);
    }

    void frame(App& a) override {
        app = &a; init(a);
        Gfx& g = a.g; Ui& u = a.ui;
        g.fill(Rect(0, 0, g.W, g.H), C::paper);
        std::vector<std::pair<std::string, std::string>> tabs = {{"console", "Console"}, {"commands", "Commands"}, {"lookup", "Lookup"}, {"world", "Rooms & floors"}, {"settings", "Settings"}};
        std::string before = tab;
        float top = headerH;
        Rect view(0, top, g.W, g.H - top);
        u.beginScroll(body, view);
        Rect wr = a.wrap(top + 18, 0);
        float y = wr.y;
        // .notsaved
        {
            std::string t = data()["html"]["genesis.notsaved"].str();
            float sw = g.textW(HAND_B, 13, "NOT SAVED") + 14 + 6;
            float th = para(g, 0, 0, wr.w - 24 - sw - 12, t, HAND, 15, C::ink, 1.4f, 0, 0, false);
            float h = std::max(th, 13.f + 9 + 6) + 16 + 4;
            Rect r(wr.x, y, wr.w, h);
            g.rrect(r, R4(10, 7, 11, 8), Col(140 / 255.f, 42 / 255.f, 42 / 255.f, 0.09f), C::blood, 2, 6, 4);
            Rect st(r.x + 2 + 12, r.cy() - (13 + 9 + 6) / 2, sw, 13 + 9 + 6);
            g.save(); g.rotate(-5, st.cx(), st.cy()); g.rrect(st, R4(8, 5, 9, 6), C::none, C::blood, 3); g.text(HAND_B, 13, st.x + 3 + 7, st.y + 3 + 5 - 13 * 0.2f, "NOT SAVED", C::blood); g.restore();
            para(g, st.r() + 12, r.cy() - th / 2, wr.w - 24 - sw - 12, t, HAND, 15, hex(0x5a1a1a));
            y += h + 16;
        }
        if (tab == "console") console(a, wr.x, y, wr.w);
        else if (tab == "commands") commands(a, wr.x, y, wr.w);
        else if (tab == "lookup") lookup(a, wr.x, y, wr.w);
        else if (tab == "world") world(a, wr.x, y, wr.w);
        else settings(a, wr.x, y, wr.w);
        y += 70;
        u.endScroll(body, y - top);
        int clicked = -1;
        std::vector<App::Act> acts = {{"Turn it on", B_GHOST}};
        float hh = a.header("genesis", "GenesisConsole", "book", "", acts, clicked, &tabs, nullptr, &tab);
        if (std::fabs(hh - headerH) > 0.5f) { headerH = hh; u.anim(); }
        if (tab != before) u.scrollTo(body, 0);
        if (clicked == 0) a.go("mods", "genesis");
        if (u.topLayer == 0 && u.editId == 0) {
            int dir = u.takeNav(N_TABL) ? -1 : u.takeNav(N_TABR) ? 1 : 0;
            if (dir) { int k = 0; for (size_t j = 0; j < tabs.size(); j++) if (tabs[j].first == tab) k = (int)j; tab = tabs[(k + dir + tabs.size()) % tabs.size()].first; u.scrollTo(body, 0); }
        }
    }
};

}  // namespace

Section* makeGenesis() { return new Genesis(); }

}  // namespace atlas
