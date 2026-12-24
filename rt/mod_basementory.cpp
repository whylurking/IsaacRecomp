// Basementory (mods/Basementory.mod): a history of your runs, kept in saves/basementory.txt and shown by
// tools/atlas.html#runs.
//
// Each run that ends (it reaches an ending, dies, or is left: the main menu, R held, a new run) adds one line: when it
// started, the game, the character, how it ended (win: an ending reached; death; quit) and where (its furthest
// ending, the last floor), how long it was played (game time, as BaseTime counts it: only while you can move), the
// items it had, its trinket, coins, the seed (Flash Seed), and what was special about it: one of the game's
// challenges, a Challenge Lab challenge (its name and goal), the Daily Run (its day and theme), a chosen seed, hard
// mode (Eternal Edition), GenesisConsole on (cheats), a run Continuum brought back. A run Continuum leaves to be
// resumed later isn't over: it goes into Continuum's save and goes on when it comes back.
//
// How many runs are kept is the option max_runs (mods.txt): a number N keeps the newest N (when a new run comes past
// N, the oldest goes); -1, the default (or anything under 1), keeps them all. The file is JSON Lines: its first line
// {"basementory":1,"max":N} repeats that number (-1: no limit) for the tool, one run per line after it. The tool reads
// it, and can make it again emptied.
// (Like the other mods' records, nothing here changes the game: it only reads the game's own state.)
#include "mods.h"
#include "core.h"
#include "display.h"
#include "platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace fl {
bool recompInGameplay(bool* inGame);
bool clabRunActive();   // mod_challengelab.cpp
bool clabDaily();
std::string clabName();
int clabGoal();
int clabCharacter();
bool clabFinished();
bool goneRunActive();   // mod_thegone.cpp
bool bumbaRunActive();
uint32_t continuumResumes();   // mod_continuum.cpp

namespace {
Value V(const Value& o, const char* k) { return o.isObj() ? getMemK(o, intern(k)) : VUNDEF; }
double num(const Value& v, double def = 0) { double d = toNum(v); return std::isfinite(d) ? d : def; }
Value root() { return Value((Object*)vm.root); }
std::string game() { return g_game ? g_game->tag : "wotl"; }

int s_maxRuns = -1;   // the option max_runs (-1: no limit)
const char* kCharName[] = {"Isaac", "Magdalene", "Cain", "Judas", "???", "Eve", "Samson", "The Gone", "Bumba"};
const char* kEndingName[] = {"", "Mom", "Mom's Heart", "Isaac", "Satan", "The Chest"};
const int kEndingRank[] = {0, 1, 2, 3, 3, 4};
const char* kGoalName[] = {"Mom", "Mom's Heart", "Isaac", "Satan", "The Chest"};

struct RunRec {
    std::string started, seed, clab, daily, trinket;
    int character = 0, chala = 0, clabGoal = -1, ending = 0, chaps = 1, coins = 0;
    bool alt = false, hard = false, chosenSeed = false, genesis = false, continued = false, dead = false, goalDone = false;
    long ticks = 0;
    std::vector<int> items;
};
RunRec s_r;
bool s_running = false;
uint32_t s_serial = 0, s_resumesSeen = 0;

std::string nowText() {
    time_t t = time(nullptr); struct tm lt;
#ifdef _WIN32
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    char b[32]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", &lt);
    return b;
}
std::string esc(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}
std::string path() { return g_modsSaveDir + "basementory.txt"; }

// ---- the file: the runs' lines (its header is written again from the option)
void readFile(std::vector<std::string>& lines) {
    lines.clear();
    FILE* f = platformFopen(path(), "rb"); if (!f) return;
    std::string all; char b[8192]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) all.append(b, n);
    fclose(f);
    size_t p = 0;
    while (p < all.size()) {
        size_t e = all.find('\n', p); if (e == std::string::npos) e = all.size();
        std::string l = all.substr(p, e - p); p = e + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.empty()) continue;
        if (l.find("\"basementory\"") != std::string::npos) continue;
        if (l[0] == '{') lines.push_back(l);
    }
}
void append(const std::string& line) {
    std::vector<std::string> lines;
    readFile(lines);
    lines.push_back(line);
    int max = s_maxRuns;
    if (max >= 1 && (int)lines.size() > max) lines.erase(lines.begin(), lines.end() - max);   // (the oldest go)
    std::string out = "{\"basementory\":1,\"max\":" + std::to_string(max >= 1 ? max : -1) + "}\n";
    for (auto& l : lines) out += l + "\n";
    std::string tmp = path() + ".tmp";
    FILE* f = platformFopen(tmp, "wb"); if (!f) { logf("basementory: can't write %s\n", path().c_str()); return; }
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    ok = fclose(f) == 0 && ok;
    if (ok) platformReplaceFile(tmp, path());
}

// ---- the run
int endingHere() {
    Value R = root();
    int chaps = (int)num(V(R, "chaps"), 0);
    bool alt = truthy(V(R, "altchap"));
    if (chaps >= 11) return 5;
    if (chaps >= 9) return alt ? 3 : 4;
    if (chaps >= 7) return 2;
    return 1;
}
void begin() {
    s_r = RunRec();
    Value R = root();
    s_r.started = nowText();
    int ch = (int)num(V(R, "skiner"), 0);
    int lab = clabCharacter();
    if (lab >= 0) ch = lab;
    else if (modActive("thegone") && goneRunActive()) ch = 7;
    else if (modActive("bumba") && bumbaRunActive()) ch = 8;
    s_r.character = std::max(0, std::min(8, ch));
    s_r.hard = game() == "eternal" && truthy(V(R, "hardmode"));
    s_r.genesis = genesisActive();
    if (clabRunActive()) {
        if (clabDaily()) { std::string d = dailyInfo(); s_r.daily = d.empty() ? clabName() : d; }
        else s_r.clab = clabName();
        s_r.clabGoal = clabGoal();
    } else s_r.chala = (int)num(V(R, "chala"), 0);
    s_r.chosenSeed = seedRunApart();
    s_running = true;
}
void sample(bool play) {   // what the run has now (kept from its last moment in a room)
    Value R = root(), a = V(R, "a"), p = V(a, "player");
    if (!p.isObj()) return;
    if (play) s_r.ticks++;
    int chaps = (int)num(V(R, "chaps"), 0);
    if (chaps > 0) { s_r.chaps = chaps; s_r.alt = truthy(V(R, "altchap")); }
    Value ups = V(R, "ups");
    if (ups.isObj() && ups.o->kind == OK_ARRAY) {
        auto& el = ((Array*)ups.o)->el;
        s_r.items.clear();
        for (int i = 1; i < (int)el.size() && i < 260; i++) if (num(el[i]) > 0) s_r.items.push_back(i);
    }
    Value tx = V(R, "trixer"), tr = V(R, "trix");
    s_r.trinket = tx.t == T_STR && num(tr) > 0 ? tx.s->s : "";
    s_r.coins = (int)num(V(R, "coins"));
    std::string seed = seedCurrent(); if (!seed.empty()) s_r.seed = seed;
    if (clabFinished()) s_r.goalDone = true;   // (a challenge's goal reached: a win, even before its ending shows)
    Value d = V(p, "d");
    s_r.dead = truthy(V(p, "dones")) && d.isObj() && d.o->kind == OK_CLIP && ((MovieClip*)d.o)->cur == 6;
}
std::string toJson() {
    const RunRec& r = s_r;
    const char* result = r.ending || r.goalDone ? "win" : r.dead ? "death" : "quit";
    std::string s = "{\"v\":1,\"game\":\"" + game() + "\",\"start\":\"" + esc(r.started) + "\",\"char\":\"" + esc(kCharName[r.character]) + "\"";
    s += ",\"result\":\"" + std::string(result) + "\"";
    if (r.ending) s += ",\"ending\":\"" + esc(kEndingName[r.ending]) + "\"";
    else if (r.goalDone && r.clabGoal >= 0 && r.clabGoal <= 4) s += ",\"ending\":\"" + esc(kGoalName[r.clabGoal]) + "\"";
    s += ",\"chaps\":" + std::to_string(r.chaps) + ",\"alt\":" + (r.alt ? "true" : "false");
    s += ",\"time\":" + std::to_string(r.ticks / 30);
    s += ",\"items\":[";
    for (size_t i = 0; i < r.items.size(); i++) s += (i ? "," : "") + std::to_string(r.items[i]);
    s += "]";
    if (!r.trinket.empty()) s += ",\"trinket\":\"" + esc(r.trinket) + "\"";
    s += ",\"coins\":" + std::to_string(r.coins);
    if (!r.seed.empty()) s += ",\"seed\":\"" + esc(r.seed) + "\"";
    std::vector<std::string> flags;
    if (!r.daily.empty()) flags.push_back("daily");
    if (!r.clab.empty()) flags.push_back("clab");
    if (r.chala > 0 && r.chala <= 10) flags.push_back("challenge");
    if (r.chosenSeed) flags.push_back("seed");
    if (r.hard) flags.push_back("hard");
    if (r.genesis) flags.push_back("genesis");
    if (r.continued) flags.push_back("continued");
    s += ",\"flags\":[";
    for (size_t i = 0; i < flags.size(); i++) s += (i ? ",\"" : "\"") + flags[i] + "\"";
    s += "]";
    if (!r.daily.empty()) {
        size_t bar = r.daily.find('|');
        s += ",\"daily\":\"" + esc(r.daily.substr(0, bar)) + "\"";
        if (bar != std::string::npos) s += ",\"theme\":\"" + esc(r.daily.substr(bar + 1)) + "\"";
    }
    if (!r.clab.empty()) s += ",\"clab\":\"" + esc(r.clab) + "\"";
    if (r.clabGoal >= 0 && r.clabGoal <= 4) s += ",\"goal\":\"" + esc(kGoalName[r.clabGoal]) + "\"";
    if (r.chala > 0 && r.chala <= 10) s += ",\"challenge\":" + std::to_string(r.chala);
    s += "}";
    return s;
}
void finish(const char* why) {
    if (!s_running) return;
    s_running = false;
    if (s_r.ticks < 30 && !s_r.ending) { logf("basementory: a run of less than a second (%s): not kept\n", why); return; }
    append(toJson());
    logf("basementory: run kept (%s, %s, %ld s)\n", s_r.ending || s_r.goalDone ? "win" : s_r.dead ? "death" : "quit", kCharName[s_r.character], s_r.ticks / 30);
}

// ---- Continuum: the run's state in its save, one line
std::string field(const std::string& s, const char* k) {
    std::string key = std::string(k) + "=";
    size_t p = 0;
    while (p <= s.size()) {
        size_t e = s.find('\t', p); if (e == std::string::npos) e = s.size();
        if (s.compare(p, key.size(), key) == 0) return s.substr(p + key.size(), e - p - key.size());
        p = e + 1;
    }
    return "";
}
std::string clean(std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }
}  // namespace

std::string basementorySuspend() {
    if (!s_running) return "";
    const RunRec& r = s_r;
    std::string items; for (size_t i = 0; i < r.items.size(); i++) items += (i ? "," : "") + std::to_string(r.items[i]);
    std::string s = "start=" + clean(r.started) + "\tchar=" + std::to_string(r.character) + "\tchala=" + std::to_string(r.chala) + "\tgoal=" + std::to_string(r.clabGoal) +
        "\tending=" + std::to_string(r.ending) + "\tticks=" + std::to_string(r.ticks) + "\thard=" + (r.hard ? "1" : "0") + "\tgenesis=" + (r.genesis ? "1" : "0") +
        "\tseed=" + clean(r.seed) + "\tclab=" + clean(r.clab) + "\tdaily=" + clean(r.daily) + "\titems=" + items;
    s_running = false;
    return s;
}
void basementoryResume(const std::string& s) {
    if (s.empty()) return;
    s_r = RunRec();
    s_r.started = field(s, "start"); s_r.character = std::max(0, std::min(8, atoi(field(s, "char").c_str())));
    s_r.chala = atoi(field(s, "chala").c_str()); s_r.clabGoal = atoi(field(s, "goal").c_str());
    s_r.ending = std::max(0, std::min(5, atoi(field(s, "ending").c_str()))); s_r.ticks = atol(field(s, "ticks").c_str());
    s_r.hard = field(s, "hard") == "1"; s_r.genesis = field(s, "genesis") == "1";
    s_r.seed = field(s, "seed"); s_r.clab = field(s, "clab"); s_r.daily = field(s, "daily");
    s_r.continued = true;
    s_running = true; s_serial = modsRunSerial(); s_resumesSeen = continuumResumes();
    logf("basementory: the run Continuum brought back goes on\n");
}
void basementoryDebug(const std::string& cmd) {
    if (cmd == "state") { logf("[basementory] running %d ticks %ld chaps %d ending %d dead %d items %zu\n", (int)s_running, s_r.ticks, s_r.chaps, s_r.ending, (int)s_r.dead, s_r.items.size()); return; }
    if (cmd == "json") { logf("[basementory] %s\n", toJson().c_str()); return; }
    if (cmd == "end") { finish("test"); return; }
}

void basementoryTick(const ModInfo& m) {
    { std::string v = m.opt("max_runs", "-1"); char* e = nullptr; long n = strtol(v.c_str(), &e, 10);
      s_maxRuns = (e != v.c_str() && n >= 1) ? (int)std::min(n, 1000000L) : -1; }
    Value R = root();
    bool inGame = false, play = recompInGameplay(&inGame);
    int frame = vm.root->kind == OK_CLIP ? ((MovieClip*)vm.root)->cur : 0;
    bool menu = frame == 5, newRun = truthy(V(R, "newstartt"));
    bool restarted = modsRunSerial() != s_serial; s_serial = modsRunSerial();
    if (continuumResumes() != s_resumesSeen) { s_resumesSeen = continuumResumes(); restarted = false; }   // (its start isn't a new run)
    if (s_running && (menu || restarted || (newRun && s_r.ticks > 30))) finish(menu ? "the menu" : "a new run");
    if (s_running && clabFinished()) s_r.goalDone = true;
    if (!s_running && play && !newRun && !menu) begin();
    if (!s_running) return;
    if (inGame) sample(play);
    if (frame >= 9 && frame <= 40) {   // an ending (the game shows it, then the menu or the run goes on)
        int e = endingHere();
        if (kEndingRank[e] >= kEndingRank[s_r.ending]) s_r.ending = e;
    }
}
}  // namespace fl
