// The Atlas inside the game: rich text from the page's HTML. See html.h.
#include "html.h"
#include <algorithm>
#include <cstring>

namespace atlas {

std::string decodeEntities(const std::string& s) {
    static const struct { const char* e; const char* t; } E[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&nbsp;", "\xC2\xA0"}, {"&mdash;", "\xE2\x80\x94"},
        {"&ndash;", "\xE2\x80\x93"}, {"&hellip;", "\xE2\x80\xA6"}, {"&uarr;", "\xE2\x86\x91"}, {"&darr;", "\xE2\x86\x93"}, {"&larr;", "\xE2\x86\x90"},
        {"&rarr;", "\xE2\x86\x92"}, {"&times;", "\xC3\x97"}, {"&middot;", "\xC2\xB7"}, {"&lsaquo;", "\xE2\x80\xB9"}, {"&rsaquo;", "\xE2\x80\xBA"},
        {"&rsquo;", "\xE2\x80\x99"}, {"&lsquo;", "\xE2\x80\x98"}, {"&ldquo;", "\xE2\x80\x9C"}, {"&rdquo;", "\xE2\x80\x9D"}, {"&minus;", "\xE2\x88\x92"}};
    std::string o; o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { o += s[i]; continue; }
        bool done = false;
        for (auto& e : E) { size_t n = strlen(e.e); if (!s.compare(i, n, e.e)) { o += e.t; i += n - 1; done = true; break; } }
        if (!done && i + 2 < s.size() && s[i + 1] == '#') {
            size_t sc = s.find(';', i); if (sc != std::string::npos && sc - i < 9) {
                unsigned cp = s[i + 2] == 'x' ? (unsigned)strtoul(s.c_str() + i + 3, nullptr, 16) : (unsigned)strtoul(s.c_str() + i + 2, nullptr, 10);
                if (cp < 0x80) o += (char)cp;
                else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 63)); }
                else { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
                i = sc; done = true;
            }
        }
        if (!done) o += '&';
    }
    return o;
}
std::string stripTags(const std::string& h) {
    std::string o; bool in = false;
    for (char c : h) { if (c == '<') in = true; else if (c == '>') in = false; else if (!in) o += c; }
    return decodeEntities(o);
}

std::vector<Block> parseHtml(const std::string& h) {
    std::vector<Block> out; Block cur; Run st; int depthB = 0, depthCode = 0, depthKbd = 0, depthSmall = 0, depthEm = 0, depthMuted = 0;
    std::vector<int> spanMuted;   // (per open span: whether it was "muted")
    auto flush = [&]() {
        // (trim the block's leading / trailing spaces)
        while (!cur.runs.empty() && cur.runs.front().t.find_first_not_of(" \n\t") == std::string::npos) cur.runs.erase(cur.runs.begin());
        if (!cur.runs.empty()) { auto& f = cur.runs.front().t; f.erase(0, f.find_first_not_of(" \n\t")); out.push_back(cur); }
        cur = Block();
    };
    auto text = [&](const std::string& raw) {
        std::string t; bool sp = false;
        for (char c : raw) { if (c == '\n' || c == '\t' || c == '\r' || c == ' ') { if (!sp) t += ' '; sp = true; } else { t += c; sp = false; } }
        if (t.empty()) return;
        Run r; r.t = decodeEntities(t); r.bold = depthB > 0; r.code = depthCode > 0; r.kbd = depthKbd > 0; r.small = depthSmall > 0; r.em = depthEm > 0; r.muted = depthMuted > 0;
        if (!cur.runs.empty() && cur.runs.back().bold == r.bold && cur.runs.back().code == r.code && cur.runs.back().kbd == r.kbd && cur.runs.back().small == r.small && cur.runs.back().muted == r.muted)
            cur.runs.back().t += r.t;
        else cur.runs.push_back(r);
    };
    size_t p = 0;
    while (p < h.size()) {
        size_t lt = h.find('<', p);
        if (lt == std::string::npos) { text(h.substr(p)); break; }
        if (lt > p) text(h.substr(p, lt - p));
        size_t gt = h.find('>', lt); if (gt == std::string::npos) break;
        std::string tag = h.substr(lt + 1, gt - lt - 1); p = gt + 1;
        bool close = !tag.empty() && tag[0] == '/';
        std::string name; for (size_t i = close ? 1 : 0; i < tag.size() && isalnum((unsigned char)tag[i]); i++) name += (char)tolower((unsigned char)tag[i]);
        bool muted = tag.find("muted") != std::string::npos || tag.find("small") != std::string::npos;
        if (name == "p" || name == "div" || name == "ul" || name == "ol" || name == "section" || name == "details" || name == "summary") { flush(); if (!close && (tag.find("small") != std::string::npos || tag.find("muted") != std::string::npos)) { depthMuted++; spanMuted.push_back(1); } else if (close && name == "p" && !spanMuted.empty() && spanMuted.back() == 2) {} continue; }
        if (name == "h4" || name == "h3" || name == "h2") { flush(); if (!close) cur.kind = name == "h4" ? 1 : 3; else flush(); continue; }
        if (name == "li") { flush(); if (!close) cur.kind = 2; continue; }
        if (name == "br") { flush(); continue; }
        if (name == "b" || name == "strong") { depthB += close ? -1 : 1; continue; }
        if (name == "code") { depthCode += close ? -1 : 1; continue; }
        if (name == "kbd") { depthKbd += close ? -1 : 1; continue; }
        if (name == "small") { depthSmall += close ? -1 : 1; continue; }
        if (name == "em" || name == "i") { depthEm += close ? -1 : 1; continue; }
        if (name == "span") { if (!close) { spanMuted.push_back(muted ? 1 : 0); if (muted) depthMuted++; } else if (!spanMuted.empty()) { if (spanMuted.back() == 1) depthMuted--; spanMuted.pop_back(); } continue; }
    }
    flush();
    depthMuted = std::max(0, depthMuted);
    return out;
}

namespace {
struct Word { std::string t; const Run* r; bool spaceBefore; float w; };
Font fontOf(const Run& r) { return r.code || r.kbd ? (r.bold ? MONO_B : MONO) : (r.bold ? HAND_B : HAND); }
float sizeOf(const Run& r, float size) { return r.code || r.kbd ? size * 0.86f : r.small ? size * 0.82f : size; }
// lays out runs in lines of width w: words with their run's style
float layoutRuns(Gfx& g, const std::vector<Run>& runs, float x, float y, float w, float size, Col c, bool draw, int align, float indent) {
    std::vector<Word> words; bool pending = false;
    for (auto& r : runs) {
        size_t i = 0;
        while (i < r.t.size()) {
            if (r.t[i] == ' ') { pending = true; i++; continue; }
            size_t e = r.t.find(' ', i); std::string t = r.t.substr(i, e == std::string::npos ? std::string::npos : e - i);
            words.push_back({t, &r, pending, g.textW(fontOf(r), sizeOf(r, size), t)});
            pending = false; i = e == std::string::npos ? r.t.size() : e;
        }
    }
    // spaces between runs: a run that starts with a space
    float lh = size * 1.4f, cx = 0, cy = 0; std::vector<std::pair<size_t, size_t>> lines; size_t ls = 0;
    float spaceW = g.textW(HAND, size, " ");
    std::vector<float> xs(words.size());
    for (size_t k = 0; k < words.size(); k++) {
        float ww = words[k].w + (words[k].r->kbd ? 10 : words[k].r->code ? 6 : 0);
        float sp = (k > ls && words[k].spaceBefore) ? spaceW : 0;
        if (k > ls && cx + sp + ww > w - indent) { lines.push_back({ls, k}); ls = k; cx = 0; sp = 0; }
        xs[k] = cx + sp; cx += sp + ww;
    }
    lines.push_back({ls, words.size()});
    if (!draw) return lines.size() * lh;
    for (auto& ln : lines) {
        float lw = 0; if (ln.second > ln.first) lw = xs[ln.second - 1] + words[ln.second - 1].w;
        float ox = x + indent + (align == 1 ? (w - indent - lw) / 2 : 0);
        for (size_t k = ln.first; k < ln.second; k++) {
            const Run& r = *words[k].r; float fs = sizeOf(r, size); Col col = r.muted || r.small ? C::inkSoft : c;
            float wx = ox + xs[k];
            if (r.kbd) {
                g.rrect(Rect(wx, y + cy + 2, words[k].w + 10, lh - 4), R4(5), C::paper3, C::ink, 2);
                g.fill(Rect(wx + 2, y + cy + lh - 6, words[k].w + 6, 2), C::ink);
                g.text(fontOf(r), fs, wx + 5, y + cy + (lh - fs * 1.4f) / 2 - 1, words[k].t, col);
            } else if (r.code) {
                g.rrect(Rect(wx, y + cy + 3, words[k].w + 6, lh - 6), R4(3), C::black.alpha(0.07f));
                g.text(fontOf(r), fs, wx + 3, y + cy + (lh - fs * 1.4f) / 2, words[k].t, col);
            } else g.text(fontOf(r), fs, wx, y + cy + (lh - fs * 1.4f) / 2, words[k].t, col);
        }
        cy += lh;
    }
    return lines.size() * lh;
}
}

float drawBlocks(Gfx& g, const std::vector<Block>& bs, float x, float y, float w, float size, Col c, bool draw) {
    float cy = 0;
    for (size_t i = 0; i < bs.size(); i++) {
        auto& b = bs[i];
        if (b.kind == 1 || b.kind == 3) {   // h4 (h3: bigger)
            float fs = b.kind == 3 ? size * 1.25f : size * 1.07f;
            if (i) cy += 8;
            std::vector<Run> rs = b.runs; for (auto& r : rs) r.bold = true;
            cy += layoutRuns(g, rs, x, y + cy, w, fs, c, draw, 0, 0) + 2;
        } else if (b.kind == 2) {
            if (draw) g.ellipse(x + 7, y + cy + size * 0.72f, 2.5f, 2.5f, c);
            cy += layoutRuns(g, b.runs, x, y + cy, w, size, c, draw, 0, 20);
        } else {
            cy += layoutRuns(g, b.runs, x, y + cy, w, size, c, draw, 0, 0) + 6;
        }
    }
    return cy;
}
float drawRich(Gfx& g, const std::string& html, float x, float y, float w, float size, Col c, bool draw, int align) {
    auto bs = parseHtml(html); float cy = 0;
    for (auto& b : bs) cy += layoutRuns(g, b.runs, x, y + cy, w, size, c, draw, align, 0);
    return cy;
}

}  // namespace atlas
