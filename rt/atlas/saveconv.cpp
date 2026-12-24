// The Atlas inside the game: the saves' formats. A port of tools/atlas.html's IsaacConv (keep them in step).
#include "saveconv.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace atlas {
namespace conv {

Kind detect(const std::string& b) {
    if (b.size() > 9 && (unsigned char)b[0] == 0 && (unsigned char)b[1] == 0xbf) return K_FLASH;
    if (b.size() >= 8 && b.compare(0, 8, "ISAACSO1") == 0) return K_RECOMP;
    return K_UNKNOWN;
}
const char* recompFile(const std::string& g) { return g == "og" ? "isaac_og_save.sol" : g == "eternal" ? "isaac_eternal_save.sol" : "isaac_save.sol"; }
std::string versionFromName(const std::string& name) {
    std::string n = name; for (auto& c : n) c = (char)tolower((unsigned char)c);
    if (n.find("eternal") != std::string::npos) return "eternal";
    if (n.find("_og") != std::string::npos || n.find("original") != std::string::npos) return "og";
    if (n.find("isaac_save") != std::string::npos || n.find("wotl") != std::string::npos) return "wotl";
    return "";
}

// ---- Flash LSO (AMF0) reader
namespace {
struct Rd {
    const std::string& b; size_t p = 0; std::string err;
    explicit Rd(const std::string& s) : b(s) {}
    bool need(size_t n) { if (p + n > b.size()) { if (err.empty()) err = "The Flash file is cut short."; return false; } return true; }
    unsigned u8() { if (!need(1)) return 0; return (unsigned char)b[p++]; }
    unsigned u16() { if (!need(2)) return 0; unsigned v = (unsigned char)b[p] << 8 | (unsigned char)b[p + 1]; p += 2; return v; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = (uint32_t)(unsigned char)b[p] << 24 | (uint32_t)(unsigned char)b[p + 1] << 16 | (uint32_t)(unsigned char)b[p + 2] << 8 | (unsigned char)b[p + 3]; p += 4; return v; }
    double f64() { if (!need(8)) return 0; uint64_t x = 0; for (int i = 0; i < 8; i++) x = x << 8 | (unsigned char)b[p + i]; p += 8; double d; memcpy(&d, &x, 8); return d; }
    std::string str() { unsigned n = u16(); if (!need(n)) return ""; std::string s = b.substr(p, n); p += n; return s; }
    std::string lstr() { uint32_t n = u32(); if (!need(n)) return ""; std::string s = b.substr(p, n); p += n; return s; }
    static bool digits(const std::string& k) { if (k.empty()) return false; for (char c : k) if (c < '0' || c > '9') return false; return true; }
    void pairs(V& target, bool isArr, int depth) {
        for (;;) {
            if (!err.empty()) return;
            std::string k = str();
            if (k.empty() && p < b.size() && b[p] == 9) { p++; return; }
            V v = val(depth + 1);
            if (isArr) { if (digits(k) && k.size() < 10) target.set(atoi(k.c_str()), v); }
            else target.put(k, v);
        }
    }
    V val(int depth) {
        V v;
        if (depth > 60) { err = "The Flash file is nested too deeply."; return v; }
        unsigned t = u8(); if (!err.empty()) return v;
        switch (t) {
        case 0: return V::num(f64());
        case 1: return V::boolean(u8() != 0);
        case 2: return V::str(str());
        case 3: { V o = V::obj(); pairs(o, false, depth); return o; }
        case 5: v.t = V::NUL; return v;
        case 6: v.t = V::UNDEF; return v;
        case 8: { V a = V::arr((int)u32()); pairs(a, true, depth); return a; }
        case 10: { uint32_t n = u32(); V s = V::arr((int)n); for (uint32_t i = 0; i < n && err.empty(); i++) { V x = val(depth + 1); if (x.t != V::UNDEF) s.set((int)i, x); } return s; }
        case 11: { double d = f64(); need(2); p += 2; return V::num(d); }
        case 12: return V::str(lstr());
        }
        err = "Unsupported data type (" + std::to_string(t) + ") in the Flash file.";
        return v;
    }
};
}  // namespace

bool readFlash(const std::string& b, V& out, std::string& err) {
    if (b.size() < 20 || (unsigned char)b[0] != 0 || (unsigned char)b[1] != 0xbf || b.compare(6, 4, "TCSO") != 0) { err = "This is not a Flash .sol file."; return false; }
    Rd r(b); r.p = 16;
    r.str(); r.p += 4;   // (the shared object's name + the AMF version)
    V props = V::obj();
    while (r.p < b.size() && r.err.empty()) { std::string key = r.str(); V v = r.val(0); props.put(key, v); r.p++; }
    if (!r.err.empty()) { err = r.err; return false; }
    out = props; return true;
}

// ---- Flash LSO (AMF0) writer
namespace {
struct Wr {
    std::string o;
    void b(unsigned x) { o += (char)(x & 255); }
    void u16(unsigned x) { b(x >> 8); b(x); }
    void u32(uint32_t x) { b(x >> 24); b(x >> 16); b(x >> 8); b(x); }
    void key(const std::string& k) { u16((unsigned)k.size()); o += k; }
    void num(double x) { uint64_t u; memcpy(&u, &x, 8); b(0); for (int i = 7; i >= 0; i--) b((unsigned)(u >> (i * 8))); }
};
// an array as it's written: [index, value] in order (missing: undefined)
struct Entries { int len; std::vector<std::pair<int, V>> e; };
void wval(Wr& w, const V& v);
void wentries(Wr& w, const Entries& es) {
    w.b(8); w.u32((uint32_t)es.len);
    for (auto& e : es.e) { w.key(std::to_string(e.first)); wval(w, e.second); }
    w.u16(0); w.b(9);
}
V undef() { V v; v.t = V::UNDEF; return v; }
void wval(Wr& w, const V& v) {
    switch (v.t) {
    case V::BOOL: w.b(1); w.b(v.b ? 1 : 0); break;
    case V::NUM: w.num(v.n); break;
    case V::STR: if (v.s.size() > 65535) { w.b(12); w.u32((uint32_t)v.s.size()); } else { w.b(2); w.u16((unsigned)v.s.size()); } w.o += v.s; break;
    case V::NUL: w.b(5); break;
    case V::ARR: {   // (nested arrays: every slot)
        Entries es{v.len, {}};
        for (int i = 0; i < v.len; i++) es.e.push_back({i, v.has(i) ? v.slots[i] : undef()});
        wentries(w, es);
        break;
    }
    case V::OBJ: w.b(3); for (size_t i = 0; i < v.keys.size(); i++) { w.key(v.keys[i]); wval(w, v.vals[i]); } w.u16(0); w.b(9); break;
    default: w.b(6); break;
    }
}
}  // namespace

std::string writeFlash(const V& s) {
    Wr body;
    auto flashArray = [&](const std::string& k, const V& a) {
        Entries r{a.len, {}};
        if (k == "lockor") { for (int i = a.len - 1; i >= 0; i--) if (a.has(i)) r.e.push_back({i, a.slots[i]}); }
        else if (k == "ulock") {
            std::set<int> seen; const V* lo = s.get("lockor");
            if (lo && lo->t == V::ARR) for (int j = lo->len - 1; j >= 0; j--) {
                if (!lo->has(j)) continue;
                const V& x = lo->slots[j]; int id = x.t == V::NUM ? (int)x.n : atoi(x.s.c_str());
                if (a.has(id) && !seen.count(id)) { seen.insert(id); r.e.push_back({id, a.slots[id]}); }
            }
            for (int id = 0; id < (int)a.slots.size(); id++) if (a.has(id) && !seen.count(id)) r.e.push_back({id, a.slots[id]});
        } else {
            bool zeroHole = k == "cols" || k == "boss" || k == "lcomp" || k == "mwin";
            for (int n = 0; n < a.len; n++) {
                V v = a.has(n) ? a.slots[n] : undef();
                if (v.t == V::UNDEF || v.t == V::NUL || (zeroHole && v.t == V::BOOL && !v.b)) v = zeroHole ? V::num(0) : undef();
                r.e.push_back({n, v});
            }
        }
        return r;
    };
    for (size_t i = 0; i < s.keys.size(); i++) {
        const std::string& k = s.keys[i]; V v = s.vals[i];
        body.key(k);
        if (k == "qqal") { if (v.t == V::NUL || v.t == V::UNDEF || (v.t == V::STR && v.s == "MEDIUM")) v = V::str("AUTO"); wval(body, v); }
        else if (v.t == V::ARR) wentries(body, flashArray(k, v));
        else wval(body, v);
        body.b(0);
    }
    // (the Flash game restores some stats from a backup file, serial.txt, unless "cocks" is set)
    if (!s.get("cocks")) { body.key("cocks"); wval(body, V::boolean(true)); body.b(0); }
    Wr head;
    head.o += "TCSO"; for (unsigned x : {0u, 4u, 0u, 0u, 0u, 0u}) head.b(x);
    head.u16(2); head.b(0x73); head.b(0x6f); head.u32(0);
    Wr out; out.b(0); out.b(0xbf); out.u32((uint32_t)(head.o.size() + body.o.size()));
    return out.o + head.o + body.o;
}

// ---- IsaacRecomp (ISAACSO1): n<number>; t f z(null) u(undefined) s<bytes>:<utf-8> a<count>:<values...> o<count>:<keylen>:<key><value>...
namespace {
struct RRd {
    const std::string& b; size_t p = 8; std::string err;
    explicit RRd(const std::string& s) : b(s) {}
    long long num(char term) {
        size_t e = b.find(term, p);
        if (e == std::string::npos) { err = "The IsaacRecomp save is cut short."; return 0; }
        long long n = atoll(b.substr(p, e - p).c_str()); p = e + 1; return n;
    }
    std::string bytes(long long n) { if (n < 0 || p + (size_t)n > b.size()) { err = "The IsaacRecomp save is cut short."; return ""; } std::string s = b.substr(p, (size_t)n); p += (size_t)n; return s; }
    V val(int depth) {
        V v;
        if (depth > 40) { err = "The IsaacRecomp save is nested too deeply."; return v; }
        if (p >= b.size()) { err = "The IsaacRecomp save is cut short."; return v; }
        char c = b[p++];
        switch (c) {
        case 'u': v.t = V::UNDEF; return v;
        case 'z': v.t = V::NUL; return v;
        case 't': return V::boolean(true);
        case 'f': return V::boolean(false);
        case 'n': {
            size_t e = b.find(';', p); if (e == std::string::npos) { err = "The IsaacRecomp save is cut short."; return v; }
            std::string t = b.substr(p, e - p); p = e + 1;
            std::string l = t; for (auto& ch : l) ch = (char)tolower((unsigned char)ch);
            double x;
            if (l.find("inf") != std::string::npos) x = t[0] == '-' ? -INFINITY : INFINITY;
            else if (l.find("nan") != std::string::npos || l.find("ind") != std::string::npos) x = NAN;
            else { char* end; x = strtod(t.c_str(), &end); if (end == t.c_str() || *end) x = t.empty() ? 0 : NAN; }
            return V::num(x);
        }
        case 's': { long long n = num(':'); return V::str(bytes(n)); }
        case 'a': { long long len = num(':'); V a = V::arr((int)len); for (long long i = 0; i < len && err.empty(); i++) { V x = val(depth + 1); if (x.t != V::UNDEF) a.set((int)i, x); } return a; }
        case 'o': { long long cnt = num(':'); V o = V::obj(); for (long long j = 0; j < cnt && err.empty(); j++) { std::string k = bytes(num(':')); o.put(k, val(depth + 1)); } return o; }
        }
        err = std::string("Unexpected data \"") + c + "\" in the IsaacRecomp save.";
        return v;
    }
};
// a number as JavaScript's String(n) writes it
std::string jsNumber(double x) {
    if (std::isnan(x)) return "NaN";
    if (std::isinf(x)) return x < 0 ? "-Infinity" : "Infinity";
    if (x == 0) return "0";
    char buf[64];
    int prec = 1;
    for (; prec <= 17; prec++) { snprintf(buf, sizeof buf, "%.*e", prec - 1, x); if (strtod(buf, nullptr) == x) break; }
    // digits and exponent
    std::string m = buf; size_t e = m.find('e'); int ex = atoi(m.c_str() + e + 1);
    std::string d; bool neg = m[0] == '-';
    for (size_t i = neg ? 1 : 0; i < e; i++) if (isdigit((unsigned char)m[i])) d += m[i];
    while (d.size() > 1 && d.back() == '0') d.pop_back();
    int k = (int)d.size(), n = ex + 1;
    std::string out;
    if (k <= n && n <= 21) { out = d + std::string(n - k, '0'); }
    else if (0 < n && n <= 21) { out = d.substr(0, n) + "." + d.substr(n); }
    else if (-6 < n && n <= 0) { out = "0." + std::string(-n, '0') + d; }
    else { out = d.substr(0, 1) + (k > 1 ? "." + d.substr(1) : "") + "e" + (n - 1 >= 0 ? "+" : "-") + std::to_string(std::abs(n - 1)); }
    return (neg ? "-" : "") + out;
}
void ser(std::string& o, const V& v, const std::string& k) {
    switch (v.t) {
    case V::HOLE: case V::UNDEF: o += 'u'; return;
    case V::NUL: o += 'z'; return;
    case V::BOOL: o += v.b ? 't' : 'f'; return;
    case V::NUM: o += 'n' + jsNumber(v.n) + ';'; return;
    case V::STR: o += 's' + std::to_string(v.s.size()) + ':' + v.s; return;
    case V::ARR:
        o += 'a' + std::to_string(v.len) + ':';
        for (int i = 0; i < v.len; i++) {
            V x = v.has(i) ? v.slots[i] : V::hole();
            if ((k == "cols" || k == "boss") && x.t == V::NUM && x.n == 0) x = V::hole();   // (the recompiled game leaves these empty)
            ser(o, x, "");
        }
        return;
    case V::OBJ:
        o += 'o' + std::to_string(v.keys.size()) + ':';
        for (size_t i = 0; i < v.keys.size(); i++) { o += std::to_string(v.keys[i].size()) + ':' + v.keys[i]; ser(o, v.vals[i], v.keys[i]); }
        return;
    }
}
}  // namespace

bool readRecomp(const std::string& b, V& out, std::string& err) {
    if (b.size() < 8 || b.compare(0, 8, "ISAACSO1") != 0) { err = "This is not an IsaacRecomp save."; return false; }
    RRd r(b); V d = r.val(0);
    if (!r.err.empty()) { err = r.err; return false; }
    if (d.t != V::OBJ) { err = "The IsaacRecomp save holds no data."; return false; }
    out = d; return true;
}
std::string writeRecomp(const V& f) {
    V o = V::obj();
    for (size_t i = 0; i < f.keys.size(); i++) {
        const std::string& k = f.keys[i];
        if (k == "wind" || k == "res") continue;   // (the Flash game's own display settings)
        V v = f.vals[i];
        if (k == "qqal" && (v.t == V::NUL || v.t == V::UNDEF || (v.t == V::STR && v.s == "AUTO"))) v = V::str("MEDIUM");
        o.put(k, v);
    }
    std::string s = "ISAACSO1"; ser(s, o, "");
    return s;
}

}  // namespace conv
}  // namespace atlas
