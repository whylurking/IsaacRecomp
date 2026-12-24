// The Atlas inside the game: its loop (SDL events, the Switch's buttons and keyboard -> atlas::Input; the picture
// drawn on the CPU, shown with renderSurface), and a test mode that draws to image files from a script.
#include "atlas_run.h"
#include "app.h"
#include "../render.h"
#include <SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace atlas {

namespace {
// the logical size: the page is laid out for about 720 pixels of height (and at least 360 of width)
float scaleFor(int dw, int dh) { return std::max(0.5f, std::min(dh / 720.f, dw / 360.f)); }

// a held direction repeats (D-pad, stick, arrow keys are repeated by the system)
struct Repeat {
    int dir = -1; double t0 = 0, next = 0;
    void press(int d, double now, std::vector<int>& out) { dir = d; t0 = now; next = now + 0.4; out.push_back(d); }
    void release(int d) { if (dir == d) dir = -1; }
    void tick(double now, std::vector<int>& out) { if (dir >= 0 && now >= next) { out.push_back(dir); next = now + 0.11; } }
};
}  // namespace

bool atlasRun(SDL_Window* win, const Env& env) {
    App app(env);
    Ui& ui = app.ui;
#ifdef __SWITCH__
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad); padUpdate(&pad);
    ui.plat.prompt = [](const std::string& title, std::string& text, int maxLen, bool numeric) {
        SwkbdConfig kbd;
        if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
        swkbdConfigMakePresetDefault(&kbd);
        swkbdConfigSetType(&kbd, numeric ? SwkbdType_NumPad : SwkbdType_QWERTY);
        if (numeric) swkbdConfigSetLeftOptionalSymbolKey(&kbd, "-");
        swkbdConfigSetStringLenMax(&kbd, std::max(1, std::min(maxLen, 500)));
        swkbdConfigSetHeaderText(&kbd, title.c_str());
        swkbdConfigSetInitialText(&kbd, text.c_str());
        char out[512] = {};
        bool ok = R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out));
        swkbdClose(&kbd);
        if (ok) text = out;
        return ok;
    };
    bool padMode = true;
#else
    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
    ui.plat.textInput = [](bool on) { if (on) SDL_StartTextInput(); else SDL_StopTextInput(); };
    bool padMode = false;
    for (int i = 0; i < SDL_NumJoysticks(); i++) padMode |= SDL_IsGameController(i) != 0;
    SDL_StopTextInput();
#endif
    ui.plat.setClipboard = [](const std::string& t) { SDL_SetClipboardText(t.c_str()); };
    Repeat rep; float stickX = 0, stickY = 0; int stickDir = -1;
    int lastW = 0, lastH = 0; bool first = true;
    float mx = -1, my = -1; bool down = false, touch = false, clearPointer = false;
    SDL_FingerID finger = 0; bool fingerDown = false;
    bool result = true;
    for (;;) {
        Input in; in.now = SDL_GetTicks() / 1000.0;
        int dw, dh; SDL_GL_GetDrawableSize(win, &dw, &dh);
        int ww, wh; SDL_GetWindowSize(win, &ww, &wh);
        // the picture: the window's size (on Switch at most 720 lines: docked, the GPU scales it up - the CPU draws it)
        int sw = dw, shh = dh;
#ifdef __SWITCH__
        if (shh > 720) { sw = (int)std::lround(dw * 720.0 / dh); shh = 720; }
#endif
        float s = scaleFor(sw, shh) * dw / sw;   // (logical -> drawable pixels: the input's)
        float ss = scaleFor(sw, shh);            // (logical -> the picture's pixels)
        double fx = ww ? (double)dw / ww : 1, fy = wh ? (double)dh / wh : 1;
        bool changed = first || dw != lastW || dh != lastH;
        if (clearPointer) { mx = my = -1; clearPointer = false; changed = true; }
        bool editing = ui.editId != 0;
        SDL_Event e;
        bool any = false;
        while (SDL_PollEvent(&e)) {
            any = true;
            switch (e.type) {
            case SDL_QUIT: result = false; goto done;
            case SDL_MOUSEMOTION:
                if (e.motion.which == SDL_TOUCH_MOUSEID) break;
                mx = (float)(e.motion.x * fx / s); my = (float)(e.motion.y * fy / s); touch = false;
                if (std::abs(e.motion.xrel) + std::abs(e.motion.yrel) > 1) padMode = false;
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.which == SDL_TOUCH_MOUSEID || e.button.button != SDL_BUTTON_LEFT) break;
                mx = (float)(e.button.x * fx / s); my = (float)(e.button.y * fy / s); down = true; in.pressed = true; touch = false; padMode = false;
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.which == SDL_TOUCH_MOUSEID || e.button.button != SDL_BUTTON_LEFT) break;
                mx = (float)(e.button.x * fx / s); my = (float)(e.button.y * fy / s); down = false; in.released = true;
                break;
            case SDL_MOUSEWHEEL: if (e.wheel.which != SDL_TOUCH_MOUSEID) in.wheel -= e.wheel.y * 48.f + e.wheel.preciseY * 0; break;
            case SDL_FINGERDOWN:
                if (fingerDown) break;
                finger = e.tfinger.fingerId; fingerDown = true;
                mx = e.tfinger.x * dw / s; my = e.tfinger.y * dh / s; down = true; in.pressed = true; touch = true; padMode = false;
                break;
            case SDL_FINGERMOTION:
                if (!fingerDown || e.tfinger.fingerId != finger) break;
                mx = e.tfinger.x * dw / s; my = e.tfinger.y * dh / s;
                break;
            case SDL_FINGERUP:
                if (!fingerDown || e.tfinger.fingerId != finger) break;
                fingerDown = false; mx = e.tfinger.x * dw / s; my = e.tfinger.y * dh / s; down = false; in.released = true; touch = true;
                clearPointer = true;   // (no finger: nothing is under it after this frame)
                break;
            case SDL_TEXTINPUT: if (editing) in.text += e.text.text; break;
            case SDL_KEYDOWN: {
                SDL_Keycode k = e.key.keysym.sym;
                if (editing) {
                    switch (k) {
                    case SDLK_BACKSPACE: in.keys.push_back(EK_BACK); break;
                    case SDLK_DELETE: in.keys.push_back(EK_DEL); break;
                    case SDLK_LEFT: in.keys.push_back(EK_LEFT); break;
                    case SDLK_RIGHT: in.keys.push_back(EK_RIGHT); break;
                    case SDLK_HOME: in.keys.push_back(EK_HOME); break;
                    case SDLK_TAB: in.keys.push_back(EK_TAB); break;
                    case SDLK_UP: in.keys.push_back(EK_UP); break;
                    case SDLK_DOWN: in.keys.push_back(EK_DOWN); break;
                    case SDLK_u: case SDLK_c: if (e.key.keysym.mod & KMOD_CTRL) in.keys.push_back(EK_CLEAR); break;
                    case SDLK_END: in.keys.push_back(EK_END); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: in.keys.push_back(EK_ENTER); break;
                    case SDLK_ESCAPE: case SDLK_AC_BACK: in.keys.push_back(EK_ESC); break;
                    case SDLK_v: if (e.key.keysym.mod & KMOD_CTRL) if (char* c = SDL_GetClipboardText()) { in.text += c; SDL_free(c); } break;
                    default: break;
                    }
                    break;
                }
                int nav = -1;
                switch (k) {
                case SDLK_UP: nav = N_UP; break; case SDLK_DOWN: nav = N_DOWN; break;
                case SDLK_LEFT: nav = N_LEFT; break; case SDLK_RIGHT: nav = N_RIGHT; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: nav = N_OK; break;
                case SDLK_ESCAPE: case SDLK_AC_BACK: case SDLK_BACKSPACE: nav = N_BACK; break;
                case SDLK_PAGEUP: case SDLK_q: nav = N_TABL; break;
                case SDLK_PAGEDOWN: case SDLK_e: nav = N_TABR; break;
                default: break;
                }
                if (nav >= 0) {
                    in.nav.push_back(nav);
                    if (nav != N_BACK && nav != N_OK) padMode = true;   // (the keyboard moves the outline)
                    if (nav == N_OK && padMode == false && ui.focus == 0) {}
                }
                break;
            }
#ifndef __SWITCH__
            case SDL_CONTROLLERDEVICEADDED: SDL_GameControllerOpen(e.cdevice.which); padMode = true; break;
            case SDL_CONTROLLERBUTTONDOWN: {
                padMode = true; int b = e.cbutton.button, nav = -1;
                if (b == SDL_CONTROLLER_BUTTON_A || b == SDL_CONTROLLER_BUTTON_START) nav = N_OK;
                else if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_BACK) nav = N_BACK;
                else if (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) nav = N_TABL;
                else if (b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) nav = N_TABR;
                else if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) { rep.press(N_UP, in.now, in.nav); break; }
                else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) { rep.press(N_DOWN, in.now, in.nav); break; }
                else if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) { rep.press(N_LEFT, in.now, in.nav); break; }
                else if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) { rep.press(N_RIGHT, in.now, in.nav); break; }
                if (nav >= 0) { if (editing) in.keys.push_back(nav == N_OK ? EK_ENTER : EK_ESC); else in.nav.push_back(nav); }
                break;
            }
            case SDL_CONTROLLERBUTTONUP: {
                int b = e.cbutton.button;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) rep.release(N_UP); else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) rep.release(N_DOWN);
                else if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) rep.release(N_LEFT); else if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) rep.release(N_RIGHT);
                break;
            }
            case SDL_CONTROLLERAXISMOTION:
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) stickX = e.caxis.value / 32767.f;
                else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) stickY = e.caxis.value / 32767.f;
                break;
#endif
            case SDL_WINDOWEVENT: changed = true; break;
            default: break;
            }
        }
#ifdef __SWITCH__
        if (!appletMainLoop()) { result = false; break; }
        padUpdate(&pad);
        {
            uint64_t kd = padGetButtonsDown(&pad), ku = padGetButtonsUp(&pad);
            if (kd) { padMode = true; any = true; }
            if (kd & (HidNpadButton_A | HidNpadButton_Plus)) in.nav.push_back(N_OK);
            if (kd & (HidNpadButton_B | HidNpadButton_Minus)) in.nav.push_back(N_BACK);
            if (kd & (HidNpadButton_L | HidNpadButton_ZL)) in.nav.push_back(N_TABL);
            if (kd & (HidNpadButton_R | HidNpadButton_ZR)) in.nav.push_back(N_TABR);
            if (kd & HidNpadButton_Up) rep.press(N_UP, in.now, in.nav);
            if (kd & HidNpadButton_Down) rep.press(N_DOWN, in.now, in.nav);
            if (kd & HidNpadButton_Left) rep.press(N_LEFT, in.now, in.nav);
            if (kd & HidNpadButton_Right) rep.press(N_RIGHT, in.now, in.nav);
            if (ku & HidNpadButton_Up) rep.release(N_UP);
            if (ku & HidNpadButton_Down) rep.release(N_DOWN);
            if (ku & HidNpadButton_Left) rep.release(N_LEFT);
            if (ku & HidNpadButton_Right) rep.release(N_RIGHT);
            HidAnalogStickState st = padGetStickPos(&pad, 0);
            stickX = st.x / 32767.f; stickY = -st.y / 32767.f;
        }
#endif
        {   // the stick: a direction past half-way, repeated while held
            int d = -1;
            if (std::fabs(stickX) > 0.55f || std::fabs(stickY) > 0.55f) d = std::fabs(stickX) > std::fabs(stickY) ? (stickX > 0 ? N_RIGHT : N_LEFT) : (stickY > 0 ? N_DOWN : N_UP);
            if (d != stickDir) { if (stickDir >= 0) rep.release(stickDir); if (d >= 0) { rep.press(d, in.now, in.nav); padMode = true; any = true; } stickDir = d; }
        }
        size_t before = in.nav.size();
        rep.tick(in.now, in.nav);
        if (in.nav.size() != before) any = true;
        in.mx = mx; in.my = my; in.down = down; in.touch = touch; in.pad = padMode;
        if (any) changed = true;
        if (changed || app.wantsFrames()) {
            {   // (at most about 60 pictures a second, vsync or not)
                static Uint32 lastDraw = 0; Uint32 t = SDL_GetTicks();
                if (t - lastDraw < 15) SDL_Delay(15 - (t - lastDraw));
                lastDraw = SDL_GetTicks();
            }
            app.g.begin(sw, shh, ss);
            bool stay = app.frame(in);
            const std::vector<IRect>& d = app.g.end();
            static std::vector<std::array<int, 4>> rects; rects.clear();
            for (auto& r : d) rects.push_back({r.x, r.y, r.w, r.h});
            fl::renderSurface(dw, dh, app.g.pixels(), sw, shh, rects);
            fl::renderEndFrame();
            static int shotFrames = getenv("ISAAC_ATLAS_SHOT") ? atoi(getenv("ISAAC_ATLAS_SHOT")) : -1;   // (testing: "<frames> <file>")
            if (shotFrames >= 0 && --shotFrames < 0) { const char* sp = strchr(getenv("ISAAC_ATLAS_SHOT"), ' '); fl::renderScreenshot(sp ? sp + 1 : "atlas.png"); result = false; break; }
            SDL_GL_SwapWindow(win);
            lastW = dw; lastH = dh; first = false;
            if (!stay) break;
        } else {
            SDL_Delay(8);
        }
    }
done:
#ifndef __SWITCH__
    SDL_StopTextInput();
#endif
    return result;
}

// ---- tests: "<frame> <op> <args>" per line; ops: move x y, down, up, click x y, tap x y, wheel n, nav up|down|left|right|ok|back|tabl|tabr,
// text <s>, key back|enter|esc, pad 0|1, shot <file>, size w h, quit. Logical pixels, 1280 x 720 unless "size".
int atlasTest(const Env& env, const std::string& scriptPath, int w, int h) {
    App app(env);
    std::ifstream f(scriptPath);
    struct Cmd { int frame; std::string op, rest; };
    std::vector<Cmd> cmds; std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line); Cmd c; ss >> c.frame >> c.op; std::getline(ss, c.rest);
        size_t p = c.rest.find_first_not_of(' '); c.rest = p == std::string::npos ? "" : c.rest.substr(p);
        cmds.push_back(c);
    }
    float mx = -1, my = -1; bool down = false, pad = false, touch = false;
    size_t ci = 0;
    int maxFrame = cmds.empty() ? 1 : cmds.back().frame + 1;
    for (int fr = 0; fr <= maxFrame; fr++) {
        Input in; in.now = fr / 60.0;
        std::vector<std::string> shots;
        bool quit = false;
        while (ci < cmds.size() && cmds[ci].frame <= fr) {
            Cmd& c = cmds[ci++]; std::istringstream a(c.rest);
            if (c.op == "move") { a >> mx >> my; touch = false; }
            else if (c.op == "time") { static double t0 = 0; double t = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); if (t0) fprintf(stderr, "atlas: %.2f ms per frame\n", (t - t0) * 1000 / std::max(1, atoi(c.rest.c_str()))); t0 = t; }
            else if (c.op == "down") { down = true; in.pressed = true; }
            else if (c.op == "up") { down = false; in.released = true; }
            else if (c.op == "click" || c.op == "tap") { a >> mx >> my; touch = c.op == "tap"; in.pressed = true; in.released = true; pad = false; }
            else if (c.op == "wheel") { float n; a >> n; in.wheel += n; }
            else if (c.op == "nav") {
                std::string d; a >> d;
                static const char* names[] = {"up", "down", "left", "right", "ok", "back", "tabl", "tabr"};
                for (int k = 0; k < 8; k++) if (d == names[k]) in.nav.push_back(k);
            }
            else if (c.op == "text") in.text += c.rest;
            else if (c.op == "key") { if (c.rest == "back") in.keys.push_back(EK_BACK); else if (c.rest == "enter") in.keys.push_back(EK_ENTER); else if (c.rest == "esc") in.keys.push_back(EK_ESC);
                                      else if (c.rest == "tab") in.keys.push_back(EK_TAB); else if (c.rest == "up") in.keys.push_back(EK_UP); else if (c.rest == "down") in.keys.push_back(EK_DOWN); }
            else if (c.op == "pad") { int v; a >> v; pad = v != 0; }
            else if (c.op == "size") { a >> w >> h; }
            else if (c.op == "shot") shots.push_back(c.rest);
            else if (c.op == "quit") quit = true;
        }
        in.mx = mx; in.my = my; in.down = down; in.pad = pad; in.touch = touch;
        if (in.pressed && in.released) {   // (a click: pressed this frame, let go the next)
            in.released = false; down = true; in.down = true;
            cmds.insert(cmds.begin() + ci, Cmd{fr + 1, "up", ""});
            maxFrame = std::max(maxFrame, fr + 2);
        }
        static float s = getenv("ISAAC_ATLAS_SCALE") ? (float)atof(getenv("ISAAC_ATLAS_SCALE")) : 1.f;
        app.g.begin(w, h, s);
        bool stay = app.frame(in);
        if (getenv("ISAAC_ATLAS_FULL")) app.g.invalidate();
        const std::vector<IRect>& drt = app.g.end();
        if (getenv("ISAAC_ATLAS_DIRTY")) { long a = 0; for (auto& r : drt) a += (long)r.w * r.h; fprintf(stderr, "frame %d: %zu rects, %.1f%%", fr, drt.size(), 100.0 * a / (w * h)); if (drt.size() < 4) for (auto& r : drt) fprintf(stderr, " [%d %d %d %d]", r.x, r.y, r.w, r.h); fprintf(stderr, "\n"); }
        for (auto& sp : shots) {
            FILE* o = fopen(sp.c_str(), "wb"); if (!o) continue;
            fprintf(o, "P6\n%d %d\n255\n", w, h);
            const uint32_t* px = app.g.pixels();
            std::vector<unsigned char> row(w * 3);
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) { uint32_t p = px[y * w + x]; row[x * 3] = (p >> 16) & 255; row[x * 3 + 1] = (p >> 8) & 255; row[x * 3 + 2] = p & 255; }
                fwrite(row.data(), 1, row.size(), o);
            }
            fclose(o);
        }
        if (quit || !stay) break;
    }
    return 0;
}

}  // namespace atlas
