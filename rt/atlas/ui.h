// The Atlas inside the game: what the player does (mouse, touch, keyboard, controller) and the pieces that answer
// it. Immediate mode: every frame the screen is drawn again and each piece says where it is (hit tests and the
// controller's moves use the places of the frame before). A controller moves a red outline from piece to piece (the
// nearest one in that direction); A / cross presses it, B / circle goes back.
#pragma once
#include "gfx.h"
#include <functional>
#include <string>
#include <vector>

namespace atlas {

enum Nav { N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_TABL, N_TABR };
enum EditKey { EK_BACK, EK_DEL, EK_LEFT, EK_RIGHT, EK_HOME, EK_END, EK_ENTER, EK_ESC, EK_TAB, EK_UP, EK_DOWN, EK_CLEAR };   // (the last four: for the field's owner)

// what happened since the last frame (filled by the platform loop, in logical pixels)
struct Input {
    float mx = -1, my = -1;            // the pointer (-1: none)
    bool down = false;                 // a button / finger is down
    bool pressed = false, released = false;
    bool touch = false;                // the pointer is a finger
    float wheel = 0;                   // + down
    std::vector<int> nav;              // Nav
    std::string text;                  // typed text
    std::vector<int> keys;             // EditKey
    bool pad = false;                  // a controller is connected (or the keyboard moved the focus): show the outline
    double now = 0;                    // seconds
};

// the platform: text typed with the system's keyboard (Switch: the console's, at once; elsewhere: SDL's text input)
struct Platform {
    std::function<bool(const std::string& title, std::string& text, int maxLen, bool numeric)> prompt;   // modal keyboard (Switch); null elsewhere
    std::function<void(bool on)> textInput;                                                               // SDL_Start/StopTextInput
    std::function<void(const std::string&)> setClipboard;
};

struct Scroller {
    float pos = 0, vel = 0, max = 0, view = 0;   // pos: how far down; view: the visible height
    float target = -1;                           // (smooth scrolling to here, -1 none)
    void clamp() { if (pos > max) pos = max; if (pos < 0) pos = 0; }
};

uint32_t hid(const std::string& s);
uint32_t hid(const std::string& s, int n);

class Ui {
public:
    uint32_t submitted = 0;   // (the field where Enter was pressed this frame)
    uint32_t stayId = 0;      // (a field that stays open after Enter: the console's line)
    Gfx& g; Platform plat;
    explicit Ui(Gfx& gfx) : g(gfx) {}
    Input in;
    // ---- frame
    void begin(const Input& input);   // after Gfx::begin
    void end();                       // focus outline, focus moves
    bool animating = false;           // something moves: draw again next frame
    void anim() { animating = true; }
    // ---- layers: 0 the page, then a sheet (drawer), a list, a question... only the top one answers
    int layer = 0, topLayer = 0;
    // ---- places: a piece at r (in the current transform: what's added with offset()) that can be pressed
    struct Item { uint32_t id; Rect r; int layer; Rect clip; Scroller* sc; float scY; bool focusable; };
    std::vector<Item> items, prev;
    float ox = 0, oy = 0; Rect clipNow; Scroller* scNow = nullptr; float scTop = 0;
    void push(float dx, float dy) { ox += dx; oy += dy; }
    void pop(float dx, float dy) { ox -= dx; oy -= dy; }
    Rect screen(const Rect& r) const { return Rect(r.x + ox, r.y + oy, r.w, r.h); }
    void item(uint32_t id, const Rect& r, bool focusable = true);
    // ---- what a piece does this frame
    bool hovered(uint32_t id) const { return hot == id && in.mx >= 0 && !in.touch; }
    bool held(uint32_t id) const { return active == id && in.down && !dragging; }
    bool clicked(uint32_t id);        // pressed and let go on it (not a drag), or A on it
    bool focused(uint32_t id) const { return focus == id; }
    void setFocus(uint32_t id) { focus = id; }
    uint32_t focus = 0, hot = 0, active = 0;
    bool focusShown() const { return in.pad && focus != 0; }
    bool hideFocus = false;   // (this frame: something is moving in or out - the outline waits for it to settle)
    bool takeNav(int n);              // a piece uses this move itself (a slider's left / right)
    bool navPending(int n) const;
    // ---- a scrolling area: what's drawn between beginScroll and endScroll moves with it
    void beginScroll(Scroller& s, const Rect& view);
    void endScroll(Scroller& s, float contentH);
    void scrollTo(Scroller& s, float y);
    bool dragging = false;
    // ---- text typed into a field
    uint32_t editId = 0; std::string editText; size_t caret = 0; double caretT = 0;
    bool editField(uint32_t id, std::string& value, const Rect& r, int maxLen, bool numeric, const std::string& title);   // true: changed
    void stopEdit();
private:
    std::vector<int> navLeft;
    float pressX = 0, pressY = 0; uint32_t pressId = 0; Scroller* pressSc = nullptr; float pressPos = 0, lastY = 0; double lastT = 0;
    bool okNow = false; int focusMissing = 0;
    void moveFocus(int dir);
    void reveal(const Item& it);
    const Item* findPrev(uint32_t id) const;
};

}  // namespace atlas
