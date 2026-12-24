; IsaacRecomp mod. Turn it on or off with tools/atlas.html#mods (or "mods =" in isaac.ini).
id = basementory
name = Basementory
version = 1.1
author = IsaacRecomp
category = Tools
summary = A history of your runs: open it with tools/atlas.html#runs.
engine = basementory
description = Keeps a history of your runs in saves/basementory.txt: when each started, the game, the character, how it ended (an ending, a death or quitting) and where, the game time played, its items and trinket, its coins and seed. Runs with something special are marked: one of the game's challenges, a Challenge Lab challenge, the Daily Run (Flash Seed), a chosen seed, hard mode, GenesisConsole on, a run brought back by Continuum. Open tools/atlas.html#runs in a browser and drop the file on it to see them, with a summary and filters; the page can also clear the history. How many runs are kept is the option max_runs: a number keeps that many, the newest (a new run past it takes the oldest one's place); -1, the default, keeps every run. A run Continuum leaves for later is written down when it is over. It only reads the game: runs play exactly the same with it on.

; options
; max_runs = how many runs the history keeps: a number keeps the newest that many (the oldest goes when a new one comes); -1 keeps every run (no limit)
max_runs = -1
