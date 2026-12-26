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
| Right hold | Over trees, rocks or a heap: gather more, and keep it on letting go. Over a site: pour, and the walls rise |
| Left drag, wheel, middle drag | Pull the land, zoom toward the hand, turn |
| M, or the left round button | Miracles open as a wheel around the hand; the middle shows prayer |
| B, or the right round button | The build tray slides up: each building's portrait, what it gives, what it costs; Road and Remove beside them |
| 1 to 9 | Pick from the open menu; with none open, that miracle |
| R; Delete | Road; remove |
| - = Space | Speed, pause |
| F1 | This list on screen |

A click beside an open menu closes it and does nothing else. Portraits are taken in the game from the same meshes.

Enter from a village (`Up` from orbit, then `Enter`). `Esc` leaves.

## Rules

- **Callings lean, they do not order.** Setting someone down by trees makes forestry worth more to them. They still decide each day.
- **The hand builds by pouring; people build by carrying.** Both fill the same site.
- **Prayer** comes from people who choose to worship at a shrine.
- **Deeds are seen.** Hurting or healing within sight of others changes how the village holds its god; light, sky and hand follow.
- **Feet wear paths.** Where many walk, the grass goes; it grows back. Drawn roads are paved, stay, and are quicker.
- **People take up room.** Neighbours found through a hashed grid push apart, so a crowd is a crowd and not one ball in another.
- **Woodcutters leave seed trees.** People never cut the last share of the wood (`folk-land.json`, `wood.leave`); a god can. The heaviest boulders (`stone.leave`) are likewise beyond them, so there is always one to throw.

## The other village

Villages are founded in pairs on one land, each under its own god (`folk-gods.json`, `perLand`). The one next door prays to
Orrun, who acts for itself: it feeds, mends, waters and builds for its people, courts yours with food, and answers with a
dread sign when its people slip away. It chooses with the same SoulSketcher policy as everyone and pays in its own people's prayer.

- **Everyone has their own opinion of each god.** It is made of what the god did to them or in front of them, awe that fades as
  memories do, and what others tell them. Love and fear can both win people.
- **People move.** Leaning, food, beds and a beautiful town draw a household over. They pack, walk across the land with a bundle, and
  take a new home. Some leave you the same way. Each person
  weighs leaving on their own day, once every `reviewDays`, so a town empties a household at a time: the worst day measured is 7%.
- **A village turns** when most of its grown people already lean to the god next door. Then its prayer is that god's.
- **Who you save remembers it.** Put out a fire another god set and those near it know who came. Crush a home and its
  residents hold it against you. Both tell others.
- **One known for speaking of you** carries a light, or a dark ember if they speak against you.
- **What is theirs stays theirs.** You can lift, feed, frighten, heal and rain on them; you cannot call them, build, draw roads
  or tear down there until they pray to you. Miracles anywhere are paid by the people who pray to you.

The two towns share one ground: two height grids sampling one field, whole cells apart, meeting point for point on the line
between the hearts. Each town keeps its own metres, people and things (`FVale`, the first holding the other as `Next`). The hand,
what it holds and what flies pass over the line; goods crossing are one logged act (`hand-carry`). The second card shows
who leans which way; hovering a person shows what they would tell of a god.

## Data

`Content/Seed/Land/land.json`: clock, walking, throwing, fire, miracles, which place gives which calling.
`Content/Seed/Souls/folk-works.json`: callings, buildings, prayer. `folk-acts.json`: what each hand act is and how it is felt.

`Content/Seed/Souls/folk-gods.json`: the gods, how far apart two towns stand, awe, moving, telling, turning, and what a god that
acts for itself may do.

## Patterns used

- Black & White's village conversion by impressing people, and Black & White 2's migration to the more attractive town.
- Staggered decisions (Calvo 1983), for when each person weighs leaving home.
- DeGroot (1974) averaging bounded by trust, for how a story moves the hearer's opinion.
- Black & White and Black & White 2 (Lionhead): land-grab camera, hand, disciples by placement, poured miracles, world that shows its god.
- A* path search (Hart, Nilsson, Raphael 1968) on a coarse grid with cheap road cells.
- Smooth union of distance fields (Quilez) meshed by marching cubes for the hand, trees and rocks.

## Look at it

`python Tools/capture.py --planet --world 3 --watch land --seconds 97` films the whole tour; `--watch landsheet --seconds 2`
gives six views from one launch (day, tray, wheel, dusk, night, close). `--profile` logs what each part of the view costs.

`--watch landtwo --seconds 2` gives six views of the two towns; `--watch landrival --seconds 80` films the other village.

## Debts

- Only two villages share a land. There are no armies, and Orrun has no visible hand.
- Stories spread and turn people, but there is no festival or cult to watch yet.
- A person carried over the line and let go walks home; you cannot take people by hand.
- Saves from before the pairing do not load: the old file is kept beside the new one, and the villages are founded anew.
- The land's shape comes from the village's seed and habitat, not from the planet's own mesh at that spot.
- The forest on the far hills is scenery; only trees within reach are the village's wood.
- Things in flight and fires are not saved; leaving the land puts them out.
