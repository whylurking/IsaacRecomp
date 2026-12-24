// The Atlas inside the game: input and focus. See ui.h.
#include "ui.h"
#include <algorithm>
#include <cmath>

namespace atlas {

uint32_t hid(const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) { h ^= c; h *= 16777619u; } return h ? h : 1; }
uint32_t hid(const std::string& s, int n) { return hid(s + "#" + std::to_string(n)); }

namespace {
struct Area { Scroller* sc; Rect view; int layer; };
std::vector<Area> g_areas, g_areasPrev;
std::vector<std::pair<Scroller*, Rect>> g_scStack;   // (open scroll areas: the one being drawn, and the clip before it)
Rect isect(const Rect& a, const Rect& b) {
    float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y), x1 = std::min(a.r(), b.r()), y1 = std::min(a.b(), b.b());
    return Rect(x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0));
}
}

const Ui::Item* Ui::findPrev(uint32_t id) const { for (auto& it : prev) if (it.id == id) return &it; return nullptr; }

void Ui::begin(const Input& input) {
    in = input;
    prev.swap(items); items.clear();
    g_areasPrev.swap(g_areas); g_areas.clear(); g_scStack.clear();
    animating = false; hideFocus = false; ox = oy = 0; clipNow = Rect(0, 0, g.W, g.H); scNow = nullptr;
    navLeft = in.nav; okNow = false; submitted = 0;
    for (int n : in.nav) if (n == N_OK) okNow = true;
    navLeft.erase(std::remove(navLeft.begin(), navLeft.end(), (int)N_OK), navLeft.end());
    // what's under the pointer: the last piece drawn there, in the top layer
    hot = 0;
    if (in.mx >= 0)
        for (auto it = prev.rbegin(); it != prev.rend(); ++it)
            if (it->layer == topLayer && it->r.in(in.mx, in.my) && it->clip.in(in.mx, in.my)) { hot = it->id; break; }
    Area* under = nullptr;
    if (in.mx >= 0) for (auto it = g_areasPrev.rbegin(); it != g_areasPrev.rend(); ++it) if (it->layer == topLayer && it->view.in(in.mx, in.my)) { under = &*it; break; }
    if (in.pressed) {
        active = hot; pressX = in.mx; pressY = in.my; lastY = in.my; lastT = in.now; dragging = false;
        pressSc = under ? under->sc : nullptr; pressPos = pressSc ? pressSc->pos : 0;
        if (pressSc) { pressSc->vel = 0; pressSc->target = -1; }
        if (!in.touch && hot && editId && hot != editId) stopEdit();
        if (editId && hot != editId) stopEdit();
    }
    // a finger dragged in a scrolling area scrolls it (and isn't a press any more)
    if (in.down && in.touch && pressSc) {
        if (!dragging && std::fabs(in.my - pressY) > 10) { dragging = true; }
        if (dragging) {
            float y = in.my; double dt = std::max(1e-3, in.now - lastT);
            pressSc->pos = pressPos - (y - pressY); pressSc->clamp();
            pressSc->vel = (float)(-(y - lastY) / dt) * 0.5f + pressSc->vel * 0.5f;
            lastY = y; lastT = in.now; animating = true;
        }
    }
    if (in.released && in.touch && dragging && pressSc && std::fabs(pressSc->vel) < 60) pressSc->vel = 0;
    // the wheel: the area under the pointer
    if (in.wheel != 0 && under) { under->sc->pos += in.wheel; under->sc->target = -1; under->sc->clamp(); }
    // scrolling on its own: after a finger's flick, or towards a target
    static double lastFrame = 0; double dt = lastFrame ? std::min(0.05, in.now - lastFrame) : 0.016; lastFrame = in.now;
    for (auto& a : g_areasPrev) {
        Scroller* s = a.sc;
        if (!(in.down && in.touch && s == pressSc) && std::fabs(s->vel) > 5) { s->pos += (float)(s->vel * dt); s->vel *= (float)std::pow(0.05, dt); float p = s->pos; s->clamp(); if (p != s->pos) s->vel = 0; animating = true; }
        else if (!(in.down && s == pressSc)) s->vel = 0;
        if (s->target >= 0) {
            float d = s->target - s->pos;
            if (std::fabs(d) < 1) { s->pos = s->target; s->target = -1; } else { s->pos += d * (float)std::min(1.0, dt * 14); animating = true; }
            s->clamp();
        }
    }
}

void Ui::item(uint32_t id, const Rect& r, bool focusable) {
    Rect sr = screen(r);
    items.push_back({id, sr, layer, clipNow, scNow, r.y, focusable});
}

bool Ui::clicked(uint32_t id) {
    if (layer != topLayer) return false;
    if (okNow && focus == id && in.pad) { okNow = false; return true; }
    if (in.released && active == id && hot == id && !dragging) { focus = id; return true; }
    return false;
}
bool Ui::takeNav(int n) {
    auto it = std::find(navLeft.begin(), navLeft.end(), n);
    if (it == navLeft.end()) return false;
    navLeft.erase(it); return true;
}
bool Ui::navPending(int n) const { return std::find(navLeft.begin(), navLeft.end(), n) != navLeft.end(); }

void Ui::beginScroll(Scroller& s, const Rect& view) {
    Rect sv = screen(view);
    g_areas.push_back({&s, sv, layer});
    g_scStack.push_back({scNow, clipNow});
    s.view = view.h;
    clipNow = isect(clipNow, sv); scNow = &s;
    g.save(); g.clip(view); g.translate(0, -std::round(s.pos * g.s) / g.s);
    push(0, -std::round(s.pos * g.s) / g.s);
}
void Ui::endScroll(Scroller& s, float contentH) {
    s.max = std::max(0.f, contentH - s.view); s.clamp();
    pop(0, -std::round(s.pos * g.s) / g.s);   // (pos may have been clamped: undo what was pushed)
    g.restore();
    if (!g_scStack.empty()) { scNow = g_scStack.back().first; clipNow = g_scStack.back().second; g_scStack.pop_back(); }
    // (the offset pushed used the position before clamping: recompute from the items' own record next frame)
}
void Ui::scrollTo(Scroller& s, float y) { s.target = std::max(0.f, std::min(s.max, y)); s.vel = 0; animating = true; }

void Ui::reveal(const Item& it) {
    if (!it.sc) return;
    Scroller* s = it.sc; const float m = 24;
    float top = it.clip.y, bot = it.clip.b();
    // (the item's own clip is the area's view; its rect is where it was drawn this frame)
    float want = s->target >= 0 ? s->target : s->pos;
    if (it.r.y < top + m) want -= (top + m - it.r.y);
    else if (it.r.b() > bot - m) want += std::min(it.r.b() - (bot - m), it.r.y - (top + m));
    // the first (last) piece of the area: all the way up (down), so what is above it without a piece of its own -
    // headings, a section's top - shows too
    bool above = false, below = false;
    for (auto& o : items) {
        if (o.sc != s || !o.focusable || o.id == it.id || o.layer != it.layer) continue;
        if (o.r.b() <= it.r.y + 1) above = true;
        if (o.r.y >= it.r.b() - 1) below = true;
    }
    if (!above && it.r.y < bot) want = 0;
    else if (!below && it.r.b() > top) want = s->max;
    want = std::max(0.f, std::min(s->max, want));
    if (want != s->pos) scrollTo(*s, want);
}

void Ui::moveFocus(int dir) {
    const Item* cur = nullptr; for (auto& it : items) if (it.id == focus && it.layer == topLayer) cur = &it;
    if (!cur) {   // nothing chosen yet: the first piece of the top layer (on screen if possible)
        const Item* first = nullptr; bool firstSeen = false;   // (the top-left one on screen; else the first)
        for (auto& it : items) {
            if (it.layer != topLayer || !it.focusable) continue;
            bool seen = it.clip.overlaps(it.r) && it.r.y >= it.clip.y - 1;
            if (!first || (seen && !firstSeen) || (seen == firstSeen && (it.r.y < first->r.y - 4 || (std::fabs(it.r.y - first->r.y) <= 4 && it.r.x < first->r.x)))) { first = &it; firstSeen = seen; }
        }
        if (first) { focus = first->id; reveal(*first); }
        return;
    }
    // what lies that way, as a person reads the page: up and down go to the nearest row and the piece in it closest
    // across; left and right stay in the same row if anything there, else the nearest column. Pieces wholly past
    // the edge first; only if none, the ones whose centre is past it (overlapping ones).
    const bool vert = dir == N_UP || dir == N_DOWN;
    const Rect& c = cur->r;
    auto major = [&](const Rect& r, bool strict) -> float {   // how far that way (edge to edge), or -1: not that way
        float d = dir == N_DOWN ? r.y - c.b() : dir == N_UP ? c.y - r.b() : dir == N_RIGHT ? r.x - c.r() : c.x - r.r();
        if (strict) return d >= -4 ? std::max(0.f, d) : -1;
        bool past = dir == N_DOWN ? r.cy() > c.cy() + 1 : dir == N_UP ? r.cy() < c.cy() - 1 : dir == N_RIGHT ? r.cx() > c.cx() + 1 : r.cx() < c.cx() - 1;
        return past ? std::max(0.f, d) : -1;
    };
    auto gapAcross = [&](const Rect& r) { return vert ? std::max(0.f, std::max(r.x - c.r(), c.x - r.r())) : std::max(0.f, std::max(r.y - c.b(), c.y - r.b())); };
    auto centreAcross = [&](const Rect& r) {   // (from a piece wider than these: any of them under it is as close; then the one toward its start)
        float lo = vert ? c.x : c.y, hi = vert ? c.r() : c.b(), m = vert ? r.cx() : r.cy(), half = std::min(hi - lo, vert ? r.w : r.h) / 2;
        float a0 = lo + half, a1 = std::max(a0, hi - half);
        return (m < a0 ? a0 - m : m > a1 ? m - a1 : 0.f) + (m - lo) * 0.01f;
    };
    const Item* best = nullptr;
    // inside a scrolling area, its own pieces first (also those scrolled out of sight: it scrolls to them), then the
    // rest; pieces of another area that are out of its sight don't count
    for (int pass = cur->sc ? 0 : 2; pass < 4 && !best; pass++) {
        const bool strict = pass % 2 == 0, own = pass < 2;
        std::vector<std::pair<const Item*, float>> cand;
        for (auto& it : items) {
            if (it.layer != topLayer || !it.focusable || it.id == cur->id) continue;
            if (own && it.sc != cur->sc) continue;
            if (it.sc && it.sc != cur->sc && !it.clip.overlaps(it.r)) continue;
            // sideways at an edge: stay, don't jump to another row or up to the fixed header
            if (!vert && gapAcross(it.r) > 0 && (!strict || (cur->sc && !it.sc))) continue;
            float m = major(it.r, strict); if (m >= 0) cand.push_back({&it, m});
        }
        if (cand.empty()) continue;
        if (!vert) {   // the same row: pieces level with this one
            const Item* b = nullptr; float bm = 1e30f;
            for (auto& x : cand) if (gapAcross(x.first->r) <= 0) { float s = x.second + centreAcross(x.first->r) * 0.1f; if (s < bm) { bm = s; b = x.first; } }
            if (b) { best = b; break; }
        }
        // the nearest row (or column): what starts within a little of the nearest piece; then the closest across
        const Item* near = nullptr; float nm = 1e30f; for (auto& x : cand) if (x.second < nm) { nm = x.second; near = x.first; }
        float slack = std::max(12.f, std::min((vert ? near->r.h : near->r.w) * 0.5f, 40.f));
        float bs = 1e30f;
        for (auto& x : cand) {
            if (x.second > nm + slack) continue;
            float s = gapAcross(x.first->r) * 3 + centreAcross(x.first->r) * 0.2f + x.second * 0.5f;
            if (s < bs) { bs = s; best = x.first; }
        }
    }
    if (best) { focus = best->id; reveal(*best); animating = true; }
}

void Ui::end() {
    for (int n : navLeft) if (n == N_UP || n == N_DOWN || n == N_LEFT || n == N_RIGHT) moveFocus(n);
    if (in.pad && focus) {
        bool there = false; for (auto& it : items) if (it.id == focus && it.layer == topLayer) there = true;
        if (there) focusMissing = 0;
        else if (++focusMissing > 2) {   // (the focused piece is gone - not just coming next frame: the top-left one)
            focus = 0; focusMissing = 0; moveFocus(N_DOWN);
        }
    }
    // the red outline around the focused piece
    if (focusShown() && !hideFocus) {
        for (auto& it : items) if (it.id == focus && it.layer == topLayer) {
            g.save(); g.clip(Rect(it.clip.x - 6, it.clip.y - 6, it.clip.w + 12, it.clip.h + 12));
            g.rrect(Rect(it.r.x - 5, it.r.y - 5, it.r.w + 10, it.r.h + 10), R4(9), C::none, C::blood, 3);
            g.restore();
            break;
        }
    }
    if (editId) animating = true;   // (the caret blinks)
}

// ---- a text field
void Ui::stopEdit() { if (editId) { editId = 0; if (plat.textInput) plat.textInput(false); } }
bool Ui::editField(uint32_t id, std::string& value, const Rect& r, int maxLen, bool numeric, const std::string& title) {
    item(id, r);
    bool changed = false;
    bool c = clicked(id);
    if (c && editId == id && in.pad && !in.released) { stopEdit(); return false; }   // (A again: done)
    if (c && editId != id) {
        if (plat.prompt) {   // (Switch: the console's keyboard, at once)
            std::string t = value;
            if (plat.prompt(title, t, maxLen, numeric) && t != value) { value = t; changed = true; }
            return changed;
        }
        editId = id; editText = value; caret = editText.size(); caretT = in.now;
        if (plat.textInput) plat.textInput(true);
    }
    if (editId != id) return false;
    // (while typing: Enter / Esc / B / A end it)
    for (size_t i = 0; i < in.text.size();) {
        size_t i0 = i; uint32_t cp = utf8Next(in.text, i);
        std::string ch = in.text.substr(i0, i - i0);
        if (numeric && !(cp >= '0' && cp <= '9') && !(cp == '-' && caret == 0) && cp != '.') continue;
        if (cp < 32) continue;
        if (maxLen > 0) { size_t n = 0; for (size_t k = 0; k < editText.size();) { utf8Next(editText, k); n++; } if ((int)n >= maxLen) break; }
        editText.insert(caret, ch); caret += ch.size(); caretT = in.now;
    }
    for (int k : in.keys) {
        switch (k) {
            case EK_BACK: if (caret > 0) { size_t p = caret - 1; while (p > 0 && ((unsigned char)editText[p] & 0xC0) == 0x80) p--; editText.erase(p, caret - p); caret = p; } break;
            case EK_DEL: if (caret < editText.size()) { size_t p = caret + 1; while (p < editText.size() && ((unsigned char)editText[p] & 0xC0) == 0x80) p++; editText.erase(caret, p - caret); } break;
            case EK_LEFT: if (caret > 0) { caret--; while (caret > 0 && ((unsigned char)editText[caret] & 0xC0) == 0x80) caret--; } break;
            case EK_RIGHT: if (caret < editText.size()) { caret++; while (caret < editText.size() && ((unsigned char)editText[caret] & 0xC0) == 0x80) caret++; } break;
            case EK_HOME: caret = 0; break;
            case EK_END: caret = editText.size(); break;
            case EK_ENTER: submitted = id; if (stayId != id) stopEdit(); break;
            case EK_ESC: stopEdit(); break;
        }
        caretT = in.now;
    }
    if (takeNav(N_BACK)) stopEdit();
    if (editText != value) { value = editText; changed = true; }
    return changed;
}

}  // namespace atlas
