// The Atlas inside the game: the room with its tools, the sections (paper sheets over it), and what's shared by them
// (toasts, the question box, lists to choose from, the files of the game's folders).
#pragma once
#include "ui.h"
#include "widgets.h"
#include "html.h"
#include "json.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace atlas {

// where things are (main.cpp fills it)
struct Env {
    std::string base, modsDir, savesDir;   // each ending in a separator
    std::vector<std::string> games;        // the games found: og / wotl / eternal
    std::string modsForced;                // isaac.ini's "mods =" (it decides which mods are on; "" none)
    bool touchFirst = false;               // Android / Switch: a touch screen is the usual pointer
    std::string platform;                  // "windows", "linux", "android", "switch"
};

class App;
struct Section {
    virtual ~Section() {}
    virtual void enter(App&) {}                  // each time it's opened
    virtual void frame(App&) = 0;                // draws the whole sheet (header and all)
    virtual bool back(App&) { return false; }    // B / Esc: true if it closed something of its own
    virtual void reveal(App&, const std::string&) {}
    virtual int topLayer() const { return 0; }
    virtual bool leave(App&) { return true; }   // the sheet is closing: false if it asks first (unsaved changes)   // a sheet / drawer of its own open: its layer
    bool ready = false;
};

class App {
public:
    explicit App(const Env& e);
    Env env;
    Gfx g; Ui ui{g};
    // one frame: draws it all; false when the player leaves the Atlas
    bool frame(const Input& in);
    bool wantsFrames() const { return ui.animating || leaving > 0; }

    // ---- sections
    std::string current;                   // "" the room
    std::map<std::string, std::unique_ptr<Section>> secs;
    void go(const std::string& id, const std::string& reveal = "");
    void close(bool force = false);
    double openT = -1, closeT = -1; std::string closing;   // (the circle that opens / closes a sheet)
    // ---- the page's helpers
    // "file" saved in "folder" (the folder as this system writes it, without its last separator)
    static std::string savedIn(const std::string& file, const std::string& dir, const std::string& more = "") {
        auto esc = [](std::string t) { std::string o; for (char c : t) o += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : std::string(1, c); return o; };
        std::string d = dir; while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
        return "\u201C<b>" + esc(file) + "</b>\u201D saved in <code>" + esc(d) + "</code>" + more;
    }
    void toast(int kind, const std::string& html, double secs = 3.8);   // kind: 0 plain, 1 ok, 2 error
    void ask(const std::string& text, const std::string& ok, bool danger, std::function<void(bool)> cb);
    // three ways out: cb(1) ok, cb(0) the "no" button, cb(-1) dismissed (B, a click outside): nothing done
    void ask3(const std::string& text, const std::string& ok, const std::string& no, std::function<void(int)> cb);
    void openList(uint32_t owner, const std::vector<std::string>& opts, int sel, const Rect& at);
    int listResult(uint32_t owner);        // the index chosen in the list owner opened (once), -1 none
    // ---- a sheet's header (the page's .ph): back, icon, title, badge, buttons on the right; then tabs (if any).
    // Returns the header's height. acts: the buttons' labels and kinds; clicked: their index (-1 none)
    struct Act { std::string label; int kind; bool hidden = false; };
    float header(const std::string& id, const std::string& title, const std::string& icon, const std::string& badge, const std::vector<Act>& acts,
                 int& clicked, std::vector<std::pair<std::string, std::string>>* tabs = nullptr, std::vector<std::string>* counts = nullptr, std::string* tabSel = nullptr);
    Rect wrap(float y, float h) const;      // .wrap: max 1020 wide, centred, 16 at the sides
    bool helpOpen = false;                  // the "?" box
    float helpBox(const std::string& sectionId, float x, float y, float w);   // the section's help box (its page's HTML); its height
    // files
    bool readFile(const std::string& path, std::string& out) const;
    bool writeFile(const std::string& path, const std::string& data) const;   // (written beside, then replaces it)
    std::vector<std::string> listDir(const std::string& dir) const;

    int layerSheet = 1, layerList = 2, layerAsk = 3;
    double now = 0;
    int leaving = 0;
private:
    struct Toast { std::string html; int kind; double t0, dur; };
    std::vector<Toast> toasts;
    struct Ask { bool open = false; std::string text, ok, no = "Cancel"; bool danger = false; std::function<void(int)> cb; double t0 = 0; } askS;
    struct List { bool open = false; uint32_t owner = 0; std::vector<std::string> opts; int sel = 0, result = -1; uint32_t resultOwner = 0; Rect at; Scroller sc; double t0 = 0; } list;
    void drawRoom();
    void drawToasts();
    void drawAsk();
    void drawList();
    Scroller roomSc;
    bool lastPad = false;
};

const J& data();
std::string sh(const std::string& s);   // (html escaping for toasts built with names)

}  // namespace atlas
