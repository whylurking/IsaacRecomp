// The Atlas inside the game: the page's shared pieces (tools/atlas.html's "shared pieces" CSS), drawn and answering.
#pragma once
#include "ui.h"
#include <string>
#include <vector>

namespace atlas {

class App;

enum BtnKind { B_DARK = 0, B_GHOST = 1, B_DANGER = 2, B_SM = 4, B_ROUND = 8, B_WIDE = 16 };
float btnW(Gfx& g, const std::string& label, int kind);
float btnH(int kind);
bool btn(Ui& u, uint32_t id, const Rect& r, const std::string& label, int kind, bool disabled = false);
// .back: the round button with the arrow
bool backBtn(Ui& u, uint32_t id, const Rect& r);
// .tab (selected: black); n: the count after it ("" none)
float tabW(Gfx& g, const std::string& label, const std::string& n);
bool tab(Ui& u, uint32_t id, const Rect& r, const std::string& label, const std::string& n, bool sel);
// a row of tabs (wraps onto more rows); returns its height. sel: the selected key; changed: set to the clicked one
float tabRow(Ui& u, const std::string& idBase, float x, float y, float w, const std::vector<std::pair<std::string, std::string>>& tabs,
             const std::vector<std::string>& counts, std::string& sel, bool draw = true);
// .switch (sm: the small one); animates the knob
bool switchW(Ui& u, uint32_t id, const Rect& r, bool& on, bool sm, bool focusable = true);   // (not focusable: a mouse or touch only)
// .tog: a tick box drawn as a card (title, small text under it)
float togH(Gfx& g, float w, const std::string& title, const std::string& sub);
bool tog(Ui& u, uint32_t id, const Rect& r, bool& on, const std::string& title, const std::string& sub, bool disabled = false);
// the Save Converter's tick cards (.sv-grid .tog): a bold title (15), and under it "#n" in mono and a text
float togBH(Gfx& g, float w, const std::string& title, const std::string& id, const std::string& sub);
bool togB(Ui& u, uint32_t uid, const Rect& r, bool& on, const std::string& title, const std::string& id, const std::string& sub, bool disabled = false);
// a plain tick box (accent: blood)
bool tick(Ui& u, uint32_t id, const Rect& r, bool& on);
// a range (slider): value between lo and hi, by step
bool slider(Ui& u, uint32_t id, const Rect& r, double& v, double lo, double hi, double step);
// .in: a text / number field
bool field(Ui& u, uint32_t id, const Rect& r, std::string& v, int maxLen, bool numeric, const std::string& title, Font f = HAND, float size = 16, int align = 0);
// .sec: a heading with a line after it; returns its height (with its margins)
float secHead(Gfx& g, float x, float y, float w, const std::string& label, const std::string& badge, bool first, const std::string& icon = "");
// text over several lines (wrapped to w); returns the height
float para(Gfx& g, float x, float y, float w, const std::string& t, Font f, float size, Col c, float lh = 1.4f, int align = 0, int maxLines = 0, bool draw = true);
// .card / .tile and friends
void card(Gfx& g, const Rect& r, bool dashedOff = false);
// a small text label with a box (chips, tags)
float chip(Gfx& g, float x, float y, const std::string& t, Col fg, Col bg, Col border, Font f = HAND, float size = 13);
// a select (the list opens above everything: App::openList)
bool selectBox(Ui& u, App& app, uint32_t id, const Rect& r, int& idx, const std::vector<std::string>& opts, bool bigDark = false);

// .dropzone: a big dashed box with a picture, a title and a line under it (in the game: a place to choose a file
// from, or an empty state); returns clicked. dropzoneH: its height for a width
float dropzoneH(Gfx& g, float w, const std::string& sub, bool sm = false);
bool dropzone(Ui& u, uint32_t id, const Rect& r, const std::string& icon, const std::string& title, const std::string& sub, bool sm = false);
// .tiles: the stats notes (value + what it is), minmax(128px, 1fr), gap 12; returns the height
float statTiles(Gfx& g, float x, float y, float w, const std::vector<std::pair<std::string, std::string>>& tiles, bool draw = true, float minW = 128);
// the widest of some texts (for a select's width: + 12 + 34)
float textsW(Gfx& g, const std::vector<std::string>& t, Font f = HAND, float size = 16);

// animation helpers: a value eased towards a target, per piece
float ease(Ui& u, uint32_t id, float target, float speed = 10);
float flash(Ui& u, uint32_t id, double dur);     // 1 -> 0 over dur seconds after trigger(); 0 when not running
void trigger(Ui& u, uint32_t id);

}  // namespace atlas
