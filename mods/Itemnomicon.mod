; IsaacRecomp mod. Turn it on or off with tools/mod_manager.html (or "mods =" in isaac.ini).
id = itemnomicon
name = Itemnomicon
version = 1.5
author = IsaacRecomp
category = HUD
summary = Walk up to an item, trinket or card to see what it is and what it does.
description = Walk up to an item, a trinket or a card you can pick up or buy, and a card over it tells you what it is: its name (in the colour of its quality: grey 0, white 1, blue 2, violet 3, gold 4, as Rebirth rates the same items), what kind of thing it is (passive or active item, and its quality), the stats it changes (green up, red down) and what it does. In the collection ("Stuff I found"), the item you point at gets a note under its picture saying what it does (option collection). The stat changes are the game's own, measured in each version of the game. It only reads the game: runs play exactly the same with it on.

; options
; range = 0.5-4: how close you have to be, in tiles (1: next to it)
range = 1
; opacity = 30-100 (%)
opacity = 100
; trinkets = 1 shows the card over trinkets too (0: only items and cards)
trinkets = 1
; cards = 1 shows the card over tarot and playing cards too (0: not over them)
cards = 1
; collection = 1 writes what the item pointed at does on a note under its picture in the collection (0: not there)
collection = 1
