# Godgame guide for agents

Unreal Engine 5.8, C++, one module in `Source/Godgame`. `README.md` is the running record of every feature, its controls and its measured results. This file holds the vision and the laws; change them here only.

## What the game is (owner, 2026-12-19)

An aquarium galaxy for gods. Players are gods; they do not play a character. They watch and nudge a galaxy that evolves on its own: throw resource-filled asteroids at a village, bless people in a time of need, open a portal so demons invade and test them. Many gods can share one galaxy.

The creatures are nobodies doing village work. They learn, discover resources and knowledge, develop their own techniques when adversaries challenge them, and in time reach for the stars: simple villages, then colonies, then empires, all made of individuals. Think Black and White 2 villages in an open sandbox, a 3D WorldBox, a Spore with nothing abstracted away.

Fauna and thinking beings have limbs and organs that do things, as in RimWorld. Implants, bionics and surgery let them upgrade themselves; doctrines for and against that should emerge from their souls, and so should what follows from it.

## Laws every change follows

1. **Every creature is an individual with a stored soul.** Its record (id, parents, birth, soul, needs, skills, knowledge, body history) is saved and its soul is inherited. A crowd that is only a head-count or a dice roll is a defect.
2. **No scripts, no illusions.** Behaviour comes from needs, soul and the situation in front of the creature. A fixed job list, a hard-wired cast seat ("the mother", "the calf") or an outcome nothing caused is a defect. Effects on screen show real state.
3. **One soul system: SoulSketcher.** Axes, weights, option tags, commitment margin and the scoring formula come from `C:\dev\SoulSketcher` (`data\contracts\soul-policy-v1.json`, `data\axes.json`, reference scorer `toys\soul-policy.js`, shared cases `data\contracts\soul-policy-v1.cases.json`). Godgame adds its own situations and options as data in the same format. Never write a parallel temperament model; the older ones (`FDaySoul`, the hare `Temper` byte, the wolf history `Bold`) are to be folded into it.
4. **Knowledge lives in heads.** A technique exists while someone alive knows it. It spreads by teaching and is lost when the last knower dies.
5. **One path at every distance.** Near a god's eye and across the galaxy, the same creatures follow the same rules; only the step size and the detail of movement change. Far-away outcomes still come from the individual's soul, skills and body.
6. **Gods nudge, they do not puppet.** A god's act changes the world or a creature's situation (a stock, a wound, a threat, a need). It never writes a decision into a creature.
7. **Rules, numbers and content are data.** An authored number has a name and a unit and lives in a named law struct or a data file, never inline in logic. No code path for one species, one trade or one planet.
8. **Look before you build.** Find what already does the job and extend it (`FResident`, `FPatient` body events, `Matter.h` studies and trades, `Habitats.h`, the range save). A second record, a second list or a second rule copy is a defect.
9. **Performance is a feature.** Creatures decide on events, not every frame. Every new behaviour states its cost per creature, measured in an automation test and written in the README.
10. **Deterministic.** All chance uses seeded streams keyed by seed, place and step, as `FRangeLife` does. The same seed gives the same history. This is what lets a server run the one true galaxy.

## Build and prove

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' GodgameEditor Win64 Development '-Project=C:\Users\shonh\Documents\Codex\2026-12-15\do-you-see-godgame-its-a\outputs\Godgame\Godgame.uproject' -WaitMutex
```

Tests are Unreal automation tests named `Godgame.Genesis.*` and run headless on the Genesis map with `UnrealEditor-Cmd.exe ... /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 "-ExecCmds=Automation RunTests <names joined by +>" "-TestExit=Automation Test Queue Empty"`. `Tools\Verify.ps1` runs the standing set; add a new standing test to its list. A new system is done when it has such a test, is in `Verify.ps1`, and has a README section with how to run it and what was measured.

## Working rules

- Headless only. Never open a visible editor or game window, never send real mouse or key input, never capture the desktop. Tests use `-nullrhi`; films use `Tools\capture.py`, which renders offscreen.
- One Unreal process at a time on this PC, and one writer in this checkout at a time. Do not clone the project or its `Intermediate`, `Binaries` or `Saved` folders.
- Literal absolute paths in every command that writes, moves or deletes. No `~`, `%TEMP%`, `$env:`, relative paths or globs as write targets.
- Git: the main Claude session merges, pushes and cleans up. A worker commits on the branch it was given and does nothing else in git.
- Match the code already here: plain structs in `namespace Biosphere`, law structs with units in comments, no new frameworks or plugins.
