# Godgame guide for agents

Unreal Engine 5.8, C++, one module in `Source/Godgame`. `README.md` is the running record of every feature, its controls and its measured results. This file holds the vision and the laws; change them here only.

## What the game is (owner, 2026-12-19)

An aquarium galaxy for gods. Players are gods; they do not play a character. They watch and nudge a galaxy that evolves on its own: throw resource-filled asteroids at a village, bless people in a time of need, open a portal so demons invade and test them. Many gods can share one galaxy.

The creatures are nobodies doing village work. They learn, discover resources and knowledge, develop their own techniques when adversaries challenge them, and in time reach for the stars: simple villages, then colonies, then empires, all made of individuals. Think Black and White 2 villages in an open sandbox, a 3D WorldBox, a Spore with nothing abstracted away.

Fauna and thinking beings have limbs and organs that do things, as in RimWorld. Implants, bionics and surgery let them upgrade themselves; doctrines for and against that should emerge from their souls, and so should what follows from it.

## The individual (owner, 2026-12-19)

Logic first. On screen a person is a plain circle and a body is a list; nobody designs how folk look until the owner says so. One baseline humanoid comes first. Elves, orcs, humans, dwarfs, gnomes and halflings come later as rows of the same data, never as code.

Every person carries one sheet. Each line is real stored state or is derived from it; nothing on the sheet is a label that code branches on.

| Part | What it holds | State today |
|---|---|---|
| Kin | id, mother, father, birth, partner, children, household (who shares a pantry), house (a line of descent with a founder) | built: parents, partner, children, house, and a ledger of the dead so a line traces past the living |
| Genes | two copies of every gene, one from each parent, with small exact mutation (`Allele.h`) | built for folk (`FolkGenes.h`, ten genes in `folk-genes.json`); the elk still have one herd-level trait (`FRangeGenes`) |
| Traits | what the genes express: body (strength, stamina, size, pace of ageing, fertility, senses, hardiness) and mind (learning, memory, deftness). A trait word ("Strong", "Frail") is only a name for a strong expression | built: eleven traits, each scaling one existing rule through `FFolkMap::Scale`, including presence (the esteem a person's deeds earn) and memory (how long a feeling lasts); new gene rows roll on their own keyed stream. A derived six-stat sheet (Might, Vigour, Finesse, Wits, Senses, Presence; inborn and now, with the mark that costs most) and a calling (`folk-stats.json`) are words for real numbers: no rule reads them. People differ too little today (the middle 80% within about 8% of average); size is not a trait yet |
| Kind | a template row: a starting spread for every gene, a body plan, a pace of life. Two kinds can have children if their pair row allows it; the child mixes gene by gene | built as rows (`folk-kinds.json`, with pair rows); the game has one kind, Folk; other kinds exist only in the lab folders under `Content\Seed\SoulsLab` |
| Body | parts and organs from the kind's body plan. Each part supplies capacities (sight, moving, handling, breathing, blood, digestion, thought, speech, bearing young). A healthy body stores nothing; a wound, sickness, loss, wear of age or implant is an event on a part (`Vitality.h` pattern). Capacities scale work, needs and survival | built for folk (`folk-bodies.json`: a humanoid plan of 26 parts, ten capacities, injury by task, wear of age, three illnesses, a mending act; every death names what failed); no implants yet; the elk still use their own fixed list (`Vitality.h`) |
| Soul | ten SoulSketcher axes, stored and inherited. Axes drift from experience, as SoulSketcher states; drift is an event with a cause, never a timer | stored and inherited; no drift |
| Mind | studies known, skill per trade, needs, mood, and a short memory of what happened to them and who did it | built (`folk-needs.json`, `folk-mind.json`, `FolkMind.h`): needs as rows (meters for curiosity, longing and company), mood derived from needs and felt memories, acting only through rows; up to 8 memories a person, 12 bytes each, with a repeat count, formed on the one event dispatch; names derived, no rule reads them (`FolkNames.h`). No stat sheet, no ambitions yet |
| Bonds and loyalties | a short capped list of ties, each to a person (kin, partner, friend, teacher, rival, enemy) or to a group (household, house, village, later guild, faith, realm) or to a god. A tie has a strength and a sign, is made and moved by events, and tilts the worth of options toward or against its target. Belief in a god is a tie to that god | built (`FolkTies.h`, `folk-ties.json`): up to 8 ties a person toward people, houses, the village and gods, moved by event rows and fading; they steer whom people ask, give to, learn from, court and take from. No guilds, faiths or realms yet |
| Holdings and standing | what they own (pantry, tools, later a home, land, heirlooms) and who inherits it by a rule that is data. Standing is what others' ties to them add up to; a leader is whoever the ties point at, never an appointed role | built: standing is earned esteem (tie event rows state their esteem share; a tie keeps regard and its esteem in 16 bytes and both fade together; regard as a whole still drives giving, visiting and courting), heirs by an order in data (food, tools, baskets and shares of the regard and esteem pass on), upbringing; the most regarded person is leader in name only until a village-wide choice exists; leaders are measured, never ruled by age or role; no homes, land or heirlooms yet |

Later on the same sheet: abilities (the rogue and mage things) are techniques in heads gated by traits; implants are body events with their own weaknesses; a doctrine is what a group's souls and ties add up to.

Budget: at most 256 bytes for the fixed person record; rare things (body events, memories) live in a sparse list per village; ties are capped per person. State the measured size and cost per person with every step.

Owner, night of 2026-12-19: "focus on the individual itself, ambitions and desires maybe, stats and needs definitely, memory, family, dynasty and loyalties", and "emergent individuals, their bands, groups, businesses".

Owner, 2026-12-19, on souls: "is everybody packing the 10 axes and mutate depending on their perceptions and experiences? can a peaceful village become warlike and vice versa? can xenophiles become xenophobic after being enslaved or something?" So a soul must change from what a person lives through and does, each change with its cause; a village changes through its people changing, through children raised by changed people, and through who survives. Follow SoulSketcher's own rule for drift (a small, repetition-gated nudge with a receipt, never a rewrite).

Build order, one step per brief (do only the step your brief names). Built: lives that make sense (hunger, asking, soul expression); heredity (genes, traits, kinds, houses); body (plans, capacities, wounds, illness, age); ties (bonds, loyalties, standing, belief); mind (needs as rows, mood, memory of a life, names); the self, part 1 (standing that is earned, a derived stat sheet and calling). Next: people who change and differ (souls drifting from what happens and from upbringing, a say in courtship, wider differences between people, homes that can be rebuilt); ambitions and desires; then conflict between villages and trade inside a village, in the order the owner chooses; groups (households, bands, workshops). After that: travel between villages, abilities, implants.

A day runs in two parts (`FFolkMap::Advance`): the village part runs every village at once on all workers and may read and write that village only, taking chance from that village's dice and counting through its share of the day; the ordered part runs on one thread in village order and holds everything that crosses villages or mints ids. The saved bytes must be identical at any worker count; `Godgame.Genesis.FolkMind` checks it. A listener hook writes shared state only through `FFolkMap::Later`. State the cost of a new behaviour on one worker (`FolkLaw.DayWorkBudgetMs`) as well as on all of them.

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
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' GodgameEditor Win64 Development '-Project=C:\dev\Godgame\Godgame\Godgame.uproject' -WaitMutex
```

Tests are Unreal automation tests named `Godgame.Genesis.*` and run headless on the Genesis map with `UnrealEditor-Cmd.exe ... /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 "-ExecCmds=Automation RunTests <names joined by +>" "-TestExit=Automation Test Queue Empty"`. `Tools\Verify.ps1` runs the standing set; add a new standing test to its list. A new system is done when it has such a test, is in `Verify.ps1`, and has a README section with how to run it and what was measured.

## Working rules

- Headless only. Never open a visible editor or game window, never send real mouse or key input, never capture the desktop. Tests use `-nullrhi`; films use `Tools\capture.py`, which renders offscreen.
- Where things live: the game's home is `C:\dev\Godgame\`. `Godgame\` inside it is this repository, the main checkout. `FirstLight\` (the packaged Windows player), `Tide\` and `Radiation\` (films, stills and measurements) sit beside it; the README and `Tools\capture.py` reach them with `../`, so they must stay beside every checkout.
- One writer per checkout. A second builder lane, when one runs, is a git worktree beside the main checkout (`C:\dev\Godgame\Godgame-view\`) with its own `Intermediate`, `Binaries` and `Saved`; only the main Claude session creates or removes it. Never copy those folders between checkouts.
- Always build with `-WaitMutex`, so two lanes never compile at once. Before starting an Unreal process, check that at least 4 GB of memory is free and wait if not.
- Literal absolute paths in every command that writes, moves or deletes. No `~`, `%TEMP%`, `$env:`, relative paths or globs as write targets.
- Git: the main Claude session merges, pushes and cleans up. A worker commits on the branch it was given and does nothing else in git.
- Match the code already here: plain structs in `namespace Biosphere`, law structs with units in comments, no new frameworks or plugins.
