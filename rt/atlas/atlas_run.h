// The Atlas inside the game: opened from the game list (main.cpp).
#pragma once
#include <string>
struct SDL_Window;
namespace atlas {
struct Env;
bool atlasRun(SDL_Window* win, const Env& env);   // until the player goes back to the list; false: the window was closed
int atlasTest(const Env& env, const std::string& scriptPath, int w, int h);   // (tests: no window, draws to .ppm files)
}
