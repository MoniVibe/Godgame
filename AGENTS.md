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
| Kin | id, mother, father, birth, partner, children, household (who shares a pantry), house (a line of descent with a founder) | built: parents, partner, children, house, and a ledger of the dead so a line traces past the living. A household is a couple and the people under their roof; beds belong to it (`folk-land.json`), and the roofless lodge with a parent, then a grown child, then a sibling. Courtship is an offer the courted person answers through SoulSketcher; the freshly bereaved hold back |
| Genes | two copies of every gene, one from each parent, with small exact mutation (`Allele.h`) | built for folk (`FolkGenes.h`, ten genes in `folk-genes.json`); the elk still have one herd-level trait (`FRangeGenes`) |
| Traits | what the genes express: body (strength, stamina, size, pace of ageing, fertility, senses, hardiness) and mind (learning, memory, deftness). A trait word ("Strong", "Frail") is only a name for a strong expression | built: eleven traits, each scaling one existing rule through `FFolkMap::Scale`, including presence (the esteem a person's deeds earn) and memory (how long a feeling lasts); new gene rows roll on their own keyed stream. A derived six-stat sheet (Might, Vigour, Finesse, Wits, Senses, Presence; inborn and now, with the mark that costs most) and a calling (`folk-stats.json`) are words for real numbers: no rule reads them. People differ: strength and learning span about 0.81 to 1.22 between the tenth and the ninetieth percentile and stat points about 7 to 14 (survival genes keep a narrower spread); size is not a trait yet |
| Kind | a template row: a starting spread for every gene, a body plan, a pace of life. Two kinds can have children if their pair row allows it; the child mixes gene by gene | built as rows (`folk-kinds.json`, with pair rows); the game has one kind, Folk; other kinds exist only in the lab folders under `Content\Seed\SoulsLab` |
| Body | parts and organs from the kind's body plan. Each part supplies capacities (sight, moving, handling, breathing, blood, digestion, thought, speech, bearing young). A healthy body stores nothing; a wound, sickness, loss, wear of age or implant is an event on a part (`Vitality.h` pattern). Capacities scale work, needs and survival | built for folk (`folk-bodies.json`: a humanoid plan of 26 parts, ten capacities, injury by task, wear of age, three illnesses, a mending act; every death names what failed); no implants yet; the elk still use their own fixed list (`Vitality.h`) |
| Soul | ten SoulSketcher axes, stored and inherited. Axes drift from experience, as SoulSketcher states; drift is an event with a cause, never a timer | built: inborn (`FFolk::Born`) and current (`FFolk::Soul`), both stored. Drift comes only from memory rows (at most 15 per event, gated by how often the event repeated, each with a cause and a receipt through the `Drifted` hook) and from upbringing toward whoever raises the child. Current minus inborn is the sum of the receipts, always. A child inherits the parents' inborn souls. No row moves Warlike or Peaceful yet: nothing in village life is war |
| Mind | studies known, skill per trade, needs, mood, and a short memory of what happened to them and who did it | built (`folk-needs.json`, `folk-mind.json`, `FolkMind.h`): needs as rows (meters for curiosity, longing and company), mood derived from needs and felt memories, acting only through rows; up to 8 memories a person, 12 bytes each, with a repeat count, formed on the one event dispatch; names derived, no rule reads them (`FolkNames.h`). No ambitions yet |
| Bonds and loyalties | a short capped list of ties, each to a person (kin, partner, friend, teacher, rival, enemy) or to a group (household, house, village, later guild, faith, realm) or to a god. A tie has a strength and a sign, is made and moved by events, and tilts the worth of options toward or against its target. Belief in a god is a tie to that god | built (`FolkTies.h`, `folk-ties.json`): up to 8 ties a person toward people, houses, the village and gods, moved by event rows and fading; they steer whom people ask, give to, learn from, court and take from. No guilds, faiths or realms yet |
| Holdings and standing | what they own (pantry, tools, later a home, land, heirlooms) and who inherits it by a rule that is data. Standing is what others' ties to them add up to; a leader is whoever the ties point at, never an appointed role | built: standing is earned esteem (tie event rows state their esteem share; a tie keeps regard and its esteem in 16 bytes and both fade together; regard as a whole still drives giving, visiting and courting), heirs by an order in data (food, tools, baskets and shares of the regard and esteem pass on), upbringing; the most regarded person is leader in name only until a village-wide choice exists; leaders are measured, never ruled by age or role; no homes, land or heirlooms yet |

Later on the same sheet: abilities (the rogue and mage things) are techniques in heads gated by traits; implants are body events with their own weaknesses; a doctrine is what a group's souls and ties add up to.

Budget: at most 256 bytes for the fixed person record; rare things (body events, memories) live in a sparse list per village; ties are capped per person. State the measured size and cost per person with every step.

Owner, night of 2026-12-19: "focus on the individual itself, ambitions and desires maybe, stats and needs definitely, memory, family, dynasty and loyalties", and "emergent individuals, their bands, groups, businesses".

Owner, 2026-12-19, on souls: "is everybody packing the 10 axes and mutate depending on their perceptions and experiences? can a peaceful village become warlike and vice versa? can xenophiles become xenophobic after being enslaved or something?" So a soul must change from what a person lives through and does, each change with its cause; a village changes through its people changing, through children raised by changed people, and through who survives. Follow SoulSketcher's own rule for drift (a small, repetition-gated nudge with a receipt, never a rewrite).

## Intent and attempt (owner, 2026-12-19)

Owner: "those things, like all things, should pretty much emerge per how an entity rolls its intent and how it rolls its attempts", by "a sort of dnd dice roll weighed by their stats for activities, and a sort of the same dnd dice roll but for their mental stuff too, learning and ideological decisions alike". On who reaches for trouble: "largely the souls, mainly the warlike, bold, chaotic, materialist and corrupt axes", "depending on later things like language".

So conflict, trade, bands and businesses are never features to schedule. Each is an option any person may come to intend and a deed that may succeed or fail. A raid is several people who intended the same thing.

The model. Sources: the owner's own Chances note (below), the d20 check of D&D with the four degrees of success of Pathfinder 2e, and SoulSketcher for the choice.

1. **Notice.** An option is on the table only if the person notices it: a Senses check against how plain the opportunity is. Need lowers the bar.
2. **Judge.** Its worth is what the person judges, not the truth: the true worth with an error set by a Wits check. A critical failure can read a danger as a chance.
3. **Choose.** SoulSketcher picks among the noticed options at their judged worth, by its own contract, unchanged. The dice enter through which options are seen and what they seem worth, never through a second scoring rule.
4. **Initiative.** How often a person weighs a life-changing option at all (pair, move, found something, leave, strike back) is a rate from their soul and state; a grudge raises it. His note: "Initiative determines when villagers act autonomously; behavioral traits determine what they choose to do."
5. **Attempt.** The deed is a check: a die plus the stats and the skill its row names, against the task's difficulty, or against another person's check when someone opposes it (a taker's Finesse against a keeper's Senses). The degree maps in data to yield, time, skill gained and harm. A mishap is the critical failure of what the person was doing, not a separate chance.
6. **The mind rolls the same way:** learning from a lesson, working something out alone, picking up a technique by watching someone work, teaching, persuading, and holding or yielding when an experience pushes on the soul.
7. **Growth.** Attempting is how skill grows. What a person intends again and again, and how it turns out, moves the soul through rows with receipts.

Rules for builders: one check function and one table of check rows; a stat enters a rule through a check or through a scale, never both; with the check rows removed the previous step is reproduced exactly; all dice come from the village's stream; state the cost per person.

**The owner's old concept notes** are at `C:\dev\Tri\_mainline\godgame-main\Docs\Concepts` (written for an earlier Unity version, 2025; read-only). Mine them for his intent and ignore their engine details and their numbers; his newest words win. The ones this game leans on:

- `Core\Chances_System.md`: perceive, weigh the risk, invest, roll, grow. Bold people take marginal chances, cautious ones need better odds, desperate ones take almost any.
- `Implemented\Villagers\Villager_Behavioral_Personality.md`: initiative, weighted choices, grudges, life decisions (a family, a business, adventure). It leaves open whether hardship changes a person for good ("Undecided - user flagged uncertainty"). His words of 2026-12-19 settle it: it does. Build its option C on top where the simulation has the event: how a wrong ends (payback taken, justice denied, an apology accepted) decides which way the person turns.
- `Core\Aggregate_Entities_And_Individual_Dynamics.md`: groups. "A guild doesn't have 'personality' - it has the averaged characteristics of its members." "Aggregates create ambient pressure, not rigid control." Outliers are possible; when members leave or die the group's character shifts. Desires are status, wealth, power and knowledge; ambition is how hard a person pursues one.
- `Meta\Generalized_Alignment_Framework.md`: a deed that fits a person's leaning reinforces it; one that conflicts either pulls them or is resisted, by their traits.
- For later steps: `Villagers\Guild_Formation_And_Dynamics.md`, `Villagers\Bands_Vision.md`, `Implemented\Villagers\Band_Formation_And_Dynamics.md`, `Economy\BusinessAndAssets.md`, `Economy\Trade_And_Commerce_System.md`, `Villagers\Education_And_Tutoring_System.md`, `Villagers\Wealth_And_Social_Dynamics.md`, `Core\Languages_And_Magic_System.md`, `Implemented\Villagers\Entity_Relations_And_Interactions.md`.

Build order, one step per brief (do only the step your brief names). Built: lives that make sense (hunger, asking, soul expression); heredity (genes, traits, kinds, houses); body (plans, capacities, wounds, illness, age); ties (bonds, loyalties, standing, belief); mind (needs as rows, mood, memory of a life, names); the self, part 1 (standing that is earned, a derived stat sheet and calling); people who change and differ (souls drifting from memories and upbringing with receipts, courtship answered by the courted, wider differences between people, household beds and wood that regrows). Known debts from that step, to settle inside the next one: finding a roof is searched every day and is most of its added cost (0.59 of 0.71 ms a day on one worker; decide it on events: a death, a pairing, a hut built or lost); a robbed person cannot answer back; one-worker cost stands at about 5.4 ms of the 6 ms budget. Next: intent and attempt (the checks above, for deeds and for the mind, with taking, driving off and striking back as options anyone may come to intend); ambitions and desires (status, wealth, power, knowledge, pursued at the person's initiative); groups as what their members add up to (households, bands, workshops), with trade and businesses as deeds people intend. After that: travel between villages and language, abilities, implants.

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
- One writer per checkout, one lane per field. The main checkout holds the villagers' simulation (`Folk*`, `Soul.*`). Other lanes are git worktrees beside it, each with its own `Intermediate`, `Binaries` and `Saved`: `C:\dev\Godgame\Godgame-view\` for the close view (`FolkNear*`, the view hooks of `FolkView.cpp`, `Genesis.*`, `HearthCapture.cpp`, `Tools\capture.py`) and `C:\dev\Godgame\Godgame-fauna\` for the animals (`RangeLife.*`, `FirstDay.*`, `Ecology.*`, `Vitality.*`). Only the main Claude session creates or removes a worktree. Never copy those folders between checkouts, and never edit another lane's files: say what you need from it.
- Always build with `-WaitMutex`, so two lanes never compile at once. Before starting an Unreal process, check that at least 4 GB of memory is free and wait if not.
- Lanes share one PC, so a timing is only a measurement when nothing else builds or tests. The cost checks (`FolkLaw.DayBudgetMs`, `DayWorkBudgetMs`) fail under another lane's load even when the work is identical: before believing a cost number or a failed budget, confirm no other `UnrealEditor-Cmd`, `cl` or `link` ran during it, and compare the control arm (if the old rules slowed by the same factor, it was the machine).
- Literal absolute paths in every command that writes, moves or deletes. No `~`, `%TEMP%`, `$env:`, relative paths or globs as write targets.
- Git: the main Claude session merges, pushes and cleans up. A worker commits on the branch it was given and does nothing else in git.
- Match the code already here: plain structs in `namespace Biosphere`, law structs with units in comments, no new frameworks or plugins.
