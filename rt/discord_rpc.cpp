// Discord Rich Presence (Good Saac's option "discord"): what the player is doing, shown to their Discord friends.
// Discord's own local IPC, no library: a Unix socket (Linux, macOS: discord-ipc-0..9 in $XDG_RUNTIME_DIR, $TMPDIR...,
// Flatpak's and Snap's folders too) or a named pipe (Windows: \\.\pipe\discord-ipc-0..9). Frames: a little-endian
// opcode and length, then JSON; 0 = handshake ({"v":1,"client_id":...}), 1 = a command (SET_ACTIVITY).
// A thread of its own does the talking, so a slow or absent Discord never holds the game: the logic thread only
// hands over what to show (discordPresence). Discord is asked at most every 15 s (its limit: 5 updates in 20 s); when
// it isn't running, it is looked for again every 20 s. Nothing on Switch, Android and PSP (no Discord there).
#include "platform.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <mutex>
#include <string>
#include <thread>

#if !defined(__SWITCH__) && !defined(__ANDROID__) && !defined(__PSP__)
#define DISCORD_RPC 1
#endif

#if DISCORD_RPC
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#endif
#endif

namespace fl {
void logf(const char* fmt, ...);

#if DISCORD_RPC
namespace {
struct Want { std::string app, details, state; int64_t start = 0; bool on = false; };
// (made once and never destroyed: at exit glibc's condition variable destructor waits for the worker still waiting on
// it, and the program never ended)
std::mutex& g_mx = *new std::mutex; std::condition_variable& g_cv = *new std::condition_variable;
Want g_want; bool g_changed = false;
std::chrono::steady_clock::time_point g_lastCall;   // (no word from the game for 6 s - Good Saac turned off: nothing shown)
std::thread g_thread; bool g_started = false;

std::string jsonStr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

#ifdef _WIN32
struct Conn {
    HANDLE h = INVALID_HANDLE_VALUE;
    bool open() {
        for (int i = 0; i < 10; i++) {
            char name[64]; snprintf(name, sizeof name, "\\\\.\\pipe\\discord-ipc-%d", i);
            h = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) return true;
        }
        return false;
    }
    void close() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); h = INVALID_HANDLE_VALUE; }
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    bool write(const void* p, size_t n) { DWORD w = 0; return WriteFile(h, p, (DWORD)n, &w, nullptr) && w == n; }
    // what Discord has sent, without waiting: the bytes read (0: nothing yet; -1: closed)
    int readSome(char* buf, int n) {
        DWORD avail = 0;
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) { close(); return -1; }
        if (!avail) return 0;
        DWORD r = 0;
        if (!ReadFile(h, buf, avail < (DWORD)n ? avail : (DWORD)n, &r, nullptr) || !r) { close(); return -1; }
        return (int)r;
    }
    uint32_t pid() const { return (uint32_t)GetCurrentProcessId(); }
};
#else
struct Conn {
    int fd = -1;
    bool open() {
        const char* bases[] = {getenv("XDG_RUNTIME_DIR"), getenv("TMPDIR"), getenv("TMP"), getenv("TEMP"), "/tmp"};
        const char* subs[] = {"", "app/com.discordapp.Discord/", "snap.discord/", ".flatpak/com.discordapp.Discord/xdg-run/"};
        for (const char* b : bases) {
            if (!b || !*b) continue;
            for (const char* sub : subs)
                for (int i = 0; i < 10; i++) {
                    std::string path = std::string(b) + (b[strlen(b) - 1] == '/' ? "" : "/") + sub + "discord-ipc-" + std::to_string(i);
                    sockaddr_un a{}; a.sun_family = AF_UNIX;
                    if (path.size() >= sizeof a.sun_path) continue;
                    memcpy(a.sun_path, path.c_str(), path.size() + 1);
                    int s = socket(AF_UNIX, SOCK_STREAM, 0);
                    if (s < 0) return false;
#ifdef SO_NOSIGPIPE
                    int one = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
                    if (connect(s, (sockaddr*)&a, sizeof a) == 0) { fd = s; return true; }
                    ::close(s);
                }
        }
        return false;
    }
    void close() { if (fd >= 0) ::close(fd); fd = -1; }
    bool ok() const { return fd >= 0; }
    bool write(const void* p, size_t n) {
        const char* c = (const char*)p;
        while (n) {
#ifdef MSG_NOSIGNAL
            ssize_t w = send(fd, c, n, MSG_NOSIGNAL);
#else
            ssize_t w = send(fd, c, n, 0);
#endif
            if (w <= 0) return false;
            c += w; n -= (size_t)w;
        }
        return true;
    }
    int readSome(char* buf, int n) {
        ssize_t r = recv(fd, buf, (size_t)n, MSG_DONTWAIT);
        if (r > 0) return (int)r;
        if (r == 0) { close(); return -1; }   // (Discord closed it)
        return 0;
    }
    uint32_t pid() const { return (uint32_t)getpid(); }
};
#endif

// what happens with Discord, on stderr (the program's messages)
void dlog(const char* fmt, ...) {
    char line[600];
    va_list ap; va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
    logf("discord: %s\n", line);
}
// Discord's frames, as they come: whole ones out of the bytes read
struct Inbox {
    std::string buf;
    // a whole frame (op, its JSON), if one is in; reads what is there first
    bool next(Conn& c, uint32_t& op, std::string& json) {
        char tmp[4096];
        for (int i = 0; i < 64 && c.ok(); i++) { int r = c.readSome(tmp, sizeof tmp); if (r <= 0) break; buf.append(tmp, (size_t)r); }
        if (buf.size() < 8) return false;
        auto u32 = [&](size_t o) { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)(uint8_t)buf[o + i] << (8 * i); return v; };
        op = u32(0); const uint32_t len = u32(4);
        if (len > (1u << 20)) { buf.clear(); c.close(); return false; }
        if (buf.size() < 8 + (size_t)len) return false;
        json = buf.substr(8, len); buf.erase(0, 8 + len);
        return true;
    }
};
// a JSON string's value by its key (enough for Discord's answers: "evt", "message", "username")
std::string jsonField(const std::string& j, const char* key) {
    std::string k = std::string("\"") + key + "\":";
    size_t p = j.find(k);
    if (p == std::string::npos) return "";
    p += k.size();
    while (p < j.size() && j[p] == ' ') p++;
    if (p >= j.size() || j[p] != '"') { size_t e = j.find_first_of(",}", p); return j.substr(p, e == std::string::npos ? std::string::npos : e - p); }
    std::string v;
    for (p++; p < j.size() && j[p] != '"'; p++) { if (j[p] == '\\' && p + 1 < j.size()) p++; v += j[p]; }
    return v;
}
// what Discord says: errors (a wrong ID, an activity it refuses) go to the log
void readAnswers(Conn& c, Inbox& in) {
    uint32_t op; std::string j;
    while (c.ok() && in.next(c, op, j)) {
        if (op == 2) { dlog("Discord closed the connection: %s (code %s)", jsonField(j, "message").c_str(), jsonField(j, "code").c_str()); c.close(); return; }
        if (jsonField(j, "evt") == "ERROR") dlog("Discord refused it: %s (code %s)", jsonField(j, "message").c_str(), jsonField(j, "code").c_str());
    }
}

bool sendFrame(Conn& c, uint32_t op, const std::string& json) {
    std::string f(8, '\0');
    uint32_t len = (uint32_t)json.size();
    for (int i = 0; i < 4; i++) { f[i] = (char)((op >> (8 * i)) & 255); f[4 + i] = (char)((len >> (8 * i)) & 255); }
    f += json;
    if (!c.write(f.data(), f.size())) { c.close(); return false; }
    return true;
}

std::string activityJson(const Want& w, uint32_t pid, int nonce) {
    std::string act = "null";
    if (w.on) {
        act = "{";
        bool first = true;
        auto add = [&](const char* k, const std::string& v) { if (!first) act += ","; first = false; act += "\""; act += k; act += "\":"; act += v; };
        if (!w.details.empty()) add("details", jsonStr(w.details.substr(0, 127)));
        if (!w.state.empty()) add("state", jsonStr(w.state.substr(0, 127)));
        if (w.start > 0) add("timestamps", "{\"start\":" + std::to_string(w.start) + "}");
        act += "}";
    }
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":" + act + "},\"nonce\":\"" + std::to_string(nonce) + "\"}";
}

void worker() {
    Conn c; Inbox in; std::string connectedApp; Want sent; bool sentAny = false; int nonce = 0; bool saidMissing = false;
    dlog("Rich Presence on");
    auto lastSend = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    auto lastTry = lastSend;
    for (;;) {
        Want w;
        {
            std::unique_lock<std::mutex> lk(g_mx);
            g_cv.wait_for(lk, std::chrono::milliseconds(getenv("ISAAC_DISCORD_FAST") ? 50 : 2000), [] { return g_changed; });
            g_changed = false; w = g_want;
            if (std::chrono::steady_clock::now() - g_lastCall > std::chrono::seconds(6)) w.app.clear();
        }
        const auto now = std::chrono::steady_clock::now();
        if (c.ok()) readAnswers(c, in);
        if (w.app.empty()) {   // (off: what was shown is taken back, and Discord let go)
            if (c.ok()) { Want off; sendFrame(c, 1, activityJson(off, c.pid(), ++nonce)); c.close(); dlog("off: the presence taken back"); }
            connectedApp.clear(); sentAny = false;
            continue;
        }
        if (c.ok() && connectedApp != w.app) { c.close(); sentAny = false; }
        if (!c.ok()) {
            if (now - lastTry < std::chrono::seconds(20)) continue;
            lastTry = now;
            if (!c.open()) {
                if (!saidMissing) dlog("Discord not found (is the Discord app open on this computer? Discord in a browser can't be reached); looking again every 20 s");
                saidMissing = true;
                continue;
            }
            saidMissing = false; in.buf.clear();
            if (!sendFrame(c, 0, "{\"v\":1,\"client_id\":" + jsonStr(w.app) + "}")) { dlog("Discord found, but the handshake couldn't be sent"); continue; }
            // its answer first: READY (and who is signed in), or why not (a wrong application ID...)
            bool ready = false;
            for (int t = 0; t < 250 && c.ok() && !ready; t++) {
                uint32_t op; std::string j;
                if (in.next(c, op, j)) {
                    if (op == 2) { dlog("Discord refused the connection: %s (code %s)", jsonField(j, "message").c_str(), jsonField(j, "code").c_str()); c.close(); break; }
                    if (jsonField(j, "evt") == "READY") { ready = true; dlog("connected to Discord (signed in as %s)", jsonField(j, "username").c_str()); }
                } else std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            if (!ready) { if (c.ok()) { dlog("Discord didn't answer the handshake"); c.close(); } continue; }
            connectedApp = w.app; sentAny = false;
        }
        const bool same = sentAny && sent.on == w.on && sent.details == w.details && sent.state == w.state && sent.start == w.start;
        static const bool fast = getenv("ISAAC_DISCORD_FAST") != nullptr;   // (tests: no waiting)
        if (same || (!fast && now - lastSend < std::chrono::seconds(15))) continue;
        if (!sendFrame(c, 1, activityJson(w, c.pid(), ++nonce))) { dlog("the connection to Discord was lost"); continue; }
        dlog("shown: %s | %s", w.on ? w.details.c_str() : "(nothing)", w.state.c_str());
        sent = w; sentAny = true; lastSend = now;
    }
}
}  // namespace

// What to show (app: the Discord application's ID - empty: nothing, and Discord let go; on false: in the game, nothing
// to say). Cheap: only a copy under a lock, the thread does the rest.
void discordPresence(const std::string& app, bool on, const std::string& details, const std::string& state, int64_t start) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_lastCall = std::chrono::steady_clock::now();
    if (g_want.app == app && g_want.on == on && g_want.details == details && g_want.state == state && g_want.start == start) return;
    g_want.app = app; g_want.on = on; g_want.details = details; g_want.state = state; g_want.start = start;
    g_changed = true;
    if (!g_started && !app.empty()) { g_started = true; g_thread = std::thread(worker); g_thread.detach(); }
    g_cv.notify_one();
}
#else
void discordPresence(const std::string&, bool, const std::string&, const std::string&, int64_t) {}
#endif
}  // namespace fl
