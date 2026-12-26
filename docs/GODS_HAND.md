# The god's hand

Owner's ask, 2026-12-26: Black & White 2's play in Godgame, without the creature. Pick up and throw things, miracles, roads,
placing buildings, pouring held material into a site or letting the circles build it, callings given by where a person is
set down, a soft bright look, and our own ideas on top.

## Layers

| Layer | Files | Owns |
| --- | --- | --- |
| Village | `Folk.*`, `FolkHands.cpp` | People, decisions, every stock, works, roads, prayer. A day at a time. Saved, replayable. |
| Land | `Vale.*`, `ValeHand.cpp` | Metres and seconds: where things stand, errands, flight, fire, the hand. Not saved. |
| View | `ValeView.*`, `ValeArt.*`, `ValeHud.cpp`, `ValeFilm.cpp` | Camera, light, meshes, words, films. |

The land never changes a village except through `FVale::Do`, which logs one `FGodAct`. The same acts on the same days give the
same village. A standing tree is some of the land's wood; a log in the heap is some of the store's.

## Controls

| Input | Does |
| --- | --- |
| Right click | Pick up; click again to set down |
| Right flick | Throw what is held, or the miracle |
| Right hold | Over trees, rocks or a heap: gather more. Over a site: pour, and the walls rise |
| Left drag, wheel, middle drag | Pull the land, zoom toward the hand, turn |
| 1 to 7 | Miracles, paid in prayer |
| R; Z X C V B; Delete | Road; buildings; remove |
| - = Space | Speed, pause |

Enter from a village (`Up` from orbit, then `Enter`). `Esc` leaves.

## Rules

- **Callings lean, they do not order.** Setting someone down by trees makes forestry worth more to them. They still decide each day.
- **The hand builds by pouring; people build by carrying.** Both fill the same site.
- **Prayer** comes from people who choose to worship at a shrine.
- **Deeds are seen.** Hurting or healing within sight of others changes how the village holds its god; light, sky and hand follow.
- **Feet wear paths.** Where many walk, the grass goes; it grows back. Drawn roads stay and are quicker.
- **Woodcutters leave seed trees.** People never cut the last share of the wood (`folk-land.json`, `wood.leave`); a god can.

## Data

`Content/Seed/Land/land.json`: clock, walking, throwing, fire, miracles, which place gives which calling.
`Content/Seed/Souls/folk-works.json`: callings, buildings, prayer. `folk-acts.json`: what each hand act is and how it is felt.

## Patterns used

- Black & White and Black & White 2 (Lionhead): land-grab camera, hand, disciples by placement, poured miracles, world that shows its god.
- A* path search (Hart, Nilsson, Raphael 1968) on a coarse grid with cheap road cells.
- Smooth union of distance fields (Quilez) meshed by marching cubes for the hand, trees and rocks.

## Debts

- The land's shape comes from the village's seed and habitat, not from the planet's own mesh at that spot.
- The forest on the far hills is scenery; only trees within reach are the village's wood.
- Things in flight and fires are not saved; leaving the land puts them out.
