// The Atlas inside the game: reading and writing the games' saves - the Flash game's .sol (AMF0) and IsaacRecomp's
// (ISAACSO1) - as tools/atlas.html's IsaacConv does, so that a save edited here comes out the same as from the page.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace atlas {
namespace conv {

// a value as the page keeps it: arrays have a length and slots (a slot can be missing: a hole), objects keep their
// keys' order
struct V {
    enum T { HOLE, UNDEF, NUL, BOOL, NUM, STR, ARR, OBJ } t = UNDEF;
    bool b = false; double n = 0; std::string s;
    int len = 0; std::vector<V> slots;              // ARR: slots[i] (HOLE: not there); slots may run past len
    std::vector<std::string> keys; std::vector<V> vals;   // OBJ
    static V num(double x) { V v; v.t = NUM; v.n = x; return v; }
    static V boolean(bool x) { V v; v.t = BOOL; v.b = x; return v; }
    static V str(const std::string& x) { V v; v.t = STR; v.s = x; return v; }
    static V arr(int length = 0) { V v; v.t = ARR; v.len = length; return v; }
    static V obj() { V v; v.t = OBJ; return v; }
    // arrays
    bool has(int i) const { return t == ARR && i >= 0 && i < (int)slots.size() && slots[i].t != HOLE; }
    const V* at(int i) const { return has(i) ? &slots[i] : nullptr; }
    void set(int i, const V& x) { if (i < 0) return; if ((int)slots.size() <= i) slots.resize(i + 1, hole()); slots[i] = x; }
    void del(int i) { if (i >= 0 && i < (int)slots.size()) slots[i] = hole(); }
    // objects
    const V* get(const std::string& k) const { for (size_t i = 0; i < keys.size(); i++) if (keys[i] == k) return &vals[i]; return nullptr; }
    V* get(const std::string& k) { for (size_t i = 0; i < keys.size(); i++) if (keys[i] == k) return &vals[i]; return nullptr; }
    void put(const std::string& k, const V& x) { if (V* p = get(k)) *p = x; else { keys.push_back(k); vals.push_back(x); } }
    static V hole() { V v; v.t = HOLE; return v; }
};

enum Kind { K_UNKNOWN, K_FLASH, K_RECOMP };
Kind detect(const std::string& bytes);
// false + why when it can't be read
bool readFlash(const std::string& bytes, V& out, std::string& err);
bool readRecomp(const std::string& bytes, V& out, std::string& err);
std::string writeFlash(const V& s);
std::string writeRecomp(const V& s);
// IsaacRecomp's file names by game: og / wotl / eternal
const char* recompFile(const std::string& game);
std::string versionFromName(const std::string& name);   // "" when the name doesn't tell

}  // namespace conv
}  // namespace atlas
