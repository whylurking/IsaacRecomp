// The Atlas inside the game: the page's shared pieces. See widgets.h. Sizes and colours are the page's CSS.
#include "widgets.h"
#include "app.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace atlas {

// ---- little animations
namespace { struct Anim { float v = -1; double t = -1; }; std::unordered_map<uint32_t, Anim> g_anim; double g_last = 0; }
float ease(Ui& u, uint32_t id, float target, float speed) {
    Anim& a = g_anim[id];
    if (a.v < 0) a.v = target;
    double dt = std::min(0.05, std::max(0.0, u.in.now - (a.t < 0 ? u.in.now : a.t))); a.t = u.in.now;
    if (std::fabs(a.v - target) > 0.002f) { a.v += (target - a.v) * (float)std::min(1.0, dt * speed); u.anim(); } else a.v = target;
    (void)g_last;
    return a.v;
}
void trigger(Ui& u, uint32_t id) { g_anim[id ^ 0x5bd1e995u].t = u.in.now; g_anim[id ^ 0x5bd1e995u].v = 1; u.anim(); }
float flash(Ui& u, uint32_t id, double dur) {
    auto it = g_anim.find(id ^ 0x5bd1e995u); if (it == g_anim.end() || it->second.t < 0) return 0;
    double k = (u.in.now - it->second.t) / dur;
    if (k >= 1 || k < 0) { it->second.t = -1; return 0; }
    u.anim(); return (float)(1 - k);
}

// ---- .btn
float btnH(int kind) { return kind & B_ROUND ? 42 : kind & B_SM ? 14 + 9 + 4 : 16 + 16 + 6; }
float btnW(Gfx& g, const std::string& label, int kind) {
    if (kind & B_ROUND) return 42;
    if (kind & B_SM) return g.textW(HAND_B, 14, label) + 18 + 4;
    return g.textW(HAND_B, 16, label) + 28 + 6;
}
bool btn(Ui& u, uint32_t id, const Rect& r0, const std::string& label, int kind, bool disabled) {
    Gfx& g = u.g; u.item(id, r0, !disabled);
    bool hv = !disabled && u.hovered(id), dn = !disabled && u.held(id);
    Rect r = r0;
    g.save();
    if (dn) { g.translate(0, 2); g.scaleAt(0.97f, r.cx(), r.cy()); }
    if (disabled) g.opacity(0.4f);
    int k = kind & 3; bool sm = kind & B_SM, round = kind & B_ROUND;
    float bw = sm ? 2 : 3; R4 rad = round ? R4(r.h / 2) : kR;
    Col bg = C::black, fg = C::paper2, bd = C::black;
    if (k == B_GHOST) { bg = hv ? C::black.alpha(0.08f) : C::none; fg = C::ink; }
    else if (k == B_DANGER) { bg = hv ? C::blood : C::none; fg = hv ? C::paper2 : C::blood; bd = C::blood; }
    else if (hv) { bg = C::blood; bd = C::blood; }
    g.rrect(r, rad, bg, bd, bw);
    float fs = round ? 20 : sm ? 14 : 16;
    g.text(HAND_B, fs, r.cx(), r.cy() - fs * 0.7f + (round ? 0 : 1), label, fg, 1);
    g.restore();
    return !disabled && u.clicked(id);
}
bool backBtn(Ui& u, uint32_t id, const Rect& r) {
    Gfx& g = u.g; u.item(id, r);
    bool hv = u.hovered(id);
    float t = ease(u, id, hv ? 1.f : 0.f, 18);
    g.save(); g.rotate(-10 * t, r.cx(), r.cy()); g.scaleAt(1 + 0.08f * t, r.cx(), r.cy());
    g.rrect(r, R4(r.w / 2), hv ? C::white : C::paper3, C::black, 3);
    g.iconNamed("back", Rect(r.cx() - 12, r.cy() - 12, 24, 24));
    g.restore();
    return u.clicked(id);
}

// ---- .tab
float tabW(Gfx& g, const std::string& label, const std::string& n) { return g.textW(HAND_B, 15, label) + (n.empty() ? 0 : 4 + g.textW(HAND, 15, n)) + 26 + 4; }
bool tab(Ui& u, uint32_t id, const Rect& r, const std::string& label, const std::string& n, bool sel) {
    Gfx& g = u.g; u.item(id, r);
    bool hv = u.hovered(id);
    g.rrect(r, R4(14, 11, 13, 12), sel ? C::black : hv ? C::black.alpha(0.07f) : C::none, C::black, 2);
    Col fg = sel ? C::paper2 : C::ink;
    float x = r.x + 15, y = r.cy() - 15 * 0.7f + 1;
    g.text(HAND_B, 15, x, y, label, fg);
    if (!n.empty()) g.text(HAND, 15, x + g.textW(HAND_B, 15, label) + 4, y, n, fg.alpha(0.7f));
    return u.clicked(id);
}
float tabRow(Ui& u, const std::string& idBase, float x, float y, float w, const std::vector<std::pair<std::string, std::string>>& tabs,
             const std::vector<std::string>& counts, std::string& sel, bool draw) {
    float cx = x, cy = y, h = 34;
    for (size_t i = 0; i < tabs.size(); i++) {
        std::string n = i < counts.size() ? counts[i] : "";
        float tw = tabW(u.g, tabs[i].second, n);
        if (cx > x && cx + tw > x + w) { cx = x; cy += h + 6; }
        if (draw && tab(u, hid(idBase + tabs[i].first), Rect(cx, cy, tw, h), tabs[i].second, n, sel == tabs[i].first)) sel = tabs[i].first;
        cx += tw + 6;
    }
    return cy + h - y;
}

// ---- .switch
bool switchW(Ui& u, uint32_t id, const Rect& r, bool& on, bool sm, bool focusable) {
    Gfx& g = u.g; u.item(id, r, focusable);
    bool changed = false;
    if (u.clicked(id)) { on = !on; changed = true; }
    float W = sm ? 48 : 60, H = sm ? 26 : 32, K = sm ? 16 : 20, B = sm ? 2.5f : 3;
    Rect t(r.x, r.y + (r.h - H) / 2, W, H);
    float k = ease(u, id, on ? 1.f : 0.f, 14);
    bool hv = u.hovered(id), dn = u.held(id);
    Col track = mix(hv && !on ? hex(0xc8beaf) : hex(0xd3cabd), C::blood, k);
    g.rrect(t, R4(H / 2), track, C::black, B);
    g.save(); g.clip(t.inset(B)); g.fill(Rect(t.x, t.y + B, t.w, 3), C::black.alpha(0.13f + 0.12f * k)); g.restore();   // (inset shadow)
    float x0 = t.x + (H - K) / 2, x1 = t.x + W - (H + K) / 2, kw = K + (dn ? 5 : 0);
    float kx = x0 + (x1 - x0) * k - (dn && on ? 5 : 0);
    Rect kn(kx, t.cy() - K / 2, kw, K);
    g.rrect(Rect(kn.x, kn.y + 2, kn.w, kn.h), R4(K / 2), C::black.alpha(0.25f));
    g.rrect(kn, R4(K / 2), mix(C::paper3, C::white, k), C::black, B);
    return changed;
}

// ---- .tog
float togH(Gfx& g, float w, const std::string& title, const std::string& sub) {
    float tw = w - 34 - 10 - 4;
    float h = g.wrap(HAND, 16, title, tw).size() * 16 * 1.1f + (sub.empty() ? 0 : g.wrap(HAND, 12, sub, tw).size() * 12 * 1.1f) + 10 + 4;
    return std::max(40.f, h);
}
bool tog(Ui& u, uint32_t id, const Rect& r, bool& on, const std::string& title, const std::string& sub, bool disabled) {
    Gfx& g = u.g; u.item(id, r, !disabled);
    bool changed = false;
    if (!disabled && u.clicked(id)) { on = !on; changed = true; }
    if (!g.visible(r)) return changed;
    g.save(); if (disabled) g.opacity(0.5f);
    g.rrect(r, R4(6, 9, 7, 8), on ? mix(C::paper3, C::flesh, 0.3f) : C::paper3, on ? C::blood : hex(0x8d8780), 2);
    Rect bx(r.x + 9, r.cy() - 8, 20, 20);   // (::before: content-box, 16 + its border; margin-top -8)
    g.rrect(bx, R4(4, 6, 4, 5), C::white, C::black, 2);
    if (on) g.rrect(bx.inset(5), R4(1.5f), C::blood);   // (checked: blood inside a 3px white ring)
    float tw = r.w - 34 - 10 - 4;
    auto tl = g.wrap(HAND, 16, title, tw); auto sl = sub.empty() ? std::vector<std::string>() : g.wrap(HAND, 12, sub, tw);
    float th = tl.size() * 16 * 1.1f + sl.size() * 12 * 1.1f, y = r.cy() - th / 2;
    for (auto& l : tl) { g.text(HAND, 16, r.x + 34, y - 16 * 0.15f, l, C::ink); y += 16 * 1.1f; }
    for (auto& l : sl) { g.text(HAND, 12, r.x + 34, y - 12 * 0.15f, l, C::inkSoft); y += 12 * 1.1f; }
    g.restore();
    return changed;
}
// the small line under a tick card's title: "#id" then the text after it, the first line after the id, the rest full width
static std::vector<std::string> togSub(Gfx& g, const std::string& id, const std::string& sub, float tw, float& mw) {
    mw = id.empty() ? 0 : g.textW(MONO, 11, id) + g.textW(HAND, 12, " ");
    if (sub.empty()) return id.empty() ? std::vector<std::string>() : std::vector<std::string>{""};
    auto first = g.wrap(HAND, 12, sub, tw - mw);
    if (first.size() <= 1) return first;
    size_t at = sub.find(first[0]); at = at == std::string::npos ? first[0].size() : at + first[0].size();
    while (at < sub.size() && sub[at] == ' ') at++;
    auto rest = g.wrap(HAND, 12, sub.substr(at), tw);
    std::vector<std::string> o{first[0]}; o.insert(o.end(), rest.begin(), rest.end());
    return o;
}
float togBH(Gfx& g, float w, const std::string& title, const std::string& id, const std::string& sub) {
    float tw = w - 34 - 10 - 4, mw;
    float h = g.wrap(HAND_B, 15, title, tw).size() * 15 * 1.15f;
    h += togSub(g, id, sub, tw, mw).size() * 12 * 1.1f;
    return std::max(44.f, h + 10 + 4);
}
bool togB(Ui& u, uint32_t uid, const Rect& r, bool& on, const std::string& title, const std::string& id, const std::string& sub, bool disabled) {
    Gfx& g = u.g; u.item(uid, r, !disabled);
    bool changed = false;
    if (!disabled && u.clicked(uid)) { on = !on; changed = true; }
    if (!g.visible(r)) return changed;
    g.save(); if (disabled) g.opacity(0.5f);
    g.rrect(r, R4(6, 9, 7, 8), on ? mix(C::paper3, C::flesh, 0.3f) : C::paper3, on ? C::blood : hex(0x8d8780), 2);
    Rect bx(r.x + 9, r.cy() - 8, 20, 20);
    g.rrect(bx, R4(4, 6, 4, 5), C::white, C::black, 2);
    if (on) g.rrect(bx.inset(5), R4(1.5f), C::blood);
    float tw = r.w - 34 - 10 - 4;
    auto tl = g.wrap(HAND_B, 15, title, tw);
    float mw;
    auto sl = togSub(g, id, sub, tw, mw);
    float th = tl.size() * 15 * 1.15f + sl.size() * 12 * 1.1f, y = r.cy() - th / 2;
    for (auto& l : tl) { g.text(HAND_B, 15, r.x + 34, y - 15 * 0.125f, l, C::ink); y += 15 * 1.15f; }
    if (!sl.empty()) {
        if (!id.empty()) g.text(MONO, 11, r.x + 34, y - 12 * 0.15f + 0.5f, id, C::inkSoft);
        for (size_t i = 0; i < sl.size(); i++) { g.text(HAND, 12, r.x + 34 + (i == 0 ? mw : 0), y - 12 * 0.15f, sl[i], C::inkSoft); y += 12 * 1.1f; }
    }
    g.restore();
    return changed;
}
bool tick(Ui& u, uint32_t id, const Rect& r, bool& on) {
    Gfx& g = u.g; u.item(id, r);
    bool changed = false;
    if (u.clicked(id)) { on = !on; changed = true; }
    Rect b(r.cx() - 11, r.cy() - 11, 22, 22);
    if (on) {
        g.rrect(b, R4(4), C::blood);
        g.path("M" + std::to_string(b.x + 5) + " " + std::to_string(b.y + 11.5f) + "L" + std::to_string(b.x + 9.5f) + " " + std::to_string(b.y + 16) + "L" + std::to_string(b.x + 17) + " " + std::to_string(b.y + 6.5f),
               C::none, C::white, 3);
    } else g.rrect(b, R4(4), C::white, hex(0x767676), 1.5f);
    return changed;
}

// ---- a range
bool slider(Ui& u, uint32_t id, const Rect& r, double& v, double lo, double hi, double step) {
    Gfx& g = u.g; u.item(id, r);
    bool changed = false; double old = v;
    float x0 = r.x + 8, x1 = r.r() - 8;
    if (u.held(id) || (u.active == id && u.in.down && !u.in.touch)) {
        double k = std::max(0.f, std::min(1.f, (u.in.mx - x0) / (x1 - x0)));
        v = lo + k * (hi - lo);
    }
    if (u.focused(id) && u.in.pad) {
        if (u.takeNav(N_LEFT)) v -= step;
        if (u.takeNav(N_RIGHT)) v += step;
    }
    if (step > 0) v = lo + std::round((v - lo) / step) * step;
    v = std::max(lo, std::min(hi, v));
    if (std::fabs(v - old) > 1e-9) changed = true;
    (void)u.clicked(id);
    float k = (float)((v - lo) / (hi - lo));
    float cy = r.cy();
    g.rrect(Rect(x0, cy - 3, x1 - x0, 6), R4(3), hex(0xefefef), hex(0xb2b2b2), 1);
    g.rrect(Rect(x0, cy - 3, (x1 - x0) * k, 6), R4(3), C::blood);
    g.ellipse(x0 + (x1 - x0) * k, cy, 8, 8, C::blood);
    return changed;
}

// ---- .in
bool field(Ui& u, uint32_t id, const Rect& r, std::string& v, int maxLen, bool numeric, const std::string& title, Font f, float size, int align) {
    Gfx& g = u.g;
    bool editing = u.editId == id;
    g.rrect(r, R4(5), C::paper3, editing ? C::black : hex(0x8d8780), 2);
    bool ch = u.editField(id, v, r, maxLen, numeric, title);
    g.save(); g.clip(r.inset(2));
    const std::string& t = editing ? u.editText : v;
    float tw = g.textW(f, size, t), tx = align == 2 ? r.r() - 9 - tw : r.x + 9;
    float ty = r.cy() - size * 0.7f;
    if (editing) {   // (keep the caret in view)
        float cw = g.textW(f, size, t.substr(0, u.caret));
        if (tx + cw > r.r() - 9) tx = r.r() - 9 - cw;
    }
    g.text(f, size, tx, ty, t, C::ink);
    if (editing && std::fmod(u.in.now - u.caretT, 1.0) < 0.55) {
        float cx = tx + g.textW(f, size, t.substr(0, u.caret));
        g.fill(Rect(cx, r.y + 5, 2, r.h - 10), C::ink);
    }
    g.restore();
    return ch;
}

// ---- .sec
float secHead(Gfx& g, float x, float y, float w, const std::string& label, const std::string& badge, bool first, const std::string& icon) {
    float top = first ? 4 : 26, fs = 21, tx = x;
    if (!icon.empty()) { g.iconNamed(icon, Rect(x, y + top - 4, 34, 34)); tx += 44; }
    g.text(HAND_B, fs, tx, y + top - 2, label, C::ink);
    float lx = tx + g.textW(HAND_B, fs, label) + 10;
    if (!badge.empty()) { g.text(HAND, 14, lx, y + top + 4, badge, C::inkSoft); lx += g.textW(HAND, 14, badge) + 10; }
    float ly = y + top + fs * 0.85f;
    g.save(); g.rotate(-0.3f, (lx + x + w) / 2, ly);
    g.rrect(Rect(lx, ly, x + w - lx, 3), R4(2), C::black);
    g.restore();
    return top + fs * 1.1f + 10;
}
float para(Gfx& g, float x, float y, float w, const std::string& t, Font f, float size, Col c, float lh, int align, int maxLines, bool draw) {
    auto ls = g.wrap(f, size, t, w);
    if (maxLines > 0 && (int)ls.size() > maxLines) {
        ls.resize(maxLines);
        std::string& l = ls.back();
        while (!l.empty() && g.textW(f, size, l + "\xE2\x80\xA6") > w) { l.pop_back(); while (!l.empty() && ((unsigned char)l.back() & 0xC0) == 0x80) l.pop_back(); }
        l += "\xE2\x80\xA6";
    }
    if (draw) for (size_t i = 0; i < ls.size(); i++) g.text(f, size, align == 1 ? x + w / 2 : x, y + i * size * lh + (lh - 1.4f) * size / 2, ls[i], c, align);
    return ls.size() * size * lh;
}
void card(Gfx& g, const Rect& r, bool off) {
    R4 rad(6, 12, 8, 14);
    if (off) { g.rrect(r, rad, C::none, hex(0x9e9586), 3, 7, 5); return; }
    g.shadow(r, rad, 4, 5, C::black.alpha(0.14f));
    g.rrect(r, rad, C::paper2, C::black, 3);
}
float chip(Gfx& g, float x, float y, const std::string& t, Col fg, Col bg, Col border, Font f, float size) {
    float w = g.textW(f, size, t) + 14, h = size + 9;
    g.rrect(Rect(x, y, w, h), R4(h / 2), bg, border, 2);
    g.text(f, size, x + 7, y + 4.5f - size * 0.2f, t, fg);
    return w;
}
float dropzoneH(Gfx& g, float w, const std::string& sub, bool sm) {
    float pic = sm ? 58 : 88, pad = sm ? 18 : 30;
    float subH = sub.empty() ? 0 : 6 + para(g, 0, 0, w - 40, sub, HAND, 14, C::ink, 1.4f, 1, 0, false);
    return pad * 2 + 8 + pic + 6 + (sm ? 18 : 21) * 1.4f + subH;
}
bool dropzone(Ui& u, uint32_t id, const Rect& r, const std::string& icon, const std::string& title, const std::string& sub, bool sm) {
    Gfx& g = u.g; u.item(id, r);
    bool hv = u.hovered(id) || (u.focused(id) && u.in.pad);
    float t = ease(u, id, hv ? 1.f : 0.f, 14);
    float pic = sm ? 58 : 88, pad = sm ? 18 : 30, fs = sm ? 18 : 21;
    g.save(); if (u.held(id)) g.scaleAt(0.99f, r.cx(), r.cy());
    if (t > 0) g.rrect(r, R4(14, 9, 16, 10), Col(201 / 255.f, 150 / 255.f, 148 / 255.f, 0.18f * t));
    g.rrect(r, R4(14, 9, 16, 10), C::none, mix(hex(0x8d8780), C::blood, t), 4, 10, 6);
    float y = r.y + pad + 4;
    Rect pr(r.cx() - pic / 2, y, pic, pic);
    g.save(); g.rotate(-6 * t, pr.cx(), pr.cy()); g.scaleAt(1 + 0.08f * t, pr.cx(), pr.cy()); g.iconNamed(icon, pr); g.restore();
    y += pic + 6;
    g.text(HAND_B, fs, r.cx(), y, title, C::ink, 1); y += fs * 1.4f + 6;
    if (!sub.empty()) para(g, r.x + 20, y, r.w - 40, sub, HAND, 14, C::inkSoft, 1.4f, 1);
    g.restore();
    return u.clicked(id);
}
float statTiles(Gfx& g, float x, float y, float w, const std::vector<std::pair<std::string, std::string>>& tl, bool draw, float minW) {
    if (tl.empty()) return 0;
    const float gap = 12;
    int cols = std::max(1, std::min((int)tl.size(), (int)((w + gap) / (minW + gap))));
    float cw = (w - (cols - 1) * gap) / cols, y0 = y;
    for (size_t r0 = 0; r0 < tl.size(); r0 += cols) {
        float rh = 0;
        for (size_t i = r0; i < std::min(tl.size(), r0 + cols); i++)
            rh = std::max(rh, 10 + 28 * 1.1f + para(g, 0, 0, cw - 24, tl[i].second, HAND, 14, C::ink, 1.4f, 0, 0, false) + 8);
        if (draw) for (size_t i = r0; i < std::min(tl.size(), r0 + cols); i++) {
            Rect r(x + (i - r0) * (cw + gap), y, cw, rh);
            float rot = i % 3 == 2 ? -0.4f : i % 2 ? 1.2f : -1.f;
            g.save(); g.rotate(rot, r.cx(), r.cy());
            g.shadow(r, R4(3), 0, 2, C::black.alpha(0.18f));
            g.rrect(r, R4(3), i % 2 ? C::paper3 : hex(0xefe3b5));
            {   // (a value "1\x01/7": the part after \x01 small, as <small>)
                const std::string& v = tl[i].first; size_t sp = v.find('\x01');
                g.text(HAND_B, 28, r.x + 12, r.y + 10 + (1.1f - 1.4f) * 14, v.substr(0, sp), C::ink);
                if (sp != std::string::npos) g.text(HAND, 28 * 0.55f, r.x + 12 + g.textW(HAND_B, 28, v.substr(0, sp)), r.y + 10 + (1.1f - 1.4f) * 14 + 28 * 1.4f * 0.5f - 28 * 0.55f * 0.12f, v.substr(sp + 1), C::inkSoft);
            }
            para(g, r.x + 12, r.y + 10 + 28 * 1.1f, cw - 24, tl[i].second, HAND, 14, C::inkSoft);
            g.restore();
        }
        y += rh + gap;
    }
    return y - gap - y0;
}
float textsW(Gfx& g, const std::vector<std::string>& t, Font f, float size) { float w = 0; for (auto& s : t) w = std::max(w, g.textW(f, size, s)); return w; }
bool selectBox(Ui& u, App& app, uint32_t id, const Rect& r, int& idx, const std::vector<std::string>& opts, bool big) {
    Gfx& g = u.g; u.item(id, r);
    bool hv = u.hovered(id);
    if (big) g.rrect(r, R4(9, 12, 8, 11), hv ? C::white : C::paper2, C::black, 3);
    else g.rrect(r, R4(5), C::paper3, hex(0x8d8780), 2);
    float fs = big ? 16 : 16;
    g.save(); g.clip(r.inset(3, 2));
    g.text(big ? HAND_B : HAND, fs, r.x + 12, r.cy() - fs * 0.7f + 1, idx >= 0 && idx < (int)opts.size() ? opts[idx] : "", big ? hex(0x111111) : C::ink);
    g.restore();
    // the arrow (.pr-sel::after)
    float ax = r.r() - 16, ay = r.cy() - 3;
    g.path("M" + std::to_string(ax - 5) + " " + std::to_string(ay - 2) + "L" + std::to_string(ax) + " " + std::to_string(ay + 3) + "L" + std::to_string(ax + 5) + " " + std::to_string(ay - 2),
           C::none, C::black, big ? 3 : 2);
    if (u.clicked(id)) {
        Rect sr = u.screen(r);
        app.openList(id, opts, idx, sr);
    }
    int res = app.listResult(id);
    if (res >= 0 && res != idx) { idx = res; return true; }
    return false;
}

}  // namespace atlas
