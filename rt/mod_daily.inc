// Flash Seed's Daily Run (mods/FlashSeed.mod, option "daily"): one run a day, the same for everyone.
//
// - The character select gets one more note, left of "E TO SEED": "Y TO DAILY RUN" (the controller's top face
//   button - PlayStation's triangle, Xbox's Y, Nintendo's X - when one is connected, TAP on a touch screen). It
//   starts the day's run at once.
// - The day's run is made from the date alone (the player's own calendar day): its character (any of them, locked or
//   not; a mod's character - The Gone, Bumba - only with that mod on, else one of the game's), where it ends, and a
//   theme in Challenge Lab's way (stats, items, a trinket, curses, treasure rooms...), and the seed of its floors. It
//   is a Challenge Lab run (mod_challengelab.cpp: slot -2), so a run apart: nothing it does is kept, and every
//   unlock counts as on while it lasts (every item can turn up: the same run whatever a save has unlocked). The three
//   games make it the same way: what a game doesn't have (the original game: no Eve or Samson, trinkets, curses or
//   endings past Mom's Heart) is swapped for the nearest thing it has, so the days match as much as they can.
// - Its record (saves/daily_<game>.txt): the days won, the current streak and the longest. Only the day's first run
//   counts: reaching its ending (as Challenge Lab's: its goal) adds a win and one to the streak; dying in it or leaving
//   it (the main menu, R held / Retry, closing the game) puts the streak back to 0. Days without a run don't break it,
//   and neither does Continuum: the first run left to be resumed later is still it when it comes back. The day's other
//   runs are practice: they change nothing.
// - The note is written in pastel green while the day's run hasn't been played; once it has, in the menus' grey, with
//   a small note above it counting down (hh:mm:ss) to midnight, when the next day's run is there (and green again).
// - The main menu's Stats sheet gets a note with "Daily Wins", "Actual Streak" and "Max Streak".
// - Every run apart (Challenge Lab's too) has a collection of its own (_root.colss, which the item pools read): the
//   same items for everyone, whatever each player has found before.
// (Included by mod_flashseed.cpp, inside its namespace: its notes, papers and marker letters.)

// ============================================================ the day's run
int dailyToday() {   // the player's calendar day, as yyyymmdd (tests: ISAAC_DAILY_DATE)
    if (const char* e = getenv("ISAAC_DAILY_DATE")) { int d = atoi(e); if (d > 19000000) return d; }
    time_t t = time(nullptr);
    struct tm lt;
#ifdef _WIN32
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
}
std::string dateText(int d) { char b[16]; snprintf(b, sizeof b, "%04d-%02d-%02d", d / 10000, d / 100 % 100, d % 100); return b; }
int dateOfName(const std::string& n) {   // "Daily 2026-12-05" -> 20261205 (0: not a Daily Run's)
    int y, m, d;
    if (sscanf(n.c_str(), "Daily %d-%d-%d", &y, &m, &d) != 3) return 0;
    return y * 10000 + m * 100 + d;
}
std::string dailySeedOf(int date) {   // its floors' seed: eight letters and digits, from the date alone
    uint64_t h = mix64(0x4441494C59ull ^ mix64((uint64_t)date));
    std::string s;
    for (int i = 0; i < kLen; i++) { s += kChars[h % 36]; h = mix64(h + i); }
    return s;
}
// the day's numbers: drawn in the same order in every game (what a game lacks is swapped afterwards, never skipped)
struct DayRng {
    uint64_t s;
    explicit DayRng(int date) : s(mix64((uint64_t)date * 0x9E3779B97F4A7C15ull ^ 0x5EED)) {}
    uint32_t next() { s += 0x9E3779B97F4A7C15ull; return (uint32_t)(mix64(s) >> 32); }
    int below(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
    double between(double a, double b, double step) { int n = (int)std::lround((b - a) / step); return a + step * below(n + 1); }
};
int gameLevel() { std::string g = game(); return g == "og" ? 0 : g == "wotl" ? 1 : 2; }
// items worth starting with (passive), and active ones; ids above 132 are Wrath of the Lamb's (the original's: 1-132)
const int kGoodItems[] = {1, 2, 3, 4, 5, 7, 8, 10, 12, 13, 14, 17, 20, 46, 48, 51, 52, 53, 55, 62, 63, 67, 68, 69, 70, 72,
    73, 76, 79, 80, 82, 88, 89, 92, 94, 95, 96, 98, 101, 103, 104, 106, 108, 110, 112, 113, 115, 117, 125, 132,
    138, 140, 142, 143, 149, 150, 152, 153, 154, 155, 157, 159, 162, 163, 165, 167, 169, 172, 173, 174, 176, 178, 179,
    182, 183, 184, 185, 187, 188, 189, 190, 191, 193, 194, 196, 197};
const int kActives[] = {33, 34, 35, 37, 38, 45, 49, 58, 65, 77, 78, 83, 85, 86, 93, 97, 105, 107,
    136, 146, 158, 160, 164, 166, 171, 177, 192};
const int kFamiliars[] = {8, 67, 95, 96, 99, 100, 113, 163, 167, 174};   // (they shoot: Curse of the Blind's days)
const int kTrinkets[] = {2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 16, 17, 18, 20, 21, 22, 23, 24, 26, 27, 28, 29, 30, 31, 32, 33, 34};
template <size_t N> int pick(DayRng& r, const int (&list)[N], int maxId) {   // one of them, the game's next one if it lacks it
    int i = r.below((int)N);
    for (size_t k = 0; k < N; k++) { int id = list[(i + k) % N]; if (id <= maxId) return id; }
    return list[0];
}
int maxItem() { return gameLevel() == 0 ? 132 : 198; }
int maxTrinket() { return gameLevel() == 2 ? 34 : 33; }

struct DayPlan { int date = 0; std::string seed, theme, kv; int character = 0; };
const char* kThemes[] = {"Glass Cannon", "Machine Gun", "Sniper", "Speed Demon", "Tank", "Bomber", "Big Spender", "Lights Out",
    "Labyrinth", "Lost", "Blind Faith", "Empty Pockets", "Angel Wings", "Hard Mode", "Lucky Streak", "Wild Card", "Bad Luck"};
const int kThemeCount = 17;
DayPlan dailyPlan(int date) {
    DayPlan p; p.date = date; p.seed = dailySeedOf(date);
    DayRng r(date);
    const int lvl = gameLevel();
    std::map<std::string, std::string> kv;
    auto fmt = [](double d) { char b[32]; snprintf(b, sizeof b, "%g", d); return std::string(b); };
    std::vector<int> items;
    bool active = false;
    auto add = [&](int id) { if (std::find(items.begin(), items.end(), id) == items.end()) items.push_back(id); };
    auto addActive = [&](int id) { if (!active) { active = true; add(id); } };
    // the character: one of nine (the game's seven, The Gone, Bumba); a mod's that is off (or a game without him)
    // becomes one of the game's, drawn here in every case
    int ch = r.below(9), alt = r.below(7);
    int nBase = lvl == 0 ? 5 : 7;
    bool goneOn = modActive("thegone") != nullptr, bumbaOn = modActive("bumba") != nullptr && lvl > 0;
    if ((ch == 7 && !goneOn) || (ch == 8 && !bumbaOn)) ch = alt;
    if (ch < 7 && ch >= nBase) ch = ch % nBase;   // (the original game: no Eve or Samson)
    p.character = ch;
    // where it ends: Mom 15, Mom's Heart 40, Isaac 20, Satan 15, The Chest 10
    int g = r.below(100);
    int goal = g < 15 ? 0 : g < 55 ? 1 : g < 75 ? 2 : g < 90 ? 3 : 4;
    // the theme
    int th = r.below(kThemeCount);
    static const int kMinLevel[kThemeCount] = {0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 2, 0, 0, 1};
    if (kMinLevel[th] > lvl) th = (th * 7 + 3) % 7;   // (one of the first seven: every game has them)
    p.theme = kThemes[th];
    bool hard = false;   // (a hard day: no ending past Isaac)
    int hearts = -1, soul = -1;
    switch (th) {
        case 0:   // Glass Cannon: high damage, slow tears, one heart
            kv["damage"] = "x" + fmt(r.between(1.8, 2.4, 0.1)); kv["tears"] = fmt(-r.between(0.5, 1.0, 0.25));
            hearts = 1; soul = 1; hard = true; break;
        case 1:   // Machine Gun: many weak tears
            kv["tears"] = fmt(r.between(3, 5, 0.5)); kv["damage"] = "x0.6"; kv["range"] = "2"; break;
        case 2:   // Sniper: long, fast, strong tears
            kv["range"] = fmt(r.between(6, 9, 1)); kv["shot_speed"] = "x1.6"; kv["damage"] = "x1.5"; kv["tears"] = "-0.75";
            add(3); break;   // (Spoon Bender)
        case 3:   // Speed Demon
            kv["speed"] = fmt(r.between(0.5, 0.7, 0.1)); kv["tears"] = "1"; kv["damage"] = "x1.1"; hearts = 2; break;
        case 4:   // Tank: many hearts, slower
            hearts = 7 + r.below(3); kv["speed"] = "-0.15"; kv["damage"] = "x1.15"; break;
        case 5: {   // Bomber
            static const int kB[] = {106, 125, 52};   // Mr. Mega, Bobby-Bomb, Dr. Fetus
            add(kB[r.below(3)]); kv["bombs"] = "25"; if (r.below(2)) addActive(37); break;   // (Mr. Boom)
        }
        case 6:   // Big Spender: money, fewer treasure rooms
            kv["coins"] = fmt(r.between(50, 80, 5)); kv["treasure_rooms"] = "fewer"; add(64); add(94); break;   // (Steam Sale, Sack of Pennies)
        case 7:   // Lights Out: Curse of Darkness on every floor
            kv["curse"] = "darkness"; add(91); kv["luck"] = "1"; break;   // (Spelunker Hat)
        case 8:   // Labyrinth: the XL floors, and a trinket
            kv["curse"] = "labyrinth"; add(21); kv["trinket"] = std::to_string(pick(r, kTrinkets, maxTrinket())); break;   // (The Compass)
        case 9:   // Lost: Curse of the Lost, and the map
            kv["curse"] = "lost"; add(54); break;   // (Treasure Map)
        case 10: {   // Blind Faith: Curse of the Blind (his own tears never leave), three familiars shoot for him
            kv["curse"] = "blind"; hard = true;
            for (int k = 0; k < 3; k++) { int f = pick(r, kFamiliars, maxItem()); add(f); }
            if (items.size() < 3) add(113);
            break;
        }
        case 11:   // Empty Pockets: no treasure rooms, three items to start with
            kv["treasure_rooms"] = "none"; for (int k = 0; k < 3; k++) add(pick(r, kGoodItems, maxItem())); break;
        case 12:   // Angel Wings: flight (Transcendence) and an item
            add(20); add(pick(r, kGoodItems, maxItem())); break;
        case 13:   // Hard Mode (Eternal Edition), two items and two soul hearts to face it
            kv["hard_mode"] = "1"; add(pick(r, kGoodItems, maxItem())); add(pick(r, kGoodItems, maxItem())); soul = 2; hard = true; break;
        case 14:   // Lucky Streak
            kv["luck"] = fmt(r.between(3, 5, 1)); add(46); if (lvl > 0) kv["trinket"] = std::to_string(pick(r, kTrinkets, maxTrinket())); break;   // (Lucky Foot)
        case 15:   // Wild Card: two items, one active
            add(pick(r, kGoodItems, maxItem())); add(pick(r, kGoodItems, maxItem())); addActive(pick(r, kActives, maxItem())); break;
        case 16:   // Bad Luck: 7 Years Bad Luck's rule, two items for it
            kv["bad_luck"] = "1"; add(pick(r, kGoodItems, maxItem())); add(pick(r, kGoodItems, maxItem())); break;
    }
    // and a twist, drawn every day: nothing (4 in 10), a trinket, an item, an active item, pickups
    int tw = r.below(10), twItem = pick(r, kGoodItems, maxItem()), twActive = pick(r, kActives, maxItem()), twTrinket = pick(r, kTrinkets, maxTrinket());
    if ((tw == 4 || tw == 5) && lvl > 0 && !kv.count("trinket")) kv["trinket"] = std::to_string(twTrinket);
    else if (tw == 6 || tw == 7) add(twItem);
    else if (tw == 8) addActive(twActive);
    else if (tw == 9) { if (!kv.count("coins")) kv["coins"] = "15"; if (!kv.count("bombs")) kv["bombs"] = "5"; kv["keys"] = "3"; }
    // the character's own starting items (a Challenge Lab run has none of them): his passive ones, and his active one
    // unless the day gives one
    switch (ch) {
        case 1: addActive(45); break;                 // Magdalene: Yum Heart
        case 2: add(46); break;                       // Cain: Lucky Foot
        case 3: addActive(34); break;                 // Judas: The Book of Belial
        case 4: addActive(36); break;                 // ???: The Poop
        case 5: add(122); add(117); break;            // Eve: Whore of Babylon, Dead Bird
        case 6: add(157); break;                      // Samson: Bloody Lust
    }
    // hearts: the game's characters only (The Gone's and Bumba's mods give theirs); ??? has soul hearts alone
    if (ch < 7) {
        if (ch == 4) { if (hearts >= 0 || soul >= 0) kv["soul_hearts"] = std::to_string(std::max(1, std::max(0, hearts) + std::max(0, soul))); }
        else { if (hearts >= 0) kv["hearts"] = std::to_string(hearts); if (soul >= 0) kv["soul_hearts"] = std::to_string(soul); }
    } else { kv.erase("coins"); }   // (Bumba's coins are his own)
    // the goal, in reach: a hard day or The Gone up to Isaac / Mom's Heart; the original game has nothing past Mom's Heart
    if (hard && goal > 2) goal = 1;
    if (ch == 7 && goal > 1) goal = 1;
    if (lvl == 0 && goal > 1) goal = 1;
    if (lvl == 0) { kv.erase("curse"); kv.erase("trinket"); kv.erase("bad_luck"); }
    static const char* kGoal[] = {"mom", "moms_heart", "isaac", "satan", "the_chest"};
    static const char* kChar[] = {"isaac", "magdalene", "cain", "judas", "bluebaby", "eve", "samson", "thegone", "bumba"};
    std::string s = "name=Daily " + dateText(date);
    s += kSep2 + std::string("goal=") + kGoal[goal] + kSep2 + "character=" + kChar[ch] + kSep2 + "items=";
    for (size_t i = 0; i < items.size(); i++) s += (i ? "," : "") + std::to_string(items[i]);
    for (auto& e : kv) s += kSep2 + e.first + "=" + e.second;
    p.kv = s;
    return p;
}

// ============================================================ its record (saves/daily_<game>.txt)
struct DailyRec { int wins = 0, maxStreak = 0, streak = 0, lastWon = 0, lastPlayed = 0, active = 0, suspended = 0; };
DailyRec s_rec; bool s_recLoaded = false;
std::string recPath() { return g_modsSaveDir + "daily_" + game() + ".txt"; }
void recSave() {
    if (genesisActive()) return;   // (GenesisConsole: nothing is kept)
    std::string tmp = recPath() + ".tmp";
    FILE* f = platformFopen(tmp, "wb"); if (!f) return;
    fprintf(f, "; Flash Seed's Daily Run: its record in this game\nwins %d\nmax_streak %d\nstreak %d\nlast_won %d\nlast_played %d\nactive %d\nsuspended %d\n",
            s_rec.wins, s_rec.maxStreak, s_rec.streak, s_rec.lastWon, s_rec.lastPlayed, s_rec.active, s_rec.suspended);
    bool ok = fclose(f) == 0;
    if (ok) platformReplaceFile(tmp, recPath());
}
void recLoss(const char* why) {
    if (s_rec.streak) logf("flashseed: the Daily Run of %s %s: the streak (%d) is over\n", dateText(s_rec.active).c_str(), why, s_rec.streak);
    s_rec.streak = 0; s_rec.active = 0; s_rec.suspended = 0;
    recSave();
}
void recLoad() {
    s_recLoaded = true;
    if (FILE* f = platformFopen(recPath(), "rb")) {
        char line[128];
        while (fgets(line, sizeof line, f)) {
            char k[40]; int v;
            if (line[0] == ';' || sscanf(line, "%39s %d", k, &v) != 2) continue;
            std::string key = k;
            if (key == "wins") s_rec.wins = v; else if (key == "max_streak") s_rec.maxStreak = v; else if (key == "streak") s_rec.streak = v;
            else if (key == "last_won") s_rec.lastWon = v; else if (key == "last_played") s_rec.lastPlayed = v; else if (key == "active") s_rec.active = v; else if (key == "suspended") s_rec.suspended = v;
        }
        fclose(f);
    }
    // a day's run going on when the game was closed: left (unless Continuum keeps it to be resumed)
    if (s_rec.active && !(s_rec.suspended && continuumHasSave())) recLoss("was left");
}

// ---- the run (Challenge Lab's, slot -2)
bool s_dRunning = false, s_dWon = false, s_dPractice = false, s_dSuspending = false;
uint32_t s_dSerial = 0; int s_dDate = 0;
void dailyRunTick(bool play, bool menu) {
    bool daily = clabDaily();
    if (s_dRunning) {
        bool restarted = modsRunSerial() != s_dSerial;
        if (menu || restarted || !daily) {   // the run is over (or left to be resumed)
            s_dRunning = false;
            if (s_dSuspending) logf("flashseed: the Daily Run is left to be resumed: its streak goes on\n");
            else if (!s_dWon && !s_dPractice && s_rec.active) recLoss(restarted ? "started again" : "died or was left");
            s_dSuspending = false;
        }
    }
    if (!s_dRunning && daily && play && !menu) {
        s_dRunning = true; s_dWon = false; s_dSerial = modsRunSerial();
        s_dDate = dateOfName(clabName());
        // only the day's first run counts (for the wins and the streak); the others are practice. Continuum bringing
        // that first run back is still it.
        bool back = s_rec.suspended && s_rec.active == s_dDate;
        s_dPractice = !back && (!s_dDate || s_rec.lastPlayed == s_dDate);
        if (back) logf("flashseed: the Daily Run of %s is back\n", dateText(s_dDate).c_str());
        else if (s_dPractice) logf("flashseed: the Daily Run of %s was played already: practice\n", dateText(s_dDate).c_str());
        if (!s_dPractice) { s_rec.active = s_dDate; s_rec.lastPlayed = std::max(s_rec.lastPlayed, s_dDate); s_rec.suspended = 0; recSave(); }
    }
}
}  // namespace (fl's)
void dailyWon() {   // (Challenge Lab) the day's run reached its ending
    if (!clabDaily() || s_dWon) return;
    s_dWon = true;
    int date = s_dDate ? s_dDate : dateOfName(clabName());
    if (s_dPractice || s_rec.lastWon == date) { logf("flashseed: the Daily Run won again (practice: only the day's first run counts)\n"); return; }
    s_rec.wins++; s_rec.streak++; s_rec.maxStreak = std::max(s_rec.maxStreak, s_rec.streak); s_rec.lastWon = date;
    s_rec.active = 0; s_rec.suspended = 0;
    recSave();
    logf("flashseed: the Daily Run of %s won: %d wins, streak %d (best %d)\n", dateText(date).c_str(), s_rec.wins, s_rec.streak, s_rec.maxStreak);
}
void dailySuspend() {   // (Continuum) the run is saved to be resumed
    if (!clabDaily() || !s_dRunning) return;
    s_dSuspending = true;
    if (!s_dPractice && s_rec.active) { s_rec.suspended = 1; recSave(); }
}
std::string dailyInfo() {
    if (!clabDaily()) return "";
    int d = dateOfName(clabName());
    return dateText(d) + "|" + dailyPlan(d).theme;
}
namespace {
void startDaily() {
    int d = dailyToday();
    DayPlan p = dailyPlan(d);
    logf("flashseed: the Daily Run of %s: %s, seed %s\n", dateText(d).c_str(), p.theme.c_str(), shown(p.seed).c_str());
    if (seedLog()) logf("[seed] daily kv: %s\n", p.kv.c_str());
    clabStartDaily(p.kv);
}
