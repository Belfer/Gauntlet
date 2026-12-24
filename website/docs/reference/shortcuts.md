---
title: Keyboard shortcuts
sidebar_label: Shortcuts
---

## Editor

| Keys | |
|---|---|
| Right mouse + W A S D / Q E | Fly the scene camera |
| Mouse wheel (while flying) | Camera speed |
| Shift | Fly faster |
| F | Frame the selected object |
| W / E / R | Move / rotate / scale gizmo |
| Ctrl + Z / Ctrl + Y | Undo / redo |
| Ctrl + C / Ctrl + V | Copy / paste the selected object |
| Ctrl + D / Delete | Duplicate / delete the selected object |
| Ctrl + S | Save the scene |
| Ctrl + R | Reload scripts and the scene |
| Ctrl + 1 to 7 | Show or hide Scene, Game, Inspector, Assets, Console, Script Editor, Debugger |
| F5 / F6 / F7 | Play or stop / pause / next frame |
| F11 | Maximise the game while playing |

The game only gets keyboard and mouse input while the Game panel is focused: click it to play. View > Reset layout puts the panels back where they started.

## Script editor and debugger

| Keys | |
|---|---|
| Ctrl + S | Save (reloads the scripts when the game isn't playing) |
| Ctrl + W | Close the file (right-click a tab to close others, to the right, saved or all) |
| Ctrl + F / Ctrl + H | Find / replace in the file |
| Enter / Shift + Enter, F3 / Shift + F3 | Next / previous match |
| Ctrl + Shift + F | Find (and replace) in the project's files |
| Ctrl + G | Go to line |
| Ctrl + D | Select the word, then add a cursor on its next match |
| Ctrl + Shift + L | A cursor on every match |
| Ctrl + click, Shift + Alt + drag | Add a cursor, select a column |
| Ctrl + / | Comment / uncomment lines |
| Tab / Shift + Tab | Indent / outdent the selected lines |
| Alt + Up / Down | Move lines |
| Shift + Alt + Up / Down | Duplicate lines |
| Ctrl + Shift + K | Delete lines |
| Ctrl + wheel, Ctrl + = / - / 0 | Bigger / smaller / default text |
| F9, or click the gutter | Toggle a breakpoint |
| F5 | Continue (while paused) |
| F10 / F11 / Shift + F11 | Step over / into / out |

Open a script by double-clicking a `.wren` file in the asset browser. See [debugging scripts](../guides/debugging.md).

## The Gilded Sin sample

Gilded Sin reads its controls from its input map (`demo/assets/Input/dungeon.inputmap`, see [input and local players](../guides/input.md)), so they can be changed in the editor.

| Keyboard and mouse | Gamepad | |
|---|---|---|
| W A S D | Left stick or d-pad | Move |
| Mouse | Right stick (with a little aim assist) | Aim (the hero faces the cursor, or where the stick points) |
| Left mouse | RT or RB | Attack (Barbarian: press again to chain the combo; Archer and Wizard: hold to keep firing) |
| Right mouse | LT or LB | Barbarian: block. Archer: dodge roll the way you move. Wizard: force field for 2 s (5 s cooldown). Highlander: whirlwind |
| E | A | Use (chests, levers, the merchant) |
| Q | X | Drink a potion |
| F | Y | Drink a Fury Draught (from the merchant) |
| R | B | Throw a Smoke Bomb (from the merchant) |
| Esc | Start | Pause |
| Enter | Start (a pad nobody plays with) | Join the run (local co-op) |
| Arrows or W A S D, Enter, Esc | D-pad or left stick, A, B | Menus and the hero picker (or click) |
| R / Enter | A | Retry after dying |

### Local co-op

Up to four players (the **Max Players** setting) play on one screen, each with their own device: the keyboard and mouse is one, each pad another. On the hero picker, press **A** on another pad (or **Enter** on the keyboard) to join; each player picks a hero with left / right and readies with **A** / **Enter** (**B** / **Esc** un-readies, then leaves). A hero someone is ready with is theirs: the others pass over it (unless every open hero is taken). The run starts when everyone is ready.

- Health, potions, gold and everything from the merchant (upgrades, Fury Draughts, Smoke Bombs) are each player's own; a coin or potion goes to whoever it flies to, and the merchant serves (and charges) whoever talks to him.
- The camera frames everyone and pulls out a little as the party spreads; a hero can't walk off the screen away from the others.
- A hero who falls is **down**: stand next to them for 3 seconds (faster with two of you) to bring them back up with a third of their health. The run ends when everyone is down.
- Monsters go for the nearest hero still standing. Each extra player adds skeletons to the story levels, and bosses get half again as much health per extra player.
- Unplugging a pad pauses the game until it comes back, or another device takes that player over by pressing **A** / **Enter**.
- During a run, press **Start** on a pad nobody plays with (or **Enter** on the keyboard) to join: the new player gets a hero nobody else is playing, starts with an empty purse and the run's dares, and appears beside the nearest standing hero. Playing alone, whichever device you last played with is yours, so only another one joins. To leave, pause and choose **Leave the run** with your own device; your hero, gold and lantern go with you (the first player ends the run from the title screen instead).
- In the Deep every hero carries their own lantern; a downed hero's lantern drops beside them and gutters until they are back up.
- Button prompts follow each player's device: keys on the keyboard, A / B / X / Y on Xbox-style pads, the shapes on PlayStation pads.
