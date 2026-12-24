# The Binding of Isaac (Flash) — native C++ recomp (design notes)

## Multiple versions (v9)
- Three games in one executable: original (`og`), Wrath of the Lamb (`wotl`) and Eternal Edition (`eternal`).
  `tools/gen.py ... --ns NAME` generates each one into `gen/NAME/` (PC, 1440x1080) and `gen720/NAME/` (Switch) inside
  `namespace fl::NAME`, with its own `GameCode g_code_NAME` (script/button tables, stage, atoms).
- swfload.cpp: `kGames` (decompressed SWF size + CRC-32); Movie::load identifies the game and sets `g_code`
  before walking the timeline. `peekSwfLength` reads only the beginning of an .exe/.swf (selector).
- Zinc: XOR key a + 0x21*i with a different `a` per executable (0xd5 og, 0x83 wotl, 0xa1 eternal): deduced from
  "CWS"/"FWS".
- The HD patch (patchhd.py) works as-is for all three. Eternal only takes the Zinc path of `fullf` if
  `mdm.System.macVerString` exists (otherwise "nozinc" mode with layers at 4x): builtins.cpp defines it.
- Switch: on exit ALWAYS call platformStopThreads() (hbloader loads hbmenu and the next .nro in the same process).
- Switch: pacing with fences (renderPaceAfterSwap/renderPaceWait, `low_latency`): at most one frame queued on the
  GPU; previously the driver allowed more to queue and the stall showed up inside "draw" (~16 ms), with more input lag.
- patches.cpp: per-game ids (`kIds`) for the options menu and the controls screen.
- main.cpp: finds every .exe/.swf in the folder, selector (`chooseGame` + `renderChooser`) if there are several,
  `game =` in isaac.ini (old `juego =` still accepted), `--game` (tests and restart after "Delete save"); save and
  preload list per game.
- Regenerate: FFDec `-export script`, patchhd.py on `frame_1/DoAction.as` (2.25 and 1.5), `-importScript`,
  `patchhd.py --bin`, `gen.py --ns`.

## Pipeline
1. `isaac.swf` (original) → `tools/patch1080.py` (+ FFDec importScript) → `isaac1080.swf`
   (1080p patch: _root at 225 %, 1440x1080 stage, high-resolution BitmapData).
2. `tools/gen.py isaac1080.swf gen/` translates ALL of the AVM1 bytecode (frame DoActions, functions,
   button actions) to C++ (`gen/*.cpp`). No interpreter: each block is a C++ function.
3. The executable loads the assets (shapes, sprites, sounds, fonts) from the user's ORIGINAL SWF at
   runtime (no assets are redistributed). Actions are linked by
   (sprite_id, frame, index_in_frame) and (button_id, condition_index).

## Semantics (ported from Ruffle: https://github.com/ruffle-rs/ruffle)
- SWF8: case-sensitive, undefined→NaN, _x… properties case-insensitive.
- Scopes: Local → Target(clip) → Global. `set` without var: local if it exists, otherwise on the Target clip.
- get on DisplayObject: own props → (_root/_parent/_global/_levelN) → children by name → _x… props → proto.
- for-in: proto keys first, then own keys in REVERSE insertion order, then children (by descending depth).
- AVM1 frame: execution list (newest clip first). For each clip: enqueue onEnterFrame
  (or onLoad the first time); if playing: advance the frame (place/remove immediate, DoAction enqueued).
  Then the action queue is drained (FIFO). instantiate_child immediately runs the child's 1st frame.
  goto: rewind with PlaceObject merging by depth (see run_goto in Ruffle).
- Script depths = AS depth + 16384.

## Threads and rendering
- Logic (own thread, `main.cpp`): 30 Hz ticks on a fixed clock (T_n = base + n/30). At the end of each tick
  `buildSnapshot()` (snapshot.cpp) copies the display list into a flat preorder tree (`SnapNode`:
  uid, local matrix, cx, content, masks, filters) + BitmapData pixel uploads (dirty rectangle)
  + freed bitmaps. Input (keyboard, mouse, controller) arrives through a queue from the main thread.
- Render (main thread): presentation clock that advances one refresh period per frame (with
  vsync + glFinish to measure it accurately), simulation time = presentation − margin (adaptive, p90 of the
  logic's publish delay + 2 ms). Adopts snapshots in order (applying their uploads) and
  draws lerp(previous, current, α). Matched by uid; no interpolation (snap) if the object is new,
  changes graphic/visibility, flips, changes scale/rotation a lot, or jumps >250 px without having been thrown.
  Matrices: scale and angle handled separately. If the logic is late, extrapolates up to α = 1.35.
- The renderer never touches live objects: it rasterizes from `RasterSrc` (def + ratio + copied text).
- Shapes → PlutoVG in parallel (thread pool per calling thread: raster.cpp) → atlas of 2048² pages
  created at startup (shelf packing; the least-used page is evicted). No mipmaps (scale quantized to
  quarter octaves). Uploads through a PBO ring (no waits). BitmapData textures per uid with size
  pooling; bitmaps that stop being visible return their texture after 2 ticks.
- Per-frame commands: leaves, bitmaps, masks (stencil) and blur groups (FBO, reusable best-fit
  intermediate textures).
- BitmapData.draw (logic thread): two phases — plan leaves (shape + final matrix, 1/64 subpixel),
  rasterize those missing from the leaf cache (in parallel, large ones in strips) and composite in order
  (premultiplied source-over). Whatever is under a mask is painted directly. Exact dirty rectangle.
- PlutoVG: per-thread persistent cell memory; plutovg_texture_smooth per thread.
- GC: marking from roots + pinned objects (gcPin), lazy sweep; also triggered by external memory
  (pixels). Pixel buffers are recycled.

## Status (first release)
- Recompiled: 679 frame scripts, 225 functions, 62 button actions (47 distinct AVM1 opcodes, all supported).
- Verified: intro, cutscenes with streaming audio, menus, character select, rooms, transitions,
  items, combat, damage, saving. 3×20,000 ticks with random input and no failures. Logic ≈1.5 ms/tick.
- Compared against Ruffle (same patched SWF): same composition on the title and character select screens.

## Rebuilding
    python3 tools/patch1080.py patch1080/scripts/frame_1/DoAction.as   # on top of the FFDec decomp
    java -jar ffdec-cli.jar -importScript isaac.swf s1.swf patch1080/scripts
    python3 tools/patch1080.py --bin s1.swf isaac1080.swf
    python3 tools/gen.py isaac1080.swf gen
    cmake -G Ninja -B build && ninja -C build
    # Windows: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_PREFIX_PATH=<SDL2-mingw>/x86_64-w64-mingw32 ...
  `gen/` ships pre-generated, so CMake is all you need.

## Automated tests (headless)
    isaac isaac.swf --headless [--norender] --frames N --script script.txt --monkey SEED --wav out.wav [--stats] [--perf]
  script: "<tick> down|up <keycode>", "<tick> shot file.ppm", "<tick> shotf <frac> file.ppm",
  "<tick> eval _root.a.player._x", "<tick> eval tree _root 2", "<tick> eval set <path> <value>",
  "<tick> eval call <path> <method> [args]", "<tick> eval dumpbd <BitmapData path> file.raw", "<tick> quit".
  --stats: logic/render times per tick and collections. --perf: F3 overlay enabled.
  Environment variables: ISAAC_THREADS=n (extra raster threads), ISAAC_DRAWPROF=1 (BitmapData.draw
  profile), ISAAC_LEAFPROF=1 (slow leaves), ISAAC_NOLEAF=1 (draw() without cache, for comparison).

## Switch (homebrew, .nro)
- Toolchain: devkitA64 + libnx + switch-sdl2 + switch-mesa (nouveau, desktop OpenGL via EGL).
  With devkitPro's pacman, just install `switch-dev switch-sdl2 switch-mesa switch-libdrm_nouveau`.
  Without it, `switch/build-devkit.sh` builds everything from source (gcc 16.1, binutils 2.46, newlib,
  libnx, libdrm_nouveau, mesa 20.1 switch branch, SDL 2.28.5), with the libraries built -fPIC (.nro files are PIE).
- Build (DEVKITPRO must be in the environment: libnx's specs read it):
      export DEVKITPRO=/opt/devkitpro
      cmake -G Ninja -B build-switch -DCMAKE_TOOLCHAIN_FILE=cmake/switch.cmake && ninja -C build-switch
  → build-switch/isaac.nro (nacptool + elf2nro with switch/icon.jpg in POST_BUILD; nacp author "native recomp").
- 720 variant (`gen720/`): 960x720 stage with `_root` at 150 % (on PC 1440x1080 at 225 %), which
  cuts the game's fullscreen BitmapData to less than half. Generated the same way as `gen/`:
      python3 tools/patchhd.py --scale 1.5 patch720/scripts/frame_1/DoAction.as   # copy of the FFDec decomp
      java -jar ffdec-cli.jar -importScript isaac.swf s720.swf patch720/scripts
      python3 tools/patchhd.py --scale 1.5 --bin s720.swf isaac720.swf
      python3 tools/gen.py isaac720.swf gen720
  CMake uses gen720 on Switch (ISAAC_GEN_DIR). With --scale 2.25 patchhd.py reproduces patch1080.
- rt/platform.h: per-platform memory limits (GC threshold, external memory, pixel pool, leaf
  cache, render cache, PBO, atlas pages, raster threads). Building on x86 with
  `-DCMAKE_CXX_FLAGS=-DFL_SWITCH_MEMORY -DISAAC_GEN_DIR=gen720` applies the Switch limits so they can be measured on PC
  (build-swmem: peak ≈ 254 MB RSS while playing).
- Threads: logic on core 1 (16 MB stack), 2 rasterizers on cores 2 and 1, render on core 0
  (core 3 belongs to the system).
- Render (v6): recorded frame (GOp: draw calls + state changes in std::function) replayed in
  renderEndFrame with a single VBO mapping; VBO/PBO rings with fences (StreamRing), no glBufferData per
  frame; asynchronous rasterization (RJob, queue + service threads; the frame waits up to rasterWaitMs while helping);
  no glFinish on Switch (gpu_sync=0). Threads: logic core 1 (0x2C); raster service core 2 (0x2D) and
  0 (0x3C); logic helpers core 2 (0x3B) and 0 (0x3D). Horizon doesn't time-slice between threads of equal
  priority: a render thread must not share a core and priority with long-running logic work.
- v7: "GPU" BitmapData (display.h: displayed/gpu/cpuRead/lazy): layers attached with attachBitmap and never
  read receive draw/fillRect/copyPixels as GpuOps (snapshot.cpp) that the renderer runs in order into an FBO on
  the layer's texture (render.cpp: runGpuOps/renderScene, uFlip = -1). The logic no longer rasterizes or composites; a
  new BitmapData doesn't allocate pixels until the CPU needs them (ensurePx). Reading a GPU layer moves it back to
  the CPU with a warning in log.txt (doesn't happen in this game: only grid/grid2/tests/org are read).
- v7: preloading (PreKey: id, type, variant, scale relative to screen height or absolute for layers): built-in lists
  rt/preload_<game>.inc (tools/preload_list.py merges the ISAAC_LEARN_OUT lists) + learned preload*.txt
  (old precarga*.txt files are merged in once).
- v7: filter cache by uid + content signature; blur with downsampling (1/2 if radius >= 8, 1/4 if >= 24).
- v8: game data from Steam's Isaac.exe (MDM Zinc projector, UPX): after the PE image comes a container
  (header 14 09 13 49 49 13 09 14) holding the SWF as CWS (zlib level 6), preceded by its u32 length and encrypted with
  XOR k(i) = 0x83 + 0x21*i. swfload.cpp: swfFromExe (also Adobe projectors and unencrypted SWFs). Verified:
  the decrypted SWF is byte-for-byte identical to the v1.48 .swf (md5 055f7891...). Binding_of_Isaac.exe is the launcher.
- v8: asynchronous preloading (renderPreload enqueues into g_rqPreQueue; renderPreloadPending advances it each frame) during
  the intro cutscene, with input blocked (pushIn drops keys/mouse) until it finishes.
- v8: seams between adjacent fills: on empty surfaces (textures, leaves) paintShape paints front to
  back with PLUTOVG_OPERATOR_SATURATE (added to third_party/plutovg: dst += src * min(coverage, 1 - dst.a)).
  In the interior it's equivalent to reversed SRC_OVER; on shared edges it leaves the pixel opaque, like Flash.
- v8: mdm.FileSystem.deleteFile("serial.txt") (Delete Save) → g_restartRequest; main relaunches the executable
  (Switch: envSetNextLoad; Windows: CreateProcess; Linux: execv). On Switch hbloader loads the .nro again in the
  SAME process: all helper threads must be stopped first (platformStopThreads; the loops check
  platformStopping()), or the previous program's threads stay alive and corrupt the new one's heap.
- Memory limits (g_lim) chosen at startup: Switch in application mode (>1.5 GB) uses the PC ones.
- Touch: SDL_FINGER* → stage mouse outside of gameplay (the game's on(release) buttons).
- Input: libnx pad → game keys with three mappings (gameplay / pause / menus) depending on the snapshot.
  L3+R3 = F3. Everything (swf, ini, save, log.txt) lives in sdmc:/switch/isaac/.
- Tests: cmake/aarch64-linux-test.cmake builds for aarch64-linux (static) and runs under qemu:
  same deterministic result as x86 (--monkey). Also tested on real hardware.
- Fixes that came out of the port and benefit PC: Mouse.removeListener() with no arguments (it cleared the
  listeners and kept each room's clip alive: ~1 GB after a long run) and shape collision polygons
  computed only when needed (−95 MB).

## PSP (shelved)
Started for v1.5 and shelved: it runs on a real PSP but at about one frame every 2-4 s (drawing a frame took 140-280 ms
on the console against 1-3 ms in PPSSPP, and the game's logic 25-95 ms per tick in rooms; the budget is 33 ms). The
code stays (it builds, and the shared changes it brought help every platform: `tryGetProp`, 32-bit `PropMap::hp` on
32-bit targets, weak auto instance names). The notes below are kept for a future attempt (a much lighter game, or the
Vita).

### PSP notes
Build: `cmake -G Ninja -B build-psp -DCMAKE_TOOLCHAIN_FILE=$PSPDEV/psp/share/pspdev.cmake && ninja -C build-psp` (pspdev,
gcc 15). Targets: `isaac` (EBOOT.PBP: the launcher, no game code) and `isaac_<game>` (`bin/<game>/EBOOT.PBP`).
Test in PPSSPP: `PPSSPPHeadless -j --memstick <dir> --appendconfig <ini with [SystemParam] PSPModel = 1> <EBOOT.PBP>`
(`--jit-profile FILE` for a profile of the hottest blocks; symbols from an unstripped build: CMAKE_BUILD_TYPE other
than Release). `saves/autotest.txt` drives a test run (main_psp.cpp: buttons, keys, clicks, god mode, quit) with the
frame clock, and turns the performance log on.
- Stage 363x272 (`genpsp/`, patchhd.py --scale 0.566667): the PSP screen's height, 4:3 in the middle (scissor).
- Memory (64 MB models, MEMSIZE = 1; ~41 MB of heap after the program):
  - One game per binary: the three games' code (~5-7 MB of text each) don't fit together. swfload.cpp refers to the
    `g_code_*` tables weakly; psp_game.cpp pulls one into each binary. The launcher starts `bin/<game>/EBOOT.PBP` with
    `sctrlKernelLoadExecVSHWithApitype(0x141)` (custom firmware's SystemCtrl, as the XMB launches homebrew: the child
    gets MEMSIZE's memory) and falls back to sceKernelLoadExec (emulators). argv[1] = the .exe chosen.
  - Lean SWF (FL_LEAN): decompressed once to `saves/swf_<len>.cache`; in RAM only the tags without sound data, shape
    records or DoAction bytecode (stubs with file offsets): 3.2 MB instead of 36. Shapes parsed on demand (LRU,
    5 MB, never one used in the last 2 s), sprite timelines parsed when first instantiated (`spriteEnsure`; 25 MB
    if parsed up front), decoded SWF bitmaps dropped over 1.5 MB (`rasterTrim`).
  - Room layers (floor, blood, gibs) at the PSP's scale: `gen.py --room-scale 0.566667` sets the game's own quality
    tier (gridxs x gridys at hdx) to 364x272 at 0.566667 instead of 640x480 at 1; the collision grid keeps the
    640x480 size. Verified identical to Ruffle (unpatched SWF) in fights of every game.
  - BitmapData pixels and rasterized shapes are stored in the GE's order on the PSP (0xAABBGGRR, `kPxABGR`,
    swfdata.h): pxFromArgb/pxToArgb at the script boundary (getPixel, setPixel, fillRect), colorOf swaps for plutovg.
    BitmapData textures are drawn in place (width a multiple of 4, 16-byte aligned) without a copy.
  - Large blocks (>= 64 KB) come from their own 24 MB arena (psp_alloc.cpp, malloc & co. wrapped): mixed with the
    small objects, newlib's heap fragmented until a 300 KB request failed with 11 MB free.
  - GC: gcMinLive 15000, growth 1.4, and a collection when either heap runs low (`g_gcMemPressure`).
  - Automatic instance names ("instanceN") are interned weakly (internWeak): pinned forever they grew without limit.
- Speed (PPSSPP's estimate of 333 MHz; real hardware may be slower: memory latency isn't modelled):
  - The FPU is single precision: doubles are emulated. libgcc's fp-bit routines took over half the CPU; LLVM
    compiler-rt's (third_party/crt_fp) are several times faster with bit-identical results (300,000 random cases
    against x86). AVM numbers stay doubles (the game encodes ids in decimals: 5.01...); the renderer uses floats.
  - Menu focus search every 4th tick; audio: resampling position in 16.16 fixed point, 16-bit output, 24 channels,
    short sounds decoded once and kept as PCM (1.5 MB LRU).
  - fillRect of a whole bitmap only clears what changed since the previous one (row spans): the game clears a
    300x300 collision-pair table every tick.
  - Rasterization: at most ~10 ms of new graphics per frame (the rest in the next frames); plutovg's cell pool 1 MB.
  - Single thread: input, logic, snapshot, GC, render, present (2 vsyncs = 30 fps, 1 when late).

## Input latency (v1.1)
- Input is read continuously: `pollInput()` runs at the start of each frame and also every ~1 ms while the main
  thread waits (Switch: GPU fence wait; PC: until 3 ms before the expected vblank, then glFinish; no vsync: the frame
  limiter). An input no longer waits for the next frame, and no longer slips to the following logic tick when a tick
  boundary falls inside that wait (model: ~8 ms less on average from press to first visible movement).
- `interp_lead` (0..0.5, default 0): simT += lead·dt, i.e. optional partial extrapolation of the interpolated view.
  Rendering only; the logic is untouched.

## Sound clip leak (v1.1)
- All three games remove each sound's `soundz` clip when `s.duration == s.position`. `position` returned 0 once the
  channel had finished, so every sound leaked a clip under _root (~4000 after 30 min: logic 30 ms/tick, GC 150 ms/s,
  eventually bad_alloc on Switch). Now SoundObj keeps the last position, and a sound that played to the end reports
  position == duration (Flash behaviour). `duration` uses the SWF rate field (5.5/11/22/44 kHz).
- Preload: keys above q100 = 800 (4x) are neither learned nor preloaded; learning dedupes by scale bucket; preloading
  stops at ~60% of the atlas (estimated from content bounds).

## Creep / blood damage (v1.1)
- All three games test floor creep with `blorz.hitTest(x + _X, y + _Y, true)` (`shit()`), and enemies on hazards
  with `dang2.hitTest(xp, yp, true)`. Flash takes that point in **_root coordinates** (the docs say "Stage"; Ruffle
  does the same: `avm1_root().local_to_global`). We treated it as stage coordinates, and since _root is scaled
  (x2.25 PC, x1.5 Switch), the test landed 1.5-2.25x away from the player: blood far away hurt, blood underneath
  didn't. `mc_hitTest` now maps the point through `_root`'s matrix. Repro: `eval call _root.a parc bloo 300 300`
  then `eval call _root.a shit 300 300` (true) / `shit 675 675` (false; it was true before).

## GC hitches (v1.1)
- Switch perf logs after ~30 min: phases of 30-90 s with GC 200-650 ms/s (lazy sweep at its 18 ms/tick ceiling),
  logic 15-38 ms/tick, "logic delayed" hitches, and 20-70 ms render-thread `adopt` spikes at the same moments
  (snapshot frees competing for the malloc lock).
- ~70% of the garbage was short strings rebuilt every tick ("m12-3.mp3", "hat2", numbers as text). `mkstr` now has
  a weak 8192-entry cache for strings <= 48 chars (Strs are immutable; entries not marked are dropped right after
  each mark). Garbage per tick in Caves: 117-254 -> 49-75 objects. Headless runs stay bit-identical.
- `gcCollect(tickMs)`: the sweep never takes the tick past 12 ms (minimum gcSweepMs, so it always progresses), and a
  mark is postponed on a heavy tick unless the heap is 1.5x over the trigger.
- Replaced snapshots are handed back to the logic thread (`renderFreeRetired`) instead of being freed on the render
  thread.
- Diagnostics: `ISAAC_GCHIST=1` (garbage by type at each collection), `ISAAC_STRPROF=1` (dynamic strings created, by
  pattern), `--stats` prints the total GC time.

## Android (v1.2)
- Same program built as `libmain.so` (SDL 2.30.9's Java activity, fetched by CMake from GitHub) with `gen720/`;
  arm64-v8a, minSdk 24. Gradle project in `android/`; `.github/workflows/android.yml` builds the APK in CI (Google's
  SDK hosts are not reachable from the development sandbox). See `android/README.md`.
- Renderer: `g_glES` → `#version 300 es` shaders and RGBA8 textures. ES has no BGRA upload format, so `texUpload`
  swaps R/B while copying into the PBO (same cost as the memcpy). Output is pixel-identical to desktop GL (max
  difference 2/255 on Mesa). `ISAAC_GLES=1` tests it on PC.
- Data: `/storage/emulated/0/IsaacRecomp/` (from `IsaacActivity.rootDir()` via JNI) holds Isaac.exe, isaac.ini,
  saves, log.txt, performance.txt. Needs MANAGE_EXTERNAL_STORAGE (Android 11+) / storage permission (older): native
  `main` waits (pumping events) until `hasStorageAccess()`. Process is `exit(0)`ed at the end (Android may reuse it).
  "Delete save" restarts through `RestartActivity` (separate process). Background: P pressed if playing, logic
  thread frozen (`logicPaused`) until foreground.
- Touch (`rt/touch.cpp`, `TouchControls`, main thread): in gameplay (snapshot `gameplay`) a finger on the left half
  spawns the movement stick (WASD, 8 sectors), on the right half the shooting stick (arrows, dominant axis with
  hysteresis); floating base; dead zone 18%. HUD targets come from the logic thread each tick
  (`recompTouchTargets`: `hud.cacher` middle row = bombs/E, `hud.it` = Space, `hud.extra` when visible = Q; same
  layout in the three games) and win over the sticks. Keys are held at least 90 ms (game polls at 30 Hz).
  Menus: the finger is the mouse; a short tap also sends an InputEv type 4: the logic thread presses Space for 3
  ticks if there is no button under it and no button on screen (`touchButtonAt` / `touchAnyButton`) - skips cutscenes,
  title cards. Back key: P in game (pause/unpause), Esc in menus (title: the game's quit dialog).
- Controllers (all SDL platforms): context-aware mapping like Switch (gameplay / pause / menu): A confirms and B goes
  back in menus; Start/Back pause in game.
- First device test (a mid-range phone): menu 18-25 fps (17 blurs on the title
  screen; each recomputed blur = FBO switches, very expensive on tiled GPUs), gameplay ~50 fps with many HELD
  frames, preload 34 s, and a tap skipped the intro during the preload (type 4 was not blocked). Changes:
  * render resolution: `IsaacActivity.setRenderHeight` → `SurfaceHolder.setFixedSize` (the display hardware scales
    for free). `IsaacSurface` re-normalizes touches by the view size (SDL divides by the buffer size). Default 720
    lines; automatic mode steps down 720→600→540→480 when gameplay stays <88% of the refresh for 10 s with the time
    in render/GPU wait (not HELD), stored as `auto_height`. `render_height` forces a value.
  * `gpu_sync` off on Android (glFinish after swap serialized CPU and GPU): fence pacing as on Switch.
  * blurs on mobile (`filterBudget` 4/frame, `filterMaxAge` 3, `filterLowRes`): changed blurs beyond the budget
    show their previous result (refreshed at least every 3 frames); smaller RTs. Overlay shows `BLURS (REDONE)`
    and upload time.
  * threads: logic and render pinned to the fastest cores (cpuinfo_max_freq), helpers to the others
    (`platformSetThread`: prio 0x2C = main roles).
  * taps blocked while preloading; touching shows "LOADING n%" (`renderHint`). `_exit` at the end (exit ran static
    destructors under live helper threads: FORTIFY "destroyed mutex"). Saves flushed on the logic thread when
    the app goes to the background.
  * joysticks: base fixed (radius back to 12% of the screen height, as in the first build) (knob clamps at the edge). Pause button right of
    "-LIFE-" (root rect 588,4-616,32; touch area +40%), drawn by `renderPauseButton`.
- Testing on PC: `ISAAC_TOUCH=1`, `ISAAC_TOUCH_INJECT=file` (synthetic touches/back/eval/screenshots in the threaded
  loop), `ISAAC_INPUT_LOG=1`. Under Xvfb without an audio device the opening cutscene can end by itself early; from
  there the title's Start did not react once (not seen when the intro is skipped with a tap).
- Second device test: performance fine. The picture filled only the top-left 2/3 of the screen: SDL adds its
  SurfaceView without layout params, so after `setFixedSize` the view measured itself to the buffer size; now it
  gets MATCH_PARENT (the buffer is then scaled to the screen). Also the activity
  forces immersive mode itself (`goImmersive`, on focus/resume; cutout short edges). Audio sounded worse than on PC:
  we mixed at 44.1 kHz and SDL resampled again to the device's 48 kHz; now the device is opened with
  `SDL_AUDIO_ALLOW_FREQUENCY_CHANGE` (48 kHz requested on Android) and we mix at its rate, with Catmull-Rom
  interpolation instead of linear (3 samples of history across refills; channel end timing and Sound.position
  unchanged, headless runs stay identical).
- Third device test (input and sound lag). In gameplay DRAW was ~14 ms per frame with ~20 quads: the driver waits
  for a free window buffer at the frame's first draw, after input was read. `renderPaceAfterSwap` now clears and
  flushes the default framebuffer right after the swap on Android, so that wait happens before the next frame polls
  input (same frame rate). Texture uploads go straight from memory on Android (the PBO path stalled: 0.2 MB/s cost
  up to 100 ms/s). Audio: 512-sample buffer on Android, and CMake patches SDL 2.30's AAudio backend to request
  `AAUDIO_PERFORMANCE_MODE_LOW_LATENCY` (SDL leaves that call unused; without it Android picks large buffers).
- Fourth device test (a 120 Hz tablet). Audio sometimes started as a rough "motor" buzz that went away when another
  app opened an audio stream (screen recording): continuous underruns. With LOW_LATENCY the AAudio stream's buffer
  size defaults to one burst, smaller than SDL's 512-frame write. The CMake patch now also enables
  `AAudioStream_setBufferSizeInFrames`/`getBufferCapacityInFrames` and sets the buffer to 2x the SDL block after
  open/reopen (capped by the capacity). Input lag: render 1-3 ms, many HELD frames at 120 Hz; what remains is the
  30 Hz game tick plus interpolation (up to ~1 tick); `interp_lead` trades part of it for slight overshoot.
- Analog movement (`joystick_acceleration`, default 1; all platforms with a stick): the game only knows 8 digital
  directions, so a native wrapper around `_root.a.dirkey` (installed by `installMoveScale`, re-wrapped if the game
  redefines it) scales the player's `xenf`/`yenf` by `g_moveScale` after the original runs. The main thread sets
  `g_moveScale` from the movement stick each frame: `moveCurve` = 0 inside the dead zone (touch 18%, controller
  20%), then 40% rising linearly to 100% at 75% of the stick's travel, never above the original speed. Keyboard,
  D-pad and `joystick_acceleration = 0` keep scale 1 (headless runs and determinism unaffected). Switch: in
  gameplay the left stick position is read directly (`padGetStickPos`) instead of the digital StickL buttons.
  Measured: scale 1 / 0.7 / 0.4 = 211 / 148 / 85 px/s.
- Switch (v1.2): `touch_controls` defaults to 1 on Switch as well, so the handheld touch screen uses the same
  `TouchControls` as Android (sticks, HUD taps, menus as mouse + tap = Space). The old Switch-only path
  (`switchTouch`: menus only) remains for `touch_controls = 0`. The pause button is drawn only in handheld mode
  (`appletGetOperationMode`). The .nro metadata (nacptool) carries the author and version 1.2.0.

## v1.3 fixes
- HUD hearts (>12): the game recolors every heart each tick with `colorit` (`new Transform(mc).colorTransform =`), then
  `hud.lif.gotoAndStop(2|3)` for the 24/48-heart layout, whose PlaceObject moves/shrinks h0..h11. We flagged the
  colorTransform setter as "transformed by script" (as Ruffle does), which froze h0..h2's matrix: big hearts on top of
  the small ones. The original Flash Player re-lays them out, so `Transform.colorTransform` now only sets
  `scriptColor` (blocks the timeline's color, not its matrix). Determinism runs unchanged.
- Tears: `create()` attaches the ball at (0,0) after the tick's movement code (`actions1` runs before `playc`); the
  next tick moves it to Isaac and sets `d._y = dy` (-23, the tear's height). The renderer snapped the parent's
  teleport but interpolated the child `d` from 0 to -23: the tear appeared low and rose. Now a teleported node's
  subtree snaps with it (`NodeInterp::jumped`), and a node created at (0,0) in the previous tick that then moves is
  treated as a teleport (`Snapshot::fresh`).
- Stuck shooting: SDL controllers shared one `padKeys` map between the left stick (WASD in game, arrows in menus),
  the right stick, buttons and triggers, and the left stick only re-mapped when it moved. Holding it into the boss VS
  screen turned WASD into an arrow that stayed pressed once the fight began. Now every source goes through
  `keySrc(src, code, down)` (a key is down while any source holds it); the left stick and held D-pad directions are
  re-mapped when gameplay/menu changes (also on Switch for D-pad/StickL buttons). Focus loss / background clears the
  mask and the controller state. `ISAAC_TOUCH_INJECT` gained `axis <n> <value>` and `button <n> <0|1>`.
- Android audio: SDL 2.30's `aaudio_PlayDevice` writes with a 1 ms timeout and drops the rest of the block. With the
  low-latency buffer full most of the time, most of each 512-frame block was lost (the "motor" sound; screen
  recording re-routes the stream to a path with other timing, which hid it). CMake now patches it to write the whole
  block (50 ms timeout, up to 4 tries; blocking is what paces SDL's audio thread) and to grow the buffer by one burst
  on each new underrun (Oboe-style latency tuning). If re-opening the stream after an output change failed, SDL's next
  write used a NULL stream and crashed (the app restarted): it now waits and retries every second. The manifest also
  handles more configuration changes itself (density, font scale, touchscreen, color mode).
- Touch HUD targets: on a wide phone the bomb row is ~2 mm tall and a tap just above/below it spawned the movement
  stick. Targets are now tested in window pixels, grown to at least 13% of the screen height around their center,
  nearest center wins.

## v1.3 features: controller menus, rebinding, save converter
- Controller navigation (`rt/menuui.cpp`, logic thread). The game's menus are SWF buttons for the mouse. In menus /
  the pause screen the main thread turns D-pad / left stick / A / B into InputEv type 5 (`NAV_*`, auto-repeat 0.38 s
  then 0.11 s); `padNavEvent` keeps a focused button among the visible, enabled, on-stage ones of the topmost
  `_root` child that has any (options sheet over the main menu, ...), moves it to the nearest button in the pressed
  direction (distance along + 2.2 x sideways), hovers it with a mouse move (the game's own rollover art) and clicks it
  with a synthetic mouse down/up at a point inside its hit shape. B: `_root.paus` on frame 2 (the pause screen) ->
  P (resume), else Escape (the game's Back buttons have `keyPress "<Escape>"`). Screens without buttons get arrow /
  Space / Escape pulses (3 ticks). The snapshot carries the uid of what turns red: the button, or for buttons that
  are only an invisible hit area (the challenges `pauss.cN`, the collection's `col.iN`) the clip around them; their
  rect is the hit area (`hitStageBounds`). The renderer marks every leaf of that subtree with alpha-add = (10 +
  brightness of the parents) * 255, and the fragment shader's "ink" mode turns pixels darker than paper into one fixed
  red, making translucent ink opaque (some labels are black at ~35% alpha) so every option has the same red. Once the
  parents are darker than 0.97 (the game's `darky` fade to black is a colorTransform on `_root`) it isn't shown: the
  old additive tint stayed red over the fade. Direction choice: candidates inside a 45-degree cone or on the same line
  first (distance between facing edges + perpendicular gap), then anything ahead (within 2:1 for up/down; any for
  left/right, e.g. Collection -> Exit Game). Default selection when a screen opens or the selected option disappears:
  Start (first button of `_root.men.men`) when it is on screen; in the paper sheets (`pauss`, `hud.paus`) the topmost
  option that isn't a Back button (key condition 19 = Escape); elsewhere the one nearest the last selection. While the
  candidates' parents move (the main menu camera, sheets sliding in; capped at 45 ticks) nothing is shown or chosen.
  The mouse over a button (or the rebinding rows) sets `Snapshot::handCursor` -> SDL hand cursor (PC only).
- PC audio: the default output device at start-up is opened by name (`SDL_GetDefaultAudioInfo`), so a controller with
  audio that becomes the system default (DualSense on Windows) doesn't take the sound. On SDL_AUDIODEVICEADDED/REMOVED
  the default is re-checked after 0.5 and 2.5 s: the game moves to it if it isn't a controller ("controller",
  "dualsense", "xbox"... in its name) or if its own device was lost. Android / Switch keep SDL's default device. Mouse/touch/keyboard input sends NAV_OFF (outline hidden). Held directions change meaning when the
  game switches between gameplay and a menu (re-evaluated every frame). Headless: `ISAAC_MENUUI=1` + `eval nav N`.
- "REBIND CONTROLS" entry: `_root.paus` (pauss in menus, hud.paus in a run) frame 8 is "Control options" in the
  three games (same layout); a synthesized text field is placed in it at script depth (local 64,186), removed on
  other frames. Click/tap (`menuMouse`) or controller confirm -> `g_rebindRequests` -> snapshot -> main thread opens
  the screen.
- Synthesized characters: `rectShape` / `textField` build ShapeDef / EditTextDef at run time (ids from 0xfffe down,
  cached by parameters) and `instantiate` them, so the rebinding screen is a normal part of the display list,
  drawn in the game's HUD font (Upheaval, found by name) and scaled with `_root`. `g_synthCharBase` keeps them out of
  the learned preload lists.
- Rebinding screen: state on the main thread (`RebindScreen`, `rt/controls.cpp`), which publishes a `UiModel`; the
  logic thread rebuilds `_root.__controls` when its version changes and returns the row rects (stage) for taps.
  While it is open no input reaches the game. Capture takes the next key / controller button (triggers = 100/101);
  assigning an input already used by another action swaps them. Closing saves isaac.ini.
- Bindings: actions -> keys (SDL keycodes) / controller inputs (SDL GameController numbering everywhere; Switch
  buttons mapped by position). A device that was never customized keeps the original behaviour exactly; once
  customized, its inputs are translated in gameplay (and Pause in the pause screen) to the key the game reads for that
  action given `so.data.frog` / `so.data.left` (`gameCode`), and original action keys that are no longer bound do
  nothing in gameplay. Controller: `controller_move_stick` swaps stick roles. Touch: side and joystick size.
- Save converter (`tools/save_converter.html`, shipped in the packages as `save_converter.html`): ISAACSO1 <-> Flash
  LSO (AMF0). Keeps every field both ways except the Flash-only `wind`/`res` (not written to IsaacRecomp); writes
  `cocks = true` to Flash saves (otherwise the Flash game restores stats from its serial.txt backup); empty cols/boss
  slots become 0 in Flash and undefined in IsaacRecomp, like each game writes them. Tested both ways and round trips
  on saves of the three versions.

## v1.3 follow-ups
- "Rebind controls" label: written with hand-drawn stroke glyphs (`rt/menuui_glyphs.inc`, original artwork; small
  caps like the game's marker labels) as one synthesized line shape, cap height 26 at (74,155) in the options sheet.
  The game's own menu labels are plain shapes (no font to reuse).
- The Hourglass (removed in v1.4, see below): slowed enemies advance their animation only on even ticks (`trgnextd` skips `nextFrame` when
  `trg.free && slow > 0 && !fra2`), while attacks fire on `trg.d.d._currentframe == N`, so each attack frame was seen
  on two ticks. `trgnextd` is wrapped natively: on a held tick the clip gets `holdTick`, and `_currentframe` reads
  N + 0.5 for the rest of that tick (equality and end-of-animation checks fail, range checks still pass).
- Touch: a gameplay <-> menu switch no longer drops the joysticks; their keys are released and re-pressed from the
  finger's last position when play resumes (`Stick::fx/fy`). Joystick type 2: the base is dragged so the finger is
  never farther than the radius.
- Touch taps: whether a tap may become Space is decided by the screen at finger-down (`tapOnButtons`): the tap's own
  click could change the screen first (Credits button -> credits, which a Space skips).

## v1.3.1
- Controller focus colour: the shader's ink mode has two targets, selected by the alpha-add marker: 10 + fade =
  pastel pink (0.78, 0.53, 0.53), 20 + fade = deep red, used only for the main menu's Start (`Snapshot::focusStrong`).
- Navigation: the "same line" test uses the middle half of each rect's perpendicular span. The collection's hit areas
  (70 px, 53 px apart, grid tilted ~5 degrees) overlap their neighbours, so with full spans the item to the left
  counted as "below" and moves went sideways. Score adds 0.3 x the centers' perpendicular offset. Collection opens on
  `i0`.
- Dialogs: a button whose hit area covers >= 80% of the stage (the exit note `men.ex`: "No" is everywhere outside the
  note; also the sheets' Back buttons) restricts the candidates to the clip that contains it; otherwise the exit note
  shared the `men` layer with the main menu and the selection stayed behind it.
- PC saves: `<program folder>/saves/` (was SDL_GetPrefPath; the old files are copied once, never deleted; if the
  folder can't be created, the old location is used). Windows file names are UTF-8 everywhere: the exe carries a
  manifest with `activeCodePage = UTF-8` (`windows/isaac.rc`; Windows 10 1903+), and the save goes through
  `platformFopen` / `platformReplaceFile` (`_wfopen`, `MoveFileExW`) so it works on older Windows too. The restart after
  "Delete save" uses the wide APIs. Before, a user folder with non-ANSI characters made the save unreadable/unwritable.
- Navigation scoring (replaces the above): sideways = distance from the current option's center to the other one's
  span (0 if the center is in front of it); pass 0 needs sideways <= along (centers); score = facing-edge gap +
  0.3 along + sideways + 0.2 center offset. Fixes Fullscreen -> Controls (skipping Music) and Back -> Lefty Flip
  (skipping the wide Rebind label).
- Not options: buttons without any action script (the pause's "Options" left under the in-game exit note on frame 6),
  the pause screen's item icons (`hud.paus.iN`), and, when a full-screen-hit button exists, buttons the mouse can't
  reach (`pointOn`: center or a 5x5 grid must hit the button itself).
- B: on the pause screen itself P; else the dialog's full-screen button ("No"), else a visible Back button (key cond
  19), clicked like the mouse; Escape only when there is none (Escape closed every sheet: Controls -> main menu).
  Default in a dialog: its full-screen button.
- While the screen moves, the current selection stays shown if it still exists; after a press that sets the screen
  moving (`g_afterClick`, 3 ticks) nothing is shown until it settles (the old option used to slide away with the
  camera and the new default appeared after it, which looked like flicker).
- Character select "Random" (`rander`) only acts when more than one character is unlocked (original behaviour).
- PC audio at start-up: if the default output is a controller, the best other output is opened (names with
  speakers / headphones in several languages first; HDMI, digital and virtual outputs last).
- Touch bomb target: `hud.cacher` exists only in Eternal; the original and WotL have the coin/bomb/key icons directly
  in `hud` at the same place, so the target comes from the same HUD-local rect (249.8,11.1)-(279.4,66.3).

## v1.4: differential tests against Ruffle (enemies)
- `tools/difftest/`: a patched Ruffle (`isaac_harness`) runs the same HD-patched SWF and test script as the recomp,
  with Flash's random generator seeded identically (`ISAAC_AVMRNG`) and a virtual clock; ball/player/room state is
  compared tick by tick. Enemy runs: every enemy type of the three games alone in the first room (600 ticks of
  random input and shooting); room tours: 12 random rooms per floor on every floor, god mode, random input.
- Random numbers: the recomp now uses Flash Player's generator (avmplus RandomFastNext + RandomPureHasher, as Ruffle):
  Math.random() = n / 2^31, random(max) = n % max. Seeded from the clock in play, fixed in headless tests.
- getTimer() in tests: `tick * 1000 / fps` (was `tick * (1/fps) * 1000`, which gave 27599 instead of 27600 and changed
  the number of random numbers the game burns at the start of each floor).
- `_x` / `_y`: stored in whole twips truncated toward zero (Flash/Ruffle), not rounded; +-Infinity -> -107374182.4;
  NaN/undefined/null ignored, Infinity accepted (was rejected).
- gotoAndStop/gotoAndPlay(frame): only a whole number is a frame number. Anything else (a fractional number too) is
  converted to a string and resolved as "path:frame" / "path.frame" (right-most ':' or '.'), the frame being a
  number (Rust f64 syntax) or a label. So `gotoAndStop(567.5)` looks for a clip named "567" and does nothing; the
  recomp went to frame 567 (clamped to the last one): a WotL boss (type 97) flashed its last sprite frame for a tick
  when hit. Frame labels are case-insensitive (stored lowercase).
- hitTest(x, y, true): exact port of Ruffle's shape_hit_test (winding numbers on the SWF edges in twips, one-sided
  fill edges, even-odd per style layer, strokes hit within half their width, min 1 px on screen) and of its mask
  handling in clips (children under a mask only hit where the mask does). The flattened polygons (6 segments per
  curve, strokes ignored) were off by up to ~1 px near curves: on WotL's spider boss (type 100) the web creep caught
  the player one tick later than in Flash (`shit()` -> `blorz.hitTest`), so movement diverged.
- Results after the fixes: every enemy type of the three games (72 OG, 90 WotL, 90 Eternal; 600 ticks each) and room
  tours of every floor (12 rooms x 300 ticks; 40-50 different enemy types met per game) identical to Ruffle, including
  rotation, scale, alpha, visibility and animation frames. Eternal runs without `mdm` there ("nozinc": _root at
  125 %), so it uses `tools/difftest/start_eternal.txt` (mouse clicks at that scale).
- The Hourglass fix (v1.3, `trgnextd` wrapper) was a deviation: Ruffle confirms the original fires twice per attack
  while slowed. Removed in v1.4 (the original behaviour is kept).
- Fistula (OG, types 71-73): identical to Ruffle in the empty room and in real rooms. It does not cross pits in the
  original either: non-flying enemies collide with `mhit()` (any `levz >= 1`, pits are 3); only `flyby` enemies use
  `mhitx()`, which lets them over pits.

## v1.4: bosses
- Each boss room template (`_root.levz[_root.bossl]`, b1-0 ... b42-x, horsemen h1-h5, alt bosses a*, demon, satan,
  krampus...) is played on its floor (`tools/difftest/gen_boss.py`: `newstart` up to the chapter, teleport to the boss
  room with that template, auto-aim at the nearest enemy (`eval aim 1`, same rule in both harnesses), random movement,
  god mode) and compared with Ruffle tick by tick until the boss dies.
- for-in over arrays: Flash (and Ruffle) store array elements as ordinary properties, so `for (z in arr)` returns the
  elements most recently ADDED first, not by descending index. `levz = new Array(200)` is filled in tile order, and
  `for (z in levz)` (killing every poop when a boss dies, `killa`) visited the cells in another order: the random
  numbers went to other cells (WotL b2-0, splash rotations, then everything). `Array::ord` keeps the insertion order
  once an element is added below an existing one; while arrays only grow upwards the old descending-index order is
  the same thing. Array setProp also left gaps as `undefined` instead of holes (they were enumerated).

## v1.4: items
- Each item (OG 1-132, WotL/Eternal 1-198) is put on a pedestal under the player (`create(x, y, 0,0,0,0, 5.1 +
  item/10000)`), picked up, then three waves of enemies are fought with auto-aim; the active item is charged
  (`_root.itc = 1`) and used every 90 ticks, bombs are placed (`tools/difftest/gen_item.py`). Pills, cards and trinkets:
  `5.07 + col * 1e-9` (col 1-6 pills, 7-28 and 70-74 cards, 29-61 trinkets), used with Q.
- _xscale / _yscale / _rotation: ported Ruffle's transform cache. The values set by script are kept (percent,
  degrees) and returned exactly; the matrix is rebuilt from them with f32 a..d; after a matrix change (timeline) they
  are derived from the matrix (atan2 * 180/pi, Rust's to_degrees / to_radians constants). The recomp stored radians
  and unit scales, so `_rotation` read back with an error in the last bit: Mom's Knife (item 114) turns with
  `knife.d.z._rotation += f1 * 0.7` and computes its position from it, so it drifted by 1e-12 px per tick until it
  hit something one tick apart from Flash. `_width` / `_height` setters follow Ruffle too (rotation-aware).
- The Hourglass (item 66, and Eternal's item 124): identical once the v1.3 slow fix was removed (v1.4: reverted).

## v1.4: physics / HD patch audit
- Ruffle with the ORIGINAL swf (800x600 stage, _root at 125 %) vs Ruffle with the HD-patched swf (1440x1080, 225 %),
  same input and seed (`tools/difftest` cmp_scale idea: only the start click differs): OG 72 enemy types (alone and
  killed), 8 floors of rooms, 132 items (1-66 all, odd ones above); WotL 90 enemy types, 8 floors, odd items 1-99.
  399 runs, all identical: the HD patch does not change the game (positions, knockback, hit tests...).
- getTimer() in play is the real time since start (as Flash): the game burns getTimer() % 100 random numbers at the
  start of each floor (`levz.length <= 1`), and the frame clock (n * 1000 / 30) only gave 0 / 33 / 66. Headless runs
  keep the frame clock (deterministic, as the Ruffle harness); `ISAAC_FRAMECLOCK=1` forces it in play. setInterval
  follows the same clock. The AUTO quality code may now see < 30 fps after a slow frame and lower `_quality`, which the
  renderer ignores.
- `-ffp-contract=off` for every target: ARM compilers (Switch, Android) contracted a*b+c into fma by default, so the
  physics differed from PC / Flash in the last bit.
- Known, not changed: SharedObject saves array holes as undefined (the game only tests them for truthiness); Eternal's
  HD scale (Zinc path) can't be checked in Ruffle (no mdm), same patch as OG/WotL.

## v1.4: input delay on Switch (performance.txt from a real console)
- Floor 1: logic ~2.5 ms/tick, display margin ~4.5-5 ms, ~30 extrapolated frames/s. Busy rooms on floors 2-3: logic
  5-7.5 ms (GC 40-64 ms per second with 16+ entities), margin 8.7-11 ms, 6-15 extrapolated frames/s: ~5-10 ms more
  input-to-image delay. Render draw ~16.2 ms per frame on every floor (no headroom, but constant).
- `gc_after_tick` (isaac.ini, default 1): gcCollect runs after the snapshot is published, so it no longer counts in
  `pubDelay` (the margin follows pubDelay). `max_margin` (ms, default 6 on Switch, 0 = automatic elsewhere) caps the
  adaptive margin; late ticks are extrapolated (alpha up to 1.35). Both are written into an older isaac.ini with their
  explanation (`kLateSettings`).
- Testing aids: `ISAAC_TICKMS=1` (headless: cost of every tick), `ISAAC_MIXMS=1` (headless: cost of mixing 1/30 s).
- Switch layout (and Android: IsaacRecomp/saves/): saves / preload / performance.txt in sd:/switch/isaac/saves/ (copied from sd:/switch/isaac/ the
  first time), tools/save_converter.html next to the .nro, as on PC.

## v1.4: sound
- Mixer locking: the audio callback used to run inside SDL's device lock and the game took the same lock for every
  Sound call (position / getVolume / setVolume / start / stop): every tick the game asks each playing sound for its
  position (the `sz` loop), so it waited for the whole mix (MP3 decoding included). Now each channel has its own
  mutex, held only while that channel is mixed / started / stopped / seeked; what the game reads every tick (active,
  decoder alive, played position, stream position) is published by the mixer in atomics. Volume / pan are atomics.
- Timeline sound envelopes (SoundInfo HasEnvelope): parsed and applied like Ruffle's EnvelopeSignal (levels / 32768,
  linear between points, positions at 44.1 kHz scaled to the output rate, counted from the start). Used by the
  ending animations (Chest_Drop at ~30 %, "Satan find" at 25-50 %), which played at full volume.
- Channel limit (48): when all are busy the oldest sound that isn't music (looping, a stream, or longer than 10 s) is
  replaced; if every channel holds music the new sound is dropped. The music used to be the first one replaced.
- Switch mixes at 48 kHz (the console's rate) like Android: no second resampling by SDL.
- Opening a chest that gives a pedestal (or some other outcomes) pushes Isaac away in the original too:
  `xbew -= dx * (70 - d) / d * 0.4` (up to ~25 px/tick when touching it); identical to Ruffle in 22 runs.
- Icon: windows/isaac.ico (16-256 px, from the Switch / Android artwork) as resource 1 in windows/isaac.rc (SDL uses the
  first icon group for the window class); Linux: rt/icon64.inc (64x64 RGBA) with SDL_SetWindowIcon.
- Android build: core.cpp's ISAAC_RNGTRACE backtrace is Linux-only (`!__ANDROID__`: bionic has no backtrace() before
  API 33). Syntax check with an empty execinfo.h first in the include path to catch this on PC.

## v1.5: mods
- `mods/*.mod` next to the program (Android `IsaacRecomp/mods/`, Switch `sd:/switch/isaac/mods/`): ini-style text,
  `id` (required; `[a-z0-9_-]{1,40}`, lower-cased), `name`, `version`, `author`, `description`, `engine` (defaults to
  the id); every other `key = value` is an option of the mod (`ModInfo::opt`). Turned on by id with `mods = a, b` in
  isaac.ini (`ISAAC_MODS` overrides it, for tests). One mod per engine. Everything is logged in log.txt.
- Engines are built into the program (`kEngines` in mods.cpp; `modsTick` dispatches them). A mod file whose engine this
  version doesn't have is listed but not loaded. No scripting: a mod is code in the runtime plus a file that turns it
  on and carries its options.
- The mods in the source tree's `mods/` are built in (CMakeLists.txt turns them into `build/gen_inc/mods_builtin.inc`)
  and written into the mods folder the first time the program sees each one (a deleted mod stays deleted - see "v1.5:
  closing round" -, a new version's new mods appear). This is how Android gets them: the APK has no folder
  to unpack. Folder listing / files go through `platformListDir` / `platformFopen` (UTF-8 paths on Windows).
  `warning` and `help` (a page in tools/) are only for the mod manager.
- `modsTick()` runs on the logic thread after the frame's scripts and `recompPatchesTick()`, before the snapshot, in
  both the headless and the threaded loops.
- tools/mod_manager.html: picks the game folder with the File System Access API (Chrome / Edge / Opera: reads
  `mods/*.mod` and `isaac.ini`, writes both back) or takes dropped / chosen files in any browser and downloads the
  new isaac.ini. It only rewrites the `mods =` line (added with its comment if missing; CRLF kept) and, for options
  changed in the page, those lines of the .mod file. Its .mod parser follows mods.cpp.

### StatOn
- Read-only, and verified so: with it on, item runs (wotl 7 items, eternal 7, og 3; 600 ticks each, `batch_item.sh`
  with `ISAAC_MODS=staton`) give output identical to Ruffle's line for line.
- Damage is the game's `_root.a.dmgdo()`. It touches the RNG and writes `_root.firrb` and `a.chal`, so StatOn saves and
  restores the RNG state and call count (`rngSave` / `rngRestore` in core.cpp) and puts both variables back (erasing
  them if they didn't exist). Eternal fires tears with an extra x1.15 when `ups[4]`, `doub`, `ups[7]` or `ups[12]`;
  StatOn shows that. Called every 6 ticks.
- Other stats: speed `_root.playsp` (recomputed by the game every tick), tears `30 / (_root.firra + 1)` per second,
  range `_root.firrr * 6.5 / 23`, shot speed the per-version multiplier from `a.ups` (a copy of `_root.ups` refreshed
  by `upa()`: `_root.ups` can be ahead of it), luck `_root.luck` (undefined in the original game: row hidden).
- Devil / angel room chance (`dealChance`): the formula of the boss room's door set-up (`trg.sat` in the room script,
  the same in the three games): `min(0.3, ups[51] * 0.2) + 0.01`, +0.25 `_root.it == 2` (Book of Belial: `_root.it`
  is the active item's number minus 32, or 40 from item 55), +0.35 `_root.it == 38` (Book of Revelations), +0.35
  `_root.bumkill`, +0.35 `bossdmg` (reset with each room: counted as true outside the boss room), +0.99 `_root.devil`
  (true at the floor start, false once hurt by `playerhurt` with `f2 <= 200`); halved if `_root.lastdev + 3 > chaps`,
  again if `+ 2 >`; never on chaps 1, nor >= 9 (the original: == 9). `_root.devil` 2 = the door appeared, 3 = the roll
  failed. Angel (WotL / Eternal): `_root.altsat = random(2) == 0 && evs == 0 && lastdev > 0` at the floor start; shown
  as half and half, the real roll only once the door opens.
- Drawn as clip `__staton` at depth 1048000 inside `_root.hud` (so it follows the HUD's visibility and scale), with the
  synthesized shapes / text fields of menuui.cpp (`synth*` wrappers) and the HUD's font. Rebuilt when the HUD is
  replaced; removed outside gameplay (`recompInGameplay`). Deltas add up for 60 ticks and fade in the last 15.

## v1.5: GenesisConsole
- `rt/mod_genesis.cpp` (`mods/GenesisConsole.mod`, engine `genesis`). The main thread only routes input (main.cpp:
  the console key - scancode, ` by default, so the key left of 1 on any layout -, SDL_TEXTINPUT, the controller's
  Back / Switch Minus, three fingers on a touch screen) to `genesisKey` / `genesisText`; editing, history
  (`saves/genesis_history.txt`), Tab completion and the commands run in `genesisTick` on the logic thread. While it is
  open, every input goes to it (keys released on open) and the logic loop skips runFrame / runIntervals /
  recompPatchesTick (`genesisPausesGame`), still building snapshots so the console is drawn. Headless runs don't
  pause (scripts count ticks); `eval genesis open|close|type ...|key <n>|<command>` drives it in tests,
  `ISAAC_GENESIS_LOG=1` copies its output to the log. The test injection clock (ISAAC_TOUCH_INJECT) adds the ticks
  spent paused; it has `key|kdown|kup <SDL key name>` and `text <string>`.
- On the Switch, SDL's inline software keyboard (SDL_StartTextInput on A) sends the whole line when it closes: run at
  once. Pad input is ignored while it is shown (it reads the controller itself).
- Nothing saved: `g_saveLocked` makes SharedObject.flush a no-op (exit, background, the game's own flush). Nothing
  unlocked: `_root.locker` (the unlock flags; `unlos()` shows them and calls the Steam achievements) is write-guarded:
  a write turning an entry on is dropped. The write guard is generic: `Object::guarded` (a byte in the padding after
  `kind`) routes setProp, and setMem's array fast path, through `g_writeGuard`; objects without the flag pay one test.
- Game functions used: `create(x, y, 0, 0, 0, 0, type)` (pickups `5 + frame / 100 + col * 1e-9`: frame 1 hearts (col
  1 red, 2 half, 3 soul, 4 eternal), 2 coins (1 penny, 2 nickel, 3 dime), 3 keys (2 golden), 4 bombs (2 double, 3
  troll), 5 chest, 6 locked chest, 7 pill / card / trinket (col 1-6 pills, 7-28 tarot, 70-74 playing cards, 29-62
  trinkets), 8 slot machine; `5.1 + item / 10000` a pedestal; enemies by type, a decimal = variant). The original has
  no eternal hearts, dimes, golden keys, troll bombs, trinkets or playing cards. `give`: as golev() gives starting
  items (`player.empty = false; lastcra = -100; highs = player; player.it = n; powerlevel()`). `kill`: `hurt(ball,
  hp + 1000)` on every ball with s >= 10 (not 33, 37, 42, 44). `goto`: `a.tar = room; a.teller()` (room 166: devil /
  angel by `levz[166]` "satan" / "sata" and `altsat`; 169 the error room). `stage`: `_root.chaps = n - 1;
  newstart(0, 1)`; chaps > 8 other than 11 becomes 9, so `next` from 9 sets 10 first. The alternative floor is a coin
  flip at generation unless `_root.heaven == 2` (reset by the next room's set-up); for the normal floor the floor is
  made again (stageTick) until `altchap` is 0. `doors`: `a.keyd = true` (Dad's Key). `map`: `_root.world = true` +
  `upa()`.
- Held stats: the game recomputes them all the time, so the console wraps functions on `_root.a` (installed / removed
  every tick: each room makes a new `_root.a`; same technique as the analog-movement `dirkey` wrapper): `dmgdo`
  returns the fixed damage; `firr(trg)` (called at each shot: `player.fire` is the cooldown, `_root.firra` what the
  HUD / StatOn read) sets the fixed delay `30 / tears - 1`; `create` changes the player's tears (round(type) 2,
  not `ba` / knife) for range (`dy = -range * 23 / 6.5 - dm * 5`, the inverse of `firrr = -dm * 5 - dy`) and shot
  speed (velocity * fixed / the game's own multiplier); `playerhurt` does nothing in god mode. Speed: `_root.playsp`
  is computed and used inside playc(), so _root is write-guarded while speed is fixed (every write of playsp becomes
  the fixed value).
- Enemy names (`mod_genesis_enemies.inc`): the game has none; Rebirth kept the Flash type numbers, and every type of
  WotL was spawned and looked at to check them (95 shows nothing alone). Item names: `_root.st1` at run time;
  trinkets / cards: the lists in the game's own functions.
- Drawn as `_root.__genesis` (depth 1048500, above the rebinding screen) with synthesized rectangles / text fields in
  the HUD font; text measured with the font's advances (raster.cpp's layout) for wrapping and the caret. Badge
  `_root.__genesisbadge` while a run is on.

## v1.5: WideSaac
- The renderer has a view (snapshot `view` / `viewClip`, set by the logic thread through `g_viewReq`): the stage
  rectangle fitted to the window and centered; `viewClip = false` draws (and scissors to) the whole window. Unset:
  the whole stage letterboxed, as before. View changes are eased (~14/s exponential) and nothing is cut while easing.
  `stageToWindowFor` follows the view, so mouse / touch mapping, the touch pause button and the focus outline do too.
- Outside the 640x480 frame the games draw `_root.overlay` (above the HUD): a tiled background of faces. With
  `fill`, the view is the stage with `viewClip = false`, so that art fills the sides of a wide screen instead of
  black bars (it covers about 1.5 stages; past it, black).
- Hyper Zoom, while playing (`recompInGameplay`, GenesisConsole closed): the view is the room, _root (0, 77.5) -
  (640, 480). HUD pieces are moved / hidden in the snapshot only (`g_snapOv`: per display object, hide and / or a
  replacement local matrix, applied in `addNode`), so the game never sees it and runs are unchanged. Groups (HUD
  coordinates, the same in the three games): `lif` (hearts) to the top right; `it` (active item and its charge
  pips) + its text; the counters block (x 212-300, y < 75: icons, numbers, `kep`, Eternal's `cacher`); `pilll` /
  `extra` (pill / card). Everything else entirely above the room is hidden, and `_root.mapa`. They go over the room's
  right wall: past the room, `_root.overlay` would cover them. `wideHudMove(group)` gives the move to
  `recompTouchTargets`, so the touch areas (bomb counter, active item, pill / card, pause button) follow.
- `g_windowAspect` (set by the renderer each frame) tells the logic thread the window's shape.

- Minimap+ (option `minimap`, Hyper Zoom only): `_root.mapa` is a bitmap the game redraws with every room (its map
  code draws each seen room piece at `(e % 10 * 25 + 15, floor(e / 10) * 10 + 7)` map units and centres the map on
  (130, 40) through `mapa._x / _y`, keeping the extremes in `_root.a.minx / maxxx / miny / maxy`). Shown, its snapshot
  matrix is `translate(room centre) * scale(k) * translate(-130, -40) * mapa.m` (k up to 2.3, fitted to 470 x 300) with
  `SnapOv::alpha` (new: multiplies the node's alpha); a backdrop (`__widemap`, a clip at depth 1047900 in the HUD,
  under `mapa`: the HUD is at depth 16684, mapa 16685) is sized from those extremes. Fades in / out over 4 ticks, and
  to a quarter while Itemnomicon's card is shown (the card is in the HUD too, so under the map).
- Toggle (main thread, `wideToggleMinimap`; `wideMinimapAvailable` is set by wideTick while the Hyper Zoom view is
  on): M (unless M was bound to an action in the rebinding screen; the game doesn't use it), the controller's L3 (in
  place of its default pause: Start / Back still pause; not when L3 was rebound to another action), on Switch L3
  released without R3 (L3 + R3 stays the diagnostics overlay), and four fingers: three fingers wait 0.2 s for a
  fourth before opening GenesisConsole. Tests: `eval wide minimap`.
- WideSaac leaves the HUD's `__*` children (the mods' own clips) alone when it hides the band.

## v1.5: PillLog and Itemnomicon
- Shared: `rt/mod_ui.*` (text fields in the HUD font, measured and wrapped; rectangles as a scaled 100x100 synthesized
  shape). Both draw in a clip inside `_root.hud` (`__pilllog` 1047940, `__itemnomicon` 1047950) and read the room's
  pickups: `_root.a.ball` entries with `s == 5`, not `empty` (a taken pedestal) nor `dones` (being picked up).
  `d._currentframe`: 10 pedestal (`it` = item), 15 shop slot (`d.d` frame 4 an item with `it`; 3 a card / pill with
  `col`; 1, 2, 16 hearts / bombs / keys...), 7 pill / card / trinket on the floor (`col`). Test: `eval pickups`.
- PillLog: `_root.piller[col]` is a pill colour's effect, rolled the first time one is taken (`piller()`; `.2` = the
  positive variant, forced by Lucky Foot / PHD) and reset with each run; the HUD already names the held pill with it
  (`_root.hud.pilll.tex`). `effectOf` is that HUD switch per version (OG: 13 = TelePills, no 14 / 17; Eternal: 17
  Shot Speed, "Full Health?" in hard mode). The pill's look: `pic(col)` = `_root.picers[col - 1]` (OG: col). The
  pickup banner is `st11("Pills here!")` -> `_root.hud.st1.tex`, which the game only writes: PillLog replaces that text
  when the held pill is known (the only write; a determinism run with all the mods on differs from one without only
  in that text). The pause list (when `hud.paus` is on frame 2) shows pill icons as copies of the HUD's `extra` clip
  (frame 11 of its `d`, `d.p` on the pill's frame).
- Itemnomicon: the nearest described thing within `range` of the player (not while paused). Texts and stat lines
  are generated: `tools/itemnomicon/gendata.py` -> `rt/mod_itemnomicon_data.inc` from `texts.py` (names and
  descriptions, checked against the game's code: `powerlevel()` per item, the `ups[n]` / `trixx(n)` uses, the card
  switch) and `measured_*.json` (`measure.py` / `parse.py`: each item given alone with GenesisConsole, before / after
  stats). Tears come from the game's tear formula (`firr()` per version) instead: Ipecac, Mutant Spider and
  Polyphemus set `ups[2]` (the Inner Eye's triple shot) and removing them doesn't clear it, which skews the later
  measurements; the formula matches every clean measurement. Range changes under 0.5 are the game's random tear
  height. Active items get no stat lines (giving one replaces the held one). Charges: the game's `itc` table by
  `_root.it` (item - 32, or - 40 from 55; `itc[n]` set later for the WotL actives). Trinket stats from the code
  (Curved Horn +2 damage after dmgdo's square root, Goat Hoof +0.15 speed, Cancer -2 tear delay, Eternal's Game
  Squid +1 damage). The card goes over the thing, under it if the player stands above, beside it if neither fits.
- Mod manager and `mods/enabled.txt`: Chrome's File System Access refuses `.ini` names ("Name is not allowed" from
  getFileHandle), so the manager can't read or write `isaac.ini` there. It writes the list of mods that are on to
  `mods/enabled.txt` (one id per line, `;` comments) and `modsInit` uses that file, when it exists, instead of
  isaac.ini's `mods =` (logged). It still shows isaac.ini's line if the browser lets it read the file (directory
  iteration), and downloads enabled.txt in browsers without folder access.

## v1.5: BaseTime and The Gone
- Shared: `modsTick` clears `g_snapOv` once per tick before the mods run (each mod adds its snapshot-only changes;
  WideSaac merges into existing entries instead of replacing them). `SnapOv::hasCx` applies a colour transform over the
  node's own. `modsRunSerial()` counts the game's `newstart(true)` calls (new run: from the menu, Replay after dying,
  R held), from a wrapper on `_root.a.newstart` installed while BaseTime or The Gone is on: `_root.newstartt` is set
  and cleared within the same tick on Replay, so it can't be seen from outside. `synthHandText` (menuui.cpp) writes any
  text in the menus' marker style with `menuui_caps.inc` (`tools/hand_glyphs.py`: original strokes for A-Z, digits,
  a few signs; small letters as small capitals).
- BaseTime: game ticks (30/s). Run: starts on the first tick playing (`recompInGameplay`) after the menu / a new run
  (`newstartt` false); counts every tick. Floor time: ticks playing; reset when `_root.chaps` changes. End candidates:
  death (`player.dones` with `player.d` on frame 6; 50 ticks later deathscripts revives with 1up! / Dead Cat / Ankh,
  which discards it) and endings (`_root` frames 9-40: `_root.gotoAndStop(9 + wins ...)` from the chest / big
  chest; Mom's ending in the original goes back to the game, which discards it). Finalized (logged, saved to
  `saves/basetime.txt`, not with GenesisConsole on) at the menu (`_root` frame 5) or a new run; with no candidate it's
  "unfinished". Drawn in `_root.hud` (`__basetime`, left of the map; with Hyper Zoom at the room's bottom left), and
  on the main menu as a clip on the menu sheet (`_root.men.men`, which pans: the main page is at sheet (-227.6,
  -198.6) from _root, the same in the three games).
- The Gone, character select: the ring is `_root.men.men.cha` (WotL / Eternal; unnamed in the original: the child
  with `i0` and `inc`). Its onEnterFrame (keys / arrows change `cha.skiner`, the ring turns toward `skiner * 360 /
  chars`, `_root.skiner` from it, portraits i0..i6 placed with `x = -sin(a) * 100 + 100`, `y = cos(a) * 25 + 65`,
  scale / alpha y, depth `round(y) * 10 + e`) is wrapped: `cha.skiner` == chars or -1 selects The Gone (the game then
  sees 0: Isaac), +1 / -1 from it go to Isaac / the last character; after the game's code the portraits are placed
  again on a ring of chars + 1 (the per-version slot tables: which `i` clip and which skiner value brings each to the
  front) with a pale copy of i0 for The Gone. Its card: `inc` hidden in the snapshot, `__gonecard` in marker text.
- The Gone, in the run (the game plays Isaac): Spirit of the Night given like a starting item (original: Transcendence
  + Ouija Board); every tick `player.hp` and `player.mhp` 0 (the game recomputes mhp each frame from a base of 3; hp
  0 with soul hearts is how ??? lives), `_root.armor` at most 0.5 (a hit then kills by the game's own rule in
  playerhurt), `_root.eta` false, `ups` 11 / 81 / 161 and `catlives` 0 (both `_root.ups` and `a.ups`). `balljunk`
  (the collision handler; `lows` / `highs` the pair) is wrapped: a heart (pickup frame 1, or a shop slot on frames 1,
  5, 13, 17) isn't collected (`nohit = false`: pushed, as at full health); a devil deal (shop slot, `a.satan`) is
  bought with the game's coin path (`satan` false and its price added to the coins for the call, given back if not
  bought), then `_root.evs` / `locker[54]` as the deal path does, and the other deals get `done` (removed). HUD:
  `lif` hidden in the snapshot, "-LIFE-" (part of the band's art) covered by a rectangle in the band's colour; the
  player clip's colour transform inverted (Spirit of the Night's black body becomes white; original: just pale).

## v1.5: later fixes (mods)
- Text raster cache: `EditTextObj::version` (the cache key's variant) is now a hash of the text and colour instead of
  a counter, so a field showing a text it already showed reuses its raster. BaseTime's run timer (a new string every
  tick) was rasterized and uploaded 60 times a second (text + shadow): on the Switch that meant GPU stalls of ~43 ms
  (draw time, "rasterized 2" in performance.txt) a few times a second. It now draws one field per character, so
  after the first seconds nothing is rasterized at all.
- StatOn's range: `_root.firrr` comes from the last tear, whose fall has a random part (`dm = rand() * 0.2`, up to
  0.28 of range): changes under 0.3 are ignored, so the value and its +/- no longer flicker while shooting.
- WideSaac: in the menus (`_root` frame 5) `_root.overlay` is hidden, so on a wide screen the menu's own sheet (much
  larger than the stage) fills it. Hyper Zoom stays on whenever `_root` is on its game frame (2) with a player, also
  paused and on the death screen (whose diary page, `hud.paus` frame 3, is drawn at 0.86 in the room's middle);
  Minimap+ only while playing.
- The Gone's portrait (a pale copy of Isaac's) is created at a free depth (5000): the ring's portraits use
  `round(y) * 10 + e` (400-910), and placing it at 900 replaced Isaac's when Isaac was in front.
- BaseTime: digits sit in fixed-width slots (the timer doesn't shift as it counts) and are centred in them: the
  narrow "1" left-aligned left a hole before the next character ("01 :00"). Main menu: a note of its own (the menu
  notes' paper `0xe7e0c9` and grey ink, tilted 2.5 deg, shadow, tape). With Hyper Zoom the timer is on the room's
  bottom left wall, where Eternal's hard-mode pentagram (`hud.hardon`) is: the mark is drawn 35 units higher
  (snapshot only).
- WideSaac, boss intros: `_root` on its `bosscuts` frame (4) between the boss room's door and the fight showed the
  whole 640x480 (the zoom went out and back in). With Hyper Zoom the view stays the room's and the intro's root
  children are drawn scaled by 402.5/480 and centred into it (`g_snapOv`); `overlay`, `hud`, `mapa` and `olda` are
  hidden. The new `ViewReq::cut` / `Snapshot::viewCut` rectangle (stage pixels) narrows the renderer's drawn area
  (scissor and background quad), so the sides are the clear colour (black) whatever the intro draws there.
- Boss music (patches.cpp, all three games): `soundfra()` ends the boss theme the first frame `_root.a.ashut == 0`
  (`bossmusic = 2`, once per room). A boss that splits on death (Duke of Flies' `flya()` in `deathscripts`) leaves
  one frame with no counted enemies before its spawn is counted: the theme faded and restarted (ashut > 0.9 again)
  and when the spawn died `bossmusic` was already 2, so no "boss defeated" jingle. `_root.soundfra` is wrapped: while
  the room has been empty for fewer than 3 frames, the music code sees `ashut = 1` (restored afterwards). Music only.
- Phase lock (main.cpp, threaded loop): performance.txt showed "HELD" ~30 of 60 frames during play on Switch: a
  tick published just after a frame started is due for that frame but not there, so the frame extrapolates the
  previous motion (alpha up to 1.35) and the tick appears one frame later. Not a v1.5 regression in code, but a
  faster logic (lower margin) made it more frequent. The render loop now measures where frames start (circular mean
  of `fstart mod period`) and, when the tick period is a whole number of refresh periods (60 / 120 Hz), the logic
  loop nudges its clock (`base`, at most 0.4 ms per tick) so each tick is published ~1.5 ms + the recent worst
  publish delay before a frame starts: no extrapolated frames, evenly spaced interpolation (alpha ~0.5 / ~1.0) and
  the earliest possible first appearance of each tick. `ISAAC_NOPHASELOCK=1` turns it off. Timing only.
- `ISAAC_MODPROF=1`: time spent in each mod (mean / max ms, logged every 3000 ticks). All mods are under 0.01 ms per
  tick on PC.

## v1.5: last round (mods)
- Built-in mods are updated in place: when the program's copy of a mod (`mods/*.mod`, built in) has a higher
  `version` than the file in the mods folder, the file is rewritten (`upgradeBuiltin`, mods.cpp), keeping the player's
  value of every option whose comment line above it is unchanged (an option that changed meaning - Itemnomicon's
  `range`, now in tiles - gets the new default). A deleted mod stays deleted, as before.
- Mod manager: an option whose comment reads `; key = a | b | c: ...` is a drop-down list; 0/1 options are tick boxes
  unless the comment gives a numeric range (`range = 0.5-4` with value 1).
- The Gone: the original game only hurts a player with `hp > 0` (`if (lasth - fra < 0 && ... && player.hp > 0 ...)`
  in its hurt function), so hp kept at 0 made him immortal there. In the original his red hearts are kept at 0.5
  (never drawn: the HUD's hearts are hidden): a hit takes the half soul heart (armor) and the game's own death test
  (`player.hp <= 0 or !(player.mhp > 0 or armor > 0)`) kills him. Damage: Isaac's (`firrb = 3.5`).
- The Gone's card on the character select screen is made of the game's own lettering: the cards of the ring's `inc`
  clip (a frame per character, a sprite whose depth-1 shape is the hand-drawn text; identical in the three games)
  are split into outlines, grouped into rows (by height) and letters (by horizontal overlap), and the letters needed
  are taken from known places (`kLetters`: e.g. T, H, E, A, R from YUM HEART) and put together into new shapes:
  "THE GONE" (x1.1) and the item name(s), scaled down to fit. G is a C with a bar (MAGDALENE's G touches its D: one
  outline). Icons (heart, speed, damage, item box) are the clips placed on Isaac's card; the speed and damage tallies
  are Isaac's (II, II). OG: two item rows, TRANSCENDENCE and OUIJA BOARD, as Eve's two items.
- Itemnomicon: no background; texts drawn with eight dark copies around them (`modui::textOutlined`: one raster for
  the eight, same field and text). Names in the colour of the item's quality (Rebirth / Repentance's quality of the
  same item number, `kQuality`; 43 and 61 are not real items). `range` in tiles (45 units each, +12 for the bodies).
- BaseTime: game time = ticks while `recompInGameplay` (pauses, cutscenes, loading excluded); total time = the game
  clock `g_player.timeMs` since the run's first tick (real time in the threaded loop, the frame clock in headless
  tests). Both freeze at a death or an ending and resume if the run goes on. Endings: `_root` frames 9-40, named by
  the floor (`_root.chaps`: 6 Mom (the first Mom kill only), 8 Mom's Heart, 9 Isaac (Cathedral, altchap) / Satan
  (Sheol), 11 The Chest) with ranks 1, 2, 3, 3, 4. The best time (one per `menu_time`: game / total) is the fastest
  run to the furthest-ranked ending; a further ending replaces it whatever its time. A run that reached any ending is
  a "win". basetime.txt: `last_game`, `last_total`, `last_result`, `best_game(_ending)`, `best_total(_ending)` (1.0's
  `last_run` is read as both times; its `best_run` is dropped: its ending is unknown).
- WideSaac, shading: a plain rectangle (one solid fill, one outline of at most 6 verbs, no lines) that covers the whole
  640x480 in `_root` coordinates - among `_root`'s children, the HUD's and the pause sheet's (two levels) - is drawn
  8x larger around its middle (snapshot only), so the pause dimming and fades cover the sides of a wide screen.
  Cutscenes: `bossIntro` also handles the `cuts` frame (between floors) and, once Hyper Zoom was on in the run,
  the endings (frames 9-40).
- RainbowVision (`mod_rainbow.cpp`, engine `rainbow`): daltonization (Fidaner et al. 2005) with the Machado et al.
  2009 simulation matrices (full severity): `C = I + k * Shift * (I - Sim)`, Shift moving red's loss into green and
  blue (protan / deutan) or blue's into red and green (tritan). Applied in the main fragment shader (`uColOn`,
  `uColR/G/B` rows) only while drawing to the window (`Target.fbo == 0`: off-screen layers get it when composited),
  on premultiplied colour (linear, clamped to alpha). Not on the PSP renderer.

## v1.5: final round
- mods/mods.txt replaces enabled.txt / isaac.ini's `mods =` and the per-file option edits: one `[id]` section per mod
  with `on = 0/1` and its options (comment lines: the mod's name, version and description, and each option's note,
  taken from the .mod files: `ModInfo::optKeys` / `optNotes`). Read at startup (options override the .mod file's);
  written when missing (from enabled.txt / isaac.ini, for older installs) or when a mod isn't in it (added, off);
  sections of mods no longer in the folder are kept. `ISAAC_MODS` (tests) ignores it and doesn't write it.
  tools/mod_manager.html no longer opens folders: the built-in mods are put in the page (`tools/embed_mods.py`, run
  by the packaging script), an existing mods.txt can be opened (file input / drop; it also brings other mods'
  sections), and the result is downloaded (or copied) as mods.txt.
- The Gone in the original game: its `onEnterFrame` recomputes `player.mhp` (heart containers) from the character
  every frame, so after a hit took the half soul heart the death test (`!(mhp > 0 or armor > 0)`) never fired and a
  second hit was needed. There his soul hearts are now kept at 0 (`armor` 0) and red at 0.5: the first hit takes
  the half red heart, `hp <= 0`, dead.
- The Gone and "Random": the ring's `rander()` (its Random button and R) picks from `cha.rand` (the unlocked ones);
  it's wrapped so The Gone is one more equal choice (own generator: the game's random numbers are not used).
- Multi-finger gestures (main.cpp): the last finger-down times are kept; 3 / 4 fingers count only when the last 3 /
  4 went down within 0.25 s.
- WideSaac: shading rectangles are scaled just enough for the window's shape (not 8x) and never inside a filter;
  the search looks inside every `_root` child but the room (`a`) and the menu sheet (`men`), so the main menu's
  options sheet (`pauss`) dims the whole screen. With Hyper Zoom the room view starts as soon as `_root` is on its
  game frame (before the HUD shows: the empty, white HUD band flashed at the top as a run started). Boss intros:
  the cut rectangle is a pixel in from each side (some intros have a white line at the stage's very edge) and the
  background inside it is black. Minimap+ has no border.
- Renderer: (1) GPU bitmaps keep a box of where they have content (`g_bmBox`: cleared by a transparent fill,
  grown by uploads - exact for full ones -, copies and draws - the quads `renderScene` emits -); a bitmap is drawn
  only inside its box (the game's full-room layers: blood, gibs, debris, shadows are mostly empty). (2) A shape that
  is one solid axis-aligned rectangle (`plainRectOf`) is drawn as a coloured quad with the white texture, never
  rasterized (fades, dimming, panels; any scale). `ISAAC_NOBMBOX`, `ISAAC_NOPLAINRECT` turn them off (tests);
  `ISAAC_QUADLOG` logs the fill (window areas per frame), `ISAAC_GPUOPLOG` the bitmap operations, `ISAAC_GLFINISH`
  makes headless render times include the GPU's, `ISAAC_SPLATLOG` / `ISAAC_SPLATSKIP` trace the game's splater().
- Switch: `appletInitializeGamePlayRecording` + `appletSetGamePlayRecordingState(true)` as an application when the
  host game supports recording (needed when its setting is "enabled" rather than "automatic").
- BaseTime: game time mm:ss, total time mm:ss:mmm; the menu shows the best game time and the last run's total time
  (mm:ss); `menu_time` is gone. Itemnomicon is back to its dark card (with the quality colour and "QUALITY n").

## v1.5: closing round
- Pause: `menuEscapeResumes()` (menuui.cpp): Escape / back while in a run, paused, with no options sheet open (or it
  on its first frame), sends P (80) - the game's a-script only resumes on P; its own Escape handling showed the
  "back to the main menu?" question.
- "Who Am I?" with a controller (`padNavEvent`): on the menu sheet's `pos` 3 the ring (`cha`, or in the original the
  clip with `i0` and `inc`) turns with left / right (sends 37 / 39); up / down move the focus among the buttons
  outside the ring, sorted by height.
- WideSaac: `fill` defaults to 0 (black bars). The renderer clips to the game area also while the view is easing
  (the background showed for a moment between screens). `stretchShades` recurses to depth 3 and only skips the
  inner `men` (the Delete Save / Exit Game dims live in `_root.men.ex` and `_root.pauss`); a rectangle counts as a
  shade when it covers 85% of the stage. Hyper Zoom adds a view cut from the room's top edge up (`g_viewReq.cut`),
  so the HUD band can't flash white above the room; with a cut the background quad is black. Soul hearts (heart
  clip 609 frames 5+) have a 20%-alpha outline made for the dark HUD band: with Hyper Zoom each gets a black
  silhouette of the red heart under it (`hud.lif.__soulback`, depth -16384, below the timeline children).
- GenesisConsole: while it pauses the game, `recompMusicTick()` (patches.cpp) still runs `_root.soundfra`, so a song
  that ends starts the next one. `unlock` sets indices 1-99 of `_root.locker` / `ulocker` (the same arrays as
  `so.data.lock` / `ulock`; nothing is queued in `lockor`, so no achievement pop-ups) with the write guard off for
  that object; nothing is flushed and `g_saveLocked` stays on, so it lasts only until the game is closed.
- mods/installed.txt is gone: a built-in mod with no file whose id has a section in mods.txt was deleted by the
  player and is not written again. An existing installed.txt is read once: its deleted mods get (empty) sections,
  mods.txt is rewritten and installed.txt removed (`platformRemove`). Deleting mods.txt brings deleted built-in mods
  back.
- .mod files have two more lines for the mod manager: `category` (HUD, Screen, Characters, Cheats; others listed
  after them) and `summary` (one line). The manager groups by category, shows the summary (the full description
  under "More"), shows options only while a mod is on, and draws `key = a-b` options as sliders (step 0.1 when a
  bound has decimals, 5 for spans over 20, else 1).
- StatOn 1.1: `size` (1-5: scale 0.7 / 0.85 / 1 / 1.2 / 1.4, anchored at the top row) and `margin` (1-5: 10 px of the
  stage further from the left edge each step). Itemnomicon 1.3: the line under the name is only "PASSIVE ITEM" /
  "ACTIVE ITEM" and " - QUALITY n" (charges and "FOR SALE" made it too long for narrow cards).

## v1.5: The Gone's unlocks
- Runtime: `MovieClip::reqFrame` keeps the frame number last asked for (gotoFrame); a clip sent past its last frame
  with a number >= 100 is listed in `g_overFrames` (an Array: it keeps them alive until the mod drops them).
  `SnapOv` gained `hideKids` (the node's children are not emitted) and `extra` (a display object emitted as its last
  child: mods draw detached clips, `newDetachedClip()`, that are on no display list). `g_soSaveHook` (builtins.cpp)
  runs around every SharedObject flush, before / after serialising (The Gone takes its secret cards out of lockor).
- mod_thegone_unlocks.inc (included by mod_thegone.cpp). New things get numbers past the game's: items 230 (The Void
  Shard), 231 (Black Mirror; the game's short active number 231 - itn(231) = 191) and 232 (Nothing), card colour 120
  (Negative Isaac), secret cards 150-154. The game's code does the rest: pools (`_root.ittt` treasure, `ittt7` devil:
  added while unlocked and not seen this run), pedestals and prices (devil frame 9: 2 hearts / 3 soul hearts for
  ???), pickup and banner (`st1` / `st2x` names), card drops (`tater` wrapped: 1 in 27), `tart` (the card's name).
  Every clip sent to one of those numbers (past its sprite's last frame) is drawn with the mod's picture (hideKids +
  extra), cached per clip; the HUD's active clip (`hud.it.d`, by short number) the same while `_root.it` is 191.
  Floor cards (inside a pickup, `s` 5) get the cards' back (frame 7) and the pickup's red tint; held or in the HUD,
  the face: a dark red card with the player's head drawing (learnt from `player.d.d.d.d`) in negative.
- Black Mirror: `powerlevel` is wrapped; the game takes 231 as a passive (it isn't in its active list), so after its
  pickup the mod does what the game's active branch does (the held active back on the pedestal, `_root.it` 191,
  `itc` from `_root.iter`); `a.itc[191] = 3` (charges) on each room's copy. Used = `_root.itc` falls from full while
  `_root.it` is 191: 210 ticks of a negative room (snapshot colour transform of `_root.a`) and each enemy pushed
  towards the nearest other, hurting it (`hurt`, 5) every 8 ticks when they touch.
- The Void Shard (`_root.ups[230]`): `playerhurt` wrapped: source 4 (enemy shots) skipped one time in four; after a
  real hit, one in twenty: `hurt(e, 50)` for every enemy (done in the mod's tick, not inside the game's call).
- Nothing (`ups[232]`): 3 ticks into each room, each enemy (`s` >= 10, not `bosser` / `aboss` / `boss` / `minb`, no
  `worm` / `mags` parts) gets `done = true` one time in ten: the game's ball loop removes it with no death (no drop).
- Negative Isaac used (`_root.pilc` goes from 120 to nothing): `a.playsave = 450` (Book of Shadows' shield, 300 in
  the game: it ends with the room as the game's).
- Progress: the floor streak counts a floor as clean until `playerhurt` returns true or a heart is picked up (the
  existing `balljunk` wrapper: floor heart frame 1, shop frames 15 / 1, 5, 13, 17); counted when `_root.chaps` goes
  up or an ending shows (root frames 9-40). Endings of a Gone run (by `_root.chaps` and `altchap`, as BaseTime):
  Mom's Heart (card; Nothing too if `_root.cols` didn't grow and `_root.it` didn't change after the start), Isaac,
  Satan. Unlocks are refused while `g_saveLocked` (GenesisConsole); its `unlock` sets session-only flags.
- Locked: The Gone's portrait darkened with "LOCKED" (the row of another portrait's locked frame), his card with
  "UNLOCKED BY" (Magdalene's locked card row) and three lines in the cards' lettering. Select is blocked by setting
  `_root.skiner` to 99 while he is selected (the game's start buttons only accept known, unlocked characters); Random
  skips him.
- Unlock cards: `_root.unlll = 150 + n`, `_root.unl.gotoAndPlay(2)` when `unl` is idle (frame 1). The card's own
  paper (the sprite clips of its first frame) is placed again, with the heading "YOU UNLOCKED" (the ink on the line
  of the first card's first letter), the name between quotes and a line in the character cards' lettering, and a
  picture. In the menus the cards are put at the front of `_root.lockor` (the found secrets) and taken out of
  every save.
- Collection: on the last page of `men.men.col`, after the game's last slot (the same row step as the last ten), a
  "?" (slot frame 201) or the item; pointing at one sets the large picture (`itt`) and `ittz` after the game's code.
- Itemnomicon describes them (`goneThingInfo`).
- Eternal Edition's pedestal code (`if (enfcheck(xp, yp, xpp, ypp, 30)) { xp = xp * 0.3 + xpp * 0.7; ...; if
  (levzz(...) < 1) xpp = xp }`) moves a pedestal's home to where it was pushed, and in the recomp an empty pedestal
  could be pushed across the room; in the Flash game it stays put (reported from the real game; the generated code
  matches the bytecode, so the difference is upstream, in the collision: not found). v1.6: patches.cpp
  `eternalPedestals` keeps each frame-10 pedestal's first home in the room (a change under 60 px is undone).
- A tear is made at the room's origin and placed on the next tick; a very large one (high damage) showed its shadow
  at the top left for that image. A room child at exactly (0, 0) with `d.sh` is hidden for that image
  (mods.cpp `hideUnplacedTears`, always on).
- WideSaac: the death screen's diary is scaled down with Hyper Zoom; its dimming (a child covering 85% of the stage)
  gets the inverse matrix so it still covers everything. The menus (root frame 5) are always drawn uncut.
- Floor pictures: an item clip inside a pickup (`s` 5) or the player (`s` 1, the held item) is the coloured sprite
  (learnt there: `g_itemSprite`); any other (the collection, the pause screen's list, the death diary: the grey
  drawings, `g_sketchSprite`, learnt from `men.men.col.i0`) gets the grey version: the shard in ink, Black Mirror as My
  Reflection's drawing darkened (no negative). The HUD's Black Mirror uses the coloured sprite, inverted, as on its
  pedestal. Negative Isaac is a playing card: `tater` returns 120 for 1 in 6 of its playing cards (70-74; the
  original game, which has none, 1 in 23 of all), and its floor picture is the playing cards' red back (frame 70).
- Collection: the controller can select the three slots (menuui `menuSetExtras`: a mod's extra options with their
  stage rectangles, added after the topmost-layer filter, not under a dialog; selecting one moves the pointer there
  as for buttons); pointing at one shows it (`itt`, `ittz`).
- Black Mirror: every walking enemy (speed > 0.15) gets its whole velocity turned towards the nearest other enemy
  (at least 1.6), every tick, so they stop going for the player; shots still aim at him.
- The Gone: no D6 / The Dice (the game gives it to `_root.skiner` 0 when `locker[38]`, once per run by
  `_root.wtfuuz`: set at his start, and `_root.it` cleared).
- patches.cpp `charSelectGuard`: Select / Space check `_root.skiner`, which the ring sets on its own frame from
  `cha.skiner`; pressing Select right after moving checked the previous character and started the new one. The pair
  (`cha.skiner`, `_root.skiner`) is recorded when settled (unchanged since the last tick) while `pos` is 3, and put
  back on every tick of `pos` 4 (the start), unless Random chose (`cha.done`). The Gone's mod keeps its own selection
  as it was at that check.
- main.cpp: getTimer() leaves out the time GenesisConsole kept the game paused (`pausedSec`). The game's fade
  (`darky`) moves by the time since its last tick; the original game's clamp is broken (`f5 = 15` instead of `f1`),
  so a long pause pushed `dark` far below 0 and the colour multiplier far above 1.
- menuui: on "Who Am I?" the first selection is Select (the option outside the ring with the largest x + y); up / down
  also reach Random (the ring's lowest button); the first up / down only shows the selection.
- Black Mirror (revised): while it lasts, `aistuff` (the enemies' code) is wrapped and runs with `a.player` set to
  one of the enemies (the target changes every second) - the game's own decoy mechanism (`rply` / `decer`) - so they
  chase and shoot it instead of Isaac; their shots (`s` 9, 5+ ticks old) hurt an enemy they touch (3.5), and every enemy hurts each other one it touches (`hurt` 10, every 15 ticks), like contact with Isaac. Back to
  normal when it ends or the room changes (a new `_root.a`).
- The Gone: `giveit` is wrapped: an item whose only effect is health (15, 16, 22-26, 45, 92) is chosen again from the
  same pool. At his start Isaac's D6 is also taken out of `ups` / `cols` (Replay gave it before the mod's tick).
- Collection: the selected slot is drawn red (as the game's own); the large picture (`itt`) is set to its empty frame
  and drawn by the mod, and its name (`ittz`) is pushed to its text field at once (`updateBoundTexts`: the game's update ran before) (its frames past 199 are other pictures: 230 was a soul heart). Original game: Negative
  Isaac's floor picture is the plain tarot back. GenesisConsole lists "Negative Isaac" among the cards with The Gone on.

## v1.6: Good Saac (`mod_goodsaac.cpp`, engine `goodsaac`)
Bug fixes for the Flash games, chosen from the community's bug lists (Fandom "Wrath of the Lamb/Bugs") and checked
against the decompiled code; most are what Eternal Edition changed later (diff of the three games' scripts):
- `subtitles` (og, wotl): `_root.st2x` (the pickup banner's second line) for 14 items is set to Eternal's text. The
  items' code is the same in WotL and Eternal (e.g. ups[182] Sacred Heart: homing + damage; ups[193] MEAT!: damage +
  HP; ups[194] Magic 8 Ball: shot speed), so Eternal's lines are the right ones; OG gets those of its 132 items.
- `names` (og, wotl): `st11` wrapped: "Magdalena vs " -> "Magdalene vs ", "XXX vs " -> "??? vs " (Eternal's arrays).
- `eternal_heart` (og, wotl): playerhurt's death test is `hp <= 0 && armor <= 0 || !(mhp > 0 || armor > 0)`;
  Eternal's adds `&& !eta` / `|| eta`. The wrapper (called after the original) undoes a death that only the old test
  gave: `player.dones = false`, `player.d` frame 2 (the hit's animation, as the else branch). Not for f3 hits.
- `mom_voice` (og, wotl): Mom's Heart's `else if (frame == 5 or momstate == 3)` runs every image of the out animation
  once momstate is 3 (Eternal: `frame == 5` and then `fire < 40 || momstate == 3`); `_root.soundy` is wrapped and
  "Mom_Vox_Filtered_Isaac_*" / "heartout.wav" play at most once every 30 ticks. The logic is unchanged.
- `challenge_music` (all): `_root.amusic` is cleared when a room starts; the root music code fades only when `amas`,
  which is set for amusic rooms other than the challenge room (`_root.lev != chamb`). Leaving the challenge room
  other than through its door (bossmusic handles that) kept m6 / m27 playing. Fade when the music is m6-* / m27-*
  and none of amusic, bossmusic, amas, fade is set.
- Pedestals (Eternal) are no longer a Good Saac option: always on, in patches.cpp (`eternalPedestals`).
- Not fixed (looked at): the Treasure Map / Compass minimap (already redrawn on pickup, `mapd()`), Dead Sea Scrolls,
  sound-less items, unlock pop-ups (Steam/FlashAchievements matters), the many crashes/softlocks of the wiki's list
  that depend on the Flash player or on room generation.
- Wrapping a game function is shared (`mod_hook.h`: `hookGameFn` / `callGameOrig`): a wrapper isn't put on again when
  it is already in the chain of wrappers on that object, so The Gone and Good Saac can both wrap `playerhurt` (before,
  each mod re-wrapped whatever wasn't its own wrapper: two mods would have called each other forever).

## v1.6: touch, lost finger lifts
- `TouchControls::prune` (every frame, Android / real touch only, not with ISAAC_TOUCH_INJECT): a stick or HUD
  button whose finger is not in SDL's list of fingers on the screen (`SDL_GetTouchFinger`) is let go. Finger-up
  events can be eaten before the touch controls (GenesisConsole open, the 3/4-finger gestures).
- `update`: any move / shoot key with a reference but no stick finger wanting it (and no HUD hold) is released; and
  when play resumes, every stick key no finger holds is sent up again.

### Good Saac 1.1: the bug list, one by one
A list of ~80 reported Flash bugs was checked against the decompiled scripts of the three games. Fixed (options in
`mod_goodsaac.cpp`'s header): heart_name, last_will, shop_pills, challenge_pause, mom_red, foot_shadow, gamekid_head,
daddy_stomps, unlocks (Headless Horseman / Chest ??? and Eve), xl_depths, forget_me_now, secrets_keys, select_click,
plus the v1.6.0 ones. Findings worth keeping:
- Death diary (`hud.paus.kill`, 203 frames): empty frames 2, 3, 9, 33, 37, 70, 95, 103-199, 202 (OG also 85-102).
  202 is the Razor Blade's only source (`playerhurt(0.5, 202)`); empty enemy frames are what "killed by nothing" is.
  The diary's item list (`paus.i0`..) uses the grey item sprite: the Razor Blade drawing comes from it (frame 126).
- `<3`: the collection's name field (`men.men.ittz`, EditText with the HTML flag) drops it; the pickup banner's is not
  HTML and shows it. After setting `ittz`, `updateBoundTexts()` (the game's own update already ran).
- Shop pills: a shop slot's picture is `d.d.d` frame `col`, the same sprite as a floor pill's `p` (frames 1-6 and
  101-103); floor / HUD / use go through `pic(col)` (`_root.picers`, WotL/Eternal only).
- Challenge waves: `if (chama) {...}` runs every tick, paused or not, and while paused no enemy counts (`shutdoor`
  stays 0): `chamb` reaches 50 every 20 ticks. Tested: paused, chama went 2 -> 5.
- Mom's flash: `colorit(_root, ...)` while `momdown` counts (also set for Satan); a new `_root.a` never resets it.
- The Gamekid: `pacoo`, which would put the head's `_xscale` back, is never set true in any of the three games.
- Daddy Longlegs: stomps start inside the `whaf` branch (target farther than 20 px); tested on Gurdy: 1 stomp in 700
  ticks without the fix, 6 with it.
- Unlocks: `locker` index -> what it unlocks is in the pool code (`locker[n]` -> `ittt*.push` / `junxx.push`; trinket
  t is name `t - 29` of the trinket names). `_root.lox` (challenges) is right (2 -> 78 Lucky Toe, 3 -> 77 Burnt
  Penny); `acnam` (Steam achievement names) is shifted there, but the recomp has no Steam achievements. bosssp's
  Chest table `f10 = [91,92,96,93,97,94,95]` gives ??? 97 (Eve's Bird Foot) and Eve 94 (???'s Soul). giveit's
  `bosss == 22` (Headless Horseman) branch sets `locker[32]` (Little Chad) like C.H.A.D.'s.
- XL Depths: the first boss is in `bossl2` (`bosss` becomes `bosss2` when it dies); bosssp's test
  `chaps != 6 || locker[4] && (chala > 4 || chala == 0)` sends it to Mom's branch: no item, challenge reward.
  bosssp runs once per room (`nobob`, `trg.firsttx`).
- Forget Me Now (`shroom = 3`, `chaps - 1`, `newstart(false)`): the floor is made again with `altchap = 9` only if
  `heaven == 2`, which every room of chaps 9 clears. Wrapping `newstart` is avoided (mods.cpp wraps it with its own
  wrapper, not a GameHook: two wrappers that don't know each other would re-wrap forever); `moveon` is wrapped.
- Secrets screen: buttons 7197/7198 have `on(release, keyPress <Left>/<Right>)` doing `ax--/++`, and the sheet's
  onEnterFrame does it too on `Key.isDown`. Eternal's buttons have no keyPress. OG the same as WotL.
- Not bugs here: the Treasure Map / Compass minimap (`mapd()` on pickup in all three), the Ultra Pride pop-up (shown
  once: `ulocker` is saved as `so.data.ulock`), duplicate trinkets with Mom's Purse (`trixx(f2)` refuses a held one; a
  copy would do nothing), the Womb's freeze and brightness (the Flash player; not in the recomp).
- Not fixed (enemy AI, room generation, or not reproducible without much more work): see the reply that came with
  1.1; among them the pits trap, Monstro / War / B. Licker walls, The Chest teleports, Joker in The Chest, Tech 2
  and Brimstone combinations, familiars turning into Brother Bobby, Ankh / Dead Cat in challenges.

### Good Saac 1.2: deals after Mom, Breakfast
- `mom_deals` (all): the room-clear roll in Mom's room (bossl) sets `_root.devil = 2` and opens the deal door
  (`sat`, made visible by golev for that room), but Mom's parts snap to the door holes and set `door._visible =
  false`, the deal's hole too, and the roll only opens `levz[blo]` for visible doors: so deals did appear on Depths 2,
  behind a hidden, closed door. `momDealsTick`: in bossl, with `devil == 2`, the room open (`keyo`) and `momdown > 0`,
  each `a.door` with `sat` that is hidden is shown and its tile opened (`levz[blo] = clevc[blo] = 0`). Tested: the
  door shows and leads to room 166.
- Womb 2's deals "always lead to Sheol": not reproduced. With It Lives! unlocked (wins 12), a devil room forced
  after Mom's Heart, going in and back: the beam (frame 34, `d.d` 5) and the trapdoor are both still there, and
  `heaven` stays true. Nothing changed.
- `breakfast` (all): with every item owned (Dice + Habit + Scapular rerolls...) `giveit()` loops on `itz()` forever
  (vanilla froze in the three games). `itz` is wrapped while giveit runs (`g_giveDepth`): after 600 tries it returns
  25 (Breakfast, an HP up), as Rebirth does.

## v1.6: from HellRok's fork (RG CubeXX)
HellRok's fork (github.com/HellRok/IsaacRecomp) ported the recomp to the RG CubeXX (Linux, OpenGL ES, little
memory). Taken, with credit in the code (`(from HellRok's RG CubeXX fork)`):
- `ebac9fe`: GL context fallback (desktop GL, then GLES 3.0 / 2.0) and GLES detection in `renderInit`; Linux links
  `${CMAKE_DL_LIBS} rt`.
- `1798f4c`: `makeStencilFbo`: on GLES, layers and filter targets use a stencil-only renderbuffer (`STENCIL_INDEX8`,
  with the old depth-stencil as a fallback).
- `fc6dbd2`: `render_height` on PC / Linux (it was Android-only): the game draws into an offscreen base FBO of that
  height (`renderSetOutput`) and `renderEndFrame` scales it up to the window; screenshots use the output size. 0
  (default) is unchanged. Hunk #2 of the patch depended on a skipped commit: `renderSizeFor` in main.cpp was added
  by hand (preload and the render loop; headless is unchanged).
- `201124f`, `448ed88`: on the reduced-memory profile only (`g_lim.small`), a rasterized graphic is capped at 1536
  px a side (4096 otherwise) and atlas pages are 1024 px (4 MB) instead of 2048; the bitmap release
  (`rasterReleaseBitmaps`) runs only there too.
- `30d95b1`: frame-like shapes (>= 2000 units, containing the origin: the 3000x3000 border overlay) are rasterized
  only in their middle (+-640 units around the stage) and the rest is filled with plain quads (`TexEntry.frame/fill`,
  `rasterFrameSelfTest`). Less memory and time, and the overlay is sharper. Checked against the old binary at
  1920x1080, 2520x1080 and 1080x1920: only the stage edges differ (max 30 levels).
- `PaintGuard` (`g_paintActive`) around rasterization, from the same commits.
Not taken: `e879344` (memory logging every 5 s and periodic `malloc_trim`: diagnostics for that device),
`d8afacb` (frees GPU caches when RSS nears 500 MB: a workaround for that device's OOM killer, and the caches are
then made again, which costs frames), `200800f` (`raster_flags.txt`, a diagnostic tool). The NOTES and diagnostics
lines that depended on them were left out. Game logic is untouched by all of this (same eval output as before).

## v1.6: Continuum (`mod_continuum.cpp`, engine `continuum`)
Rebirth's "continue": leave a run from the pause screen and come back to it.
- The confirm note is `hud.paus` frame 6. Its "Yes" is a button that also answers to Enter (key code 13); "No" is
  no button of its own: the full-screen button under the note (it answers to Escape, code 19) goes back to frame 2
  (the pause screen) wherever it is clicked. Continuum's "No" is a click on that button where the word is drawn: to
  the right of "Yes" (`onNoWord`: from Yes.x1 + 0.6 w to Yes.x1 + 1.9 w, Yes's height +- 25 %; the same layout in the
  three games). `display.cpp` calls `g_buttonReleaseHook` before a button's release actions (true: taken); the
  controller's A on the note's "No" (menuui's focus there) counts too, its B does not (`g_menuNavClick`: 0 mouse,
  1 A, 2 B). Anywhere else, Escape and B: back to the pause screen as before.
- Only in a clear room: `a.shutdoor == 0 && a.ashut == 0` (the enemies that close the doors, counted every image),
  `fra > 30`, no game over. Otherwise "No" is the old one.
- Saving: every variable of `_root` that is a number, string, boolean, array or plain object (recursively; shared
  objects and cycles kept with references; arrays' for-in order `ord` kept), except the program's: those that
  existed when the main menu first showed (options, the save `so`, the unlocks `locker`, the item tables `st1`...),
  the menus' and fades', and scratch names (`f1`, `v2`, `e`, `z`). A variable holding anything else (a clip, a
  bitmap) is left out whole. ~160 variables, ~4.5 KB in WotL. Then what "Yes" does: `levz = undefined`, `moveon()`,
  `door = undefined`, `gotoAndStop("menu")`. The game writes the room's state into `_root` every image (`levit` items
  on the floor, `levsav`, `levcol`, `beenlev`...) and `_root.hp` / `mhp` from the player, so nothing else is needed.
- Resuming: on the title, the press that opens the character select (`men.men.pos` undefined -> 3) with a save:
  `chala = undefined; darky(150)` (the character select's Start), then the saved variables are put back over
  `_root` in the same tick (darky sets `chaps = 1`, `intro`...). The game's frame then finds `_root.levz` (no new
  floor) and builds room `lev` like after a door, with `door = undefined` (no slide-in) and `playerx / playery` the
  spawn point. The file is removed. Checked: the variables after resuming equal those saved (except the spawn).
- Spawn: the centre tile (320, 280) if `a.levz` is 0 there and nothing of `a.ball` (pedestal, trapdoor, chest,
  pickup...) is within 32 px; otherwise the free tile of the room (x 2-14, y 4-10) nearest to `_root.playerx /
  playery` as the player came in (next to that door; 320, 400 after a teleport). Worked out when saving.
- Other mods: The Gone (`goneResume`: its run goes on without giving his items again) and BaseTime
  (`basetimeSuspend` / `basetimeResume`: the clocks are not recorded as a finished run, and go on from where they
  were; the time in the menu doesn't count).
- Tests: `eval continuum keys` (what would be saved), `dump <file>`, `state`, `dialog`; `ISAAC_CONT_LOG=1`.

### Continuum: where the player comes back
Not the centre of the room any more: in front of the door he last came in by - `_root.playerx / playery`, where the
game put him when he walked in (the space just inside that door) - or, in a floor's first room while no other room
of the floor has been visited (no other `beenlev` entry), the middle of the room (320, 280). If that tile is taken
now (a pushed rock, an item dropped there...), the free tile nearest to it.

## v1.6: Challenge Lab (`mod_challengelab.cpp`, engine `challengelab`)
Up to 8 challenges of the player's own on a second page of the challenge list, made with
`tools/challenge_lab_maker.html` (`mods/customchallenges.txt`, read each time the list opens). WotL and Eternal only.
- The game's challenges (`_root.chala` 1-10, the same code in WotL and Eternal): golev gives `f1[chala]` items
  (4 Dead Cat, 5 Mulligan + Infestation, 6 Dr. Fetus + Doctor's Remote, 7 Cube of Meat x4, 8 Mutant Spider + Spider
  Bite, 9 Halo + Holy Grail) and no D6 (`chala != 0`); newstats gives luck -2 for 2; floor making forces darkness
  for 1 and the labyrinth (`double`) for 3, has no treasure room for `chala >= 5` and none one time in three for 2;
  Mom ends the run for 1-4 (`momdown == 50`); after Mom's Heart 9 gets only the trapdoor, 10 only the chest, and
  `heaven` (the chest as the beam to the Cathedral) is only worked out for 0 and 10; the reward is `_root.lox[chala]`
  at the last boss's death (1-8 Mom / Mom's Heart, 9-10 on floor 9). Every challenge is Isaac (`chal()` sets
  `skiner = 0`). Names on the list: the sheet's own drawing (pauss frame 9, rows c1..c10; the numbers are part of the
  sheet's shape). The longest are 20 characters ("Isaac Was Good Today", "The Doctors Revenge!"): the name limit.
- A Lab run: `_root.chala = 11` (not one of the ten: no items, no D6, no reward, Mom's trapdoor open). `_root.darky`
  is wrapped (a root function: `_root.a`'s functions are new with each room and the floor is made in the new room's
  first script, before any tick could wrap them): darky(120) is the first thing floor making does, and there chala
  becomes the number of the wanted floor rules (1 darkness, 3 labyrinth, 5 no treasure, 2 fewer, 0 usual); the tick
  after, back to 11, and when one number can't do both (darkness / labyrinth with fewer / no treasure rooms) the
  treasure rooms are taken out of the made floor: `boner` / `boner2` cleared and their `levz` entry (a "t0".."t5"
  string) given a plain room's layout number, then `mapd()`. golev (the items, the D6) only runs on the room's first
  enterFrame, a tick later: chala is 11 by then.
- Items: given on the first playing tick as the game gives its challenges' (`gofind`, `highs`, `player.it`,
  `powerlevel()`), again after a restart (R: newstart(true), `modsRunSerial`). Luck: -2 with bad_luck (undoing the
  -2 that number 2 gives at newstats when fewer treasure rooms was the floor rule).
- Character: the character select's ring (`men.men.cha`) writes `_root.skiner` every image from its own slot and its
  clip starts over (`skiner = 0`) when the menu moves on: its slot (Isaac, Magdalene, Cain, Judas, Eve, ???, Samson;
  ??? only with `locker[41]`) is set again every tick until the run starts. The Gone's selection is cleared.
- Endings: Mom - when `momdown` reaches 50 in Mom's room, what the game does for challenges 1-4 (locker 4-6,
  `colorit`, `levz = undefined`, `moveon`, frame 9). Mom's Heart's room (chaps 8, bossl): `heaven` true for Isaac /
  The Chest (the chest is the beam), false otherwise (the chest ends the run); for Satan the chest is taken away
  (`done`) and the trapdoor made if the game didn't (`create(320, 280, ..., 5.09)`: it only makes it after 10 wins);
  for the others the trapdoor is taken away. The Chest: `trixx(47)` (the Polaroid) is true in the Cathedral's boss
  room (wrapped). Finished: the goal floor's boss room cleared after it was seen closed (Mom: at the ending), kept
  in `saves/challengelab_<game>.txt` (the challenge's name and rules as its key; not with GenesisConsole).
- Locked like the game's: an ending past Mom needs `locker[4]` (the game ends the first run that beats Mom anyway),
  and the character unlocked (Magdalene / Cain / Judas `locker[1..3]`, ??? 41, Eve 54, Samson 88).
- Its state is `_root.clabRun` (a string): Continuum saves it with the run. It is cleared when the menu shows - only
  if it exists: made on the menu's first tick it would have been one of the variables Continuum leaves alone.
- Menu: the page is drawn in a clip of the sheet (`__clab`): the collection's arrow picture (the shape of
  `men.men.col`'s "next page" button, which mirrors it), the names in the menus' hand-drawn letters (`synthHandText`),
  the title and the unused numbers covered with paper-coloured rectangles; the game's rows are hidden (their buttons
  too). Clicks: `g_modMouseHook` in `mouseEvent` (display.cpp), before the buttons. Controller: `menuSetExtras`,
  now one list per mod (The Gone's collection cleared everyone's every tick).
- Tests: `eval clab state | lab | std | start <n> | force <n>`.

### Challenge Lab: second round
- No locks: every challenge can be played from the start. What the game would need is made true for the run: Mom as
  beaten (`locker[4]`, or the first run that beats her ends there) and, for ???, `locker[41]` (his place on the
  ring) - in `ulocker` too, or the game shows "You unlocked" for them.
- Runs apart: when one starts, `so.data` is deep-copied; while it runs `g_saveLocked` (nothing written to disk) and
  a write guard on `_root.locker` / `ulocker` (no flag turns on: no unlock cards, achievements, secrets); when the
  menu shows again the copy goes back into `so.data` and `_root`'s names for its arrays (`locker` lock, `lockor`,
  `ulocker` ulock, `colss` cols, `bossk` boss, `lcomp`, `minwin` mwin). BaseTime records nothing for them
  (`clabRunActive`); The Gone's unlocks are already kept out by `g_saveLocked`.
- `_root`'s write guard (`g_writeGuard`, chained with GenesisConsole's: Lab's is installed over it and calls it) holds
  the curses while a floor is made: from `darky(120)` to the end of that tick, writes of `darks`, `double`
  (labyrinth, floors before the Womb 2) and `big` (Curse of the Lost: four more rooms) are made true, so any of
  them can go together; `chala` at that moment is only the treasure rule (2 fewer, 5 none, 0 usual). `wtfuuz` (the
  game's "starting items given") is held true then too: with chala 0 or 5 the room's first golev would give the D6
  or challenge 5's items.
- Characters: `character = thegone` is Isaac for the game and The Gone for his mod (`clabCharacter()` in
  `thegoneTick`'s run start); without the mod, Isaac.
- Trinket: `_root.trix = 28 + n` and `trixer` = its name (what picking one up does; the HUD reads them).
- Base stats (advanced; all worked out again by the game all the time, so applied after it): damage `dmgdo` x,
  tears `firr` (the player's `fire` from shots per second + n), range and shot speed in `create` for the player's
  tears (as GenesisConsole's overrides, which win), speed after `playc` (`_root.playsp` + n), luck once at the start.
  Heart containers: the game recomputes `player.mhp` every image from the character's own (3,4,2,1,3,2,1) and the
  items', so the difference goes into `ups[22]` (Lunch) and they are filled a few ticks later. Soul hearts
  (`armor`), coins, bombs, keys once at the start.
- GenesisConsole's wrappers of `dmgdo`, `firr`, `create`, `playerhurt` are now `GameHook`s (mod_hook.h): with its own
  wrapping, the two mods would have wrapped each other's wrappers forever. Once on in a room, a wrapper stays until
  the room changes (it lets everything through while its override is off).
- Finished: `complete = 1` written into that challenge's section of `customchallenges.txt` (the n-th `[challenge]`, if
  its name still matches), not while GenesisConsole is on. (The earlier `saves/challengelab_<game>.txt` is gone.)

### Challenge Lab: third round
- Clicks through the sheet: with a menu sheet open (`_root.pauss` visible, `cur > 1`, menu frame 5) the main menu's
  buttons stayed under it in the display list and took clicks outside the sheet's own. `buttonAt` (display.cpp,
  `behindMenuSheet`) now skips every button that is not inside the sheet while it is open.
- Controller: the extras given by `menuSetExtras` are candidates whose `show` is the extra itself, so the renderer
  draws them in the pink ink mode like the game's options. (Headless shots need `ISAAC_MENUUI=1` to show it.)
- The page arrow sits right of Back, inside the sheet: Back is moved 30 units left once per sheet instance and the
  arrow (0.85 scale, mirrored on the Lab page) is centred on Back's hit bounds.
- Save limbo: while a run apart starts, every `locker` / `ulocker` flag 1..len-1 is set (after the deep copy), so
  the pools hold every item and no unlock card can show; `colss` writes are kept in the copy only. The copy has to go
  back before the menu art (clip 5834) is built, because it reads the lockers in its first frame: `_root` gets an own
  `gotoAndStop` (DONTENUM) that, for "menu" / 5 during a run apart, restores the save first and then calls the
  MovieClip one. Without it the title showed Isaac beating Mom after a Lab run.
- Lettering: the Lab's title and names use The Gone's card lettering kit (`cardTextShape` & co. in mod_thegone.cpp,
  built from `_root.men.men.cha.inc`), the letters of the character select. Capitals at 29 units, small letters at
  0.74; anything the cards lack falls back to `synthHandText`. The game's row letters can't be reused: they are
  joined strokes, not separate glyphs.

### v1.6: the last round (Challenge Lab, Continuum, Good Saac, The Gone, GenesisConsole)
- Continuum resumes only after the main menu's own Start: a click on one of `_root.men.men`'s buttons
  (`g_buttonReleaseHook`) or Enter / Space / Right (`g_startKeyTick`, display.cpp; the menu's onEnterFrame turns
  Right into `pos = 3` and the Enter / Space key handler does the same) in the 3 ticks before `pos` goes -1 -> 3.
  A Challenges press that resumed the saved run could not be reproduced headless; the gate keeps any other way to
  `pos 3` from resuming.
- Continuum and the run's character: `skiner` is saved now (it was one of the menu's own keys, `s_sysKeys`), and
  until the menu has faded out the ring (`men.men.cha.skiner`, mapped as the ring orders them) and `_root.skiner`
  are held at it every tick: the game takes the character from the ring as the run starts, and a Challenge Lab run's
  ring shows Isaac (Samson came back with Isaac's 3 containers + his ups[22] difference = 4). Challenge Lab also holds
  its character every tick on the menu while a run is on (a resumed one too).
- Challenge Lab and a resumed run: the resume's start goes through `newstart` too (`modsRunSerial` changes), which
  read as an R restart and gave the items, hearts (`ups[22]` again) and pickups once more. `continuumResumes()`
  counts resumes; the first restart after one is not a restart.
- Challenge Lab: only the challenge's items. `newstats` sets `_root.classit` and the first `golev` gives the
  character's own item (Magdalene 45 Yum Heart, Cain 46, Judas 34, ??? 36, Eve 117 + 122, Samson 157); the write
  guard holds `classit` false while the floor is made, as it holds `wtfuuz` (Isaac's D6) true. The Gone's mod gives
  Spirit of the Night itself. Items 230-232 (The Gone's) are given only with his mod on; in a Lab run his items are
  in the pools (`unlocked()` true) and picking one up doesn't add it to his collection.
- Curse of the Blind (`curse = blind`): the player still aims (the familiars shoot where he does), but his own tears
  never leave: `plff` (the player's shot) and `create` are wrapped, and a tear made inside `plff` (7th argument 2)
  is made `done` and hidden as it is made. The familiars' tears are made with the same type 2 from `friends` (`ba` is
  set on the familiar, not on its tear), so the first version, by type alone, killed some of theirs as well (short,
  jumping shots); and the one before it hid the arrow keys from `Key.isDown` (no aiming at all). Checked tick by tick
  with Brother Bobby: his shots are the same with and without the curse. Then: `plff` also makes some familiars' tears itself (Brother
  Bobby among them), and with several of them none shot. Now a tear made in `plff` (not inside `friends`) is the
  player's only when it starts on him (within 10 px; his eyes give 3-8, the nearest familiar 25 or more), and it is
  hidden at once and made `done` at the end of the image (the familiars shoot off his shot). The game shows three
  familiars at most (as in the game without the mod), so "Babysitter" now has three.
- Challenge Lab's speed did nothing: playc works `_root.playsp` out and moves the player with it in the same call,
  so a value written after it came too late. The root's write guard is on during playc, and its first write of
  `playsp` in each call gets the challenge's difference (the later writes add to it). Measured: 0.5 / 1 / 1.8 walk
  96 / 129 / 206 px in 20 ticks. Tears, damage, range and shot speed did work (measured too); range and shot speed
  now only touch the player's own tears (made in plff), not the familiars'. Soul hearts are set again a few ticks
  after the start: ??? gets his own after it, and they went on top.
- Challenge Lab's own challenges: `mods/customchallenges.txt` (eight, from fun to very hard) is built in
  (`clab_bundle.inc`, made by CMake like the .mod files) and written into a mods folder that has no list, once:
  `saves/challengelab_bundle.txt` marks it, so a list deleted later stays deleted. A player's own list is never
  touched. It is not in the release's mods folder: unpacked over an older one, it would replace a player's list.
- Challenge Lab and The Gone's Black Mirror: the items are given before The Gone's tick has wrapped the run's
  `powerlevel` (it does so in `effectsTick`), so the mirror stayed a passive in `ups` and was never held.
  `goneHookItems(a)` wraps it first. Checked: every item 1-198, 230 and 232 ends up in `ups`.
  Its HUD picture comes from the items' sprite, which The Gone's mod learned only from an item seen in a run (a
  pedestal): held from the start, the slot stayed empty until it was used. It is learned on the menu now, from the
  collection's large picture (`men.men.itt`: 3354 in Eternal, 3304 in WotL), and the HUD's clip is sent to the
  mirror's number if the game hasn't yet.
- Controller on the challenge list (`_root.pauss` frame 9): left / right go straight to Back (`isBackButton`), or to
  the place `g_challengeNavHook` names (Challenge Lab: right -> its arrow on the game's page, left -> its arrow on its
  own page).
- challenge_lab_maker.html: "Bring in a challenge" is gone (and the game's ten with it); The Gone's three items are
  in the item list; the Curse of the Blind checkbox.
- GenesisConsole's unlock and the secrets screen: the screen shows `_root.unl2.d` at frame `lockor[ax]`; that clip
  has 64 frames in the original, 107 in WotL (99-107 empty) and 113 in Eternal, and past its last frame it stays on
  the last one (Eternal Life again and again in Eternal). Now only 1-64 / 1-98 / 1-113, the new ones in order from 1
  before the ones already found (the screen starts at the list's first). 15-17 (Yum Heart, Lucky Foot, Book of
  Belial) have pictures in all three, so they stay.
- GenesisConsole's unlock and The Gone: his items show in the collection for the session (`collSession`, next to the
  saved `coll`); his unlocks were already session-wide (`session`), so they are in their pools.
- Good Saac `select_click`: Eternal already plays the ring's sound for the keys (it sounded twice); WotL only now.
  The original plays it too (its ring isn't `men.men.cha`, so the fix never ran there). `ISAAC_SOUNDLOG=1` logs every
  sound started (tick, character id).
- Good Saac `start_spot`: `_root.playerx` / `playery` (and `door`) are where the player came into the room; set at
  each door, never cleared, so a new run began in the last run's doorway. Cleared whenever the main menu shows
  (undefined: the game's own start, 320, 400). Continuum sets them for a resumed run after that.
- The Gone, The Void Shard: a shot's hit calls `playerhurt(dmg, <the shooter's type>)` (not 4: the check never
  matched, and a miss was asked again every image the shot still touched him, so it hit a moment later). Now: a hit
  with an enemy shot (`s` 9) within 30 px is a shot; one in four misses, and those shots are remembered (two seconds
  at most) and miss until they have gone through.
- The Gone, Black Mirror (third version). The second one mirrored each image the turned enemies' step towards the
  player (position and speed): jumpers and chargers moved far too much. Now every enemy keeps its own behaviour and
  only its target changes, per enemy: `aistuff` (one pass over everything in the room) is wrapped, and so is
  `deathscripts`, the first thing it calls for each thing (`a.trg`); there `a.player` is set to that enemy's target
  for the rest of its turn, and put back after the pass. Half the enemies (at least one) are turned round: their
  target is a copy of the player's variables at his mirror image through them; the others go for the nearest other
  enemy (a new one every two seconds; alone, it is turned round). The walkers don't aim at `player` but at
  `a.playx` / `playy`, which playc updates only while the player stands on a free tile (flying over a rock it stays
  put: the first version's enemies, which went for other enemies through `player` alone, stopped there); they are
  set per enemy too, on the free tile nearest the target. The game's own hits only know the player, so a fighter's
  touch hurts the one it goes for (3.5, twice a second) and enemy shots hurt the enemies they hit; `playerhurt`
  called during a turn with another target is no hit.

## v1.6: GenesisConsole's "unlock", everything
It set `locker` / `ulocker` 1-99 only. Now: all of `locker` (100 in OG / WotL, 200 in Eternal), every index in
`lockor` ("View found secrets"), the collection (`colss` 1-132 / 1-198), each character's endings (`minwin`), and
in `so.data` wins >= 10 (the endings picture is `min(11, wins + 1)` + Mom; the Cathedral) and icer >= 1 (Sheol
done: challenges 9-10 open, an ending). WotL then shows 99/97 secrets: indices 15-17 and 99 are never used by the
game, but "everything" is everything. Session only, as before.

## v1.6: familiars (Good Saac `familiar_shots`, `familiars`) and Challenge Lab's hard mode
- The familiars' shots: `plff` makes the player's tear and each familiar's in turn, all along `_root.a.xenf` /
  `yenf` (the aim, a unit vector). Robo-Baby's `lasershow`, called from there, overwrites them with the vector to its
  target (not normalised), so the familiars after it (Harlequin Baby's two shots, Sister Maggy...) went that way at
  "speed" = the distance: far too fast, from the wrong side, or off screen at once. Flash behaviour (the three games'
  `lasershow` write `xenf`). `familiar_shots`: `plff` and `lasershow` are wrapped; inside `plff`, `lasershow` puts
  `xenf` / `yenf` back as it found them. Harlequin's tear speeds went from (108,-32) / (182,-18) to about (-10,+-2).
- `familiars`: `onEnterFrame` makes babies (`create(x, y, 0,0,0,0, 3)`, `minions` + 1) while `minions <
  Math.min(3, sum of the baby items)` (2 in the original), and `friends` gives each its kind `baa` every image from
  `a.ups` (not `_root.ups`: with that every baby was Abel), skipping the last two kinds given (`lastbb`, `lastbbb`).
  Kinds by item: 8->0, 67->1, 95->2, 99->3, 100->4, 113->5, 163->6, 167->7, 174->8, 188->9. With more baby items
  than the cap, the mod makes the missing babies the same way (only while `player.d._currentframe < 3`), keeps a
  baby -> kind map, and wraps `friends`: for a mapped baby, `a.ups` of the ten baby items is set to 1 for its own
  item only (0 for the rest) and `lastbb` / `lastbbb` to -1 around the original, then put back. Under the cap the
  map is cleared and nothing changes. A `GameHook` on `dirkey` must not be added: patches.cpp already wraps it
  (`dirkeyWrap`) and the two recursed forever.
- Challenge Lab `hard_mode = 1` (Eternal only): `_root.hardmode` (read by the game from `so.data.hard`) is set after
  `beginApart`; `endApart` puts back the save's `so.data.hard`. The HUD mark (`hud.hardon`) follows it.
- Build environment notes: Windows used SDL2 2.30.9 (mingw devel package). The Switch toolchain was built from source
  (binutils 2.46, gcc 16.1.0, newlib 4.6.0, devkitPro buildscripts' patches, libnx, mesa switch-20.1.0-rc3, SDL
  2.28.5 with pacman-packages' patch) when the devkitPro hosts couldn't be reached.

## v1.6: Marksman (`mod_marksman.cpp`, engine `marksman`) and Challenge Lab's hand cursor
- The game keeps no endings by character (its `eheart` / `eisaac`... atoms are the endings' sound names, not save
  flags), so the marks are the mod's own: `saves/marksman_<game>.txt`, `<character> = mom:N moms_heart:N isaac:N
  satan:N the_chest:N` (0 / 1 / 2 hard mode), characters as `_root.skiner` (0-6) and 7 The Gone (`goneRunActive`).
- An ending counts (normal runs only: `chala == 0`, no Challenge Lab run, no GenesisConsole) when the floor's boss
  room (`lev == bossl`) is cleared (`shutdoor` and `ashut` 0) after it was seen shut, or for Mom when `momdown > 0`
  there, or when `_root` goes to an ending frame (9-40, as BaseTime). Floor -> ending by `_root.chaps` (and
  `altchap`): 6 Mom, 8 Mom's Heart / It Lives, 9 Isaac (altchap) / Satan, 11 ??? (the original: 6 and 8 only). Hard
  mode: Eternal's `_root.hardmode`. The first Mom kill of a save ends the run (frames 9 -> 20 -> the menu): counted.
  `momdown` is negative in Mom's Heart's room (not used there). GenesisConsole's `kill` doesn't finish Satan (phases).
- The note: the board `_root.men.men` (shown when `pos == 3`, the character select) has the "Select!" note as two
  copies of the game's paper clip (815 Eternal / 504 the original: a shadow at alpha 0.2 and the paper), found by
  their stage bounds (centre 1138.5, 928; 453 x 441), and its pin (two clips at 1112, 799). They are copied (char id,
  matrix, colour transform) into `__marksman`, turned and made smaller (Eternal 0.5 at -5 degrees, centred 4 / -266
  stage px from Select!'s centre; the others 0.6 where Eternal's hard mode note is). The board is drawn 2.25 times
  larger than the stage: the marks clip is scaled by its inverse so the marks are laid out in stage px. Depth: Eternal
  570+ (over the hard mode note's papers 161 / 164 - same colour: the copy's paper is whitened with the colour
  transform's add so its edge shows -, under its writing 654 / 655 and Select!'s 554... the board's own); the others
  200 (under the character sheet `cha`, 528). `createEmptyMovieClip` adds `DEPTH_BIAS`: subtract it for a timeline
  depth. The character shown: `_root.skiner` (the ring writes it every image), or The Gone (`goneSelected`).
- Symbols: shapes made of marker strokes (round ends, a little jitter) in unit coordinates: a footprint (sole + 5
  toes), a heart, a cross, the cross upside down, a question mark. Not reached: the notes' ink at alpha 0x48; reached:
  the ink (0xff878484) with a light fill; hard mode: red (0xffb2392d).
- Challenge goal in the HUD: `_root.hud.__marksman` at (186, 40) (right of the map); with Hyper Zoom at (24, 136): the
  view starts at the room (y 77.5), anything above it isn't seen. Goals: Challenge Lab's (`clabGoal`), the game's 1-4
  Mom, 5-8 Mom's Heart, 9 Satan (only the trapdoor after Mom's Heart), 10 Isaac (only the chest: the beam).
- Challenge Lab: the hand cursor (`menuui.cpp` `g_hand`) also asks `g_modHandHook` (display.cpp), set by the lab to its
  own hit test (the arrows, the rows).
- Good Saac `familiars`: a baby is a follower (`s == 3`, `baa` a number) with none of the marks the other followers get
  when made (`mon` - The Relic is `mon` 3 -, `cat`, `meat`, `ang`, `fly`, `bum`, `eye`, `hairb`, `hol`, `ni`, `bird`,
  `ggho`, `dad`, `maga`, `bluf`). The Relic was taken for a baby: one baby fewer was made and the kinds moved (Brother
  Bobby gone after the next room).
- Later: the Select! note is found by its centre in the board's own coordinates (1183.5, 839.8 in the three games),
  not on the stage: the board slides between sheets and the note used to be built only after the first move.
  `seen = ...` in marksman_<game>.txt: an ending's mark is drawn only once its last boss's room has been entered in
  some run (any run but GenesisConsole's), or a character has it, or (Mom) `_root.locker[4]`. The HUD goal moved to
  (24, 136) in every view (the room's top left wall, under the trinket): next to the map, a wide map covered it.
- Packages: `mods/` (every .mod and customchallenges.txt) and an empty `saves/` ship next to the program
  (Switch: switch/isaac/). With no mods.txt the program writes it from them on the first start.

## v1.6: issues #38, #39 (and #33)
- #38 Ending 5 (root frame 14, sprite 7727): its music is a stream with no blocks on frames 402-415 (the Flash IDE
  leaves silent frames out). The channel plays all the blocks joined, so during the gap it ran 14 frames (~0.48 s)
  ahead and at frame 416 `streamSync` pulled it back (seek 608580 -> 587520): heard as the music cutting out and
  starting again. Flash plays nothing on frames without a block: `handleStream` now pauses the stream channel (the
  mixer skips a paused channel, `Chan::paused`) on a frame without a block before the stream's last block, and lets
  it go on at the next block. To reach it: Mom's Heart, touch the chest (root frame 10 at the touch), then
  `eval call _root gotoAndStop 14` on the same tick (`gotoAndPlay` lets ending 1's logic move the root on).
- #39 The Gone's one free deal per devil room was keyed by `_root.lev` only and never reset: devil rooms have the
  same index, so after a deal in one run every later devil room (same session) kept its deals locked (they are
  pushed like shop items when not paid). Now keyed by lev + 1000 * chaps and reset when a run starts.
- #33 (Loki's Horns + Technology + Mom's Knife flipping left / right, Judas with Abel, Eternal): not reproduced
  (Basement and The Chest, holding and throwing both ways): the knife always went the pressed way.
- Marksman's HUD goal, final place: (16, 50) in the HUD band (under BaseTime's two times, left of the map); with
  Hyper Zoom (24, 90), the view's top left corner (the view starts at y 77.5; StatOn's column starts below it).
- StatOn: tears and range used to change with the next tear only (the game works `_root.firra` / `firrr` out when it
  fires). Tears: `firr(o)` (the three games) writes the delay into `o.fire` and copies it to `firra` only when `o` is
  the player: called on an object of our own (the variable `f1` it sets put back). Range: create() works firrr out
  as `-5 dm - dy` with dy / dm moved by the items: 5 * (u12 - u71 + u30 + u31 + u29) + 5.5 * R, R = 0.5 * (u12 + u30
  + u31 + u29 + 3 u71 + u101 + u110 + u121, + 1.5 u182 + u197 not in the original, + u14 + u189 Eternal), and the
  character: u6 ? -13 : Cain -6 : Samson -5 (not the original); the rest is each tear's random fall. Shown: the last
  tear's firrr + (that sum now - that sum at the last tear). Runs identical with StatOn on / off (eval diff).

## v1.6: Curse of the Blind, everything; Android's held stick at a run's start
- Challenge Lab's Curse of the Blind used to stop only type 2 tears made within 10 px of the player in plff: Inner
  Eye's side ones are made at exactly 10 px. Now (wCreate, wLasershow, the tick): anything made in plff (not inside
  friends) within 18 px of him, of any type (Epic Fetus' target is 37; Dr. Fetus' bombs, Ipecac... are tears), Mom's
  Knife (one object with `knife`, made when taken, outside plff: made `done` and hidden every image), his own lasers
  (`lasershow(player)`: Technology from plff, Brimstone from playc - skipped, and `brim` set back), and Brimstone's
  beam, drawn by the head itself (`player.d.d.d.d.z`, frame 6 of the head while it fires: hidden every image).
  Familiars (25 px or more away, or inside friends; Robo-Baby's `lasershow(baby)`) still shoot.
- Android (touch.cpp): a finger put down outside play is the menu's mouse (button down). When play started with it
  still down, `menuId_` was forgotten without letting the button go and the finger was no joystick: no shooting
  (and the mouse held) until a pause reset everything. Fingers down outside play are now kept (`pend_`: where each
  landed, where it is); when play starts the mouse button is let go and each becomes its side's joystick (base where
  it landed). Reproduced with ISAAC_TOUCH_INJECT (tap Select!, a second finger down on the right while the run
  loads): before, no key 39 and mouse never up; now mouse up and key 39 at the first gameplay tick.

## v1.7: a pass of fixes (found by review with sanitizers and a harness, not from reports)
Found by reading the runtime and by driving it without game data: an ASan/UBSan build, a harness that calls the
natives directly (BitmapData, Array, String, Number, SharedObject, Matrix... with random arguments) and the threaded
loop under xvfb with a stand-in SWF of the right length. None of it was run with the real games (no game data on
that machine) or built for Windows / Switch / Android / PSP: those builds and a real play-through are still owed.
- `render.cpp`, the stage background quad: the three assignments of the colour sat on the same line *after* a `//`
  comment, so they were part of the comment and the quad was always drawn with the default `CX` (white).
  `Snapshot::bgColor` (the SWF's SetBackgroundColor) was never shown. Now on their own line. Checked with a SWF whose
  background is #202020: (255,255,255) before, (32,32,32) after. Worth a look with the real games on the first play:
  wherever the stage showed through it was white before and is the SWF's colour now.
- `builtins.cpp`, SharedObject loading (`deser`): nothing was checked. `find()` returning npos went straight into
  `substr` / the index (a cut file: `std::out_of_range`, uncaught, so the program closed on start), a count was
  trusted (`a99999999:` allocated until the process died) and a file cut in the middle of an object gave an object
  with the keys read so far, which the next `flush` wrote over the file. Now every read is bounded (a count can't be
  larger than the bytes left: each element takes at least one), any error sets `bad` and the whole file is refused.
  `so_getLocal` then: (1) copies a refused file to `<save>.corrupt` (never overwritten silently), (2) loads
  `<save>.tmp` if that one is whole (it is the newest good copy: see the next point), (3) otherwise starts empty. A
  missing save with a whole `.tmp` is loaded from it too. A whole save always wins over a `.tmp`.
- `platformReplaceFile` on Switch / PSP did `remove(to)` then `rename(from, to)`: between the two there is no save,
  only the `.tmp`, and before this version nothing looked for it. It now tries the plain rename first (in case the
  driver replaces) and the loader's `.tmp` recovery covers the window that is left.
- Numbers in the save: `%.17g` prints Infinity / NaN as `inf` / `nan` / `-nan` with glibc, bionic and newlib but as
  `1.#INF` / `-1.#IND` (msvcrt) or `nan(ind)` (UCRT) when a Windows build ends up on the system's printf instead of
  MinGW's own (not checked which one the released .exe uses), and `strtod` reads back only its own runtime's
  spelling (`1.#INF` reads as 1). `ser` now writes `inf` / `-inf` / `nan` itself and `deser` accepts every spelling
  (and save_converter.html's `Infinity` / `NaN`).
- `bd_fillRect`: the clipped rectangle wasn't checked for being empty; with x1 < x0 (rectangle wholly to the right
  of the bitmap, or a negative width) `std::fill(row + x0, row + x1, c)` ran with begin > end and wrote past the row
  (ASan: heap-buffer-overflow). Returns early now. The games' own calls are always inside.
- `num_toString(radix)`: `(int64_t)n` with n = NaN / Infinity / beyond int64 is undefined (and `-v` overflowed for
  INT64_MIN); those go through the decimal path now.
- Touch (`main.cpp`, the TouchControls key callback): touch.cpp presses fixed codes (WASD, arrows, E, Space, Q, P)
  and they went to the game as they were, so the game's "Lefty Flip" and "Azerty" options reinterpreted them (lefty:
  the sticks swapped roles; frog: left stick left = `A` = the card key, up = `W` = nothing). Each code is now turned
  into its action and sent as `gameCode(action, frog, lefty)`; the key sent on the press is remembered per touch
  code so the release lets go of the same one if the option changed in between. With both options off the mapping
  is the identity (nothing changes for most players). Not testable here (the stand-in SWF never reaches gameplay):
  only the mapping table was checked for the four combinations. A controller that was never rebound still sends
  the original keys on purpose ("devices that were never customized keep the original behaviour", controls.h), so
  Azerty still breaks it; left as it is.
- Audio with no device (`audio.cpp`): `mix()` only ran as SDL's callback, so with `g_dev == 0` (open failed at start,
  or `audioDeviceTick` closed a lost device and couldn't open another) no channel ever advanced: `allocChan` ran out
  of channels, positions stood still, `onSoundComplete` never fired. `audioDeviceTick` now mixes against the clock
  into a scratch buffer while there is no device (at most 0.25 s of catch-up per call), and `audioDevicesChanged`
  (SDL_AUDIODEVICEADDED) schedules a quiet reopen. Tried with `SDL_AUDIODRIVER=alsa` on a machine with no sound
  card (ASan, threaded loop): clean; the reopen path itself was not exercised.
- `snapQ` (logic -> render) had no bound: while the main thread doesn't take snapshots (Windows runs a modal loop
  while a window is dragged / resized; any blocking system dialog) the logic thread kept pushing 30 a second, each
  holding its display list. At 90 queued (3 s) the logic thread now waits and re-bases its clock, exactly as
  `logicPaused` does.
- `tools/save_converter.html`: the Flash writer expected every array to have gone through `flashArray` (`entries`),
  which only happens for the save's top-level arrays; an array inside an object or two levels down threw
  ("Cannot read properties of undefined"). Built on the spot now. The ISAACSO1 reader maps the inf / nan spellings
  above (`Number("inf")` is NaN) and reports a cut file instead of reading past the end.
- Phase lock (`main.cpp`, logic loop), the estimate of how long a tick takes to publish: it was
  `pubEst = max(pubDelay, pubEst - 0.00002)`, the worst ever seen, forgotten at 0.02 ms per tick = 0.6 ms/s. A room
  being built (100-300 ms on the Switch, tens of ms on PC) therefore left it wrong for minutes, and as only
  `pubEst mod P` matters the lock's target slid through the whole frame period every ~28 s: the lock locked onto a
  moving, meaningless phase. A model of the same arithmetic (tick 9 +-3 ms, a 180 ms room every ~25 s,
  60 Hz): the wait between a tick's publication and the next frame start was uniform over 0..16.7 ms (mean 8.3,
  p90 15) - what no lock at all gives - against 1.5 ms asked for. Now: the highest `pubDelay` of the last 90 ticks
  leaving out one in thirty (so the three slow ticks of a room change don't count, a heavy phase does). Same model:
  mean 4.3 ms, p90 6.7 (what is left is the ticks' own jitter: the lock aims at the slowest ordinary tick); with
  PC-like ticks (1.5 +-0.5 ms) 2.0 ms. Only the tick clock's phase moves, at most 0.4 ms per tick as before: the
  game's state and the headless runs are not touched. performance.txt has a new figure for it, TICK WAIT (mean ms
  from a tick's publication to the start of the frame that adopts it). **Not measured on a console or with vsync at
  all** (the test machine has no vsync, so the lock is off there): to check on the Switch with L3 + R3, TICK WAIT
  should stay within a few ms and steady instead of wandering between 0 and 16. (Without vsync the figure also
  holds the display margin, as a tick is adopted only once `time <= present - delta`: ~12 ms at 66 fps here. HELD
  says nothing either way on the Switch: with max_margin = 6 every second frame runs past the tick on purpose.)
  Other latency left on the table, on purpose: interpolation between ticks (one frame at 60 Hz; `interp_lead`
  trades it for overshoot), the one frame queued on the Switch's GPU (waiting for the last fence instead of the one
  before would drop to 30 fps whenever a frame runs long), and starting each frame later in the refresh ("late
  latch": needs a reliable bound on the render time, which new rooms don't give).
- Looked at and left alone: `rollOut` vs `dragOut` in `mouseEvent` (not compared with Ruffle yet), narrow-path file
  APIs on Windows before 1903, The Gone's art ids, and the harness finding that `a[4294967295] = x` on an Array
  resizes the dense storage to that index (the games never index that far).
- (review of the v1.7 pass) Checked with the three games' data: headless runs of the same script with 1.6.0 and 1.7.0
  (three games, mods off and on): identical. The real Eternal save loads to the same data; cut in half, 1.6.0 loaded
  half of it and wrote that back (776 -> 722 bytes), 1.7.0 keeps it as .corrupt and starts empty, or takes the whole
  .tmp when there is one. Touch (ISAAC_TOUCH_INJECT, real loop): with so.data.left the movement stick sent 68 (shoot)
  and the shooting one 39 (walk) in 1.6.0, now 39 / 68; with so.data.frog left was 65 (card), now 81. No device
  (SDL_AUDIODRIVER=alsa, no card, the real loop with play for ~70 s): 1.6.0 had to cut the oldest sound 168 times
  for want of a free channel (none ever ended), 1.7.0 none. The games' background is #cccccc: only the odd edge
  pixel changes (by 1). The phase lock was not measurable here (no vsync).
- SDL's audio is started on its own (`SDL_InitSubSystem` after `SDL_Init`): a system with no audio back end
  (`SDL_AUDIODRIVER` unknown, no PulseAudio server) made SDL_Init fail and the program close. It now goes on with no
  device (the mixer runs on the clock); a device can't come back in that case (SDL's audio never started).
  `ISAAC_SOUNDLOG` also logs when a sound has to cut the oldest one for want of a free channel.
- PSP: frozen at 1.6.0 (the owner's decision). `build-psp` is no longer built or tested; its code is left as it is.

## v1.7: issues #42, #46, #47, #49 (and #45); The Gone 1.5
- #47 (black line, windowed, WotL / Eternal only): the HUD keeps two empty bars, `hud.black` and `hud.black2`, at
  `_xscale` 0.1 (0.1 px wide). Drawn as a textured quad, a quad that thin is solid wherever it covers a pixel
  centre: at 960x720 (scale 1.5) `black` at x 43.6 covers the centre of column 65. `compileNode` now skips content
  thinner than 0.34 device px (and anything with a degenerate matrix); checked pixel by pixel: at 960x720 only that
  line changes, nothing at 1386x1040 / 1920x1080, nothing in the original game.
- #49 (StatOn, show_deals = 0): `removeClip` left `Row::shown` false while `build` makes every row visible, so a row
  turned off was never hidden again after the HUD was rebuilt (boss room, new floor). `removeClip` resets it.
- #42 (Curse of the Blind, Bob's Rotten Head): the thrown head is a tear made in `plff` (`bomb` true, set after
  `create` returns) while `_root.bombnext` is set (the game clears it right after). `wCreate` doesn't treat what
  is made then as the player's tears.
- #46 (Android, custom storage): `IsaacActivity.rootDir()`: the folder on the first line of
  `IsaacRecomp/datadir.txt` (internal storage), else an `IsaacRecomp` folder at the root of another volume
  (`getExternalFilesDirs`: `<volume>/Android/...`), else the internal one. Writable folders only.
- #45 (flicker of the head with BaseTime + StatOn + PillLog (+ Itemnomicon), original game): not reproduced (the
  reporter couldn't either); every frame of a run with the four mods, shooting in turns, looked normal.
- The Gone 1.5: Nothing's condition is now only `_root.cols` growing (passive items); an active item (`_root.it`)
  is fine, as were trinkets, cards, pills and bombs (never in `cols`: checked in the three games). Option `buffed`:
  `dmgdo` x1.2 (`GameHook g_wDmgdoB`, not with GenesisConsole's damage), `_root.pilc = 120` at the run's start once
  Negative Isaac is unlocked (the HUD shows it and Q uses it, as one picked up), and when a boss room (`bossl`, or
  `bossl2` on an XL floor) is clear after it was seen shut (or Mom down), `create(250, 280, ..., 5.35)`: the game's
  own random trinket (5.3, a random card, in the original game, where 5.35 makes nothing). Not in Challenge Lab runs.

## v1.8: Flash Seed (rt/mod_flashseed.cpp)
- The game draws every random number from Flash's one generator (core.cpp `avmRandom`, 31-bit state `g_rngU`).
  A seed (8 of A-Z0-9) sets that state (`rngRestore`, FNV-1a of the seed mixed with a salt by splitmix64) at:
  - a run's start: `darky(150)` (newstats, the menu's start) or `newstart(true)` (Retry, R held: darky(150) isn't
    called again; mods.cpp's newstart wrapper calls `g_runStartHook`), once per tick;
  - `newstats` (wrapped on the new `_root.a`: it is defined by the "reset" frame just before it is called, so the
    hook is put on from the darky(120) wrapper): the run-start salt before it and the floor's salt after it. On a
    run from the menu the game calls it after darky(120) (`newstartt`), on Retry from newstart: without this the
    first floor differed between the two (newstats draws ~20 numbers);
  - each floor's making: the first `darky(120)` of a tick (the game calls it once per attempt), salt
    chaps * 16 + altchap;
  - a room's first entry on a floor: `_root.lev` written (root's write guard, `seedGuard`; not during the floor's
    making tick). The room is built right after in the same tick (checked: entering after a different number of
    draws in the room before gives the same room).
  - Before the run starts, `_root.bosss` (the last boss: the next is drawn again while equal) and `_root.fullhp`
    (sacrifice rooms: random(7)==0 && (random(4)==0 || fullhp) in the floor's making) are cleared: both are left
    from the run before, and differed between a game's first run and a Retry (found by tracing the random calls'
    callers with ISAAC_RNGTRACE and comparing). Later floors read fullhp, bookster (a book: libraries), etc. as the
    run left them, so they match only while the run goes the same way.
  - Checked: same levz / screenshots of the first room, a room entered after walking, and floor 2 (genesis next)
    with ISAAC_AVMRNG 111 and 98765, in the three games; Retry (R held) x3 after walking: the same floor 1.
- Root's write guard must stay on (`g_rootGuardKeep`): Challenge Lab (which turned it off every tick) and
  GenesisConsole leave it on. The guards are a chain installed once (Challenge Lab used to re-install itself
  whenever it wasn't first, which would loop with a second guard).
- A chosen seed's run is a run apart, as Challenge Lab's: so.data deep-copied at the start and put back (with
  _root's aliases) when the menu is back, g_saveLocked, locker / ulocker writes that would turn a flag on refused.
  Marksman, BaseTime, The Gone's collection and Continuum check `seedRunApart()`. Checked: dying and going back to
  the menu leaves isaac_eternal_save.sol byte for byte as it was.
- UI: the note is a copy of the Select! note's paper on the board (`_root.men.men`, pos 3), in coordinates that
  are the stage's when the board rests (Select!'s paper centred at 1138.85, 925.25 in the three games, x U); the
  seed note a bigger copy on `_root` (depth 1048200), the pause note a copy of the pause sheet's paper, tinted,
  on `hud.paus` (its frame 2). Clicks / taps: `g_modMouseHook2` (before Challenge Lab's), hand cursor
  `g_modHandHook2`. Main thread: the prompt (Switch: Y; a controller by type; touch: TAP; else E), the keys while
  it is open (text input on PC, the letter keys themselves without it), the menus' NAV_* through navSink (D-pad /
  stick repeat, A, B), SDL's X (and Y named on Nintendo controllers) to open; Switch: libnx swkbd, 8 characters.
- Continuum writes "seed <s>" and gives it back on resume (`seedResume`).
- Tests: `eval seed state|set <s>|random|open|type <t>|key <n>|prompt <n>|dump <root var>`; ISAAC_SEEDLOG.

## v1.8: Good Saac's Teleport to Room (option teleport, off by default)
- The map is _root.mapa: the game's mapd() draws room e (levz index, e < 110) at map point ((e % 10) * 25 + 15,
  floor(e / 10) * 10 + 7) - `Math.round(e / 10 - 0.5) * 10 + 7` - with a Matrix translate + scale(_root._xscale /
  100): bitmap pixels; mapa (scaled 1 / _root's scale, placed so the drawn rooms are centred) shows it. A stage point
  goes back through worldMatrix(mapa) (Minimap+: WideSaac's override matrix in mapa's parent, `wideMinimapMatrix`,
  only while fully shown) and is a room within 12.5 x 5 map units. Visited: _root.beenlev[e].
- Allowed: gameplay, the room clear (shutdoor / ashut 0, fra > 30, no game over: as Continuum), no teleport going.
- The teleport is the game's: `_root.a.tar = e; teller()` (GenesisConsole's goto). When telf's animation ends the
  game sets _root.lev = tar - only below Sheol (chaps < 9) or for 166 / 169; otherwise a random room
  (`while (lev == lastl || !levz[lev] || lev > 150) lev = random(levz.length) + 1`). While ours is on its way, root's
  write guard holds lev at the room asked for (lastl cleared first, so that loop ends at once). The new room puts
  the player at _root.playerx / playery (the spot inside the last door he went through), unchanged by a teleport;
  if that tile is taken there (a rock, an item), the nearest free one (as Continuum).
- Input: a third mod mouse hook (`g_modMouseHook3`; mouse clicks reach mouseEvent during play too). Touch: a fifth
  touch target (snapshot touchRects[4], mask 16: the map's rectangle while a tap can teleport): a finger landing
  there is a click, not a joystick; on Switch with touch_controls = 0 a tap in play is let through there only.
- Checked in the three games: a click / tap on the first room after a cleared room (Basement, and Sheol for WotL /
  Eternal: lev held), spawn inside the bottom door; enemies alive or an unvisited room: nothing; a tap on Minimap+
  (Hyper Zoom, real loop) teleports.

## v1.8: issue #55 (Android, Bluetooth audio), The Gone's active deals; #54 not reproduced
- #55: no sound and the game crawling with Bluetooth headphones. Our SDL AAudio patch asked for the low-latency mode
  and set the stream's buffer to two 512-frame blocks; Bluetooth outputs don't get the low-latency mode and their
  bursts are much larger. Now (CMakeLists.txt): the buffer is only set when AAudioStream_getPerformanceMode says
  LOW_LATENCY, and never below two bursts; a failed write waits 100 ms before SDL re-opens the stream (it went at
  the audio thread's full speed, each re-open heavy work for the audio server). audio.cpp: a watchdog (Android) -
  frames the device callback asked for vs the output's rate over 2 s windows; below 50% twice running, SDL's audio
  is restarted with OpenSL ES ("openslES"). isaac.ini audio_driver = aaudio / opensles chooses and turns the
  watchdog off. ISAAC_AUDIO_WDTEST forces a switch on desktop (to "dummy") to test the path. The patched
  SDL_aaudio.c was checked with clang -fsyntax-only against stub AAudio headers.
- The Gone, devil room: with an active item in hand, buying an active one swaps them: the pedestal then holds the
  old item (frame 10, not done) - the deal wasn't seen as taken. Taken now: done, or the pedestal no longer for
  sale (frame != 15), or _root.it changed. Checked (Eternal, Bible in hand, The D6 bought): the other deal goes.
- #54 (Android: a charge shot stuck after holding fire through a floor / boss transition): not reproduced in the
  real loop with touch injection (Brimstone, Chocolate Milk; finger landing during a floor's transition, walking
  through a door holding it, teleport, boss intro): every release fired.

## v1.8: second round (Flash Seed alternating floors, map taps, hard mode focus, The Gone's Buffed cards)
- Flash Seed: the same seed gave floor A, then B, then A... after "Yes" (die) and a new run. The floor salt used
  `chaps * 16 + altchap`, and `_root.altchap` is still the previous run's when the new run's first floor is made
  (it alternated 0 / 1 between attempts). The salt is `chaps * 16` now. Checked: levz hash identical over four
  menu cycles in each game (Eternal, Wrath of the Lamb, original).
- Good Saac, touch: `goodsaacMapRect` gave the map rectangle only while a teleport was possible, so in a room
  with enemies a finger on the map started the joystick or hit the bomb's target. Now the map is reserved
  (mask bit 16) whenever the option is on and the map is shown in play, with a 6-unit margin; tpMouse ignores the
  tap when no teleport is possible. The option was 0 in every place it comes from (.mod, the embedded manager,
  the packs); a mods.txt line `teleport = 1` from turning it on once keeps it on (mods.txt wins over the .mod).
- Menus (controller), character select: the hard mode note is drawn anew when toggled, so the selected object
  disappeared and ensureFocus fell back to Select!. A confirm on the character select remembers the option's
  centre for 150 ticks; ensureFocus picks the option within 40 px of it first. Checked with ISAAC_MENUUI:
  three toggles in a row stay on `men.men.b5`.
- The Gone, Buffed: one card in five is Negative Isaac. Eternal / Wrath of the Lamb: tater() (the random card),
  wTater returns 120 with rnd(5) == 0. The original game has no tater(): create() with type 5.3 sets
  `col = random(22) + 7` itself, so there create() is wrapped (original only) and the col changed after it; a
  pickup with col 120 is picked up as Negative Isaac there too (checked). The same wrapper gives the original
  game its 1 in 23 Negative Isaac without Buffed, which wTater meant but never reached there. Checked: 60
  random cards, 12 Negative Isaac in each game. Damage: dmgdo's result x1.2 covers everything (Eternal / OG:
  base 3.5 -> 4.2; with Blood of the Martyr 5.19 -> 6.23; + Magic Mushroom 5.6 -> 6.72).

## v1.8: Bumba (`mod_bumba.inc`, engine `bumba`; Wrath of the Lamb and Eternal only)
- Lives in mod_thegone.cpp's translation unit (included after mod_thegone_unlocks.inc) to share The Gone's
  machinery, which was generalised for it:
  - The ring holds a list of mod characters (`X_GONE`, `X_BUMBA`, each while its mod is on: `xAvail`); `s_selX`
    replaces The Gone's `s_sel`. Order: the game's characters, The Gone, Bumba, then Isaac again; from a mod
    character +1/-1 move along them. Random picks among the unlocked ones (`wRander`). Each has its own portrait,
    card and locked card (`XChar`). Bumba's portrait is the collection's grey drawing of the Bum Friend (sketch
    sprite frame 144), sized like Isaac's; his card's tallies are Isaac's strokes with one more for damage.
  - Unlocks are two sets (`kSets`: saves/thegone_<game>.txt, saves/bumba_<game>.txt), secret cards 150-154 and
    155-159 (`g_popups` holds secret numbers now), items 0-5 = 230-235 (`kItemSet`, `itemAvail`). Pictures,
    collection (the mods' items after the game's last one: The Gone's, then Bumba's), the HUD's active item
    (Black Mirror 191, Piggy Bomb 193: `itemShort`), pools and names (`itemsTick`) are shared and run from
    `extrasTick`, once a tick, from whichever of the two mods is on. `unlockIn` also refuses seeded runs.
- The run: as The Gone, the game plays Isaac. Start (`bumbaStartRun`): no D6 (wtfuuz, ups[105]), heart containers
  ups[22] - 2 then filled, armor 2 (no black hearts in the Flash games), 25 coins, 0 bombs, 0 keys, Mom's
  Contact (110) through powerlevel once unlocked. Stats as Challenge Lab's base stats: dmgdo x1.25, firr -0.45
  tears/s, playc's first playsp write +0.15 (a write guard in the chain), range -1.5 and shot speed x0.85 on his
  own tears. Look: the familiars' sprite (export "b3") frame 134 (the Bum Friend) at x1.25 as a child of the player
  clip; the player's body ("bo") and head ("d") hidden; while he holds an item up, the pose clip is kept down to
  its child "it" (the item) only. The parts of frame 134 have a darker second frame: held on frame 1.
- Coins: plff is wrapped; the tears create makes inside it right on the player (within 18 px, not from friends)
  are his shot. After plff, those still tears (Dr. Fetus turns them into bombs, Bob's Rotten Head...) become coins
  (one paid per shot, `__bcoin` on the tear; nickel x3 damage, dime x6) or, without coins, dry tears (x0.7 damage,
  -1 range, x1.15 shot speed, colorit 1.5/2/2 as Ouija Board). Their picture: the coin pickup's turning coin (the
  sprite under export "b5" frame 2 whose child "p" has the metals) as SnapOv extra of the tear's clip while it is on
  its first frame (then the game's splash), stepped by hand, with the inverse of the tear's tint so it keeps its
  metal. Kills: ballhit(e, a) wrapped; an enemy whose hp went from > 0 to <= 0 in a call with a coin drops a coin
  at its place after the tick (create 5.02 + col e-9).
- Beggars: pickups on frame 8 are the machines and beggars by col (1 blood donation machine, 2 beggar, 10 shell
  game beggar, 31 devil beggar, 41 fortune machine): 2, 10 and 31 are taken away in his runs.
- Items: Piggy Bomb is plff's Dr. Fetus bomb with Mr. Mega (create type 2, s 4, attach 4, dmg = dmgdo x4 + 50,
  scale 123, its tint undone), sent at the nearest enemy at speed 9, its speed and fuse held (fuse clip back to
  30 past 40) until an enemy is within 30 px, it stops or leaves the room: then its fuse is sent to its end (the
  game's explosion). Coins when its clip leaves frame 1. Penny Shot: noticed when ups[234] turns on. Bumba Friend:
  the mod's own clip in _root.a (depth 99000) following the player's trail (never closer than 28 px); it shoots
  when the player does, every 17 images at most, a familiar tear (babymode 1) made free coin.
- Unlocks: 99 coins at once in any run (not Challenge Lab, not a seeded run, not with GenesisConsole) -> Bumba;
  his runs' endings (The Gone's way): Mom -> Mom's Contact, Isaac -> Bumba Friend, Satan -> Piggy Bomb, ??? -> Penny
  Shot. Continuum keeps "bumba 1"; Marksman has his marks (character 8); Challenge Lab lists his items only with
  his mod on. Checked in Eternal and Wrath of the Lamb (ring, cards, run start values, coins, kills, dry tears,
  beggars, the three items, unlock cards, collection, monkey runs); the original game: no Bumba.
- Second round: the coins hit x1.8 (nickel x4, dime x8) and set the next shot's delay x1.5 (player.fire, which firr
  set inside plff); one shot in three is paid. Flight: the tear's speed is ramped each tick from 40% to 125% of what
  the game gave it (keeping its direction: homing still turns it); the picture wobbles (rotation, scale, bob), a
  glint flickers, and a shadow is drawn at the floor (the tear clip's d._y undone). Shop: x5 prices while coins are
  shot - paid in The Gone's balljunk wrapper (hookBalljunk is also installed by Bumba: one wrapper), the extra taken
  before the game's purchase and given back if nothing was bought; the price labels (the shape at depth 1 of the
  shop sprite's frame) redrawn with the game's own digits split from those labels (1 2 3 5 7, the cent sign; a 0
  drawn as a ring). Dry tears' range -2.2. His portrait: under the drawing, every outline of its shapes filled with
  the portraits' light colour (so nothing shows through). His body: its shadow aligned on the player's (feet and
  centre: the hitbox matched). Death (player clip frame 6): he shakes and sinks from his feet, a mound of earth
  grows and clods fly. Bumba Friend: no keeping away from the player (he goes through), every 26 images, damage
  0.8 x a player's penny; the bow redrawn in the game's style (black outline, fold, light spot, tails) on the side
  of his head. Piggy Bomb: the owner's drawing traced as shapes (piggyShape), stretching and squashing as it
  charges, with a shadow; it explodes on the first obstacle: an enemy within 28 px or inside its drawing's bounds
  (bosses), the next position's tile on the room's grid not free (rocks, pits, blocks) or outside the grid (walls).

## v1.8: third round (GenesisConsole 1.1, Itemnomicon 1.5, the collection's grey items, Bumba's balance)
- GenesisConsole: `Cmd.alias` is a "a|b|c" list (cmdIs / findCmd / canonCmd; help prints "Also: ..."; Tab
  completion goes through canonCmd), with short forms for every command (dmg, tear, tps, coin, bomb, key, ss, spd,
  rng, lck, mhp, souls, floor, tp, inv, search, q...). Limits: coins / bombs / keys and soul hearts 0-999; past 99
  the game's onEnterFrame write of min(99, x) is refused by the root write guard (kCoins / kBombs / kKeys, the root
  guarded while bigCounts()). maxhp 0-999: up to 12 through ups[22] (both arrays); past 12 the console keeps
  `s_mhpOvr` and an H_FRAME hook (after onEnterFrame, which recomputes mhp from the items and caps it at 12) writes
  it back, with the player guarded so the game's hp clamp to that 12 is refused. Stat ranges widened (tears to 30,
  damage to 999, range to 100...). `spawn` takes the count first and pickups in the plural ("spawn 3 pennies"),
  and items past 99 (5.1001, then `it` and the pedestal's d.d.d.d frame set). New command `mod` (mods / options /
  opt): lists the mods, shows a mod's options with their notes (from its .mod file), turns one on / off and
  changes an option, for the session only (modFind: id or name, exact or a unique prefix). StatOn shows the
  console's tears too. The original game's `stage`: hud.chaps lagged one floor after newstart, set from levn.
- Itemnomicon's collection note (option `collection`, default 1): while the menus show, `_root.showoff` is the
  collection slot pointed at (the game's own: its frame, 201 an empty slot; itt shows the same frame), The Gone /
  Bumba items come from goneCollectionHover() (set by their collection code the same tick). The note is a clip on
  the sheet (_root.men.men) with the inverse of the sheet's world matrix (stage coordinates, rebuilt every tick: the
  board slides): the large picture's paper (the smallest clip of the sheet around itt; the last of a paper and its
  shadow) copied twice over an opaque back, stretched under that paper, turned 2 degrees, with the description in
  the menus' marker (synthHandText; ',' '+' ';' added to menuui_caps.inc). Its width stops at what the screen shows
  (WideSaac on a wide window: the sheet's sides). Long descriptions get smaller writing (17 down to 12 px).
- Collection: the mods' items on the page are grey copies of their coloured pictures (greyClone / mapClone: shapes'
  fills, lines and gradients through greyArgb - luminance x0.55 + 98, the sheet's soft greys -, the clips' colour
  transforms averaged, an inverting one kept as is); the large picture pointed at stays in colour. Penny Shot's
  coin at 0.56 of the item size (pedestal, HUD, collection), Piggy Bomb from the given pixel art only (kPiggyPx).
- Starting items (The Gone's Spirit of the Night, Bumba's Mom's Contact): giveStartItem calls powerlevel with
  a.fra 0 (no jingle, as the game's own in a room's first images), then puts the player's clip back on frame 1 (no
  hold-up pose) and hides the name banners (hud.st1, _root.st2). A Retry used to show them. stripD6: Isaac's D6,
  which the game gives again on a Retry after the run has begun, is taken while held in the run's first 15
  seconds, and 105 is kept out of _root.cols (the pause screen's list).
- Negative Isaac: its shield went on when _root.pilc went from the card to nothing - also when a new run cleared it
  (newstats) after one ended holding the card. effectsTick now takes the card / active item as they are on its
  first tick after the menus (a gap of more than 3 ticks) or a new run serial.
- Bumba: damage x1.1 (was x1.25), coins x1.6 (nickel x3.2, dime x6; were x1.8, x4, x8), one shot in two paid,
  half of the coins' kills drop a coin (a third of the friend's; a nickel's or a dime's always), the drop a nickel
  1 in 8 and of those a dime 1 in 10; spidcol (Mom's Contact's freeze, 1 in 5 per hit) wrapped to run half the
  time in his runs. Body x1.4, 10 units lower (standing on the player's shadow); the bow (putBow, now -0.2 rad) on
  him in a clip with the body's matrix, and on his portrait (shapes mapped: light to the portraits' fill, dark
  lines x0.8). His portrait's drawing is a mapClone of the sketch with its dark colours x0.8, as the other
  portraits' lines. Locked: no darkening (only The Gone is drawn dark); "LOCKED" gets the inverse of the portrait's
  colour transform, so it is the others' grey. No mound when he dies (only the clods). Bumba Friend: swapDepths to
  the game's own depth for balls, round(yp) * 100 + 10030 + 99, so the player is drawn over him when he is above.

## v1.8: fourth round (Bumba's own look, secret coin tiers, the collection's hover)
- Bumba's look (bumbaLookBuild / bumbaLookPose, mod_bumba.inc): the owner's own pictures, pixel for pixel
  (mod_bumba_art.inc: runs of one colour each, facing right - mirrored for left - and from behind; 94 x 108 at 0.5
  unit a pixel; a first redrawn version was refused), plus the coloured bow, in the player's units, feet (the hitbox, the player's origin) at 0, 0 - Isaac's own parts measured in play: head
  -44..-9, body down to +8 -, so the shadow ("sh", y +2.5) is where Isaac's is. Clips "sh", "v" (the picture "r" or "k" from
  behind, with their bows "br" / "bk"; mirrored for left, a small bob while walking). (A bitmap fill was tried
  first: the synthesized BitmapDef didn't draw.) The head follows the game's own hidden head, player.d.d.d.d: frames 1-4 down /
  right / up / left, 5-8 the same while shooting (frame 1 is also standing still): right or down -> right, left ->
  left, up -> behind (bow on the left), for 12 ticks after a shot; otherwise where the body faces (xbew). Bumba
  Friend uses the same look at 0.62, his head following his own last shot (s_friendShotDir); the item's picture and
  Bumba's secret card too (greyify for the grey ones). The old bowOn / bumDrawing are gone.
- bowShape(w, sketch, lwAbs): the coloured bow's outline 0.16 w (was 0.11). On the portrait the bow is drawn with
  an outline 0.15 w wide in the portrait's own line colour: the sketch draws its lines as fills of black at 35%
  (0x5a000000), so the bow's outline is that grey made solid on the portrait fill (overlapping parts don't darken).
- Coin tiers (coinTier, for Bumba and Penny Shot, not shown anywhere): 0-20 coins: one shot in three paid, a dime
  shot 1 in 70, 3 kills in 4 drop a coin (his and his friend's), and a cleared room (shutdoor and ashut 0 after
  having been shut, roomRewardTick) leaves a coin in its middle half the time; 21-40: one in two paid, a kill's
  nickel is a dime 3 times in 10; 41-75: one in two (as before); 76+: every shot paid. Coins x1.3 (kCoinDmg 2.08 /
  4.16 / 7.8).
- Piggy Bomb: the given 32 x 32 pixel art, orange now (same layout; palette from the picture, white = transparent).
- Collection: the mod items' red tint when pointed at was ours: removed. The hand cursor (menuui g_hand) also
  shows over the mods' extra slots (menuSetExtras rects); The Gone clears its slots when the collection's last page
  is not shown (collectionOff), so no stale rectangle stays for the controller or the cursor.
- Last touch: Bumba drawn at 80% and his hitbox too (the game's touch distance is sizes[s1] + sizes[s2], a room
  clip's array: sizes[1], the player's, set to 80% of its value in each room of his runs); speed +0.05 (was +0.15);
  coin tears within 60 px of the player are swapped just over his depth, so walking the way he shoots doesn't hide
  them under his body.

## v1.8: closing touches
- Bumba's bow mirrored (its loops rise toward the middle of his head) in play, on the portrait (putBow) and on the
  cards. Hurt: while the game blinks the player's clip (its _alpha 0 / 100 after a hit, the 12 ticks after the last
  blink) the owner's sad pictures (kBumbaPicH, facing right / mirrored left; from behind he has no face) replace
  the usual ones.
- roomRewardTick: a room pays only when it was shut with the player in it past its first 20 images (entering a
  room gave a coin: shutdoor read before the room had set it). With 20 coins or fewer: a dime at each floor's first
  room, one or two nickels on entering its boss room (_root.lev == _root.bossl, once a floor).
- Bumba's cards (cardPencil): the grey pictures (greyify, 98-238) mapped on the card's ink so the black outline
  is the ink and the rest pale, as the game's pencil cards.
- GenesisConsole: `charge always` keeps _root.itc at 1 every tick, `charge normal` stops it.

## v1.8: last round (Bumba's coin economy, the pools, Quick Reset, the map's press)
- Pools (itemsTick): ittt is the treasure rooms' pool, ittt7 the devil's, ittt3 the secret rooms' (giveit: lev == hide).
  Penny Shot goes into ittt7 and ittt3; the game's itz prices a devil item it doesn't list as dear at one heart
  (d.d frame 9; ???: frame 11, three soul hearts). Piggy Bomb and Bumba Friend stay in ittt.
- Coins: pickCoin - a penny, nickel or dime as likely among those affordable, paid in full; kCoinDmg 1.1 / 1.4 / 1.8,
  kCoinDelay 1.2 / 1.5 / 2.0 times the tear delay. A kill always drops rollDrop(col) (a penny's 1 in 8 a nickel, a
  nickel's 1 in 10 a dime). A paid coin that ends without an enemy touch (ballhit marks __bhit) drops its coin where
  it ended (__bx / __by of its last image, freeSpot: inside 70-570 x 170-410, off tiles where levz isn't 0, rings of
  20 px around). Those dropped coins (dropTemp) live 150 ticks, blink the last 50, then done + s -20 (the game takes
  balls with s below -10 away); they are taken out of _root.levit[lev] (the game rewrites it every image from the
  room's pickups), also from the room just left. Piggy Bomb's coins stay (Drop.temp false).
- Floor coins (floorCoinsTick): marks in _root.levsav[900] / [901] - levsav is made again for each floor and saved by
  Continuum, so a resumed run doesn't get them twice.
- Treasure rooms (lev == boner / boner2): pedestals (d frame 10) cost 25 cents while coinPrices(); paid in the
  balljunk wrapper, the pedestal then marked __bpaid (a swapped active item comes back free). The label is the shop's
  15-cent label (the pedestal sprite's frame 15, clip "d", sub-frame 4) redrawn as 25, put as the pedestal's extra
  with that place's matrix.
- Bumba Friend: every 22 ticks scaled by the coin's delay, 0.9 x the player's coin damage, paid by the player one time
  in two (free ones neither pay nor drop on a miss).
- Good Saac Quick Reset: g_player.keys E + R, or P held (keyboard P, Start / +, the touch pause button), or
  g_padQuickReset (main.cpp: both SDL triggers past 8000, Switch ZL + ZR): a black clip on _root over 75 ticks, then
  the death screen's Retry (a.unpause, moveon, levz / door undefined, newstart(true), "reset"); the game's own R
  restart (a.resee > 30) is held at 0 while E is down too.
- Good Saac teleport: the game's own mouse listener sets a.md (Isaac shoots toward the pointer) on a press it sees;
  a press on the map that it saw, with the release taken by the map, left md on. tpMouse now takes every press on the
  map (a room or the map's rectangle) and its release, wherever, and never one that started elsewhere.
- Bumba's own drawing hides the player's body (bo) and head (d) - but not what the game draws in them that isn't
  Isaac: the item held up ("it"), Technology's laser ("l") and Brimstone's beam ("z"), both in the head's eye clip
  (d.d.d). Before, the laser and the beam were hidden with the head (an invisible laser, issue of v1.8.0).
- Coins and the items' tints (Chocolate Milk, Mom's Contact...): the tint is taken off the tear's clips in the
  snapshot (SnapOv cx = its inverse, so the drawn transform is plain) instead of an inverse on the coin, which
  overflowed when a multiplier was near 0.
- Last numbers: Bumba starts with 40 coins. A paid coin touching an enemy drops its own coin 22-36 px from the hit
  (__bhitdrop: once per coin, piercing or not), a temporary one; the kill drop comes on top. The floor's dime and the
  boss room's nickels go on free places at random (90-550 x 185-395, then freeSpot); the nickels are temporary, the
  dime stays.
- One coin a shot: the kill drop is gone; a paid coin drops itself once, near its first enemy or where it ended. Free
  coins (Bumba Friend's unpaid shots) drop nothing. rollDrop is only Piggy Bomb's now.
- Coins again (the last word): Bumba starts with 20. One coin per paid shot, the first of: a miss (where it ended);
  a hurt (the enemy's hp went down in ballhit - its touch also comes for tears passing an enemy that takes nothing:
  not a hit) - the same coin 24-38 px from the enemy; a kill - rollDrop(col) where the enemy died, instead.
- Good Saac 1.7, Discord Rich Presence (rt/discord_rpc.cpp): Discord's local IPC without a library - a Unix socket
  ($XDG_RUNTIME_DIR, $TMPDIR, $TMP, $TEMP, /tmp, and Flatpak's / Snap's folders; discord-ipc-0..9) or a named pipe on
  Windows; frames of opcode + length + JSON, a handshake {v:1, client_id} then SET_ACTIVITY with the process id. A
  thread of its own: the game hands over details / state / start (presenceTick, once a second); Discord is told at most
  every 15 s, looked for again every 20 s, and let go when the game stops saying anything for 6 s (Good Saac turned
  off). ISAAC_DISCORD_FAST=1 (tests) sends at once. The project's application, "Isaac Recomp" (ID
  1578530066705551533; no option to change it): an application ID is public (Discord shows it with any
  presence); its secret and bot token are private and never used - Rich Presence over IPC needs only the ID. Text: "In the menus" + the edition; "Playing as X" / "Died as X" + the
  floor (hud.chaps); in a challenge "Challenge: name" (Eternal / WotL: chala 1-10) or "Custom challenge: name"
  (Challenge Lab), with the character and the floor; the run's start time.
- Coins stronger: kCoinDmg 2.2 / 3.6 / 5.0 (twice the damage, the gaps wider).
  Dropped coins live 360 ticks (12 s), blinking the last 120. coincol is wrapped
  (wBCoincol) while coins are shot: every coin plays pennypickup.mp and gives its value without the game's st22
  text ("a Nickel" / "a Dime"). stripD6 also clears _root.colit when it is the D6 (105) and _root.it isn't: Retry's
  newstart sets colit from highs.it, and the pause screen's list shows colit with cols.
- Closing 1.8.0. Boss intro / floor transition pictures (cardsTick, mod_thegone.cpp; the art in mod_cards_art.inc as
  PNG, decoded with stb_image into a BitmapData attached to a detached clip): _root.d on root frames 3 (cuts) / 4
  (bosscuts); its character clips (Eternal 7068 art + 6023 name / 7064's 6853; WotL 6988 + 5948 / 6773; OG 4535 +
  5320 / 4537) get hideKids + extra. Isaac's art clip holds the puddle (6086) and him at 70.57 % from x 69.75; the
  transition's holds only him at 100 % from x 4.2: there the picture without its puddle (its own PNG). Pictures are
  1080p-stage pixels (x 1/2.25), the art 300.8 units wide from 0, bottom at 142.8; the name from x -4.3, middle 20.5.
  Matting of the art (black background, black outlines): the light fill, and near-black within 34 px of it, are the
  character; the puddle's alpha from its brightness (/28).
- Coins: every tear of a shot is paid on its own (processShot; the first tear's coin sets the delay), dry once
  unpaid. pickCoin weights 70 / 22 / 8 among the affordable. Temp coins 300 ticks (10 s), blinking the last 150.
  freeSpot also keeps out of living enemies' touch (sizes[s] + the player's + 12; rings up to 240 px). Floor coin by
  coins (<20 dime, <=40 nickel, else a penny half the time), boss room (<25 three nickels, <=50 one, else a penny,
  1 in 8 a dime); floorCoinsTick's room key is a + lev. Bumba starts with 5. Charged: Brimstone (ups 118) /
  Chocolate Milk (ups 69) with a.chaf set and fra - chaf >= 36 / 40: the sad pose, no blink.
- Character select art (the author's, mod_select_art.inc; pngBitmap / pngChild in mod_thegone.cpp: PNG -> BitmapData,
  attached to a clip of its own): the ring portraits are a clip with "n" (as drawn) and "l" (locked) children, fitted
  to Isaac's portrait bounds (frameBounds of i0, frame 1: 95 % of his height, his feet's line, centred), the ghost
  colouring gone; g_xPB keeps their bounds for the "LOCKED" label. Cards: the name and item rows as pictures, placed
  as on the author's card against the stats row (still the game's icons + tallies). Isaac's card, in inc units: stats
  row x 0-183.6 from y 40.15, his name 53.0-140.2 (centre 96.6), Magdalene's 111.7 wide (the names are kept within it).
  Rendering a sprite alone for reference: debug "showsprite <id> <frame> <x> <y> <scale> <rrggbb>" (root is 2.25).
- Discord: the handshake waits for Discord's READY (5 s) before any activity, and Discord's answers are read as frames:
  a close (op 2) or an ERROR event goes to the log with its message and code. The log, on stderr: found or not, READY and the signed-in
  user, what is shown, refusals, a lost connection. The time shown is the session's (since the game opened), menus too.

## v1.8.1: #54 fixed, rebindable fullscreen, LAQ, Windows log and audio fallback
- #54 (Android: shooting stuck after a floor transition / boss intro). Reproduced in the real loop with touch
  injection (ISAAC_TOUCH_INJECT, xvfb: `set _root.cuts 1` + `genesis next` plays the floor transition; a finger down
  on the right during it, held into play, through a door, released): Isaac kept shooting towards where the finger
  had landed, in every room. The finger is the menu's mouse while there is no play; its press reached the previous
  room's mouse listener (each room makes one and removes the others with Mouse.removeListener()), whose room is
  gone: `md` (mouse shooting) was set in _global; the release came when the new room's listener alone was there and
  cleared that room's own md. patches.cpp: with no mouse button down, a true `md` on _root or _global is cleared
  every tick. Checked: normal tears follow the stick again, Brimstone fires on release.
- Fullscreen as a bindable action (A_FULLSCREEN, controls.h): keyboard F11 by default, controller none; it can be
  emptied (Backspace while capturing; a controller's same button again). bind_keyboard / bind_controller lines
  written with 12 actions still load (F11 / none added). Alt+Enter stays fixed. A bound key toggles anywhere except
  while the console, Flash Seed's note or the rebinding capture takes the keys; a bound button / trigger anywhere.
  With custom keys the game's own F (key 70) no longer reaches the game. The Options page's note "(press F anytime
  to change to full)" is taken out of shape optNote (fill 2) into a shape of its own at load (patchOptionsNote);
  tweakOptions shows it, or our two lines in handText naming the first bound key; both removed on other pages.
  Not on Switch / Android (no window).
- Windows: stderr goes to log.txt next to the program (ISAAC_NOLOGFILE=1: not). Audio: when the first back end
  opens no output, SDL's others are tried in turn (dummy and disk skipped), unless isaac.ini audio_driver chose one.
- LAQ (rt/laq.inc in audio.cpp, rt/laq_decoders.cpp: dr_flac, dr_wav, stb_vorbis; MP3 with dr_mp3). Music pieces:
  exports m<n>-<k>.mp3, m-b*.mp3, credits*, isaactitleloop.mp3 (mono 44.1 kHz in all three games). Analysis on a
  low-priority thread: onset envelopes (10 ms; log energy rise of the first difference), FFT cross-correlation per
  file, then 0.75 s of each piece against the file around the best places (FFT, normalized by the window's
  running energy, +/- 14 ms): r >= 0.7 taken, the earliest place within 0.03 of the best (a loop's first play).
  Gain: the piece's power over the file's there. Cache saves/laq_<game>.txt (key: file names and sizes); report
  mods/LAQ/found_<game>.txt. Playback: soundStart takes a ready decoded clip (PcmClip, stereo int16 at the file's
  rate; the SWF's skip scaled to it); otherwise the MP3 plays and laqTick moves the channel over at the frame being
  heard when the worker has decoded it (the rest of the song's pieces are decoded ahead). Budget 320 MB (Switch 96).
  The worker's mutex / condition variable are never destroyed (glibc's destroy waits for waiters: the exit hung).
  Tested with files made from the games' own MP3s (FLAC 48 kHz x1.4, WAV, Ogg x0.8, an unrelated tone): the five
  pieces in them found exactly (r 1.0, gains 1.01 / 1.41 / 1.25 as made), the tone not; 3 s for four files; the
  mix identical to the MP3's at the switch-over.

## v1.9.0: Daily Run, Basementory, photosensitive options, controller icons
- Daily Run (Flash Seed option `daily`; rt/mod_daily.inc, included by mod_flashseed.cpp). The day is the local
  calendar date (yyyymmdd; tests: ISAAC_DAILY_DATE). Everything comes from it through one splitmix64 stream drawn in
  the same order in every game (what a game lacks is swapped afterwards, never skipped, so the rest stays the same):
  the character (of nine: a mod character with its mod off, or Eve / Samson in the original game, becomes one of the
  game's), the goal (Mom 15, Mom's Heart 40, Isaac 20, Satan 15, The Chest 10 %; hard themes and The Gone up to Mom's
  Heart / Isaac, the original game up to Mom's Heart), one of 17 themes (those a game lacks fall back to one of the
  first seven), a twist (trinket, item, active, pickups or nothing) and the character's own starting items (a
  Challenge Lab run has none). Items are picked from curated lists (passives worth starting with, actives, shooting
  familiars for Curse of the Blind, trinkets): an id the game doesn't have is replaced by the list's next one. The
  floors' seed: 8 characters from the date's hash. The plan is a Challenge Lab challenge (toKV's text) started with
  clabStartDaily: slot -2, so markDone calls dailyWon instead of marking the list. Challenge Lab's run engine
  (clabTick(false): no menu page) runs with Flash Seed on even when Challenge Lab is off. Its run apart also turns every
  unlock on for the run: the item pools are the same for everyone. Flash Seed gives such a run the day's seed (not a
  chosen one: Continuum can save it). Same date, same game: the same floors (levz / levit dumps identical over runs).
- Its record, saves/daily_<game>.txt: wins, max_streak, streak, last_won, active (the date of a day's run going on),
  suspended. A win (the challenge's ending, once a day) adds to wins and streak. The run ends (main menu, R held /
  Retry, the run variable gone) without a win: streak 0 - unless Continuum just saved it (dailySuspend, from saveRun:
  suspended = 1); when it comes back, active again. On start-up an active run that isn't suspended with Continuum's
  save there was left (the game closed): streak 0. Runs of a day already won are practice (no change). Checked with
  the user's example: W W - W (left) W -> wins 4, max streak 3.
- The notes: "Y TO DAILY RUN" is drawn in Flash Seed's character select note clip (left of the sheet's pin; its own
  hit rectangle; the key Y, the pad's top face button - SDL's Y, X for Nintendo's labels -, Switch's X, a tap). The
  seed note's controller button on Nintendo is now Y only (X is the Daily Run's). The Stats sheet (board pos 1) rests
  at -1098.8, -168.55: the note's clip is a child of the board whose matrix is the inverse of the board's world
  matrix at that rest, so it slides in with the sheet. The Select! paper is copied for both (three games checked).
- Basementory (rt/mod_basementory.cpp). A run starts as BaseTime's (playing, not newstartt, not the menu) and ends at
  the menu, a new run or R held; Continuum's resume isn't a new run (continuumResumes). Sampled while in a room:
  game ticks while playing, chaps / altchap (the tool names floors with the game's levn / levn2 lists), _root.ups (ids
  held), trixer, coins, the seed, death (player.dones with its clip on frame 6, as BaseTime). An ending frame (9-40)
  sets the furthest ending. Result: win if an ending was reached, else death if dead at the end, else quit. Runs under
  a second are not kept. The file is JSON Lines with a header {"basementory":1,"max":N} (default 100, up to 5000);
  written whole each time (newest N). Continuum: "basementory <tab-separated fields>" in its save's head, resumed with
  the run (flag "continued"). tools/basementory.html (since then the Atlas, #runs) reads it, filters, and downloads a new file (another max, or
  emptied). Item names: Itemnomicon's list plus The Gone's / Bumba's 230-235.
- RainbowVision: g_flashDim (0-1) applied in snapshot.cpp to every node's colour transform (dimFlash): offsets above
  40 and multipliers above 1.1 cut by that much. The games' flashes are colour transforms: hurtcol (enemies: red
  offset 200-300 for two images), Mom's death (colorit(_root) red 150), the Pony / Unicorn / Gamekid colorit strobes,
  sprite frames with large offsets. steady_blink: playcol blinks the hurt player with _alpha 0 / 100 (3 images each);
  while both were seen within 8 ticks the player gets a snapshot colour transform giving a steady 50 %. type = none:
  no colour matrix. No screen shake to reduce: checked that _root, _root.a and the room's pixels don't move on a bomb
  explosion, and the game's code has no camera shake.
- Rebind Controls: pad values are tokens ('\x01' + input + 32; LT / RT as 15 / 16) that menuui.cpp draws as icons in
  code: face buttons (Xbox's coloured letters, PlayStation's shapes, Nintendo's letters by position), plates for
  shoulders / triggers / middle buttons with their names, the d-pad with the direction lit, the sticks. The hint
  line's confirm / back buttons too. UiModel.padStyle (0 Xbox, 1 PlayStation, 2 Nintendo, from the controller type).
- Challenge Lab: character "bumba" (8; his mod gives his start: Mom's Contact always in such a run).
- Same items for everyone: itz (the item pools' check) skips an item never found (_root.colss, the save's collection)
  one time in five, with a draw of the generator - so the items, and everything drawn after them in a room, depended
  on each player's collection (shown with giveit() x6 at a daily's start: 113 186 56 149... against 113 124 160 149
  with items 1-120 found). A run apart now has its own colss (true for what it holds when it starts), the save's put
  back by endApart: identical with any collection.
- The day's first run alone counts (record last_played): a later run that day, or Retry after dying, is practice; the
  first run brought back by Continuum (suspended, active = its date) is still it. The note: green (0xff7da879) until
  the day is played, then grey with a countdown note (each character its own cached shape: a new text every second
  would pile up shapes). promptLine places each piece of the line along the slant by its middle (the Daily Run's
  text sat ~9 px higher than the seed note's). Stats note: Daily Wins, Actual Streak (record streak), Max Streak.
- (fix) The run's own collection started from _root.ups, but as a run starts from the menu ups still holds the run
  before's items: after a long run, the next Daily Run's pools differed (first treasure room: 103 on a fresh launch,
  49 after a run to The Chest with many items). It now starts empty, and Flash Seed empties it again in newstats on
  the Daily Run's Retry / R held. Checked: fresh launch, after a seven-floor run ended with the game's exit (levz,
  moveon, door, menu), after Retry, and with any save collection: the same floor (levz) and the same treasure item, in
  the three games. (Test commands: seed tomenu, seed items, seed dailynow.)
- (fix, after 1.9.0) A Bumba run of Challenge Lab (or the Daily Run) saved with Continuum got Bumba's start again when
  it came back: his tick saw the run begin (play, his Challenge Lab character) before Continuum's bumbaResume, so two
  more heart containers went (one red heart fewer each time), the coins back to 5, Mom's Contact again. The Gone's and
  Bumba's run starts now wait while Continuum is bringing a run back (continuumResuming); goneResume / bumbaResume
  set them. Test command: continuum save ("No" on the pause screen).
- Atlas (tools/atlas.html, made by the owner): the five web tools in one self-contained page - a room in the game's
  style whose objects open the sections (#mods, #challenges, #runs, #genesis, #saves; a Room Editor slot "Available
  soon..."). A file dropped anywhere opens in its section (sniff(): a Flash .sol starts 00 BF, IsaacRecomp's save
  "ISAACSO1", basementory.txt's header / run lines, "[challenge]" sections, mods.txt's "[id]" + "on ="). The old pages
  are frozen in tools/old/ (never edited: their mod list stays as it was). tools/embed_mods.py fills only the Atlas's
  <script id="builtin"> (by its tag). The .mod files, the game's texts (ini and mods.txt comments, Challenge Lab's empty
  list), README / README_SWITCH and the pack script point to atlas.html#<section>; ChallengeLab and GenesisConsole
  went to 1.2 so the installed copies get the new text (help = atlas.html#genesis: the Atlas links its own sections by
  mod id).
- Atlas, Mods: Presets (PRESETS in MODULES.mods: the owner's four mods.txt - The Void, Basement Recommendation, Extended
  Description, Speed and Run - every mod's on / off and options). A select at the right of the Loadout bar; choosing one
  rebuilds the list from the built-in mods, then the preset (a mod or option it doesn't name: as the mod comes; mods
  only in an opened mods.txt: off). It asks first only when the settings match no preset. "changed" + a reset button
  when edited; an opened mods.txt selects its preset or "Your mods.txt". The Atlas opens on The Void (later the game
  will open it on the player's own mods.txt). Also: switches sized from CSS variables (the knob was off-centre with
  border-box), options as label | control rows that stay inside the sheet, category tabs wrap on desktops.
- Basementory 1.1: option max_runs (-1, the default: every run; N: the newest N, the oldest dropped). The file's header
  "max" only repeats it (-1: no limit); the Atlas's #runs no longer rewrites it (it points to the option).
- Atlas, Saves: the converter is an editor (MODULES.saves). One drop: IsaacConv.detect (ISAACSO1 / 00 BF), the game from
  the IsaacRecomp file name, else from what it holds (lock length 200, "hard" or secrets 99+: Eternal; rox / icer, lock
  length 100, secrets 65-98 or cols past 133: WotL; else the original), changeable on Overview. It edits the object
  IsaacConv read and writes it with writeFlash / writeRecomp (now exported). What the save holds, from the games' code
  (decompiled for this): lock / ulock / lockor = found / announced / "found secrets" (newest first, strings); secrets
  1-64 original, 1-98 WotL, 1-113 Eternal, same numbers; turning one on sets all three (no pop-up), off removes it.
  cols[id] the collection (1-132 / 1-198); boss[n] bosses beaten (n = the boss intro's frame, 1-24 / 1-42); lcomp[floor]
  floor bosses beaten per floor (2 >= 25, 4 >= 20, 6 >= 15 unlock 22-24); mwin[0-6] the sins (enemy s 46-52; all
  seven: 29). Counts: deads, wins (Mom's Heart / It Lives kills), icer (floor 9 bosses), rocks, rox (tinted rocks),
  shits, bomb (bombs placed), pill (Blood Donation Machine / IV Bag), dde (Death cards), gams (arcades); each one's
  secret is only checked when the game counts it. Settings: hard (Eternal), moff, soff, full, left (left-handed: move
  with the arrows), frog (AZERTY ZQSD). Secret names: the cards themselves (sprite 1299 Eternal / 1251 WotL / 856 OG,
  frame = number, drawn with "showsprite"); boss names: their intros' name sprite (6218 Eternal). Steam's names
  (acnam) don't cover all. "Unlock everything" also sets wins >= 10 and icer >= 1 (every ending shown), as
  GenesisConsole's unlock does. Checked: an "everything" Eternal save loads in the game (every character, the D6).
- Saves' old folder (main.cpp moveOldSaves): up to 1.3.x the saves were in the user's profile (PC) or the data folder's
  root (Switch, Android). Until now they were only copied into saves/ when it lacked them, and the old file stayed:
  a save deleted later, or a new copy of the program (a fresh folder), got that old save back, with its progress, as
  if new. Now the old file is renamed "<name>.moved" once moved (or when saves/ already has its own), and never read
  again.
- The Atlas inside the game (rt/atlas/; first part: the room and Mods). The game list (chooseGame) is always shown
  in a window (not with --game / headless), with "Atlas" as its last item, a gap above it (renderChooser's
  gapBefore). Choosing it runs atlas::atlasRun (its own loop) and comes back to the list; modsInit runs again after
  it (the Atlas may have written mods.txt). modsInit now calls genesisOff() first (GenesisConsole's s_active,
  g_saveLocked and write guard were only ever set once). Why native and not a web view: Switch has none; so the page
  is ported: plutovg draws it on the CPU into one surface (premultiplied ARGB, renderSurface uploads and stretches it;
  on Switch at most 720 lines, docked the GPU scales it), only when something changed or moves (ui.animating), at
  most ~60 a second. The room's walls and floor are a cached backdrop (Gfx::backdrop): ~4 ms a frame at 1080p on PC.
  Logical pixels: the page's CSS pixels, window height / 720 (at least 360 wide). Text: Kalam (the page asks for
  Segoe Print / a hand font; Kalam is free, OFL) and DejaVu Sans Mono, subsets embedded (atlas_fonts.inc), DejaVu
  also for arrows / ticks Kalam lacks; a line box is the page's (line-height 1.4, ascent + descent centred: Kalam's
  is 1.59 em). Icons: the page's SVG strings, drawn by a small SVG reader (path, rect, circle, ellipse, g, text,
  transforms) and cached per size. Data: node tools/atlas_gen.js runs atlas.html's constants (ITEMS, ICON, SECTIONS,
  each module's lists, presets...) in a vm per module and writes them as JSON (atlas_data.inc, also each section's
  help HTML, drawn by html.cpp); embed_mods.py runs it when node is there. UI: immediate mode (ui.cpp): pieces say
  where they are each frame, hit tests and the controller's moves use the frame before; layers (page, drawer, list,
  question) so only the top one answers; a focus outline (blood, 3 px, 5 px out) when a controller / the keyboard
  moved it (the first direction only shows it), moved to the nearest piece that way; scroll areas follow it; touch
  drags scroll with inertia. Text fields: Switch opens swkbd (Ui::plat.prompt), elsewhere SDL text input (Android's
  keyboard). Mods in the game: the .mod files of the mods folder (parsed as embed_mods.py does) and mods.txt (as the
  page's load(): sections of mods not in the folder are kept and written back as the game does); the preset select
  shows "Your mods.txt" unless it matches one; leaving with changes not saved asks (Save / Don't save; B stays).
  Tests: --atlas-test (see CLAUDE.md).
- The Atlas inside the game, second part: every section (sec_challenges, sec_runs, sec_saves, sec_genesis), and
  smoother. Drawing: Gfx records each drawing (Op: kind, parameters, its matrix, opacity baked in, its clip, a device
  box) instead of painting; end() hashes them, compares with the frame before (as multisets: drawings in one frame
  and not the other mark their boxes), marks 32 px tiles, joins them into rectangles (all of it when > 70%), clears
  and repaints only those (each drawing clipped to them) in strips spread over atlasParallelFor's pool (its own
  threads: Switch cores 1 and 2, idle once a game runs), and renderSurface uploads only those rectangles. The room
  with its floating objects: ~20% of the screen a frame; still: nothing (no upload, no swap). Glyphs and pictures are
  made while recording (painting only reads the caches); font faces are per thread (plutovg's keep caches). Full
  frames: ~3-5 ms single-threaded at 720p on PC. Files in the game: Challenge Lab mods/customchallenges.txt (the
  page's parse / serialize), Basementory saves/basementory.txt ("Clear history" writes the header only), saves: every
  .sol in saves/ that is a save (detect), a list to choose from when more than one, "Save <file>" by the game chosen
  (old copy to .bak; asks before replacing another game's), "Save for Flash" saves/so.sol. saveconv.cpp checked
  byte-identical with IsaacConv (read + writeFlash + writeRecomp of five real saves). GenesisConsole: the practice
  console's commands ported (same messages); its mods: the .mod files of the folder; Lookup's tap copies the command
  (Switch: no clipboard, it runs it in the practice console instead). atlas_gen.js now also takes "ITEMS.push(...)"
  (Bumba's items) and the wiki's written parts (genesis.how, tip, notes, settings cards); the sections' whole HTML is
  no longer embedded. Text fields: Enter can keep a field open (Ui::stayId: the console's line), Tab / Up / Down /
  Ctrl+U reach the field's owner (EK_TAB...). The save editor's tick cards: togB (bold title, "#n" in mono).
- Atlas, #genesis: the practice console now uses the game's own command table (names, short forms, usage, help
  texts), lookups (findNamed: number, exact, unique start, unique part), item names (_root.st1, embedded as GN: the
  same in the three games, 1-132 / 1-198; the mods' items as their mods name them) and messages, word for word, on a
  practice run (Isaac, floor 1; The Gone's and Bumba's mods on) so items / remove / stats / kill / hp answer as in
  the game; a game selector (original / WotL / Eternal) for what each version lacks. Checked by typing the same
  commands into the game (ISAAC_GENESIS_LOG) and the page: the same lines, apart from stats changed by items (not
  simulated) and unlock's count of new things. Keep CMDS / PICK / ROOMS / FLOORS / EN / GN in step with
  rt/mod_genesis.cpp. The wiki: keyboard (the key option, Ctrl+C, the wheel), controller (D-pad left / right, L / R),
  floors (name + 2, next), limits (999, 12 containers).


### v1.9.0: mod characters in the Atlas, controller feel, forced mods
- A mod character's content shows only while his mod is on (character, items in the pools, his secret cards in
  `_root.lockor` via `secretsInMenu`); his progress stays in `saves/thegone_<game>.txt` / `bumba_<game>.txt`.
  Exception: Challenge Lab. `modForce(engine, on)` (mods.cpp) makes `modActive` and `modsTick` treat a mod as on
  without touching mods.txt; `forceModsFor` (mod_challengelab.cpp) forces The Gone for character `thegone` or items
  230-232 and Bumba for `bumba` or 233-235 (not in the original game), at `startRunOf` and every tick of the run, and
  drops it after. `unlockedIn` counts a Challenge Lab run as unlocked for both sets.
- The Atlas's save editor (page and game) shows both sets with the mods off: `MODULES.saves.MOD_UNL` (generated into
  atlas_data.inc) lists keys, names, how each unlocks, their secret numbers (150-159) and items (230-235). The game
  reads and writes the txt files in `unlSave`'s format next to the save (`.bak` kept); the page takes them dropped with
  the save and downloads the changed ones with it.
- Pad navigation (`Ui::moveFocus`): pieces wholly past the edge first (centre test only as a fallback); up / down go to
  the nearest row (what starts within half the nearest piece's height, 12-40 px) then the closest across - from a
  wider piece, any under it is as close, then the one toward its start; left / right take the same row first. The
  Mods tiles' switches are not focusable (`switchW(..., focusable = false)`): A opens the tile's drawer.
  `Ui::hideFocus` hides the outline for a frame: sections opening / closing, a question appearing, the Mods drawer.
- Secrets page (menuui.cpp): left / right with a controller set the sheet's `ax` one step (`secretStep`) instead of
  focusing the arrows; Wrath of the Lamb's own arrow keys move two.
- Scrolling areas and the pad: a move first looks among the pieces of the area the chosen one is in (also those
  scrolled out of sight), then elsewhere; pieces of another area out of its sight don't count (they were found by
  their screen position, above a fixed header). `reveal` scrolls all the way up for an area's first piece and down for
  its last, so a heading or a box above it shows too.
- In the game, the save buttons say just "Save"; the toast says "file" saved in <folder> (`App::savedIn`).

### v1.9.0: closing review (profiled with callgrind, three games, with and without mods)
- `intern()` has a 2048-slot direct-mapped table in front of the map (`internSlot`, checked by content; only pinned
  strings go in, which are never freed): the mods look the same names up by text every tick (24% of `modsTick`).
  `modsTick` with every mod but GenesisConsole and LAQ: -16% instructions.
- Testing variables read every tick or call (`ISAAC_RNGTRACE` in random(), `ISAAC_GOTOTRACE` in gotoFrame, The Gone's)
  are asked once: `getenv` was ~2% of the logic. New ones in hot code: `static const ... = getenv(...)`.
- Checked: same script and random input, old and new binary, same state dumps and same sound in the three games, with
  and without mods (without Flash Seed, whose seed is random at each start).
- Pad navigation: sideways from a scrolling area never goes to the fixed header unless level with it (left at the
  list's edge jumped to Back).
- For 1.10 (seen, not done): loading is half of a short run's work (the SWF's inflate, stb's, and `readShapeRecords`):
  a faster inflate and shapes parsed on demand or on other cores; variable lookup (`getVarK` + `getProp`, a third of the
  logic: walks the scopes each time) could remember where each name was found, per call site, in the generated code;
  link-time optimization of the runtime (not the generated code).
