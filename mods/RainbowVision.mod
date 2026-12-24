; IsaacRecomp mod. Turn it on or off with tools/atlas.html#mods (or "mods =" in isaac.ini).
id = rainbowvision
name = RainbowVision
version = 1.1
author = IsaacRecomp
category = Screen
summary = Colour-blind modes (recolours the screen so the colours you mix up look different), and options for photosensitive players.
engine = rainbow
description = Colours for colour-blind players: the whole picture is recoloured so the colours you can't tell apart (red and green, or blue and yellow) look different - hearts, pills, enemies, items. Choose your kind of colour blindness: protanopia (red-blind), deuteranopia (green-blind, the most common) or tritanopia (blue-blind). For photosensitive players there are two more options (off at first; type = none uses only them): dim flashes softens the games' flashes - enemies flashing bright red when hit, Mom's red pulse when she dies, white bursts, the colour strobing of My Little Unicorn and The Gamekid - into gentle tints; steady blink shows the player half see-through and steady after being hurt, instead of blinking on and off. (The Flash games never shake the screen.) It only changes what is on screen: runs play exactly the same with it on.

; options
; type = deuteranopia | protanopia | tritanopia | none: your kind of colour blindness (none: no colour change, for the options below alone)
type = deuteranopia
; strength = 0-100 (%): how much the colours are changed
strength = 100
; dim_flashes = 0-100 (%): how much bright flashes are softened (0: as the game has them)
dim_flashes = 0
; steady_blink = 1 shows the player steady and half see-through after being hurt, instead of blinking (0: as the game does)
steady_blink = 0
