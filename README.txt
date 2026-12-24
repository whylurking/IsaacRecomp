THE BINDING OF ISAAC — native version (C++ recomp)
==================================================

This is a static recompilation of the Flash game to C++: all of the ActionScript code has
been translated into compiled C++, and Flash Player has been replaced by a custom native
engine (SDL2 + OpenGL 3.3, or OpenGL ES 3.0 on Android). There is no Flash interpreter
and no Ruffle inside.

All three versions of the Flash game available on Steam are supported, each with its own
recompiled code:
  The Binding of Isaac (the original)         495 scripts, 180 functions, 54 buttons
  Wrath of the Lamb                           679 scripts, 225 functions, 62 buttons
  Eternal Edition (the last Flash version)    712 scripts, 245 functions, 62 buttons

WHAT YOU NEED
-------------
- 64-bit Windows (or Linux) with a graphics card that supports OpenGL 3.3.
- The Steam game, in any of its three versions. Its install folder contains two
  executables:
    Isaac.exe             the game itself: it contains all of its data (graphics, sounds,
                          music and code). This is the one you need.
    Binding_of_Isaac.exe  just the Steam launcher; it won't work.
  Graphics, sounds and music are read from Isaac.exe at startup; they aren't included here.
  The program detects which version it is by itself. (An extracted .swf works too.)

INSTALLATION
------------
1. Unzip the folder wherever you like.
2. Copy Isaac.exe from the game's Steam folder next to IsaacRecomp.exe
   (Steam → right-click the game → Manage → Browse local files),
   or set its path in isaac.ini (swf = C:\path\to\Isaac.exe). You can also copy the
   contents of this folder into the Steam folder, next to Isaac.exe.
   An extracted .swf still works.
3. Run IsaacRecomp.exe (on Linux: ./isaac).

SEVERAL VERSIONS AT ONCE
------------------------
Since all three are called Isaac.exe on Steam, copy them into the program's folder under
different names, for example:
    Isaac-Original.exe   Isaac-WotL.exe   Isaac-Eternal.exe
(the name doesn't matter: each version is recognized by its contents). If there is more
than one, a selection screen appears at startup (arrow keys or mouse, Enter to play; with
a controller: D-pad and A). Your choice is remembered (isaac.ini: game = og, wotl or
eternal) and preselected next time. Each version has its own save file.

WHAT'S DIFFERENT FROM THE FLASH VERSION
---------------------------------------
- Native 1080p: vector graphics are rasterized at your screen's real resolution
  (1440p/4K too). The original 4:3 aspect ratio is kept, with bars on the sides.
- 60 fps (or your monitor's refresh rate: 120, 144...): the game logic still runs at
  exactly 30 Hz, so speed, physics, fire rates and enemy patterns are the original ones.
  Each frame is drawn by interpolating between the last two logic ticks: movement,
  scaling, rotation, fades, color changes, morphs and the timeline's tweened animations
  (including room transitions) all play at the refresh rate. In exchange, the image runs
  on average about 20 ms behind the logic (half a tick); set smooth = 0 to go back to the
  original 30 fps.
- The game logic runs on its own thread and drawing on another, with its own clock synced
  to the monitor's refresh. A heavy tick (loading a room, an explosion with lots of
  objects) no longer delays frames.
- Performance: in testing, the game logic took on average less than 1.5 ms per tick (out
  of the 33 ms available) on a modest virtual machine, even with more than 20 enemies on
  screen. New graphics are rasterized in parallel on all cores and placed in a texture
  atlas created at startup.

CONTROLS
--------
Same as the original: WASD to move, arrow keys to shoot, E or Shift for bombs, Space for
the active item, Q for card/pill, P or Esc to pause.
- F11, Alt+Enter or F (during play): toggle fullscreen / window. Also available from
  Options; remembered for next time (isaac.ini). F11 can be rebound (REBIND CONTROLS >
  FULLSCREEN, below), to any key or a controller button.
- F12: screenshot (screenshot_N.bmp in the save folder).
- F3: performance diagnostics (see below).
Controller (XInput / SDL): left stick or D-pad = move; right stick or A/B/X/Y = shoot;
LB or left trigger = bomb; RB or right trigger = active item; right stick click = card/
pill (Q); Start, Back or left stick click = pause. In menus and in the pause screen the
selected option is highlighted in pink: D-pad or left stick = choose, A (cross on PlayStation
controllers) = press it, B (circle) = go back / close the pause screen, Start = Enter.
REBINDING: Options > "Controls" > REBIND CONTROLS (also from the pause screen's Options)
opens a screen to change the controls of the device you are using - keyboard, controller
or touch screen - with your device's own buttons. Pick an action and press the new key or
button (it swaps places with whatever had it); RESET TO DEFAULTS restores the original
layout. FULLSCREEN: any key (F11 by default; Alt+Enter always works) or controller button
(none by default); while it waits for the key, Backspace leaves none (controller: press the
button it already has); the Options page's note then names your key, and the game's own F
no longer does it. Controller: you can also choose which stick moves. Touch: which side moves, the
joystick size and its type (type 1: the base stays where the finger landed; type 2: the
base follows the finger). Saved in isaac.ini (bind_keyboard, bind_controller,
controller_move_stick, touch_move_side, touch_joystick_size, touch_joystick_type). While a device uses custom
controls, the game's "Lefty Flip" and "Azerty" options no longer change it.

MOVING SAVES BETWEEN THE FLASH GAME AND THIS VERSION
---------------------------------------------------
Open tools/atlas.html#saves (included in this package) in any web browser and drop a save
on it: IsaacRecomp's (isaac_og_save.sol, isaac_save.sol, isaac_eternal_save.sol) or the
Flash game's so.sol. It tells which kind it is and which game it belongs to, shows
everything in it - characters, secrets, the collection, bosses and sins, stats, settings -
lets you change any of it, and saves it for IsaacRecomp or for the Flash game, for all
three versions, without uploading anything. Close the game before replacing a save and
keep a copy of the old one. (Converter originally made by g333nza.)

MODS
----
Mods are small optional changes, kept as .mod files in the "mods" folder next to the
program (Android: IsaacRecomp/mods; Switch: sd:/switch/isaac/mods; the program puts the
mods that come with it there the first time). They are all off until you turn them on.
Which mods are on, and their options, are in one plain text file: mods/mods.txt (the game
writes it the first time it starts). Change it with any text editor: one [id] section
per mod, "on = 1" (on) or "on = 0" (off), and the mod's options under it, each explained
on the line above. Or open tools/atlas.html#mods in a web browser (offline, nothing to
install): flip the switches, change the options and save mods.txt, then put it in the
mods folder in place of the old one (open your current mods.txt there first to start
from it). Mods are read when the game starts; log.txt says which ones are on.
Included:
  StatOn (staton)     shows your stats on the left of the screen during a run, each with
                      its symbol: speed, tears, damage, range, shot speed and luck (luck
                      only in Wrath of the Lamb and Eternal Edition, the original game
                      has none). When one changes, the difference appears next to it for
                      a couple of seconds, green up and red down, as in Repentance.
                      Below them, the chance that this floor's boss room opens the devil
                      room and the angel room (the game's own formula: no damage taken,
                      Pentagram, Book of Belial, earlier devil rooms...).
                      Options in StatOn.mod (or in the mod manager): show_changes = 0
                      hides the differences, show_deals = 0 the devil / angel chances,
                      opacity = 10-100, size = 1-5 (3 normal), margin = 1-5 (1: next
                      to the left edge). It only reads the game: runs play exactly the
                      same with it on.
  GenesisConsole      a console to type commands during a run, like Rebirth's: give
  (genesis)           items, spawn enemies, bosses, pickups, trinkets and cards, change
                      your stats, hearts and pickups, god mode, open every door, go to
                      any room or floor, turn the other mods on or off and change
                      their options for the session ("mod")... Hearts, soul hearts,
                      coins, bombs and keys up to 999; every command has short
                      forms (dmg, tear, coin...). Open it with the key above Tab, the
                      controller's Back / Minus button or a three-finger tap; the game
                      pauses while it is open. Type "help" for the commands; all of
                      them are explained in tools/atlas.html#genesis.
                      WHILE IT IS ON, NOTHING IS SAVED: no achievements, unlocks,
                      statistics or collection (your save is left as it was). Its
                      "unlock" command unlocks everything for that session only.
  WideSaac (widesaac) for wide screens (16:9, 16:10, 21:9...) and any other shape:
                      black bars by default, or with fill = 1 the game's own
                      background fills the sides and the menus fill the whole screen
                      (more of the menu's own sheet, nothing stretched); screen-wide shading
                      (the pause screen, fades) covers the whole screen too. With Hyper Zoom (option hyper_zoom, a tick box in the mod
                      manager) the room itself fills the screen while you play: the
                      HUD band and the map go, and your hearts (top right), active
                      item with its charges, coins / bombs / keys and pill or card are
                      shown on the room's right side. It stays like that the whole
                      run, also paused and on the death screen; a boss's "VS" intro,
                      the cutscenes between floors and the endings are shown in the
                      room's space, black on their sides: the zoom never changes. With Hyper Zoom, M (L3 on a controller, a four-finger tap
                      on a touch screen) shows or hides Minimap+: the floor's map,
                      larger and see-through, in the middle of the room (option
                      minimap = 0: no map at all). It only changes what is drawn: runs
                      play the same.
  PillLog (pilllog)   pills you have already taken this run are known by sight: their
                      effect is written over every pill of that colour in the room or
                      for sale (green good, red bad), the banner says the effect when
                      you pick one up instead of "Pills here!", and the pause screen
                      lists the six pill colours of the run with what each does ("???"
                      until taken). The names are the ones the game itself shows next
                      to a pill you hold. Options: labels, banner, pause_list (1/0).
  Itemnomicon        walk up to an item, a trinket or a card you can pick up or buy
  (itemnomicon)      and a card over it says what it is: its name (in the colour of its
                      quality, as Rebirth rates the same items: grey 0, white 1, blue
                      2, violet 3, gold 4), passive or active item and its quality, the
                      stats it changes (green up, red down) and what it does. The stat changes are the
                      game's own, measured in each version (for Isaac with nothing
                      else: some items stack differently). Options: range = 0.5-4
                      tiles (1: next to it), opacity = 30-100, collection = 1/0 (in
                      the collection, a note under the picture of the item you
                      point at says what it does). Both only read the game: runs
                      play the same with them on.
  BaseTime (basetime) speedrun timers, left of the map (with Hyper Zoom, at the room's
                      bottom left): the game time (mm:ss, while you can move: it stops
                      while paused, in cutscenes and while loading) and below it the
                      total time (mm:ss:mmm, everything since the run started). The
                      main menu shows, on a note of its own, your best game time - the
                      fastest run to your furthest ending: Mom, then Mom's Heart, then
                      Isaac or Satan, then The Chest - and below it your last run's
                      total time, with "win" (it reached an ending) or "died". Kept in
                      saves/basetime.txt. It only reads the game.
  The Gone (thegone)  a new character, like Rebirth's The Lost: on the character select
                      screen, one more place after the last character, with his own
                      card like the others' (name, stats, starting item). A pale Isaac
                      (3.5 damage, Isaac's speed)
                      who starts with Spirit of the Night (the original game, which
                      doesn't have it: Transcendence and the Ouija Board) and has no
                      hearts: he can't pick up hearts, gain heart containers or extra
                      lives, and one hit kills him. In a devil room he can take one
                      deal for free; then the other deals disappear. "Random" can
                      pick him too. He is locked at first: clear three floors in a
                      row without getting hit or picking up a heart. With him, Mom's
                      Heart unlocks the card Negative Isaac (a playing card with the
                      red back: 15-second shield), Mom's
                      Heart with no passive item but his own unlocks Nothing (treasure
                      rooms: some enemies just aren't there; actives, trinkets, cards,
                      pills and bombs are fine), Isaac unlocks The Void Shard
                      (devil rooms: enemy shots may go through you) and Satan
                      unlocks Black Mirror (treasure rooms: the room in negative,
                      half the enemies turned round - what came for you keeps away
                      and the other way round - and the others going for each
                      other). Kept in saves/thegone_<game>.txt. Option buffed = 1:
                      x1.2 damage (items' changes too), Negative Isaac to start with
                      and as one card in five (once unlocked), and a random trinket
                      for each boss beaten (original game: a card).
  Bumba (bumba)       a new character, a bum who shoots coins (Wrath of the Lamb and
                      Eternal Edition: the original game has no Bum Friend, dimes or
                      ???). One more place on the character select screen (after The
                      Gone's), with his own card. A round head with a pink bow on a
                      small body, his head turning where he shoots: Isaac's stats with slower tears, more damage, a
                      lower shot speed, less range and a little more speed; no D6;
                      one red heart and two soul hearts (no black hearts in the Flash
                      games); 5 coins, no bombs, no keys. No beggars in his runs.
                      He shoots coins: they start slowly and speed up, wobbling.
                      Each coin is a penny (most often), a nickel or a dime (the
                      rarest), among those he can pay for, paid with its value:
                      penny x2.2 damage and a quicker next shot, nickel x3.6, dime
                      x5 and a slower next shot. Every tear of a shot (Inner Eye's
                      three, Mom's Eye's...) is a coin paid on its own; once he
                      can't pay, the rest are dry tears. Each coin drops a coin
                      again, once: where it lands if it misses, near the enemy it
                      hurts, or where the enemy died if it kills (there maybe a
                      better coin), always where he can reach it (out of enemies'
                      touch). Those coins go after 10 s (blinking from 5 s), or
                      when he leaves the room. A floor's first room: a dime (under
                      20 coins), a nickel (20 to 40) or half the time a penny
                      (more); it stays. Its boss room: three nickels (under 25
                      coins), one (25 to 50) or a penny (1 in 8 a dime; more); those
                      go after a while. While coins are shot (him, or Penny Shot)
                      treasure rooms' items cost 25 cents and the shop's prices are
                      x5. Out of coins: dry tears (the spectral tears' look), less
                      damage, much less range, a little more shot speed. A charged
                      shot (Brimstone, Chocolate Milk) fully charged: his sad face.
                      Dying, he digs himself into the floor. His own pictures in the
                      boss intro ("Bumba VS ...") and the floor transition (The Gone
                      too).
                      Mom's Contact freezes half as often with his coins.
                      Tear items work on the coins; what replaces the tears
                      (Brimstone, Technology, Dr. Fetus, Mom's Knife) replaces them.
                      Locked at first: hold 99 coins at once in any run. With him,
                      Mom makes him start with Mom's Contact, Isaac unlocks Bumba
                      Friend (a small Bumba with a pink bow that shoots coins with
                      you; you pay one of his shots in two), Satan unlocks Piggy Bomb
                      (active, 6 charges: a piggy bank bomb charges at the nearest
                      enemy and explodes like a Mr. Mega bomb, 1 to 6 coins) and ???
                      unlocks Penny Shot (+10 coins and coin shots for anyone; Bumba:
                      +25 coins and up to two soul hearts). Piggy Bomb and Bumba
                      Friend join the treasure rooms, Penny Shot the devil rooms
                      (one heart) and secret rooms; all three the collection. Kept in
                      saves/bumba_<game>.txt.
  RainbowVision       colours for colour-blind players: the whole picture is
  (rainbowvision)     recoloured so colours you can't tell apart look different
                      (hearts, pills, enemies). Option type = deuteranopia (green-
                      blind, the most common), protanopia (red-blind) or tritanopia
                      (blue-blind); strength = 0-100. Only the colours on screen change.

  Good Saac           fixes bugs of the Flash games (checked one by one against each
  (goodsaac)          game's code; each fix has its own option, all on):
                      - subtitles, names (original, WotL): the line under 14 items'
                        names (Sacred Heart said "Tears Up"...), "Magdalena" and
                        "XXX" in mini-boss banners.
                      - heart_name: <3 had no name in the collection.
                      - last_will: the death diary's empty picture (Razor Blade,
                        "killed by nothing").
                      - eternal_heart (original, WotL): an Eternal Heart now saves
                        ??? (or anyone with no heart containers).
                      - shop_pills (WotL, Eternal): pills for sale changed colour
                        when bought.
                      - challenge_pause: pausing in a challenge room brought all
                        the waves at once.
                      - challenge_music: its music went on after leaving the room.
                      - mom_red: a teleport during Mom's death left the screen red.
                      - foot_shadow: Mom's or Satan's foot hurt you after they died.
                      - mom_voice (original, WotL): Mom's Heart repeating "Isaac!".
                      - gamekid_head: The Gamekid left the head flipped.
                      - daddy_stomps (WotL, Eternal): Daddy Longlegs stomped only
                        once on bosses that don't move (Gurdy, Isaac).
                      - unlocks: the Headless Horseman also unlocked Little Chad;
                        (WotL, Eternal) The Chest gave ??? Eve's trinket and Eve
                        ???'s.
                      - xl_depths (WotL, Eternal): XL Depths' first boss was
                        treated as Mom (no item; Large Marge won there).
                      - forget_me_now (WotL, Eternal): in the Cathedral it made a
                        Sheol.
                      - secrets_keys (original, WotL): the secrets screen moved
                        two secrets per arrow key.
                      - select_click (WotL): no sound when changing character
                        with keys.
                      - start_spot: a new run started in the doorway you last came
                        in by in the run before.
                      - mom_deals: after Mom (Depths 2), the devil / angel room
                        door stayed hidden behind her parts. It now shows.
                      - breakfast: with every item already owned (The D6 / Dice,
                        Habit, Scapular...), the game froze looking for one. It
                        gives Breakfast instead, as Rebirth does.
                      - familiar_shots: with Robo-Baby, the familiars after it
                        (Harlequin Baby, Sister Maggy...) shot from the wrong
                        side, far too fast or not at all: its laser left the
                        wrong aim for them.
                      - familiars (an improvement, as in Rebirth): no limit to the
                        babies that follow you; every baby item has its baby (the
                        game has three at most, two in the original).
                      - teleport (an option off by default, as Rebirth's map):
                        Teleport to Room. In a room with no enemies left (its
                        doors open), click or tap a room of the map you already
                        visited on this floor: you teleport there, coming in by
                        the door you last went through. With WideSaac's Hyper
                        Zoom, on Minimap+ (M / L3 / four fingers) too.
                      - discord (on): Discord Rich Presence (Windows, Linux,
                        macOS, with Discord running): your Discord friends see
                        what you play - in the menus, playing a character on a
                        floor, in a challenge - in English, as playing "Isaac
                        Recomp" (nothing to set up), with the time since the
                        game was opened.
                      - quick_reset (on): Quick Reset. Hold E + R (keyboard),
                        ZL + ZR (controller) or the pause button: the screen goes
                        black over 2.5 s and a new run starts, as Retry after
                        dying (a seed set with Flash Seed stays; random runs and
                        challenges get another). Let go before: nothing happens.

  Continuum           leave a run and carry on with it later, as Rebirth's
  (continuum)         "Continue". On the pause screen, "Exit to main menu" asks
                      "Are you sure you want me to die?": "Yes" ends the run as
                      always; "No", in a room with no enemies left, saves the run
                      and goes to the main menu, and the next Start there takes you
                      back into it (that room, everything you had). You appear in
                      front of the door you last came in by (in the middle of the
                      room in a floor's first room, before you have been anywhere
                      else); if something is there now, on the free spot nearest. In a room with enemies, "No" does what it
                      always did. A click anywhere else, Escape or the controller's
                      B / circle go back to the pause screen. The run is kept in
                      saves/continuum_<game>.txt until you carry on with it. The
                      Gone's run and BaseTime's clocks carry on too.

  Challenge Lab       up to 8 challenges of your own (Wrath of the Lamb, Eternal
  (challengelab)      Edition). In the challenge list ("To Do List"), the arrow next
                      to Back turns to the Challenge Lab page; the same arrow there
                      goes back. Make them with
                      tools/atlas.html#challenges, which saves
                      mods/customchallenges.txt: for each one its name, where it
                      ends (Mom, Mom's Heart, Isaac, Satan, The Chest), the
                      character (The Gone and Bumba too: a challenge with their
                      character or items turns their mod on for its run, even when
                      it is off; Bumba is not in the original game), the starting
                      items (theirs too) and
                      trinket - the character starts with those only -, the rules
                      the game's own challenges use (darkness, the labyrinth or the
                      Lost on every floor, fewer or no treasure rooms, -2 luck,
                      Eternal Edition's hard mode), the
                      Curse of the Blind (your tears don't come out; familiars still
                      shoot where you aim) and, as an advanced option, other base
                      stats (speed, tears, damage, range, shot speed, luck, heart
                      containers, soul hearts, coins, bombs, keys). All of them can be played from the start. Their runs
                      are runs apart: nothing in them unlocks anything or counts in
                      your statistics, endings, secrets or collection, and the item
                      pools have every item, as if all were unlocked (the save is
                      put back as it was when the run ends). Finished ones are
                      crossed out (complete = 1 in customchallenges.txt). Eight
                      challenges come with it (from fun to very hard): they are
                      written into the mods folder when it has no list yet. With a
                      controller, left / right on the challenge list go down to
                      Back or to the arrow.
  Marksman (marksman) completion marks, as in Rebirth: on the character select, one
                      more note (in Eternal Edition between the hard mode note and
                      Select!) with a mark for each ending - Mom (a footprint), Mom's
                      Heart (a heart), Isaac (a cross), Satan (an upside-down
                      cross), ??? (a question mark); the original game has Mom and
                      Mom's Heart only; a mark only appears once that boss has been
                      met in some run, to spoil nothing - for the character shown: faint until he or
                      she has reached it, written in once reached, red when reached
                      in Eternal Edition's hard mode. The Gone has his own. An ending
                      counts when its last boss is beaten or the game shows it, in
                      normal runs (not in challenges, Challenge Lab or with
                      GenesisConsole on), from the time the mod is on (the game's
                      save doesn't keep them by character). During a challenge, the
                      goal's mark is shown small in the HUD band, top left (with Hyper
                      Zoom, in the top left corner). Options: note, challenge_goal (1 /
                      0). Kept in saves/marksman_<game>.txt. It only reads the game.
  LAQ                 the music from your own copy of the soundtrack (Danny
  (laq)               Baranowsky's The Binding of Isaac) instead of the games' mono
                      MP3: put the album's files in mods/LAQ (FLAC, WAV, Ogg Vorbis or
                      MP3 - the Bandcamp / itch.io FLAC download, or Steam's soundtrack
                      files; any names) and it plays from them, in stereo and at their
                      full quality. The first time (and when the files change) each
                      piece of the game's music is found in your files by its sound, in
                      the background (about a minute; the game's own music meanwhile);
                      mods/LAQ/found_<game>.txt says what was found where. The games'
                      loops, timing and music volume stay; what isn't in your files
                      stays the game's own. No music comes with IsaacRecomp. Not PSP.
  Flash Seed          seeds, as in Rebirth: every run has one (eight letters and
  (flashseed)         digits), on a note of the pause screen. On the character select
                      a new note above "Who am I?" says how to choose one: the
                      controller's left face button (square / X / Y) when one is
                      connected, TAP on a touch screen, else E (or a click). Type it
                      (PC), use the console's keyboard (Switch: Y opens it again, X
                      clears), or the arrows above and below each character (touch,
                      controllers: down A..Z then 0..9, up the other way); OK / Enter
                      / A, Back / Esc / B. A chosen seed is written in red; the runs
                      started from that character select play it (Retry and R held
                      too) until you go back to the menu. The seed makes the floors,
                      what each room holds and the starting items; inside a room the
                      game's chance plays as always, and later floors match while
                      the run goes the same way (the game also looks at things like
                      your health when it makes a floor). A chosen seed's run is a
                      run apart: no unlocks, secrets, statistics, marks or records,
                      the save is as it was, Continuum doesn't save it. No seeds in
                      challenges (the game's and Challenge Lab's). No options.

THE isaac.ini FILE
------------------
Created automatically next to the executable the first time you run it.
  fullscreen = 1      fullscreen (borderless)
  vsync = 1           vertical sync
  width/height        window size in windowed mode
  volume = 100        master volume (0-100)
  audio_driver =      the audio back end. Android: aaudio or opensles (empty: AAudio,
                      and OpenSL ES takes over by itself if AAudio can't keep up with
                      the output - some Bluetooth headphones: no sound, the game slow).
                      Windows: wasapi, directsound or winmm; Linux: pipewire,
                      pulseaudio or alsa (empty: the first one that opens an output).
                      No sound? log.txt (next to the program on Windows) says why.
  smooth = 1          interpolation at the refresh rate (0 = original 30 fps)
  filters = 1         blur effects in cutscenes
  cache_mb = 768      maximum video memory for rasterized textures
  gpu_sync = 1        waits for each refresh before preparing the next frame
                      (steadier pacing; set it to 0 if things feel worse)
  low_latency = 1     keeps reading keyboard/controller input while waiting for the
                      refresh, so a press reaches the game up to ~8 ms sooner (0 = off)
  interp_lead = 0     experimental, 0 to 0.5: draws that fraction of a tick ahead
                      (less visual delay, but movement can overshoot slightly when you
                      stop or turn). The game logic is never affected.
  gc_after_tick = 1   frees memory after each game tick has been sent to the screen, so
                      it doesn't delay the image (0 = inside the tick, as in 1.3)
  max_margin = 0      how far behind the game the image may be shown, in ms. It follows
                      how long the game's ticks take (smooth motion); a cap keeps the
                      delay constant, late ticks being extrapolated. 0 = automatic
                      (4-30 ms); 6 on Switch
  game = wotl         last version played (og, wotl or eternal; the old key
                      "juego" is still accepted)
  performance = 0     1 = performance diagnostics always on (same as F3, see below)
  touch_controls = 1  (Android, Switch) 0 turns off the touch joysticks, HUD taps and the
                      pause button (touch then only works in menus)
  render_height = 0   rendering resolution: on PC, 0 = the window's; lower (e.g. 540 on
                      a 720p screen) draws at that height and scales up, for slow
                      computers. On Android 0 = automatic (see ANDROID)
  joystick_acceleration = 1
                      analog movement: with a stick (touch, controller, Switch) the
                      speed depends on how far you push it, from 40% just past the
                      dead zone to full speed at 3/4 of the way (never faster than the
                      original). 0 = always full speed, as in the original game
  mods =              the mods that are on, used only until mods/mods.txt exists (see MODS)

IF YOU NOTICE STUTTERING OR SLOWDOWNS: F3
-----------------------------------------
Press F3 during play. The following appear in the top-left corner, updated every second:
  FPS (HZ)              frames per second and monitor refresh rate
  MAX FRAME             the slowest frame of the last second
  HITCHES               frames that took longer than 1.5 refreshes
  HELD                  frames where the logic hadn't finished its tick yet
  LOGIC / MARGIN        logic time per tick (30 per second) and the margin the renderer
                        leaves it to finish (adjusts itself)
  TICK WAIT             how long a finished tick waits for the next image to start (the
                        lower and steadier, the sooner your input shows: a few ms)
  RENDER                CPU time spent preparing the frame
  GPU/VSYNC WAIT        time spent waiting for the graphics card / the refresh
                        (with vsync it's normal for this to be high: it's idle time)
  RASTER / UPLOAD       new graphics rasterized and MB sent to the GPU
  NEW TEX / GC          textures created (should be 0 while playing) and garbage collector
While F3 is on, "performance.txt" is also written to the save folder (one line per second
and one line per stutter, with its breakdown). If something runs slowly, play the
problem room for a while with F3 on and send that file: it shows exactly which part is
taking the time.

ANDROID
-------
Needs a 64-bit ARM phone or tablet (practically all of them since 2017) with Android 7.0
or newer and OpenGL ES 3.0.
1. Install IsaacRecomp.apk (allow "install unknown apps" for your browser or file
   manager when Android asks).
2. Create a folder called IsaacRecomp at the root of the internal storage (next to
   Download, DCIM...) and copy Isaac.exe from the game's Steam folder into it. Several
   versions work as on PC (different names, a menu to choose).
3. Open Isaac Recomp. The first time it asks for "All files access" (Android 11 and
   newer) or for access to your files: the game, isaac.ini, the saves and log.txt all
   live in that folder.
Little internal storage? The folder can be on an SD card or USB drive instead: an
IsaacRecomp folder at the root of the card (e.g. /storage/1234-5678/IsaacRecomp) is
used when there is one (Android 11 and newer: "All files access" covers the card). Or
put the full path of any folder on the first line of IsaacRecomp/datadir.txt in the
internal storage (e.g. /storage/1234-5678/Games/Isaac): that folder is used. Android 10
and older only let apps write on a card in their own folder there:
/storage/<card>/Android/data/io.github.isaacrecomp/files (write that in datadir.txt).
log.txt, in the folder used, says which one it is.
Touch controls: put a finger on the left half of the screen to move and on the right
half to shoot; a joystick appears where the finger lands, stays there while you slide
it, and disappears when you lift it (how far you push the left one sets your speed, see
joystick_acceleration). Tap the bomb counter to drop a bomb, the "SPACE"
box to use the active item and the pill/card (top right, when you have one) to use it.
The pause button sits right of "-LIFE-"; the back button/gesture also pauses (and goes
back in menus). In menus, tap the options; on screens without options (cutscenes,
title cards) a tap continues. While the game is still loading its graphics (the first
seconds, during the opening cutscene) touches are ignored; touching shows the progress.
Bluetooth or USB controllers work as on PC (see CONTROLS); the joysticks only appear
when you touch the screen.
Performance diagnostics: set performance = 1 in IsaacRecomp/isaac.ini; the overlay
appears and IsaacRecomp/saves/performance.txt is written.
The game runs at 960x720 (like on Switch), scaled to the screen with black bars. To keep
60 fps it renders at 720 lines and, if the device still can't keep up during play, goes
down to 600, 540 or 480 by itself (remembered in isaac.ini as auto_height). To choose
yourself, set render_height in isaac.ini (e.g. 1080 for the sharpest image, 480 for the
fastest); 0 = automatic.

SAVE DATA
---------
The game is saved when you quit (and whenever the game asks for it) in:
  Windows / Linux: the "saves" folder next to the program (next to "tools")
  Android: IsaacRecomp/saves/ in the internal storage or SD card (up to 1.3.1: IsaacRecomp/, copied
           over the first time 1.4.0 starts)
  Switch:  sd:/switch/isaac/saves/ (next to "tools"; up to 1.3.1: sd:/switch/isaac/, copied
           over the first time 1.4.0 starts)
with one file per version: isaac_og_save.sol (original), isaac_save.sol (Wrath of the
Lamb) and isaac_eternal_save.sol (Eternal Edition).
Up to version 1.3.0 the PC versions saved in %APPDATA%\IsaacRecomp\WrathOfTheLamb\
(Windows) or ~/.local/share/IsaacRecomp/WrathOfTheLamb/ (Linux): the first time 1.3.1
starts, the saves found there are copied to the "saves" folder (the old ones are kept).
The same folder also holds preload.txt / preload_og.txt / preload_eternal.txt
(graphics learned on this machine), screenshots and performance.txt.
Saves from the Flash game can be converted with tools/atlas.html#saves (see above).

CHANGES IN v1.9.0
-----------------
- The Atlas is inside the game too. The game list is always shown when the game starts
  (also with only one game), with ATLAS under the games: open it from there. It is the
  same Atlas as tools/atlas.html - the same room, sheets, tiles, presets and help - but
  the game reads and writes its files itself: Mods starts from your own mods/mods.txt and
  "Save" writes it at once (a choice of game afterwards uses it; a note at the bottom says
  which file was saved and where). Mouse,
  keyboard, touch and controllers: a red outline shows what is chosen (D-pad or stick to
  move, A / cross to press, B / circle to go back, L / R for the tabs); a text field opens
  the system's keyboard. Every section is there: Mods, Challenge Lab (mods/
  customchallenges.txt), Basementory (saves/basementory.txt), GenesisConsole (with the
  practice console) and the save editor, which lists the saves in the saves folder (and
  asks which one when there are several) and writes them back there (the one it replaces
  is kept as .bak; "Save for Flash" writes saves/so.sol). Only what changed on the screen
  is drawn again, on several cores, so it runs smoothly on Switch too.
  The save editor shows The Gone's and Bumba's unlocks and items too, with their mods on
  or off (they are kept in saves/thegone_<game>.txt and saves/bumba_<game>.txt, which it
  saves with the save; on the web page drop them with the save). With a controller, up /
  down go to the nearest row and left / right stay in the row; a mod's switch on its tile
  is for the mouse and touch (the controller switches it in the mod's sheet), and the
  outline waits for a sheet or drawer to finish moving.
- Secrets page (the three games): with a controller, left / right go straight to the
  previous / next secret (before, the arrows had to be chosen and pressed).
- A mod character's progress is kept while his mod is off; his character, items and
  secrets only show with it on - except in a Challenge Lab challenge made with his
  character or items, which turns his mod on for that run.
- The mods take a little less processor time (they ask for the same names every tick).
- Atlas (tools/atlas.html): the project's web tools in one page, a room to walk around
  like the game's - Mods, Challenge Lab, Basementory (runs), GenesisConsole (with a
  practice console) and the save converter, each with its own address (atlas.html#mods,
  #challenges, #runs, #genesis, #saves). Drop a file anywhere on it and it opens where it
  belongs. Offline, nothing is uploaded. The five old pages are in tools/old/, as they
  were, no longer maintained.
  Saves from before 1.4.0 are now moved into the saves folder once (the old file is left as
  <name>.moved): before, a new copy of the program or a deleted save got the old save back.
  Mods has presets that set every mod at once, as a starting point: The Void (all off),
  Basement Recommendation, Extended Description, Speed and Run. The save converter is now
  a save editor too: drop any save (IsaacRecomp's or the Flash game's, any of the three
  games) and change its characters, secrets, items, bosses, stats and settings before
  saving it for either.
- Flash Seed: the Daily Run (option "daily", on). A second note on the character select,
  "Y TO DAILY RUN" (the controller's top face button: triangle / Y / X; TAP on a touch
  screen), starts the day's run at once. It is made from the date alone, the same for
  everyone that day: a character (any of them, locked or not; The Gone or Bumba only with
  their mod on), where it ends (Mom ... The Chest) and a theme in Challenge Lab's way
  (Glass Cannon, Machine Gun, Sniper, Speed Demon, Tank, Bomber, Big Spender, Lights Out,
  Labyrinth, Lost, Blind Faith, Empty Pockets, Angel Wings, Hard Mode, Lucky Streak, Wild
  Card, Bad Luck, and a twist), with the seed of its floors. A run apart: no unlocks, and
  every item can turn up whatever the save has unlocked. The three games make it as alike
  as they can (the original game has no Eve, Samson, trinkets, curses or later endings).
- The note is pastel green while today's run is still to be played; once played, grey, with
  a small note above it counting down (hh:mm:ss) to midnight, when the next one is there.
- Only the day's first run counts. The main menu's Stats sheet: a note with Daily Wins (its
  ending reached), Actual Streak and Max Streak (days won in a row; dying in it or leaving it
  ends the streak, days without a run and a run saved with Continuum don't). The day's
  other runs are practice. Kept in saves/daily_<game>.txt.
- Every run apart (Daily Run, Challenge Lab) has its own collection, which the item pools
  read: the same items for everyone, whatever each player has found before.
- New mod: Basementory. A history of your runs (saves/basementory.txt): when, game,
  character, win / death / quit and where, game time, items, trinket, coins, seed, and
  what was special (a challenge, Challenge Lab, the Daily Run, a chosen seed, hard mode,
  GenesisConsole, continued). tools/atlas.html#runs shows it (summary, filters, search)
  and can clear it. Option max_runs: how many runs are kept (a number: the newest that
  many, the oldest going when a new one comes; -1, the default: every run).
- RainbowVision: options for photosensitive players. dim_flashes (0-100 %) softens the
  games' flashes (enemies flashing red when hit, Mom's red pulse, white bursts, the
  Unicorn / Gamekid colour strobing); steady_blink shows the player steady and half
  see-through after a hit instead of blinking. type = none uses them alone. (The Flash
  games have no screen shake.)
- Rebind Controls: the controller's page shows its buttons as pictures, as the connected
  controller marks them (Xbox, PlayStation, Nintendo), the d-pad and the sticks too.
- Challenge Lab: Bumba can be a challenge's character.

CHANGES IN v1.8.1
-----------------
- New mod: LAQ (Lossless Audio Quality). The music from your own copy of the soundtrack
  (Danny Baranowsky's The Binding of Isaac: FLAC, WAV, Ogg or MP3, any file names) in
  mods/LAQ: in stereo and at its full quality instead of the games' mono MP3. Each piece of
  the game's music is found in your files by its sound, once, in the background; the
  games' loops, timing and volume stay. mods/LAQ/found_<game>.txt says what was found.
- Fullscreen can be rebound (REBIND CONTROLS > FULLSCREEN): any key, or a controller button
  (none by default; it can be left empty). The Options note names your key.
- Android (#54): a finger put down during a floor transition or a boss intro and held into
  play left Isaac shooting towards that spot in every room (and a charged shot never let
  go) until a pause. The game's mouse shooting stayed on; it is cleared when no button is
  held (this could happen with a mouse on PC too).
- Windows: the program's messages go to log.txt next to it (there is no console), so a
  problem (no sound...) can be looked into. No sound: when the first audio back end (WASAPI)
  can't open an output, DirectSound and then waveOut are tried (Linux: the others too);
  isaac.ini audio_driver can choose one (wasapi, directsound, winmm...).

CHANGES IN VERSION 18 (v1.8.0 public release numbering)
--------------------------------------------------------
- New mod: Bumba (Wrath of the Lamb and Eternal Edition), a new character to unlock (hold
  99 coins at once): a bum who shoots coins - heavy, slower shots that speed up as they
  fly; one in two costs a coin (1 in 20 a nickel, 1 in 100 a dime), and the shop costs
  five times as much; out of coins, dry tears; half of the coins' kills drop a coin. He starts with one red heart, two soul hearts and 25 coins, and no beggars
  appear in his runs. Beating Mom with him makes him start with Mom's Contact; Isaac,
  Satan and ??? unlock three new items, each with its own card: Bumba Friend (a small
  Bumba with a pink bow who shoots free coins), Piggy Bomb (active: a piggy bank bomb
  that charges at the nearest enemy and explodes into coins) and Penny Shot (coins and
  coin shots for anyone). With The Gone's mod on too, both are on the character select.
- GenesisConsole (mod 1.1): hearts, soul hearts, coins, bombs and keys up to 999 (the
  console keeps what the game would bring back to 12 / 99; the HUD shows it), wider stat
  ranges (tears up to 30, damage up to 999...), short forms for every command (dmg, tear,
  coin, bomb, key, ss, spd...), "spawn 3 pennies", items past 99 spawned on a pedestal, and
  a new command, "mod": turn the other mods on or off and change their options for the
  session. "stage" in the original game: the floor's name was the last one's.
- Itemnomicon (mod 1.5): a new option, collection (on by default): in the collection, the
  item you point at gets a note under its picture saying what it does.
- Collection: the mods' items (The Gone's, Bumba's) are grey drawings on the page, as the
  game's own, and in colour in the large picture when pointed at.
- The Gone and Bumba: a Retry gave their starting items with the pickup pose and jingle;
  they are given quietly now, as the game's own. Bumba: the D6 could show in the pause
  screen's item list after a Retry. Negative Isaac's shield could turn on in the first
  room of the next run (with any character) when a run ended holding the card.
- Bumba: balanced (less damage, half of the shots paid, half of the kills paying, Mom's
  Contact half as often), larger and standing on his shadow, the pink bow on him too (and
  on his portrait, in its grey), no mound when he dies, Bumba Friend drawn behind the player
  when above him; his portrait's lines and both mod characters' LOCKED as the others'.
- Bumba, last touches: his own look (a round head with a thick outline, a tilted pink bow,
  a smile, a small body), his head turning where he shoots and his body where he walks, as
  the game's characters; Bumba Friend has the same look. His feet on his shadow, as the
  others. Coins hit 30% harder (Penny Shot too). His portrait's bow drawn with the
  portrait's own lines. Piggy Bomb's new picture. In the collection, The Gone's and
  Bumba's items no longer turn red when pointed at, and the mouse shows the hand.
- Bumba's coins, last version: each shot a penny, a nickel or a dime at random, paid in
  full (x2.2 / x3.6 / x5 damage; a penny quicker, a dime slower); every shot drops its coin
  again, once (near what it hit, or where it landed), and those coins go after 12 s
  (blinking from 8 s) or when you leave the room; a dime in each floor's first room (once: Continuum
  doesn't give it again), two or three nickels in its boss room; treasure rooms' items cost
  25 cents. Every coin shot drops one coin: where it landed, near the enemy it hurt, or
  where the enemy it killed died (that one maybe better). He starts with 5 coins. Bumba Friend shoots a little faster and harder, the
  same kinds of coins, paid by you one time in two. In the pools once unlocked: Penny Shot
  in devil rooms (one heart, three soul hearts for ???) and secret rooms; Piggy Bomb and
  Bumba Friend in treasure rooms.
- Closing 1.8.0: The Gone and Bumba have their own pictures (the mod author's art) in the
  boss intro ("The Gone VS Monstro": lying in the puddle, and the name) and in the floor
  transition (lying, dreaming). Coin shots: every tear of a shot is a coin paid on its
  own (Inner Eye, 20/20, Mom's Eye...), dry tears once there is nothing to pay with;
  pennies most often, dimes the rarest (70 / 22 / 8 among those he can pay for); dropped
  coins go after 10 s (blinking from 5 s) and always lie where he can reach them (out of
  the enemies' touch: Gurdy's coins fell inside him). Bumba starts with 5 coins; fully
  charged Brimstone / Chocolate Milk shows his sad face. Floor coins by his coins: first
  room a dime (under 20), a nickel (20-40) or a penny half the time (more); boss room three
  nickels (under 25), one (25-50) or a penny, 1 in 8 a dime (more). Character select: The
  Gone's and Bumba's own drawings on the ring (and locked ones), their names and items on
  their cards (Bumba's shows Penny Shot); the stats are still the game's icons and tallies.
- Good Saac (mod 1.6): Quick Reset (quick_reset = 1): hold E + R, ZL + ZR or the pause
  button: the screen goes black over 2.5 s and a new run starts, as Retry after dying
  (let go before: nothing happens). Teleport to Room on touch screens: a tap on the map
  could leave Isaac shooting on his own (the game saw the press but not the release); a
  press on the map is now the map's until it is let go.
- Good Saac (mod 1.7): Discord Rich Presence (discord = 1, as "Isaac Recomp"): what you
  play, shown to your Discord friends in English.
- GenesisConsole: "charge always" keeps the active item charged; "charge normal" stops it.
- Bumba with Technology or Brimstone: the laser / the beam was invisible (hidden with Isaac's
  head under Bumba's drawing). They show now; coins keep their metal under any tear tint.
- Good Saac (mod 1.5): a new option, Teleport to Room (teleport = 1, off by default): in a
  room with no enemies left, a click or tap on a room of the map already visited on this
  floor teleports there; you come in by the door you last went through. WideSaac's
  Minimap+ can be clicked / tapped too. All three games.
- The Gone: in a devil room, an active item taken while he held another one didn't count
  as his one deal: the room's other deals stayed (and could be taken too). They go now.
- Android, Bluetooth headphones: no sound and the game very slow with some of them
  (issue #55). The low-latency settings are only used when the output has them, a failing
  output stream is no longer re-opened as fast as the audio thread can go, and if AAudio
  still can't keep up, OpenSL ES takes over by itself (isaac.ini audio_driver chooses).
- Flash Seed: the same seed gave two different floors, every other time, after going
  back to the menu ("Yes" to "Are you sure you want me to die?") and starting again. Fixed.
- Good Saac, Teleport to Room, touch screens: the map is a button for the whole time it
  is shown in play (not only while you can teleport): a finger there no longer moves you
  or drops a bomb.
- Character select (Eternal Edition), controller: turning hard mode on or off keeps the
  selection on the hard mode note instead of going back to Select!.
- The Gone (mod 1.6), Buffed: one card in five that turns up anywhere is Negative Isaac
  (once unlocked). The x1.2 damage was already on all of it (what items add or take away
  too): checked, e.g. 3.5 -> 4.2.
- New mod: Flash Seed (all three games, no options). Every run has a seed, shown on a
  note of the pause screen (red when it was chosen). On the character select, a new note
  above "Who am I?" ("<button> TO SEED", "TAP TO SEED" or "E TO SEED", by what you play
  with) opens a note to write one on: typed on PC, the console's keyboard on Switch,
  arrows above and below each character on touch screens and controllers. Runs with a
  chosen seed (Retry too) make the same floors, rooms and starting items, and are runs
  apart: nothing they do is kept. Not in challenges. Continuum keeps a saved run's seed.

CHANGES IN VERSION 17 (v1.7.0 public release numbering)
--------------------------------------------------------
Mostly fixes, and one new option for The Gone.
- The Gone (mod 1.5): a new option, Buffed (off by default; tools/mod_manager.html or
  "buffed = 1" in mods.txt): 20% more damage, he starts holding Negative Isaac once it
  is unlocked, and each boss he beats leaves a random trinket in its room (in the
  original game, which has no trinkets, a random card). Not in Challenge Lab runs.
- The Gone: to unlock Nothing (beat Mom's Heart with him) he may now use active items,
  trinkets, cards, pills and bombs; only a passive item picked up rules it out for that
  run. In the three games.
- Windowed: a thin black line in Wrath of the Lamb's and Eternal Edition's HUD (left,
  under the band) at some window sizes. Two empty bars of the HUD, a tenth of a pixel
  wide, were drawn a whole pixel wide whenever they happened to fall on a pixel. Shapes
  that thin are no longer drawn (Flash's own anti-aliasing leaves next to nothing of
  them). (issue #47)
- StatOn: the devil / angel room chance (show_deals = 0) and, in the original game, the
  luck line came back after the HUD was made again (a boss room, a new floor) and stayed.
  (issue #49)
- Challenge Lab, Curse of the Blind: Bob's Rotten Head disappeared when thrown (it is
  made like a tear); it is thrown and blows up again. (issue #42)
- Android: the data folder can be on an SD card or USB drive: an IsaacRecomp folder at
  the root of the card is used when there is one, or any folder written on the first
  line of IsaacRecomp/datadir.txt in the internal storage (see ANDROID). (issue #46)
- Input delay: the game's 30 ticks a second are kept in step with the screen so that
  each one is shown as soon as it is ready. One slow tick - entering a new
  room - used to throw that off for minutes: until it settled, what you pressed reached
  the screen up to one image later (8 ms on average at 60 Hz), a delay that came and
  went. It now settles within three seconds. On every platform; the Switch, where rooms
  take longest to build, is where it should show most. F3 (Switch: L3 + R3) shows it as
  TICK WAIT.
- Saves: a save file that was cut short (the power went out or the disk filled up while
  it was written) used to close the program on start, or was loaded half - and then
  written back like that, losing the rest for good. Such a file is now never used and
  never written over: it is kept next to the save as "<save>.sol.corrupt", and the game
  carries on from the last whole copy it finds ("<save>.sol.tmp") or, with none, from
  an empty save.
- Switch: if the console lost power at the exact moment the game saved, the save could
  be left deleted with the new one unfinished. The finished copy is now found and used
  on the next start.
- Touch controls: with the game's "Lefty Flip" option on, the movement joystick shot and
  the shooting one walked; with "Azerty" on, pushing the joystick left used the card /
  pill instead of walking, and up did nothing. Both joysticks and the HUD buttons now
  always do what they say, whatever those two options are set to (which side moves is
  still "Touch: which side moves" in the controls screen).
- Sound: with no sound device at all (nothing plugged in, or the only one unplugged while
  playing) the game's sounds never ended inside the game: after a while no new sound
  could start and whatever waits for a sound to finish waited forever. The game now runs
  the same with no device, and the sound comes back by itself when one appears.
- Sound: on a PC with no sound system at all (no PulseAudio server, no sound card
  driver), the program used to close on start with an error; it now starts without
  sound.
- The PSP version is no longer kept up (it stays at 1.6.0).
- The area behind the game is now painted with the game's own background colour, as
  Flash does, instead of always white.
- PC: the program no longer keeps using more and more memory while its window is being
  dragged or resized, or while a system dialog is in front of it; the game waits instead.
- Infinity and "not a number" values in a save are now written the same way by the
  Windows, Linux, Android and Switch versions (how they were written depended on how
  each one was built, and a save carried from one to another could read them as a
  different number).
- tools/save_converter.html: converting a save from this version to the Flash game no
  longer stops with an error when the save holds a list inside another list or inside
  an object, and Infinity / "not a number" values are kept as they are.
- A drawing bug that could write outside a picture's memory (BitmapData.fillRect with an
  area wholly outside the bitmap, or with a negative size) is fixed. The three games
  were not seen doing that themselves.

CHANGES IN VERSION 16 (v1.6.0 public release numbering)
--------------------------------------------------------
- New mod: Good Saac (category "Bug fixes"): 22 fixes for known bugs of the Flash games,
  each checked against the code of the three games (see MODS). Off unless turned on, like
  every mod; each fix can be turned off on its own. Among them: the devil / angel room
  door after Mom now shows, with every item already owned the game gives Breakfast
  instead of freezing, a new run no longer starts in the doorway you last came in by
  in the run before, and familiars' shots no longer go off from the other side of the
  room, far too fast or not at all when Robo-Baby is one of them (its laser left the
  wrong aim for the familiars that shoot after it). One improvement too, as in Rebirth:
  no limit to the babies that follow you - every baby item has its baby (the game has
  three at most, two in the original).
- New mod: Continuum (category "Gameplay"): leave a run from the pause screen ("No" in
  "Are you sure you want me to die?", in a room with no enemies) and carry on with it the
  next time you press Start, as Rebirth's "Continue" (see MODS).
- New mod: Challenge Lab (category "Gameplay"): up to 8 challenges of your own, on a
  second page of the challenge list, made with the new tools/challenge_lab_maker.html
  (character, items, trinket, curses - also the Curse of the Blind: no tears -,
  treasure rooms, base stats, Eternal Edition's hard mode), playable from the start and
  played apart from your save (your own hard mode setting is back as it was afterwards).
  Eight challenges of its own come with it, from fun ("Kaboom!", "Babysitter") to very hard
  ("One Way Ticket").
- GenesisConsole: "unlock" now unlocks everything: all the challenges (also 10), the
  endings, the secrets (each once, in order) and the whole collection, The Gone's items
  too (for that session, as before).
- The Gone: The Void Shard now lets the shots it dodges go right through you, and with
  Black Mirror the enemies now move and shoot as their kind does: half of them turned
  round (what came for you keeps away and the other way round), the others going for each
  other - also while you fly over a rock, where they used to stop.
- Continuum: a Challenge Lab run carried on with keeps its character's hearts.
- Continuum: when you carry on with a run you now appear in front of the door you last came
  in by (in the middle of the room in a floor's first room, when no other room has been
  visited yet).
- PC / Linux: render_height in isaac.ini now works there too: the game draws at that
  height and scales the picture up (for slow computers; 0 = as before). Also: OpenGL ES
  computers and handhelds are supported (the program falls back to OpenGL ES 3 / 2 when
  desktop OpenGL is missing), less memory is used on low-memory devices, and the big
  border picture around the room is drawn faster and sharper. These come from HellRok's
  port to the RG CubeXX handheld (github.com/HellRok/IsaacRecomp): thank you!
- Eternal Edition: an item pedestal can no longer be pushed or dragged around the room after
  you take its item (it stays put, as in the Flash game).
- Android: a finger whose lift never reached the touch controls (with the console open,
  or during a multi-finger gesture) no longer leaves Isaac walking or shooting by himself:
  the joysticks follow the fingers the system says are on the screen, every frame, and
  any move / shoot key no finger holds is let go.
- New mod: Marksman (category "HUD"): completion marks for each character, as in Rebirth,
  on a new note of the character select (Mom, Mom's Heart, Isaac, Satan, ???; red in
  Eternal Edition's hard mode; a boss's mark only shows once you have met that boss, so
  nothing is spoiled), and during a challenge the goal's mark in the HUD band, top left
  (see MODS).
- StatOn: tears and range change as soon as the item is picked up (they used to wait for
  the next tear).
- The downloads now come with the "mods" folder (every mod and the Challenge Lab list)
  and an empty "saves" folder, next to the program (Switch: in switch/isaac/).
- Challenge Lab, Curse of the Blind: the player can no longer shoot by himself in any way
  (Inner Eye's side tears, Brimstone, Technology, Mom's Knife and Epic Fetus got through);
  his familiars and active items still work.
- Android: a finger already on the shooting joystick when a run starts (put down while the
  run was loading) shoots at once; before, shooting stayed stuck until a pause.
- Ending 5's music no longer cuts out and starts again half way (a stretch of the
  animation with no sound in it: the music ran on and was pulled back). Issue #38.
- The Gone: the devil deals of a later run's devil room could all stay locked (pushed
  around like shop items) after a deal taken in an earlier run. Issue #39.
- Challenge Lab: the hand cursor now shows over its arrows and its challenges, as over the
  menus' other buttons.
- Mods that change the same function of the game (The Gone and Good Saac) work together.

CHANGES IN VERSION 15 (v1.5.0 public release numbering)
--------------------------------------------------------
- Mods: a "mods" folder next to the program, a mod manager (tools/mod_manager.html) to
  turn them on and off and change their options, and the first eight mods (see MODS), off
  unless turned on:
  - StatOn: your stats on the left of the screen during a run, with their symbols, as in
    Repentance, and the chances of a devil room and an angel room on this floor.
  - GenesisConsole: a console to give items, spawn anything, change your stats, god mode,
    teleport... (tools/genesis_wiki.html explains it all). Nothing is saved while it is on.
  - WideSaac: the whole screen on wide screens, and Hyper Zoom: the room fills the screen
    while you play, with the HUD on its right side and Minimap+ on M / L3 / four fingers.
  - PillLog: the effect of the pills you already know, written over them, in the pickup
    banner and in a list on the pause screen.
  - Itemnomicon: over items, trinkets and cards near you, their quality, stats and
    what they do.
  - BaseTime: speedrun timers (game time and total time), and on the menu your best time
    to your furthest ending and your last run.
  - The Gone: a new character, in the spirit of The Lost: no hearts, one hit and he dies.
  - RainbowVision: colours for colour-blind players (protanopia, deuteranopia, tritanopia).
- Touch screens: GenesisConsole's three-finger tap and Minimap+'s four-finger tap count
  only when the fingers touch the screen together, not when you tap while holding a stick.
- Faster drawing (all games, above all on Switch): the game's big see-through layers
  (blood, debris, shadows) are drawn only where they have something, and plain
  rectangles (fades, dimming) are drawn directly instead of as pictures.
- Switch: video capture (holding the Capture button) is asked for, for host games whose
  setting needs it.
- A mod that comes with the program is updated when a newer version of it comes with a
  newer program; your options are kept (except one whose meaning changed).
- Boss music: after a boss that splits when it dies (Duke of Flies...), the boss theme
  started again and no "boss defeated" music played when the last fly died. The room
  must now stay empty for a moment before the music changes.
- Less input lag and smoother motion: each game tick is now timed to arrive just before
  the screen draws a new image (60 / 120 Hz screens), so what you press shows up as soon
  as possible and no image has to guess where things are (fewer "HELD" frames in
  performance.txt).
- Texts that change all the time (BaseTime's timers) no longer make the game stutter, above
  all on Switch: a text that was already drawn is reused instead of drawn again.
- mods/mods.txt: which mods are on and their options, in one text file the game writes
  and reads (tools/mod_manager.html makes it too, without opening any folder).
- Slightly lower memory use and faster variable lookups in the game's code (on every
  platform; runs play exactly the same).
- Pause screen: Escape (or the controller's back button) closes it and goes on with the
  run, instead of asking whether to go back to the main menu.
- "Who Am I?" with a controller: left / right turn the circle of characters, up / down
  move between Back, Hard mode, Select and Random.
- WideSaac: black bars again by default (fill = 1 for the game's background), the
  background no longer shows for a moment between screens, the dimming behind "Delete
  Save" and "Exit Game" covers the whole screen, no white flash at the top when a run
  starts with Hyper Zoom, and soul hearts keep their dark backing with Hyper Zoom.
- GenesisConsole: the music goes on while the console is open, and a new command,
  "unlock", unlocks everything until you close the game (not saved).
- StatOn: size and margin options (1-5) for how big the stats are and how far from the
  left edge.
- Itemnomicon: the line under the name only says passive / active item and its quality,
  so it is never cut.
- Mod manager: mods grouped by kind, a one-line summary each, and sliders for options
  with a range.
- The Gone has to be unlocked (three floors in a row without a hit or a heart), shows as
  "Locked" until then, and unlocks four new things of his own: Negative Isaac (card), The
  Void Shard, Black Mirror and Nothing, each with its "You unlocked" card (also among the
  found secrets), an icon in the collection and a description in Itemnomicon.
- GenesisConsole's "unlock" unlocks everything only until the game is closed (nothing is
  saved).
- A tear of very high damage no longer shows its shadow for a moment at the top left.
- WideSaac: the menus always fill the screen; Hyper Zoom on by default; the death screen's
  dimming covers the whole screen with Hyper Zoom.
- PillLog: the banner option is off by default, and a new opacity option. Itemnomicon:
  options to leave out trinkets and cards. StatOn: size 1 by default.
- The Gone: items whose only effect is health never show up in his runs (another item of
  the same pool instead); no D6 after Replay either. Black Mirror: the enemies chase and
  shoot each other, ignoring Isaac, while it lasts. GenesisConsole can spawn Negative
  Isaac ("spawn card negative isaac").
- Character select: a locked character can no longer be started by moving onto it and
  pressing Select in the same instant (the game checked the character shown a moment
  before). With a controller, "Who Am I?" starts on Select.
- GenesisConsole: the game's clock stops while the console pauses it (closing it during a
  fade made the screen flash bright).
- mods/installed.txt is gone: a mod that came with the program and was deleted stays
  deleted because mods.txt still lists it (an old installed.txt is moved into mods.txt).

CHANGES IN VERSION 14 (v1.4.0 public release numbering)
--------------------------------------------------------
- Gameplay checked against the original: every enemy, boss, item, pill, card and trinket
  of the three games was played side by side with the original Flash game (in the Ruffle
  emulator, same input and same random numbers) and compared frame by frame. Fixed:
  - Mom's Knife drifted from the original over time (rotations and scales are now kept
    exactly as the game sets them).
  - When a boss died, the poops in the room broke in a different order than in the
    original (the order the game goes through lists in "for ... in" loops).
- The Hourglass behaves as in the original again: slowed enemies fire twice per attack
  and the Widow spawns twice the spiders (version 12 had changed it, but that is how the
  original game plays).
- The game's timer follows the real clock, as in Flash: the random numbers the game
  shuffles at the start of each floor vary as much as in the original.
- Switch and Android: the game's calculations give exactly the same results as on PC.
- Switch: saves, preload*.txt and performance.txt now go in sd:/switch/isaac/saves/, and
  the save converter comes in sd:/switch/isaac/tools/, as on PC. The saves in
  sd:/switch/isaac/ are copied there the first time (the old files are kept).
- Android: the same, in IsaacRecomp/saves/ (copied from IsaacRecomp/ the first time).
- The program has the same icon as the Switch and Android versions (Windows: the .exe and
  its window; Linux: the window).
- Save converter (tools/save_converter.html): shows the current save folders.
- Sound: the game no longer waits for the sound mixer (smoother busy rooms, especially on
  Switch); the music is no longer the first sound cut when too many play at once; the
  chest and Satan sounds of the endings play at their original (lower) volume; Switch
  mixes at the console's own 48 kHz.
- Lower input delay in busy rooms (most noticeable on Switch). Two new isaac.ini settings,
  added to an existing isaac.ini automatically: gc_after_tick (memory is freed after each
  game tick is sent to the screen) and max_margin (how far behind the game the image may
  be shown; 6 ms on Switch, automatic elsewhere; 0 = automatic as in 1.3).

CHANGES IN VERSION 13 (v1.3.1 public release numbering)
--------------------------------------------------------
- PC: saves now go in a "saves" folder next to the program. Older saves are copied there
  automatically the first time. Folders whose names have accents, Cyrillic or other
  non-English letters (Windows user names in other languages) no longer stop the game
  from loading or writing its save.
- Controllers in menus: the selected option is pastel pink again (the same tone
  everywhere); only the main menu's Start keeps the deep red.
- Controllers: moving through the collection's grid goes to the item next to the
  selected one, as expected; the first item is selected when it opens.
- Controllers: the "Are you sure you want me to die?" note (Exit Game, in the main menu
  and in the pause screen) can be answered with the controller (No is selected first);
  the options under it can no longer be selected.
- Controllers: smoother menu movement. Each press goes to the next option in that
  direction (Options: Fullscreen > Music > Controls; Controls: Back > Rebind Controls),
  B / circle goes back one screen (Controls > Options > main menu) like the Back buttons,
  and the selection no longer flickers or slides away while the screen moves (returning
  to the main menu, Stats). The pause screen's collected items are not selectable.
- PC: starting the game with a controller connected no longer sends the sound to the
  controller (Windows makes it the default output): the speakers or headphones are used.
- Touch (Android, Switch): tapping the bomb counter places a bomb in the original game
  and Wrath of the Lamb too (it only worked in Eternal Edition).

CHANGES IN VERSION 12 (v1.3.0 public release numbering)
------------------------------------------------------
- Controllers in menus: the selected option is written in red (the game's own rollover
  art is shown too); the D-pad/left stick chooses the nearest option in that direction,
  A (cross) presses it and B (circle) goes back or closes the pause screen. Works in every
  menu of the three games, on PC, Android and Switch, including the challenges list and
  the items of the collection. Each screen opens on its first option (Start in the main
  menu, Options in the pause screen, Fullscreen in Options, Lefty Flip in Controls).
- Mouse: the pointer becomes a hand over anything that can be clicked, as in the original.
- PC: connecting a controller with its own audio (DualSense, DualShock 4, Xbox headset)
  no longer takes the game's sound with it: the game keeps the output device it started
  with, and follows the system when you switch to other speakers or headphones.
- New: control rebinding (Options > Controls > REBIND CONTROLS) for keyboard,
  controller and touch screen, drawn inside the game. See CONTROLS.
- New: save converter between the Flash game and this version, both directions, all
  three versions (tools/save_converter.html, based on the one made by g333nza).
- Touch: new joystick type 2 (the base follows the finger), in the rebinding screen.
- Touch: a finger kept on a joystick through a pause or the boss "VS" screen keeps
  working when play resumes (Isaac used to stand still at the start of boss fights until
  the finger was lifted).
- The Hourglass (and other slowing effects): slowed bosses no longer fire twice per
  attack, and the Widow no longer spawns twice the spiders.
- Credits (main menu > Credits > Credits): a tap no longer skips the credits as soon as
  they start (they returned to the menu at once, restarting the music).
- Hearts: with more than 12 hearts the -LIFE- display now switches to its smaller
  24/48-heart layout as in the original, instead of the first hearts staying big and
  overlapping the rest.
- Tears no longer appear for an instant below Isaac's head and then jump up to it.
- Controllers: holding the left stick or the D-pad while the game switched to a menu
  (the boss "VS" screen, pause) could leave an arrow key pressed afterwards, so Isaac
  kept shooting by himself and the shooting controls behaved oddly. Inputs from the
  keyboard, touch and each part of the controller no longer interfere with each other.
- Android: fixed choppy, "motor-like" sound on some devices (it went away while
  recording the screen): most of every block of sound was being dropped.
- Android: changing the audio output (headphones, Bluetooth) could crash and restart the
  game; the sound now recovers instead.
- Android: the bomb counter, active item, card/pill and pause buttons are easier to hit
  on small and wide screens (the bomb row was only a couple of millimetres tall).

CHANGES IN VERSION 11 (v1.2.0 public release numbering)
-------------------------------------------------------
- New: Android version (see ANDROID): touch controls with two floating joysticks and
  taps on the HUD, Bluetooth controllers, OpenGL ES renderer.
- Controllers: menus and the pause screen can now be used with the controller alone
  (A confirms, B goes back, D-pad/left stick choose), as on Switch. Start/Back pause.
- New isaac.ini option: performance = 1 turns the performance diagnostics on at startup.
- Analog movement (joystick_acceleration = 1, on by default): with a stick (touch,
  controller, Switch) the speed follows how far you push it, like in Rebirth. Full
  speed is reached at 3/4 of the stick's travel and is never above the original.
  Keyboard and D-pad are unchanged.
- Switch: in handheld mode the touch screen now works during play too: the same
  floating joysticks and HUD taps as on Android, plus a pause button next to -LIFE-
  (see README_SWITCH.txt). The .nro shows version 1.2.0.
- Audio: sound is now mixed directly at the output device's sample rate with smoother
  (cubic) interpolation, instead of being resampled twice. Cleaner high frequencies.

CHANGES IN VERSION 10 (v1.1.0 public release numbering)
-------------------------------------------------
- Fixed a slowdown that built up during long sessions (and could end in a crash on
  Switch): every sound the game played left an invisible clip behind, because
  Sound.position returned 0 instead of the sound's length once it had finished. After
  20-30 minutes there were thousands of them. All three versions were affected.
- Sound.duration now uses each sound's real sample rate.
- The learned preload list no longer grows without limit, and preloading never takes
  more than ~60% of the texture atlas.
- Eternal Edition: the hard-mode mark no longer shows on the HUD when hard mode is off.
- Fixed damage from blood/creep puddles: the game checked the floor at the wrong
  spot (1.5x-2.25x further from the top-left corner than the player), so puddles far
  away could hurt you and the ones under you sometimes didn't. All three versions.
- Fewer hitches in long sessions: the game now produces ~60% less memory garbage, and
  cleaning it up can no longer make a game tick miss its deadline.
- Lower input latency: input is read continuously while waiting for the display
  (low_latency), plus the experimental interp_lead option.

CHANGES IN VERSION 9
--------------------
- Besides Wrath of the Lamb, the original game and Eternal Edition can now be played (see
  "SEVERAL VERSIONS AT ONCE"). Everything from previous versions (60 fps, 1080p,
  preloading, simplified options menu, controllers...) works the same in all three.
- File names and settings are now in English: log.txt, performance.txt, preload*.txt,
  screenshot_N.bmp and "game =" in isaac.ini (old files and the old key still work).

CHANGES IN VERSION 8
--------------------
- Game data is read directly from Steam's Isaac.exe: there's no need to extract the .swf
  anymore. The Windows program has been renamed IsaacRecomp.exe so it isn't confused
  with it.
- No more loading screen: graphics are preloaded in the background while the intro
  cutscene plays. It can't be skipped until preloading finishes (a few seconds).
- "Delete Save" (in Collection) really deletes the save: the game restarts itself so
  that stats, collection and unlocks go back to zero.
- In windowed mode, the window fits the usable area of the screen (without being covered
  by the taskbar) and its title bar is visible.
- The thin white seams between colored areas of the same drawing are gone (they showed up
  in boss backgrounds, floor transitions...): shapes are rasterized the way Flash does it,
  without the background showing through the joins.

CHANGES IN VERSION 7
--------------------
- Preloading: at startup the game's graphics (HUD, cutscenes, menus, enemies...) are
  rasterized in advance, so gaps or blurry versions no longer appear the first time
  something is shown. The list is included and fills itself in with whatever you see
  (preload.txt in the save folder).
- Room transitions: everything the game draws into its layers (each room's floor and
  decoration, blood, shadows, the minimap and the screen capture that slides when you
  change rooms) is now drawn by the graphics card. Going through a door used to cost the
  logic two ticks of ~35 ms on PC (and hundreds of ms on Switch); now it's under 3 ms.
- If a tick takes too long, the logic carries on from that point instead of catching up
  by running several ticks in a row (which skipped the transition animation).
- Blurs: computed at reduced resolution when they're large, and reused if their content
  doesn't change (the main menu has a dozen of them).
- Streaming music and sounds: fixed the playback position calculation.

CHANGES IN VERSION 6
--------------------
- New graphics (when entering a room, enemies spawning) are rasterized in the background:
  a frame waits a few ms at most and, if something isn't ready, it appears on the next
  frame instead of freezing the image.
- Each frame uploads its vertices in one go to a ring buffer and replays its draw calls
  at the end (previously a fresh 16 MB buffer was allocated every frame and dozens of
  small uploads were made). The F3 overlay is drawn as a single image and shows the frame
  breakdown (adopt, build, draw); performance.txt is written from another thread.
- The garbage collector frees dead objects based on time (a few ms per tick) instead of
  count: the periodic logic hitches are gone.

CHANGES IN VERSION 5
--------------------
- New: Nintendo Switch version (homebrew), in a separate package with its own
  README_SWITCH.txt. The save file is the same on both platforms.
- Fixed a memory leak: every room visited was kept in memory (with its 6.7 MB layers)
  because the game clears its mouse listeners in a way the engine didn't understand.
  After a long run the game could exceed 1 GB; now it stays stable.
- Hit areas of vector graphics are only computed when the game uses them: about 95 MB
  less memory and slightly faster startup.

CHANGES IN VERSION 4
--------------------
- "Exit Game" in the main menu now closes the game (saving first). The Steam version did this
  through its wrapper (Zinc), which doesn't exist here.
- Cleaned-up options menu: "Detail", "FullScreen Resolutions" and "Window size" have been
  removed, since they depended on Flash/Zinc and did nothing; "FullScreen" now actually
  works. On the controls screen, "Game pad?: use JoyToKey (google it!)" has been removed:
  controllers work out of the box.

CHANGES IN VERSION 3
--------------------
- New rendering engine: logic and drawing run on separate threads, communicating through
  scene snapshots (one per tick). The renderer interpolates between the last two at the
  monitor's refresh rate, with a presentation clock that advances exactly one refresh per
  frame, so motion advances in even steps.
  Previously only movement made by the game code was smoothed; now room transitions,
  fades, color flashes, rotations and scaling, and the timeline's tweened animations also
  run at 60 fps.
- Fixed the ~30 ms stutters (about 3 per second) that the diagnostics recorded every time
  a new graphic appeared: creating textures mid-game stalled the video driver. Now
  graphics go into an atlas created at startup, pixels are uploaded through an
  asynchronous buffer (PBO) without waiting, each room's layers reuse the previous room's
  textures, and menu blurs reuse their intermediate textures.

CHANGES IN VERSION 2
--------------------
- Fixed: Isaac's sprite (and those of other characters) would sometimes "come apart" and
  appear shifted downward for an instant while walking. The 60 fps smoothing was also
  extrapolating the jumps in timeline animations (body parts change position from one
  keyframe to the next); now only movement made by the game code is extrapolated, and
  only if it's consistent across ticks.
- Performance with many enemies and when changing rooms:
  * every blood splat or debris sent the whole floor layer (6.7 MB) to the graphics card;
    now only the small piece that changes is sent;
  * the garbage collector paused for ~100 ms every minute or two (more often the more
    enemies there were); now pauses are 1-2 ms;
  * each room's layers (6.7 MB each, in memory and on the GPU) weren't freed until that
    collection and piled up room after room; now they're recycled;
  * the vector rasterizer was up to 3-4 times slower than necessary with complex shapes,
    and ran on a single core; room backgrounds that have already been seen are reused.
    Entering a room cost 70-260 ms in one go; now 20-50 ms the first time and 10-25 ms
    when coming back (measured on a virtual machine with only 2 cores; considerably less
    on a normal PC);
  * vertices are sent to the GPU without sync waits;
  * cutscene blurs reuse their intermediate textures and also look right on 16:9 screens.

KNOWN LIMITATIONS
-----------------
- Frame-by-frame animations (where each frame is a different drawing, e.g. Isaac's legs
  while walking or some particles) have 30 drawings per second in the original, and
  that's how they look: there are no in-between drawings to show. Everything that moves,
  rotates, scales or changes color does run at the refresh rate.
- Tested with automated runs (thousands of frames with random input, menus, cutscenes,
  rooms, items and combat), but not in every possible situation. If you find something
  odd, note down when it happens.

Third-party software: SDL2 (zlib), PlutoVG (MIT), dr_mp3 (public domain / MIT-0),
stb_image (public domain / MIT). See THIRD-PARTY-LICENSES.txt.
