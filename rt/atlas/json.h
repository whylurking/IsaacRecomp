// A small JSON reader for the Atlas's data (atlas_data.inc, made from tools/atlas.html by tools/atlas_gen.js).
// Objects keep their keys' order, as the page's do.
#pragma once
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace atlas {

struct J {
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false; double n = 0; std::string s;
    std::vector<J> a;                                  // array items
    std::vector<std::pair<std::string, J>> o;          // object members, in order
    static const J& none() { static J z; return z; }
    const J& operator[](size_t i) const { return t == ARR && i < a.size() ? a[i] : t == OBJ && i < o.size() ? o[i].second : none(); }   // (objects: the i-th member)
    const std::string& key(size_t i) const { static const std::string e; return t == OBJ && i < o.size() ? o[i].first : e; }
    const J& operator[](const char* k) const { if (t == OBJ) for (auto& m : o) if (m.first == k) return m.second; return none(); }
    const J& operator[](const std::string& k) const { return (*this)[k.c_str()]; }
    bool has(const std::string& k) const { if (t == OBJ) for (auto& m : o) if (m.first == k) return true; return false; }
    size_t size() const { return t == ARR ? a.size() : t == OBJ ? o.size() : 0; }
    std::string str(const std::string& def = "") const {
        if (t == STR) return s;
        if (t == NUM) { char b2[32]; snprintf(b2, sizeof b2, "%.15g", n); return b2; }
        if (t == BOOL) return b ? "true" : "false";
        return def;
    }
    double num(double def = 0) const { return t == NUM ? n : t == STR ? atof(s.c_str()) : t == BOOL ? (b ? 1 : 0) : def; }
    int i(int def = 0) const { return t == NUL ? def : (int)num(def); }
    bool truthy() const { return t == BOOL ? b : t == NUM ? n != 0 : t == STR ? !s.empty() : t != NUL; }

    static J parse(const std::string& text) { size_t p = 0; J v; v.read(text, p); return v; }

private:
    static void ws(const std::string& s, size_t& p) { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) p++; }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
        else { o += (char)(0xF0 | cp >> 18); o += (char)(0x80 | ((cp >> 12) & 63)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
    }
    static std::string readStr(const std::string& s, size_t& p) {
        std::string o; p++;   // (the quote)
        while (p < s.size() && s[p] != '"') {
            char c = s[p++];
            if (c != '\\') { o += c; continue; }
            char e = s[p++];
            switch (e) {
                case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case 'u': {
                    unsigned cp = (unsigned)strtoul(s.substr(p, 4).c_str(), nullptr, 16); p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                        unsigned lo = (unsigned)strtoul(s.substr(p + 2, 4).c_str(), nullptr, 16); p += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp); break;
                }
                default: o += e;
            }
        }
        p++;
        return o;
    }
    void read(const std::string& s, size_t& p) {
        ws(s, p); if (p >= s.size()) return;
        char c = s[p];
        if (c == '{') {
            t = OBJ; p++; ws(s, p);
            if (s[p] == '}') { p++; return; }
            for (;;) {
                ws(s, p); std::string k = readStr(s, p); ws(s, p); p++;   // (':')
                o.emplace_back(k, J()); o.back().second.read(s, p); ws(s, p);
                if (s[p] == ',') { p++; continue; }
                p++; return;
            }
        }
        if (c == '[') {
            t = ARR; p++; ws(s, p);
            if (s[p] == ']') { p++; return; }
            for (;;) { a.emplace_back(); a.back().read(s, p); ws(s, p); if (s[p] == ',') { p++; continue; } p++; return; }
        }
        if (c == '"') { t = STR; this->s = readStr(s, p); return; }
        if (!s.compare(p, 4, "true")) { t = BOOL; b = true; p += 4; return; }
        if (!s.compare(p, 5, "false")) { t = BOOL; b = false; p += 5; return; }
        if (!s.compare(p, 4, "null")) { t = NUL; p += 4; return; }
        t = NUM; char* e = nullptr; n = strtod(s.c_str() + p, &e); p = e - s.c_str();
    }
};

const J& data();   // the whole atlas_data.inc (atlas.cpp)

}  // namespace atlas
