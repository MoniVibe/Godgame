# Godgame · Genesis

**Unreal Engine 5.8.0 · Win64 Development · C++**

Explore a solar system, follow a herd on Haven, or visit the original First Light island. This repository contains the Unreal source project. The earlier Unity version is available in [the previous revision](https://github.com/MoniVibe/Godgame/tree/b80fcc6a16b2627136fe3b8afb19669c4edd80be).

## Build and run on Windows

Install Unreal Engine 5.8 with the Visual Studio C++ game development tools and Windows SDK. Run these commands in PowerShell from the repository root.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.8\Engine'
$project = (Resolve-Path .\Godgame.uproject).Path
& "$engine\Build\BatchFiles\Build.bat" GodgameEditor Win64 Development "-Project=$project" -WaitMutex
.\Tools\Verify.ps1 -Engine $engine
& "$engine\Binaries\Win64\UnrealEditor.exe" $project /Game/Hearth/Genesis -game
```

The verification script restores the original Hearthmere island if missing and runs headless checks for both maps. Genesis is the default. To restore the island before packaging without running tests, use `Expand-Archive .\Maps\Hearthmere.umap.zip .\Content\Hearth`. The unpacked level exceeds GitHub's file limit. After editing it, close the editor and update the tracked copy with `Compress-Archive .\Content\Hearth\Hearthmere.umap .\Maps\Hearthmere.umap.zip -Force`.

The field notes below also reference local captures, benchmarks and a sibling FirstLight package. Generated media and builds are excluded from this checkout.

## The god's hand

2026-12-26. Press `Enter` at a village to come down to its land and use the hand: lift, throw, gather, pour, build, draw roads,
call people by where you set them down, and work seven miracles paid in prayer. Design, controls, rules and debts:
[docs/GODS_HAND.md](docs/GODS_HAND.md). Check: `Godgame.Genesis.Land`.

A second village stands on the same land under its own god, Orrun. People form their own opinion of each god, tell each
other, and move to the town they would rather live in; a village can turn. Check: `Godgame.Genesis.FolkGods`.

## The story lab

2026-12-26. A setting is a data sheet: villages, a few people with their souls, what they lack, what they believe, what lies
hidden where. Nothing in it says what happens. The simulation lives it a hundred times on different dice and counts what came
of it and why. No graphics yet, and nothing of it runs in the game itself. Design, rules and measurements:
[docs/STORY_LAB.md](docs/STORY_LAB.md). Check: `Godgame.Genesis.StoryLab`, which writes `Saved/Lab/Story/<sheet>.json`; then
`python Tools/StoryDigest.py <that file> <page.html>` makes a page to read. First sheet: `twin-emperors`, 1,100 lives in 0.6 s.
Known weak spots: the brother's open fight for the crown is too common, blackmail and theft hardly ever happen, and nobody in
the village notices that there are two emperors.

## Persistent grazing ranges

In the Development Editor game, visit Haven and press **Y** to follow a herd, **X** to cycle ranges and **U** for the year view. **Left Shift + F2** while following a herd permanently removes all regional wolves on the current planet. The change saves immediately. **P** pauses. The regional census advances on forward solar time, including travel in the system after discovery. Moving the sky back does not undo deaths or repeat meals. The census resumes once time passes the last simulated date. Very large jumps catch up in bounded batches.

The same route owns the IDs, parentage, grazing, kills and deaths used by the atlas and ground view. One ration feeds an adult elk for one twelfth of a year. Meals use monthly steps with a shared forage stock per range. Offscreen hunts are encounters between named animals (see **Animal souls and hunts** below). There is no planet-wide calculation for every blade of grass. Local grazing and casualties in **R** commit on leaving the encounter. R requires a living calf and parent. Reloading does not preserve an unfinished fight frame by frame. Existing inspection and family records use roster births for live ranges. Shore plots, small wildlife, the forest ledger, geological changes and specialized time-lapse views still have separate state.

Normal play stores versioned, checksummed range files in `Saved/SaveGames` keyed by seed, planet, geological age and luminosity. A damaged or incompatible record is protected against overwrite. Offline automation uses isolated worlds. The editor target includes this change. Older standalone packages require rebuilding.

Run **Godgame.Genesis.RangeContinuity** for the paired control, close-up death, zoom and save checks. To compare the same range without searching for an outcome, capture `--world 3 --watch year --years 5 --size 1280x720 --seconds 15` twice with separate outputs, adding `--remove-wolves` to the second call. At seed 48217, all 32 ranges started with 6,958 elk. In the original monthly dice hunt, year three reached 5,800 without intervention and 12,672 after wolf removal, and in year four the latter fell to 1,545. With hunts between individuals (2026-12-19, `Godgame.Genesis.FaunaSouls`): control 6,958, 6,781, 6,484, 6,462, 6,785, 7,425, 8,130, 8,191, 8,312, 7,195, 6,048; wolves removed 6,958, 8,932, 10,543, 12,664, 1,732, 1,318 and about 1,300 after. See the wolf comparison below for the current model. Zero stored grass means new growth is being eaten each step. This is one seed and an aggressive first balance pass.

### Animal souls and hunts (2026-12-19)

**Every range animal has a stored soul.** Each elk and wolf carries a SoulSketcher `FSoul` (the same ten axes and contract as the folk, `Soul.h`), saved with its range and inherited from both parents: a young gets the mean of its mother's and its sire's soul plus a uniform spread (`inheritSpreadQ`), founders draw around their kind's centre (`founderSpreadQ`). Kinds, options and situations live in `Content/Seed/Souls/fauna-souls.json` in the folk's option/situation shape; the code adds named state modifiers (`FFaunaLaw` in `Fauna.h`, `FDayRules` in `FirstDay.h`). Animals keep their inborn soul for life (no drift). A range animal (`FRangeAnimal` in `Migration.h`) is the folk-shared `FResident` (20 bytes, unchanged) plus a sire id and the 20-byte soul, 44 bytes; the range save format is now 3 and older range saves are refused and kept untouched, like any incompatible record. Hares, fish and foxes of a local plot carry the same kind of soul (kinds `small-prey` and `small-hunter`); their old temperament byte is gone, and the wolf family history keeps its founders' whole souls.

**Hunts happen between individuals.** Each month every living wolf weighs hunt against rest through its own soul (situation `wolf-hunger`): hunger is its share of the pack's food plus its leanness; a wound counts against hunting. Each hunter leads one attempt with up to one packmate. A thinner herd is harder to find. The hunters meet six elk and go for the most exposed: young, old, wounded, lame (from the body records) and lean elk stand out, cautious souls notice sooner. The chosen elk answers through its soul (situation `elk-alarm`): an antlered adult may charge or flee; a young with its mother hides or bolts, and its mother guards or leaves. The kill chance comes from the hunters' strength and the victim's exposure and answer. A failed attempt can wound the hunter (charge, guard) or the escaping elk. Every death goes into the range's death ledger (last 128) with its cause and, for a kill, the wolf's id. Numbers live in `FHuntLaw` in `Migration.h`.

**The door for villagers.** `FRangeMap::Within` lists the individuals of one kind within reach of a place on the planet (track, slot, id, distance, age, wounds, hunger), nearest first. `FRangeMap::Threats` lists the wolves near a place that would hunt now, hungriest first. `FRangeMap::Take` removes one animal by id for an outside hunter and records the death as `Taken` with the hunter's id. Places use the same planet-centred metres as `FCrossing::Member`.

Run **Godgame.Genesis.FaunaSouls** (in `Tools/Verify.ps1`). It checks, on the live Haven survey (seed 48217, 32 ranges): (stored) every range animal in the day carries its record's soul and a second viewing shows the same souls; the same seed gives byte-identical range histories, another seed another; save, restore and continue is byte-identical; a format-2 range file is refused and left untouched. (inherited) over 20 years, 10,140 young against the mean of their two parents: bold-axis correlation 0.60, all ten axes 0.70, shuffled pairs 0.00 (three-sigma chance 0.03). The herd grows warier where wolves hunt: mean bold went from -134 to -572 in 20 years with wolves and to -105 without. Most of the push is on the young: cautious calves hide behind their mothers (kill rate 0.53 per encounter) while bold ones bolt (0.76). Per encounter, bold adults die a little less (0.51 against 0.52 for the cautious) because they can charge (0.35 against 0.55 fleeing). (hunts) 22,943 attempts, 19,754 found elk, 10,628 kills, every one naming its wolf and its elk, and exactly as many predation deaths as kills; kill rate per encounter: young 0.57, adult 0.49, old 0.55; sound 0.54, wounded 0.55. Hunting share by hunger quarter: 0.01, 0.72, 1.00, 1.00; by wolf soul tercile 0.81, 0.81, 0.84 (hunger decides, soul shades it). (no seats) a scan of the day's rules in `FirstDay.cpp` finds no cast place; the opening shot only frames the followed young and its mother first. (experiment) see below. (door) a village standing beside an elk finds 164 elk within 150 m, nearest first, takes that one (recorded as `Hunters` with the villager's id) and finds 12 wolves within 3 km that would hunt now. (bad data) four broken rows are refused, each naming `fauna-souls.json`, the row and the field.

| Measured on this PC, Development editor `-game -nullrhi`, no other build or test running | Before souls (`5f98328`) | Souls step (`4963eab`) | Follow-up |
|---|---|---|---|
| per range-year (32 ranges × 10 years) | 0.028 ms (best of 3, 2026-12-19) | 0.041 ms | 0.053 ms |
| per animal-year | 0.12 µs | 0.18 µs | 0.24 µs |
| first day, 44 animals, 960 steps | 56.5 ms (one run, 2026-12-19) | 53.3 ms | 46.3 ms |
| save, per range animal | 20 bytes | 44 bytes | 45 bytes |

The last two columns are best of five, taken one after the other on 2026-12-20 (`Godgame.Genesis.FaunaCost`). The first column was not rebuilt for this window: it is the older measurement, best of three for the range and a single run for the day. The first day did not get slower with the one rule set (53.3 then 46.3 ms; the follow-up's day is cheaper because fewer elk start lean). The follow-up adds 0.012 ms per range-year (+30% over the souls step): the grazing scramble's sort in months the grass is short, and the press-or-withdraw choices. All 32 ranges cost about 1.7 ms per simulated year.

### Animal follow-up (2026-12-20): where each review point stands

Written for the next builder. The code is in `Source/Godgame`: the range step is `FRangeLife::Advance` in `RangeLife.cpp`; its law structs (`FPastureLaw`, `FGrazeLaw`, `FHuntLaw`, `FHuntTally`, `FRangeAnimal`) are in `Migration.h`; the soul choices are rows in `Content/Seed/Souls/fauna-souls.json`, read by `Fauna.h/.cpp` (`FFaunaSouls`, `FFaunaLaw`, `PressOrWithdraw`); the day is `FirstDay.cpp`. Rerun everything with `Godgame.Genesis.FaunaSouls` (the gate, in `Tools/Verify.ps1`) and `Godgame.Genesis.FaunaCost` (timings and a century of wolves, not in Verify). The numbers below are from those, seed 48217, 32 ranges.

**1. Caution has a price: done, measured.** When the grass left cannot feed the whole herd, elk graze it in a scramble whose order is a weighted random draw (Efraimidis and Spirakis), weight = the share of grazing time spent biting, `1 - FGrazeLaw.WatchShare (0.3) × caution`. Plenty of grass costs the wary nothing. A first version capped every elk's intake by grass cover (Holling type II) and starved whole herds to zero within five years once the cover fell; it was taken out. Over 100 years:
- Without wolves the herd grows bolder (island tameness): mean bold -134, +144 (year 10), +250 (20), +344 (30), +417 (60), +470 (100); it is still rising slowly at 100 years, held back only by the inheritance spread. Starvation per 1,000 elk-steps by soul third: cautious 24.1, middle 14.7, bold 12.7 (the wary pay for their vigilance).
- With wolves the herd turns warier while wolves last (-134, -551 at year 10, -445 at year 20) and then follows the wolfless path once they are gone (+47 at year 30, +458 at year 100). Starvation with wolves: cautious 12.6, middle 10.8, bold 10.0, against predation 4.0, 5.4, 3.1 (counted over the whole century, mostly wolfless).
- So there is a balance point only while wolves hunt, and no run here keeps wolves for long enough to see where it settles (point 2).

**2. Wolves choose far away: done; the measurement shows the packs die out.** At a defended quarry (an elk that charges, or a mother that guards its young) the lead wolf and its joining packmate press or withdraw through the same `wolf-crowd` row as the day (`PressOrWithdraw`): nerve = jaw (`NurseryLaw.Jaw`) raised by a packmate's backup, defence = (1 + `FHuntLaw.FormationNeighbours` × herd fullness) × `NurseryLaw.AdultPower`, plus `FFaunaLaw.PressHungerQ` per unit of hunger (also added to the day's choice). Withdraw means no kill and no wound. Results:
- Withdrawal is rare: by soul third, cautious 45 of 3,200, middle 4 of 4,974, bold 0 of 6,035. A hunting wolf is hungry, and hunger plus a packmate's backup outweighs one defender.
- Wolves wounded: 250, 441, 513 by third. Deaths from wounds: 0 (a wound of 0.35 heals 0.08 a month; it takes three in quick succession to kill).
- Hunting share by wolf soul third is still flat (0.84, 0.83, 0.83).
- **The packs die out on their own**: 384 wolves in 32 ranges, 65 in 10 ranges at year 10, 9 in 2 at year 20, none at year 30 (poor ranges, under 222 founding elk, are empty by year 10). Pack mean bold among the survivors rose from 141 to 339 in the rich ranges. Selection on wolves cannot be measured past 20 years. Not checked yet: whether the souls step already lost its wolves this way (it never ran a century), or whether the follow-up's breeding by sex (below) adds to it. That is the first thing to find out.

**3. Sex and antlers: done, proven.** `FRangeAnimal::Male` (1 byte; record then 45 bytes, range save format 4, format 3 refused untouched) is drawn once at birth from a stream keyed by route and id (`Pasture.MaleShare` 0.5; measured 0.501 of 5,228 born). Only a fed adult female bears; a fed adult male of the range sires (rates per female, `AnnualCalves` 0.68 and `AnnualPups` 0.36, are twice the old per-adult rates). Antlers follow the body: `FRangeRules::Antlered` = an adult bull elk, used by the far hunt (who may charge), the day (`FDayEntrant::Crown`) and the herd drawing (`FTraveller::Crowned`, set in `FCrossing::Member`). Before this, antlers came from the slot number (every third place) and a body size, and any adult could be a mother or sire. A herd with no range records draws its sex from a stream keyed by route and place. The founding newborn's mother is now the first adult cow, a bigger and hungrier cow than before; four staged Surface checks that were written against the old mother's body now stage that body explicitly (`StagedDamScale`, `StagedDamFood` in `GlobeChecks.cpp`). Not done: antlers shed and regrown by season, and pack breeding by a ranked pair.

**4. Who is taken, per head: done, measured.** `FHuntTally` counts elk-steps at risk (months a wolf of its range hunts), met, chosen and killed, by class. Chosen per elk met: young 0.54, adult 0.085, old 0.155; wounded 0.72, sound 0.16; lean 0.19, fed 0.17; soul thirds cautious 0.09, middle 0.27, bold 0.36. Once chosen, the kill rate barely depends on the class (0.47 to 0.58), which is why the old per-encounter table looked flat: the selection happens in the choosing. The wounded are 4.5 times as likely to be chosen. The lean barely more (leanness adds only `LeanExposure` 0.5 at three unfed months). "Met" differs by class only because big herds have fewer wolves per head.

**5. Honest costs: done.** Both timings are best of five, in the gate and in `FaunaCost`; the table above.

### Following a wolf and its family

On Haven in the Development Editor game press **Y** for the herd, then **L** for a wolf. The gold arcs mark the individual. Small turquoise arcs mark direct offspring in the same range. **A / D** orbits, the wheel zooms, **P** pauses, **U** changes between close and survey, and **L** or **Esc** returns to migration. **F** advances one grazing interval to the next feeding ground and pauses. Resume with **P** to see which animals give chase. **Space** advances the planet a year and pauses. This advances life on your save, including deaths. **T** advances to the brightest local time within one rotation and pauses. It uses the real sun and calendar. There may be no daylight during polar night.

| To follow | Controls |
|---|---|
| Another wolf, range or migrant | Left / Right, X or M |
| A known birth | G, number, Enter. N cycles other matches. For an exact match type the birth range, a period, then the number. |
| Dam or sire | 1 or 2 |
| A child or later descendant | Tab switches between all direct offspring and living descendants, nearest generation first. Click a row or use Up / Down and Enter. B goes back. |

On a fresh Haven survey at seed 48217, advance four years and enter **G 32.240 Enter**. Look for a migrant with a living child. After a death the survey holds the last range and the family stays open. You decide which surviving animal to follow. Other histories can end without a living descendant.

The file retains every living wolf and the latest 1,024 completed lives per range. Earlier omissions, including gaps from previous save formats, show as incomplete. Selection and camera history are session state. The archive test found 941 completed lives at year 20, 36 bytes per record in memory, and a 1,914,325-byte range file including elk. The retention test reached the cap at step 5,280 and reloaded with the gap recorded.

The response panel covers the local pack. Distance is from the selected wolf to the nearest elk. The herd narrows in woodland. Calves favour their mothers and adults seek company while keeping space. Elk check daylight, facing, terrain, trunks and footfalls. A sighting alone need not cause flight. Closing speed, temperament and distance affect flight and a frightened elk can alert neighbours. Travel reconstructs spacing from the current passage. On leaving a detailed encounter, an elk also retains a perceived threat point until the alarm expires.

Use **− / =** to run one second, one minute or one hour per second in the wolf and resident views. **P** pauses. **Space** advances a year, **F** the next grazing interval and **T** to daylight. These controls advance the same clock. Skipping time can skip over a whole chase.

Run `Godgame.Genesis.WolfLens` for the camera, live tracking, alarm, succession and unwatched control. For an isolated capture use `python Tools/capture.py --world 3 --watch wolfkin --years 4 --wolf 89064948 240 --seconds 0 --size 1280x720` with the editor path as described below. The capture accepts a stable route key instead of a survey index. Add `--wolf-kin 1` for the first child or `--wolf-kin -1` for the first living descendant. Add `--wolf-daylight` to take the same daylight action as **T**. For a specific passage, use `--wolf-seconds` instead of `--wolf-daylight`. It advances the same simulation clock by up to 86,400 seconds before attaching the camera.

On the fresh survey #240 moved from range 32 to 04 in year three and had two living children at year four. At death in year 17, #240 had five children and three living descendants. Selecting a survivor took the camera to #1055. Watched and unwatched histories matched. Existing saves have their own families.

### Wildlife on a live crossing

**E** opens the evolutionary observatory while following a wolf. The camera follows one living resident by its birth route and original ID across ranges. Use **Tab** to switch between hares and foxes, **Left / Right** to browse, **1** for a local living parent and **2** for a local living child. Advance one interval with **F** or one year with **Space**. After a move, the charts reset to the new range. They compare living bodies now with those present when you opened the panel. A shift includes births, deaths and chance. It cannot establish adaptation by itself. If the selected animal dies, its replacement gets a different ID. **E** or **Esc** returns to your wolf, even if it moved. Add `--observe grazers` or `--observe hunters` to the wolf capture below. On the fox page, range totals count small hunter kills, successful scavenging trips, gifts and kit shortfalls. A shortfall is a request for help before upkeep. The same kit can need help in several intervals.

Gold marks your wolf. A turquoise number identifies its quarry within the range. The right card shows the prey’s current response, parent ID if known and inherited adult build relative to the reference size of its body plan. A growing animal may still be much smaller. **F** visits the next pasture regardless of whether a wolf is hungry or successful. To observe a hunt after the first minute on a fresh Haven use `python Tools/capture.py --world 3 --watch wolfkin --wolf 94546791 244 --wolf-seconds 61.6 --seconds 9 --size 1280x720` with the editor path described below.

A crossing starts with 28 hares, four foxes, and the local elk and wolves. These founders and their descendants have saved identities, parents, souls, injuries, reserves, bodies and feeding sites. A single parent passes on its coat pattern, build and soul, with bounded variation. The same inheritance code runs in the ecology plot. A larger build increases sprint speed, eye height, bite reach, meal yield and upkeep. Land meshes now use encounter size, including growth. The art still uses two small land body plans.

A young animal starts at its parent’s feeding site. The parent keeps food in reserve before breeding and can spend surplus on a nearby dependent. SoulSketcher weighs guarding the young against leaving, using need and hunger. The transfer costs the parent exactly what the young gains. Young can walk toward a remembered caregiver while nearby. Each fed adult can invest in offspring. Hunting families compete for den space with other hunters. Grazers count as food prospects. Only independent hunters count towards demand for prey. Kits still occupy space. Empty slots are reused before growing the roster. A vacant slot alone cannot cause a birth.

One short encounter opens each monthly grazing interval. Wolves and small residents retain their last positions relative to the moving herd. After the burst, exertion and food reserves affect rest. Hunting wolves weigh feeding marks, shelter and travel cost when approaching another patch. In `TrailHabitat.h`, open track and sheltered margins respond differently to the planet's seasonal sunlight, sampled from the existing orbit with the route's latitude and green-up delay. Body build and stride influence which patches are profitable. Grazers share each patch, disturb browse by trampling and debit the same grass as elk. A sheltered animal is harder to see and its own movement produces footstep noise. Recent meals, hunger and escape influence future feeding grounds. These sites move with the herd. During the next hour, the simulation solves when travelling bodies enter alarm range along their rest and travel paths. At that instant both sides can perceive, miss or ignore each other. Facing, patch cover and footfalls matter. A passing threat can trigger flight even if it declines the hunt. A hunter can abandon a losing race. Each body can commit to one reactive burst on this leg. The final site check can still cause a retreat. A broad pursuer pays extra travel time through the sheltered margins of a smaller quarry’s patch. The model uses average terrain resistance, without resolving individual branches.

After the first search and escape, surviving animals can travel again. Hungry hunters can follow recent grazing marks within their local search radius. Families can head for home and an animal with a remembered threat can decline to double back towards it. A feeding opportunity can come to a stationary hunter. Reserves affect how much of the remaining interval an animal can afford to wait. The event queue solves approaches along the new paths out to the next grazing boundary. A second interruption ends this outing. Between events the herd keeps moving, and grazing, breeding and upkeep still settle monthly.

The wolf sheet and observatory report time remaining on recent contacts. Each saved contact holds a perceived point, a danger flag and an expiry. Reopening the encounter requires fresh evidence to identify the animal. Crossing to another range clears local coordinates. The region save now writes GRAE and still reads GRA4 through GRAD. The new feeding totals start at zero on upgrade.

At the annual crossing, newly mature animals and hungry older residents with no dependents can weigh a move against staying. They compare food per competitor on connected ranges, with a penalty for distance. A successful move costs reserves for travel and settlement. Small residents can make one inter-range move in their lives. A migrant retains its body, birth identity, natal parent number, learned alarm and soul. Its old local feeding memory and caregiver number expire. The observatory shows the home patch's habitat fit, seasonal change in browse, range arrivals and departures. Migrants show their birth range and number.

Longer inherited strides increase sprint speed and maintenance costs. Following a hunt, hungry neighbours can walk to nearby remains and spend time feeding. Earlier arrivals may leave less food for followers. A pack hunter takes only what its jaw can process over the handling time. Its share is credited once. The rest stays with the carcass until another animal eats it or the normal decay step recycles it.

Run `Godgame.Genesis.Gait` to sample the three stock wolf and elk shapes at each detail level. Distance drives a walking cycle or a faster, paired running gait. During a recovery wait or a detailed rest the limbs fold and the chest rises with simulation time. On the smaller procedural bodies, a fox changes from alternating feet to paired reaches and a hare pushes off with its hind legs. To see a whole opening hunt and recovery on seed 48217, take 22 seconds from `--world 3 --watch wolfkin --wolf 278638876 228`.

### Ground contact, bites and carrying

On the opening hunt above, watch wolf #228 from about six seconds. **Biting** and **Struggling** identify a living grip. The trail resolves pressure after 0.90 seconds within the handling window. A hunter that loses the grip earns nothing. **Eating** begins once the victim has died. An interrupted save retains the two resident identities and elapsed bite time. This is a short, event-driven encounter. The detailed encounter also models injuries, interception and rescue.

An elk mother can pursue a captor. A landed kick can break the grip. A jawed parent fleeing a threat can take a dependent home if the youngster is close enough and light enough, and home lies away from danger. Hunters can take a portable carcass home after meeting immediate hunger. Carried bodies stay in their own roster slots. The renderer attaches them to the posed jaw or the smaller hunter's muzzle. A protected dependent takes no bite damage. Dropping a carcass preserves the remaining meat.

The opening feeding patch stays fixed as the herd passes. Living travellers catch up at walking pace after the search. Remains retain their stopping point. The inspected rig uses up to four surface samples to adjust paw height on slopes. This correction preserves the swing of a raised foot. It does not solve joint angles or collisions against individual rocks.

Detailed strides limit turning by lateral force, speed and load. Distance, uphill work and acceleration consume the existing food reserve. `StrideWork.h` gives the game calibration for muscle, fat equivalent and kcal. These are estimated from size, condition and food. There is no independent body-composition inventory. The trail still integrates coarse travel costs over longer intervals.

In the ground-contact run on seed 48217, the wolf and carcass each drifted 0.000010 m between 0.1 seconds before the transition to search and five seconds after it. The first century ended with 2,009 hares and 17 foxes in two occupied fox ranges. With wolves present, fox counts at year 1,000 were 18, 0, 0, 7 and 0 for the five test seeds. The paired runs without wolves ended with 276, 262, 235, 265 and 236 foxes. Removing wolves changes the food web as well as direct predation.

Headless timings from `codex-continuity-jaws2.log` and the earlier `codex-continuity-verified.log` use the best of five runs.

| Workload | Earlier | Ground contact |
| --- | ---: | ---: |
| 32 ranges, ten years | 213.62 ms | 208.50 ms |
| 101 subjects, 960 detailed steps | 299.99 ms | 373.64 ms |

The two detailed encounters had different outcomes, including zero versus one elk death. These are whole-simulation timings. They cannot isolate an individual rule's cost. Neither measures rendering.

### Diet and the introduction experiment

Press **E** on a live crossing. For hares and foxes the left panel shows inherited plant and meat yields, plasticity, current acclimation, lifetime raw intake in reference meals and four fractional reserves. The right panel counts pasture rations recovered on this range. Meals improve subsequent digestion in proportion to plasticity. Acclimation fades every grazing interval. Offspring inherit digestive capacities with variation and start without their parents’ practice. Wide diets and flexibility increase small animals’ upkeep.

`Diet.h` supplies two food profiles. Protein, water, minerals and trace reserves supplement the existing energy budget. A detailed bite uses the plant’s own silica, iron and sulfur uptake. Monthly grazing uses average leaves. Elk and wolves consume pasture and pack shares respectively, with nutrient depletion affecting eligibility to breed. Wolves settle meat through the pack stock once. Hungry small grazers can scavenge, and hungry small hunters can browse. Both weigh the return through their souls. Active pursuit still requires a hunter body. Unclaimed small bodies and a share of undigested browse return to pasture as space opens. This is partial recycling, with no closed elemental cycle.

Run `Godgame.Genesis.FaunaCost` and filter for `Introduction`. On copies of Haven, remove every wolf and all but one small hunter. Compare the same founder at each site with its ordinary gut, a broad rigid gut or a broad flexible gut. Both broad founders start at 192/255 yield on both foods and differ in plasticity and its upkeep. Descendants can mutate. The control with no hunters had 3,064 small grazers and zero kills after 100 years.

| Starting range | Ordinary line | Rigid line | Flexible line | Ranges occupied by flexible line | Small grazers with flexible line |
|---|---:|---:|---:|---:|---:|
| 01 | 28 | 30 | 26 | 4 | 2,880 |
| 09 | 55 | 48 | 46 | 6 | 2,778 |
| 17 | 8 | 0 | 0 | 0 | 3,061 |
| 25 | 0 | 0 | 5 | 1 | 3,026 |

Counts are living hunters at year 100. Each trial starts with the first hunter on that range. Geography and founder both vary across rows. The experiment uses the existing single-parent small animal reproduction rule. This makes establishment from a lone founder possible. At year zero, the control and all introductions have the same 896 hares. These four cases cannot establish a general advantage or predict compatibility on another planet.

A hunter weighs hunger, injury, body size, danger, meal value and distance. A resting quarry can start running when an approaching hunter enters its alarm radius. The strike must still be in reach after windup, with reach scaled by both bodies. The winner must survive handling to bank the meal. Wolf meals enter the pack’s shared reserve before the monthly elk hunt. Wolves under six grazing intervals old cannot hunt or assist.

**R** from herd view opens a detailed encounter at 20 steps per second. Press **N** or **Space** after 48 seconds to continue. Leaving commits the elapsed time, food, injuries, deaths and remaining cues once. This can change history. Following a wolf alone leaves it untouched. The travelling intercept uses a mean burst speed and patch cover. Individual obstacles are resolved in the detailed encounter. Monthly elk hunting uses exposure on the range.

In the encounter, adult reference speeds are 9.2 m/s for pursuit and 11.4 m/s for flight. Turning, acceleration, braking, injury, wind and reserves affect actual movement. Food and the weakest nutrient store affect focus and recovery. Ground sight starts at 240 m in daylight and 55 m in darkness. Terrain, rocks, standing plants, eye height and crouching affect the line between two bodies. **F1** shows sampled sight to a calf. Plot-based flyers scan downward through a 142° cone with at most six candidate rays per tick. Terrain, trunks, crowns and boulders can block them. They still hunt within their own ecology plots.

In the live encounter, a hunter that loses sight can follow its last observation and search into the wind. Each moving animal leaves ground scent, sampled about once per metre. Up to 768 marks fade over 12 seconds on dry ground or 2.4 seconds in rain. The nose checks every 0.4 seconds, reaching up to 6 m downwind and 3 m upwind. The mark stays where the animal stepped. Marks last only in the encounter. A remembered location can survive exit. While pursuing, searching or fleeing, animals compare short routes when the direct path is blocked or costly. The next three cells can reveal water, steep ground, shelter or an obstacle. A long barrier can still trap an animal.

Run `Godgame.Genesis.Biosphere` for hunts, competing claims, family transfers, seasons and detailed settlement. Across 32 ranges the opening sample had 72 pack catches, 156 escapes and 38 delayed flights. After the first search, 134 interrupted paths resumed, the later leg recorded seven kills and 18 pursuit paths began beyond day one. Those are separate counts. Daily advances, a single grazing interval and a mid-interval reload produced identical archives at settlement.

The first year recorded 690 pack kills of small animals including 52 small predators. A grazer ate carrion in month ten. Opposite seasonal inputs changed 150 homes and 623 reserves. There were 48 crossings and a peak of 43 small residents on one range. A separate 48-second encounter recorded two deaths and 2.0217 units of meat eaten by wolves. Returning immediately retained 79 unexpired locations without identifying the target. Foxes returned to previously empty ranges eight times in a century.

Run `Godgame.Genesis.Scent` for matched trials with and without a trail, self-exclusion, weather, wind and a crowded scent field. `Godgame.Genesis.Pursuit` checks open ground, steering around a rock, water, grade, cover and the expiry of information about hidden prey.

### Wolves across the ranges (2026-12-20)

In the original Haven century the elk fell to roughly 1,300 from 6,958 founders. A wolf searching at that density could find prey at most about one time in five on a typical range, and a successful encounter could still end in escape. The old ration took 0.42 elk per wolf each month. The run recorded 9,409 kills across 24,881 wolf-months, 185 pups and 569 deaths. Once a pack lost all its mates there was no way in from another range.

The existing pasture law in `Migration.h` now lets more grass grow back after close grazing. Its seed bank term rises from 0.025 to 0.115. An adult wolf eats 0.28 elk per month and the young need 60% of that. The range keeps meat left over after full portions, including half the food value of elk that died naturally while grazing and a quarter from elk that starved. Local packs share this stock. No meat arrives from outside the range.

Elk births can expand the herd. Two founder packs of six start each range. A full pack can form a new den when two fed adults choose to disperse, another pair stays and meat and elk supplies can support expansion. Empty dens can be reused. Each pack of up to six can breed once a year if it has a fed adult of each sex and room. One pair takes up to four chances at a pup, 75% each, with both parents recorded. Young adults can follow a clear overland path of up to 1,200 km between the closest surveyed trail points. Older unpaired adults can change packs locally. Hunger, space and a possible mate affect the offer. Boldness and lawfulness weigh staying against leaving through `wolf-trail` in `Content/Seed/Souls/fauna-souls.json`. Losing the last wolf everywhere ends the population, including in an older world where that has already happened.

At the annual boundary all ranges finish grazing and breeding before dispersal. A wolf carries its birth route and birth ID as well as the new local ID. Its parents refer to the birth route. GRAC adds the last local positions of wolves and small residents plus destinations, departure times and paces for open journeys. GRAB adds 35 bytes per resident for digestion and two doubles per range for recycling. The core elk or wolf record in GRAB takes 80 bytes. GRA4–9 and GRAA imports initialize digestive traits from local keys and IDs with no remembered meals. GRAA saves seasonal state, small resident crossings and birth keys, and accepts GRA4–9. GRA9 adds stride, learned alarm, feeding memory, caregiver identity and outstanding journeys. GRA8 retains inherited bodies, local feeding sites and delayed flight. GRA7 imports keep the small residents and recover builds from the original IDs. GRA4 to GRA6 acquire their first small residents on import. Run `Godgame.Genesis.FaunaSouls` on Genesis for monthly, batched, save and resume, identity and removal checks. Add `Godgame.Genesis.FaunaCost` for matched centuries. Draws 3 through 6 change the route random streams on the same geography.

Haven, seed 48217, 32 ranges. Each cell shows wolves / ranges with at least one wolf after 100 years. The survey found 20 clear connections linking 21 ranges. A lone wolf counts as present.

| Rules | Original draw | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|
| Original pasture and food, with or without either change | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Revised pasture and food | 0 / 0 | 0 / 0 | 0 / 0 | 4 / 1 | 0 / 0 |
| Also allow movement | 39 / 9 | 9 / 2 | 0 / 0 | 29 / 6 | 7 / 3 |
| Instead allow pair litters | 15 / 3 | 7 / 2 | 2 / 1 | 10 / 5 | 12 / 2 |
| Both movement and pair litters | 238 / 23 | 184 / 19 | 236 / 24 | 214 / 22 | 203 / 20 |
| All wolves removed, either food setting | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |

The original draw recorded 664 wolf crossings and 5 returns to empty ranges in a century. After 100 years, 1,928 hares and 17 foxes remained. Mean adult build moved from 1.026 to 0.823 in hares and from 1.022 to 0.911 in foxes. Mean stride on the 0–255 scale shifted from 128.14 to 66.03 and from 131.73 to 199.35 respectively. The run counted 9,988 scavenging meals, 215 gifts and 936,382 completed feeding-site returns. Drift and selection can both contribute.

| Foxes at year 100 | Original draw | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|
| With wolves | 17 | 8 | 0 | 8 | 0 |
| Ranges still occupied | 2 | 1 | 0 | 1 | 0 |
| Wolves removed | 267 | 289 | 290 | 287 | 273 |

Run `Godgame.Genesis.FoxCohort` on the fresh survey. Each birth is followed by its original range and ID, even after migration. The two current runs share the same starting conditions except for removing wolves at the outset. The earlier figures were measured on 1087d33 with the same counters. These are cumulative counts over the first century of the original draw.

| Fox measure | Earlier | Current | Current without wolves |
|---|---:|---:|---:|
| Births | 687 | 717 | 4,373 |
| Reached maturity / births with four intervals of follow-up | 560 / 684 | 579 / 716 | 3,667 / 4,363 |
| Deaths before maturity from predation / starvation | 117 / 2 | 126 / 2 | 641 / 9 |
| Fed enough to breed / adult decisions | 11,263 / 39,205 | 10,613 / 32,158 | 115,966 / 318,344 |
| Adult decisions failing the energy / nutrient check | 27,938 / 4 | 21,435 / 110 | 198,671 / 3,707 |
| Fox kills / successful scavenges | 11,722 / 903 | 9,808 / 1,821 | 93,148 / 18,505 |
| Gifts to kits / shortfalls before help | 118 / 1,275 | 117 / 1,172 | 892 / 6,262 |
| Foxes killed by wolves / by other small hunters | 245 / 50 | 357 / 65 | 0 / 661 |
| Adult starvation deaths | 339 | 278 | 2,312 |

Most young survived to maturity. Of the 1,172 kit shortfalls, 874 occurred beyond the caregiver's reach and 43 had no local parent. Among the 156 young foxes that survived the hunts in their first independent interval without eating meat, 43 died at settlement. This accounts for 43 of the 44 settlement deaths at that age. The year-100 census reconciles 128 founders plus 717 births minus 422 predation deaths and 406 settlement deaths, leaving 17 foxes in two ranges. The share of adult decisions eligible for breeding rose from 28.7% to 33.0%, but there were fewer adults able to try, and more were killed. Counting births alone hides the decline in occupied territory.

The paired `FaunaCost` extensions advance the same five draws to year 1,000, with and without wolves. All ten histories reached 12,000 monthly steps with balanced ledgers at each century check. Foxes remained in two of five draws with wolves and all five without. The previous build retained foxes in one of five with wolves and all five without. Draws 4 and 6 were already empty at the first census in year 100. Draw 3 lost its last fox in year 962. This comparison includes competition, changes to prey and direct predation. Five draws on one geography do not predict a universal extinction rate.

| At year 1,000 | Original draw | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|
| Wolves | 182 | 189 | 197 | 203 | 204 |
| Foxes with wolves | 18 | 0 | 0 | 7 | 0 |
| Foxes without wolves | 276 | 262 | 235 | 265 | 236 |
| Hares with wolves | 2,293 | 2,172 | 2,273 | 1,991 | 2,044 |
| Hares without wolves | 1,418 | 1,446 | 1,713 | 1,543 | 1,336 |

With movement and pair litters, 5,946 elk lived at year 100. They averaged 5,618.6 in years 76–100, against 5,931.3 without wolves. Elk starvation deaths fell from 80,196 without wolves to 36,249 with them. Removing wolves led to a boom and crash from 6,958 elk to 12,897 at year four and 5,928 at year six. Paired counts with wolves were 6,958, 9,112 and 10,685.

In `Saved/Automation/codex-continuity-verified.log`, `FaunaCost` measured 213.62 ms for ten years across 32 ranges, 0.6676 ms per range-year and 2.013 µs per animal-year including small residents. The detailed encounter with 101 subjects took 299.99 ms for 960 steps, or 3.094 µs per subject-step. The earlier 1087d33 measurement was 144.18 ms (1.379 µs per animal-year) and 299.25 ms for 101 detailed subjects (3.086 µs per subject-step). These best-of-five headless Development measurements on the i7-13700KF exclude rendering and survey. Other CPU activity overlapped the run and rosters differed. This compares simulation cost. Frame rate is unmeasured.

The century check balances 384 founding wolves plus 3,945 births minus 3,479 natural deaths, 612 starvation deaths and 0 deaths from wounds, leaving 238 wolves. Transfers cancel across ranges.

## Folk up close

Visiting a village shows every living person as a flat disc on the ground: one disc per person, none for the dead, smaller for children. A disc is a **marker, larger than a body** (6 m wide for an adult, `FFolkNearLaw::AdultMarkerM`), so a person can be found and counted at a glance. Nothing here is decoration. Each disc stands where its person's current task, household and the local sun put it:

- **Layout** comes from the village's key and site facts, the same every time: homes on a spiral round a commons (one home per household: a couple, their children and any child they keep share one; a single adult has their own), places for teaching, making and building at the commons, foraging ground in a ring past the homes, a spot for each nearby source the village has found further out, and an exploring spot beyond.
- **Where a person is**: foraging on the foraging ground, gathering or studying at that material's source, making, building or teaching at its place, asking, sharing or giving at the commons, exploring at the edge, resting at home. A learner stands beside their teacher, a child fed by a parent or keeper beside them, the younger of a courting pair beside the elder, halfway between their homes. At night (the local sun below the horizon) everyone is at home: a household is put down together, adults first, each person at the free spot nearest its home, so a large household fills the room round its home.
- **Countable**: people who share a place fan out. In order of id, each group (a person and whoever stands beside them) takes the free spot nearest its place, so discs at most touch (`PackGapM` apart). Which spot inside a place a person gets therefore follows from who else is there, not from anything they do.
- **Motion**: when a visit starts everyone is already in place. When the simulation gives someone a new task, or night falls, their disc walks to the new spot at 8 m per real second (`WalkMps`); discs may cross while walking. The view only reads the folk map; it never writes it or draws from its random streams.

**The picture.** The discs are drawn by the HUD in exactly the legend's colours, by day and by night, each the projected ellipse of a ground circle with a thin dark rim (`RimU`); there is no lighting or shading on them and no asset to cook. The close view opens coloured by what people are doing; **C** cycles doing, hunger (unfed days), standing, regard toward the selected person (offered only while someone is selected), nothing, house (the nine largest houses, the rest grey), regard toward the house (with a house shown), mood. In the close view the panels fold to slim strips in a top band beside the legend, and the camera height and aim are fitted so the layout's whole outer ring sits in the open part of the screen (`CloseLookDeg`, `BandU`, `FitGapU`, `FitMarginM`). **I** brings the full panels back. **V** switches to the overview and back. The selected person has a ring with their number; **Tab** still cycles people. While the panels are folded the god acts stay as slim key chips in the left strip; the fold hint is not shown in the overview.

**Watching one person.** In the close view:

- **Point** at a disc to see a tag: number, age, what they are doing. **Click** selects the person under the pointer (the disc drawn in front wins where discs touch) and the journal follows them; a click on empty ground clears the selection.
- **Wheel** zooms between the fitted view (the box round where people actually stand, start and goal of every walk, `FitMarginM` past the outermost) and the near view, where the farthest adult in the open area is 29 px wide at 720p (`NearAdultPx`). On screen an adult disc is never narrower than 14 px (`AdultFloorPx`); children keep their share.
- **Pan** with **WASD**, a left drag (more than `DragPx` before release) or a right drag. Panning stops at the layout's edge.
- **F** follows the selected person at the near zoom, keeping them at the centre of the open area as they walk (`FollowRate`); **F** again or **Esc** lets go.
- **Family.** With someone selected, lines run from them to their partner, mother, father, each living child, the one who keeps them or whom they keep, and whoever they are acting with now (teacher or learner, the one they court, a child they raise), plus anyone whose answer to their asking is in today's event ring. Every living member of their house has a white ring. Each kind of line has its own colour, a dark outline so it reads over discs and ground, and a legend row with its count; the legend's second line is the card: living children, living parents, house size, and how many of the house's line are dead (from the village's ledger of the dead). Every line is a link stored in the folk map between two living people; nothing is inferred.

**Ties and things happening.** With someone selected:

- **Regard lines.** A line runs to everyone the person holds a stored tie toward (solid) and from everyone who holds one toward them (dashed): orange when the regard is warm, blue when cold (apart for every common colour blindness), wider and more opaque the stronger (`WebU`, `WebMinU`, `WebAlphaMin`). The regard is the one the simulation reads (kinship base plus the stored part, faded to today). The tie list is read when the person, the day, a god act or the list changes, not every frame. **L** switches the lines between family, regard and both. The legend counts each kind; the card adds standing and place in the village, how many regard them warmly and coldly, and the god they believe in (a god tie at or above the ties file's `believe` word), if any. A person's label goes through `FolkLabel` (ids until names are stored).
- **Colour by standing**: a sequential scale from dark purple (least) to yellow (most), five steps of equal width between the village's lowest and highest standing, with the numbers in the legend; the village's leaders list also gets a white pip above the disc. **Colour by regard toward the selected person**: a diverging scale, purple (cold) through pale grey (within `RegardNeutral` of zero) to orange (warm), the steps cut at the ties file's `resent` and `close` words; close regard also gets a dark dot in the disc and resent regard a dark bar, so the ends do not rest on hue alone.
- **Things happening.** Every event of the village's latest day turn (the simulation's `LatestDayEvents`) comes through a queue: new events join it in `HappeningOrder` (death, birth, god act, seizing, pairing, taking in, inheritance, injury, illness, recovery, giving, refusing, discovery, lesson, grudge, bond, making), each kind after those of the same or higher rank, and leave it one at a time, `HappeningGapSeconds` (0.4 s) apart, while fewer than `HappeningsShown` (10) marks are up. An event whose people are not all in view, or that names nobody, leaves at once and is counted; a mark lasts `HappeningSeconds` (4.5 s, the last 1.5 s fading): a ring at each person it names, a line between two, and their names with a few words (`Osost Elmby, Neline Underford: gave 5.5 food`, `refused`, `born, a girl`, `hurt: right foot`, `died: injury, ... failed`, `lesson: Aromatic`, `god 1: Plenty` at the village centre). When the next day's events land, whatever still waits is dropped and counted. No time of day is shown: the simulation notes a whole day's events at the day turn. Words that would overlap move down a row.
- **Watching time pass.** **-** and **=** step the village's day rate through x1, x4, x16 and x64 (`DayRates`), shown in the legend and the key bar. The rate takes the planet's own clock step (`TickDay`) more times per frame; the folk map follows the clock by whole days, so a rate changes only how soon things happen. **P** pauses as before.

**Houses and dynasties.** **B** shows the selected person's house (again to hide it). Everything comes from the house founder id each person and each ledger row carries, the stored mother and father, and the partner slot:

- **On the ground** the house's living members keep their white rings, ivory descent lines run from each living parent to each living child of the house, and the founder, if alive, has a gold diamond beside their disc.
- **The tree** fills a panel along the bottom (the open area shrinks above it): the founder's generation on top, each person below their parent of the house (the mother if she is of the house, else the father), partners side by side with a pink line (a partner from another house is drawn beside them with a grey ring and does not count as a member). The living are filled discs in their current circle colour, the dead hollow; the selected person has an aqua ring. At most `TreeNodes` (120) members are drawn: the selected person's line up, the founder, the living, the dead ancestors of the living, then the other dead, latest death first; the header says how many are not shown. **Click** a living node to select that person on the ground; **point** at a dead one to read their ledger row (born, died, age, cause and failed part).
- **The card** beside the tree: founder (living or dead), living members, dead in the ledger, generations, the house's standing (the simulation's `HouseStanding`) and its rank among the village's houses, how many people hold a warm or cold tie toward the house, which houses its members resent and which houses resent it (regard at or below the ties file's `resent`), and the heirs of the selected person today by the simulation's own rule (`FFolkMap::Heirs`; when the ties file names no heirs, inheritance goes to the granary and the card says so).
- **Houses of the village.** Coloured by house, the legend lists the leading houses by standing (standing, living members) in the circles' colours; clicking a row selects its most regarded living member. With a house shown, **C** offers **regard toward the house**: the diverging scale and marks of regard toward a person, for everyone who holds a stored tie toward the house; the rest are pale and counted in the legend.

**The mind on the circles.** Names come from the simulation's name functions (`FolkName`, `FolkHouse` through `FolkLabel` and `FolkHouseLabel`): "Mira Velkwick #6602" where there is room (labels, tags, cards, the dead's ledger rows), the bare name where there is not (event marks, heirs after the first, names under tree nodes), "House Mosscroft" on the house card and in the houses list. With someone selected:

- **The card** at the right, below the top band (`CardU` wide; the fitted view centres in what it leaves open): name, mood as the simulation's word (`FolkMoodWord`) and the number (`MoodOf`), every felt row of `folk-needs.json` by its `label` as a bar of its level now with a white tick at the level that wakes a decision (`Wake`), the pressing ones first in orange; then **remembers, still felt**: the memories whose faded feeling is not zero, strongest first, in the memory row's own words (`FolkRemembers`), with the feeling; at most `CardMemories` (6) and any about the dead, the rest counted.
- **Colour by mood** on **C**: a diverging scale from brown (low) through pale to teal (content), cut at `MoodCuts` shares of the mind file's mood scale (-25, -7, 3, 13 at scale 50); the legend gives each step's numbers, the village's range and how many are very low, and the very low also get a light bar across the disc so the end does not rest on hue alone.
- **Memory lines** are a fourth state of **L** (family, regard, both, memories): a line to each living person a still-felt memory is about, from the strongest memory about them; fond solid green, painful dashed red, wider the stronger (`RecallU`, `RecallMinU`), with the far end's words at the far end (`FolkRememberedBy`: "fed Alwyn, 2 times", "taught Osum Mossmere, 8 times or more"). Memories about the dead get no line; the legend counts them and the card lists them ("lost Selaka Blackford #13678, their child").
- **The tree panel** zooms with the wheel while the pointer is over it, about the pointer, up to `TreeZoomMost` (8x), and pans with a left drag on its empty ground; once neighbours stand `TreeNameMinGapU` apart each node has its given name under it.

Event words now keep clear of the selected person's label (the label and ring are reserved first and words move down), and a selected leader's pip stands above the selection ring.

**The aquarium points at stories.** One wording for events: the feed, marks, headline, log and the dead's ledger rows all call `FolkEventWords` (`FolkWords.h`, moved unchanged out of `FolkView.cpp`'s anonymous namespace with the death words, `FolkPlanOf`, `FolkPartName`, `FolkTieName`, `FolkWhole`). Marks are that sentence without ids, doer first ("Branric Underbarrow gave food to Yoro Underbarrow"), placed beside the doer and moved to the nearest free row up or down until clear of every other word box (`Settle`; memory words at the far end of lines too).

- **Stories to watch** on **O**: a panel at the left (`StoriesU` wide; the fit moves right of it) with one person per row of `FolkNearLaw.Stories`, a table of id, what it reads and its heading: lowest and highest mood, freshest grief (strongest felt bereavement memory), most esteemed (earned standing), most resented (stored ties toward them with cold regard), hungriest household (unfed days summed, its hungriest member speaks), lost their provider (a child's strongest felt orphaned memory), newest parent, newest pair (latest pairing memory of a living pair), best connected (ties held plus toward), loneliest adult (fewest ties, then the `company` need, a need id in data), oldest living, head of the leading house. A row nobody fits is skipped; each row takes its best fit not already listed, and repeats someone only if nobody else fits ("again"). Each line states the fact with its number, in the memory row's own words where there is one. A click selects and follows. Built again only when the village's day, memory list, tie list, living count or god acts change.
- **Today in the village**: the legend's next row counts the latest day's events by kind (`KindWords`, in `HappeningOrder`) and names up to `HeadlineDeaths` (2) of the dead with age and cause from the ledger. While days run above x1, a second row totals every day since the rate was raised ("since day 812 at x64, 5 days: ...").
- **Their days**: while someone is selected the view keeps every event of each day's list that names them, newest first, with the day, and the card shows the latest `CardLog` (6) under "their days, watched since day N"; days that turned without the view reading them are counted. It is the view's, not saved, and starts again with another selection.
- **The card's needs** show only the rows the needs file flags `felt`, under their `label`.

**Circles: the groups that ties already make.** A circle is read, never stored: in one village, two living people are joined when each regards the other at or above the ties file's `close` word (300), kinship base included (the same `Regard` the simulation reads), weighted by the weaker of the two. Communities are found by **label propagation** (Raghavan, Albert and Kumara 2007): everyone starts with their own id as label, then, in id order, takes the label with the most summed edge weight among their neighbours (ties to the lowest label), for up to `CircleRounds` passes; each label's connected parts are the circles. It was chosen because it is near-linear on a sparse graph, has no resolution parameter to tune, and made deterministic by the fixed order it repeats exactly; Louvain was kept in reserve for the case of one blob (a circle holding more than `CircleBlobShare` of the living), which never happened (0 blobs in 10 villages). A circle needs at least `CircleMinPeople` (3) people from at least `CircleMinHouseholds` (2) households, so a household alone is not a circle; everyone else is **on their own**. Pairs are taken from the stored ties plus the kin pairs whose base reaches `close` (partners, parents and children at 400 to 500; siblings and house only if their base reaches it). Identity carries over days by shared members: an old circle keeps its id in the new circle holding more than half of it, the largest overlap first, so colour and name stay; a circle is named after its **hub**, the member who receives the most close regard from the others in it ("the circle around Calwen Reeddale"). **Splits** (an old circle with two or more parts each holding at least `CircleEventShare` of it and at least `CircleEventPeople`), **merges** (the reverse), **new** circles (a fresh id with no such part of an old one) and **ended** circles are kept as the view's history. Circles are built again only when the village, the day, the tie list, a god act or the living count changes.

- **Colour by circle** on **C**: the `Tints`-1 largest circles each have their own colour (kept across days while still free), the rest share pale "other circles", those on their own are grey; members get a soft halo and translucent lines along their close pairs, under the discs, so it reads at night and with 300 people. The legend names the top circles by hub and size.
- **The circles panel** on **G** (the left side, shared with Stories: one at a time; **O** and **G** swap): a note that circles are read from mutual regard, the count and how many are on their own; per circle its colour, "around" the hub, size, houses, mean mood (`MoodOf`), the two soul axes whose member mean differs most from the village mean, in the axes file's pole words with the difference ("leans Warlike +322, Cautious -259"), and its hungriest household (unfed days summed) or "none unfed". A click on the row shows the circle: the view fits its members, draws only its close pairs, stronger and outlined, and fades everyone else; a click on the hub's name follows them. A click on empty ground or **G** again lets go.
- **Between circles**: every directed regard between members of two circles is counted warm (at or above `close`) or cold (at or below `resent`); the `FeudLines` (3) pairs with the most cold, at least `FeudMin` (2), get a dashed blue line between the circles' centres with the count ("3 grudges").
- **The card** says their circle and how many of their close ties are inside it ("circle around Halol Blackholt (6): 9 close ties, 4 inside"), or "none, on their own". Stories gain rows for the latest split, merge, new circle and the **bridge** (the person with close ties into another circle, by count); the headline's today row counts the day's circle events.
- **Panels cover nothing**: a disc whose centre lies under a panel is not drawn, one touching a panel is drawn faint (`CoveredAlpha`), so a followed person or a crowd never shows through the cards. Stories text is now 15 and 13 design units (`StoryHeadU`, `StoryLineU`); the tree's hint sits clear of the top right node.

**The self on the circles.** Everything here is read from the simulation's own functions (`FolkNames.h`); no word, colour or layout reads a stat to decide anything in the simulation.

- **The sheet on the card**: under the name the calling (`FolkCalling`, gold; nothing before the first rank). The six stats of the stats file (Might, Vigour, Finesse, Wits, Senses, Presence) in three columns, each its points now from `FolkSheet`, "now/inborn" in orange where a mark holds it lower; under them up to `CardWhy` (3) of those in the simulation's words (`FolkStatWhy`: "Vigour 1 of 12: wear of age in the heart"). Built to read from 1 to 20.
- **Earned standing**: the card says "standing N, earned esteem: rank of living" and the `CardEsteemers` (3) who hold the most esteem for them (the esteem part of their tie, `Esteem`), each with the deed: the esteemer's strongest felt memory about them from a row the ties file gives esteem for, in the other end's wording (`FolkRememberedBy`: "+708 taught Osum Mossmere, 8 times or more"); "no memory names the deed" if none. Colour by standing and the pips say in the legend that standing is earned esteem (thanks, lessons, shelter, hosting), not liking. A warm regard line carries a pale core as wide as its esteem share of the regard (`Esteem`, at least `EsteemMinU`), counted in the legend.
- **Colour by a stat** on **C** (or **N**, which steps through the six): a diverging scale (red, orange, pale, light blue, blue) cut at the stat's average points plus `StatCuts` (-2, 0, +1, +3: 1 to 7, 8 to 9, 10, 11 to 12, 13 to 20 at 10), the village's range in the legend.
- **Stories** gain strongest (highest Might), sharpest wits, most skilled at their calling (skill in the trade of their calling, from the first rank) and worn or wounded (the largest gap of now below inborn, with the reason), each with its number; most regarded is now **most esteemed**. The wheel over the stories panel scrolls it ("stories 7 to 17 of 17").
- **The circles panel** gives each circle's commonest calling and the stat whose member mean differs most from the village's ("6 brewers   Might 11.2 (+0.8)").
- **Visits** are a day event: marks, the headline count and the visitor's log carry them ("went to keep company"); event words, marks, headline and log use the simulation's sentences with amounts.

**Souls on the circles.** Everyone carries the ten SoulSketcher axes (signed thousandths, +1000 at the pos pole); the view reads the stored soul and only draws it:

- **The card**: under the name, beside the calling, the three strongest leanings in the axes' pole words ("Vengeful, Authoritarian, Xenophobic"). **Y** swaps the card's sheet between the stats and the **soul**: ten bars, each with its two pole words, the village's middle half shaded (lower to upper quartile), the village's mean as a tick, a white mark where the person sits and the number. Each bar also has a grey mark at the soul they were born with (`FFolk::Born`), and under an axis that life moved by 10 or more, the simulation's own line for it (`FolkDriftWords`: "grew more Vengeful (+36): robbed 3 times").
- **Colour by a soul axis** on **K** (again steps through the ten, also on **C**): the stat colour's own path with the law's `SoulCuts` (below -300, -300 to -76, -75 to 75, 76 to 300, 301 and up), neg pole purple through pale to pos pole green, the legend naming each step by its pole word with the village's range and mean.
- **The village's souls** on **M** (the left panel, one of stories, circles and souls at a time): how alike the village is (1 - rms distance from the mean per axis / 577, the rms of souls spread evenly; at least .7 very alike, .5 alike, .3 mixed, below very mixed), then per axis the bar with its middle half and mean, the lean in words ("leans Peaceful, 112 of 1000", within `SoulNeutral` of zero "leans neither way"), the spread and range, and a **trace**: the village's mean on that axis sampled once a day while a god watches, since the day watching began (kept by the view, never saved; it starts again with another village), with its change. Below, the circles (their first leaning, as the circles panel reads it) and houses (at least `SoulHouseMin` living) that lean furthest from the village.
- **Stories** gain most warlike, most peaceful, most vengeful, most good, most corrupt (the stored axis, with the number) and **least like their village** (distance of their soul from the village's mean soul, and the axis furthest).
- **Kindred lines**, the fifth state of **L**: to the `KindredShown` (4) living whose souls lie nearest theirs (mint, solid) and the 4 furthest (coral, dashed), with the distance over the ten axes (0 the same, 6325 opposite) at the far end. The search runs when the person, the day or the living change, not per frame.

**A village over the years, and all villages at a glance.**

- **Time that can run.** **-** and **=** step through x1, x4, x16, x64 (the planet's clock, as before) and x256 to x16384. Past x64 the view lives the folk map's days itself, each one `FFolkMap::Advance` of one day, as many as `DayBudgetMs` (10 ms) of real time a frame allows, then sets the clock to the same time of day on the map's new day. The dock and the legend say the rate actually achieved (local days a real second over the last second) and "(all it can)" when the budget held it back. Nothing is skipped or summarised; a backlog at the slow rates drains on the same budget. At the fast rates the map is saved when the clock path next lands a day (a slow rate, or after leaving), not every frame. On this PC one day of a 10,478-person planet costs 0.93 ms, so a frame affords about 10 days (about 600 local days, 16 local years, a real second at 60 frames).
- **History (Z)**, in the stories' place: one row per local day the view lives, counted right after the day (`CountDay`), from the village's own counters (births, deaths by cause), that day's events (answers to asks: given, refused, orphans taken in; takings, with the food moved) and its records at the day's end (living, the sum of `MoodOf`, the living without a bed from each person's `Cover` or the village's beds, food in own pantries and the granary, the unfed share). Ten charts: people; births; deaths by cause (stacked, eight causes); answers; takings, as bars per local year (dim when the year is not whole); mood, unfed share, without a bed, pantry and granary food per head as a band per pixel column from that column's lowest to highest day (no smoothing: one bad day shows). The figures beside each chart are the latest whole year's. A god's act on the village (keys 1, 2) stands as a line across every chart on the day it landed, numbered by its key; its effect on the stores shows from the next day's row. The soul trace is now also sampled inside the day loop, so it no longer skips days at speed.
- **All villages (T)**: the camera goes to orbit; a table of every village (people, starved over the last local year per 1,000 living with the count, mean mood, share without a bed, the mean of a soul axis, alikeness), sorted by a measure (**Q** steps it, **X** flips the order, **K** steps the soul axis), and every village's dot on the facing side of the planet in the measure's colour, with a legend of its steps (`TableCuts`, `StarveScale` for starvation and beds, `SoulCuts` for souls). A click on a row or a dot visits that village; the wheel scrolls the table. It is counted when the day or a god act changes, at the fast rates at most every `TableRefreshSeconds`, and says the day it shows. From orbit it looks straight down on the table's first village.
- **Proof** (same test, headless): (rates) at x16384 74 days lived in 49 frames (1.51 a frame), 75 rows, 0 missed, every row equal to a run at x1 and the saved bytes identical; (count) 40 villages watched 74 days, 3,000 rows (902 births, deaths by cause 0/25/0/0/0/69/25/18, 3,637 given, 188 refused, 13 taken in, 53 taken): every row equals an independent count from hooks set only in the test (gathered through `FFolkMap::Later`) and the records, 0 wrong, 0 missed; the soul trace is sampled on every day, 0 wrong; (table) 32 tables on two maps (one aged 12 local years), 768 cells, sort orders, bands and dot colours, 0 wrong; (acts) a meteor and plenty landed on days 45 and 47 give markers on exactly those days, 2 of 2; (read-only) 40 days with the history, trace, years and 246 table builds every day leave the saved bytes identical. Cost (best of three): one planet day of 10,478 people 0.90 ms, so the 10 ms budget affords about 10.9 days a frame; counting a day 0.017 ms (253 living) and 0.148 ms (2,054), once per lived day; the villages table 0.017 ms and 0.150 ms for one village, 0.78 ms for the 40-village planet, rebuilt at most every half second; in the film the history panel drew in 1.0 to 2.0 ms a frame (all close-view drawing) and a table build took 2.4 ms. Capture: `--watch folkhistory` (the largest village at founding, daylight, history open, the fastest rate; the meteor at 10 local years, plenty at 20; at 30 years x1, then the table by starvation and by mood; `--seconds 40`).
- **What the first 30 years of Coast village (village 1 of Haven) show:** people grow from 250 to 567, steady, about 21 births and 9 deaths a year at the end; nobody starved there (0 starved; deaths mostly wear and sickness, rising with age); mood falls steadily from 0 to -12.6; the share without a bed climbs from 0 to 66%; pantries hold about 6 food a head and the granary rises to 58 a head. Across the planet at day 1,110, 11 of 40 villages starved over 30 per 1,000 in the last year (04 Woodland 524 per 1,000, 172 dead), all woodland or steppe; the starving villages are also the unhappiest (mood -22 to -30).

**Replanning across frames.** When a day turns or night falls while people walk, the new spots are worked out over several frames (`PackTriesPerFrame` spot tests a frame) and everyone keeps walking to their old spot until the plan is done; the spots it ends with are exactly those of planning at once (checked). A visit that starts, or a step without time, plans at once.

Measured at the default close view of village 1 on Haven, day 35, 1280x720: before this pass 104 of 259 discs reached under a panel and 186 of 259 (72%) overlapped another disc by more than half; now 0 under a panel and 0 overlapping, and the disc pixels equal their legend swatches. While people walk, discs can cross (6 of 261, 2%, at the end of the 20 s film).

Test (headless): `Automation RunTests Godgame.Genesis.FolkNear` checks that the layout repeats and every household has a home; exactly one disc per living person through births and deaths; places match state (foragers on the foraging ground, within one disc of its edge; learners, fed children and courting pairs within `BesideReachM` = 18 m of whom they stand beside, and touching in 99.9% of cases; at night everyone within `HomeReach(n)` of home, n being the household's size: one home spacing plus the radius of a circle holding n discs at the disc pitch, 17.4 m for one, 22.1 m for three, 31.2 m for ten, derived from the layout, not fitted; worst measured 11.2 m, 0.44 of the bound, largest household 9; and a forced household of ten in each of the 40 villages, worst 8.4 m); no two discs overlap by day or by night; no disc walks faster than 8 m/s; the folk map's saved bytes after 37 local days are identical with the view ticking every frame (following a person) and without it. The same test proves the new controls with made-up screen points: (pick) 4,912 disc centres in 32 camera views pick their person or the disc drawn in front, 13,791 points inside discs pick that disc and 348,859 points on empty ground pick nobody, 0 wrong; (family) for 2,065 people, one loop over the eight kinds of link: 4,296 lines, every one a stored link between two living people and every stored link drawn, 0 wrong, 0 missing; house rings equal `House` and the card's counts equal the records and the ledger; (follow) a person with a partner and a child followed through 900 frames and two day turns, walking every frame, stays within 7.4 px of the open area's centre after 2 s (allowed `FollowSlackPx` = 24); (zoom) the narrowest drawn adult is 14.0 px in the fitted views of 8 villages and 29.3 px at the near zoom (floors 14 and 28). The same test proves the ties and happenings: (regard) for 2,064 people in 8 villages, 2,388 lines held and 2,388 toward them, each matched by a second walk over the tie list to a stored tie between two living people with the same regard (strongest +1000, coldest -947), 0 wrong, 0 missing, and all 901 lines with both ends in view painted; the card's warm and cold counts, standing, rank and god match the records (after six god acts, 142 of 257 people believe in a god, 0 wrong); (colour) 4,128 circle values equal standing and regard toward the selected person, each colour step holds its values, the 32 pips are exactly the leaders lists and none of the leaders stands below anyone left out, and the 29 close and resent marks are exactly the circles in view past the words; (happenings) 3 villages watched for 40 days, every event caught as the simulation notes it (the `Told` hook): of 2,346 noted, 1,347 were heard, every one the latest noted since the last look and in order (0 invented, repeated or late), and 999 (42.6%) were overwritten in the ring of 12 before the view could look (a village notes a median of 17 events a day, up to 42, all at the day turn); each of the 90 looks that found a full new ring was flagged, 84 of them with real losses and 6 with exactly twelve new; all 701 heard events naming people in the watched area got one mark, 0 wrong; (rates) three local days at x1 (9,000 frames) and at x64 (141 frames, with follow, family and regard lines, colour by regard and event marks every frame) leave the folk map byte-identical to each other and to the map advanced with no view. Capture: `--watch folkweb` (village 1 in daylight in the fitted view, the most regarded adult selected with their regard lines, colour by standing for 8 s, by regard toward them for 8 s, then days at x16 so the day turns' events show as marks; `--seconds 30` for a film), `--watch folkfollow` (village 1 in daylight, a person with a living partner and child selected and followed at the near zoom with their family lines and house rings, starting 3 s before a day turn and skipping one whole local day halfway for the second turn; `--seconds 30` for a film), `--watch folkhover` (the fitted view, nobody selected, the pointer on the adult nearest the open centre, so their tag shows), `Tools/capture.py --world 3 --watch folkcircles` (close view, coloured by doing, a person at work selected; add `--seconds 20` for a film), `--watch folkcircleshouse` (the same, coloured by house) and `--watch folkcirclesfar` (the overview). The same test proves the houses on two villages aged 80 local years headless (564 living, 2,027 ledger rows, houses up to 6 generations and 165 members): (tree) for every one of the 564 living, the tree equals a second walk of the records, the ledger and the kinds' house line: 0 wrong or missing members, 0 members of another house, every dead node its own ledger row, 0 wrong or missing parent joins, 6,212 partner joins all stored and mutual, 6,122 partners from other houses all stored and of another house, generations one below the tree parent, the ground's descent pairs exactly the living parent and child pairs; (card) standing equals `HouseStanding`, rank and the leading houses list equal an independent ranking, warm, cold and both resent lists equal a walk of the tie list per holder, heirs equal `FFolkMap::Heirs` (561 people with a named heir), each list row's most regarded is right, 0 wrong; (clicks) in the 12 deepest houses, 403 clicks on living nodes select that person, 515 points at the dead select nobody and show their own ledger row, 47 clear points do nothing, 108 house rows select their most regarded, 0 wrong, no two nodes closer than a radius; (leftovers) 200 event words never cover the label, the pip of 7 selected leaders stands above the ring; (read-only) three days with the house view open every frame (tree, card, ground lines, panel, clicks, colour by regard toward the house) leave the folk map byte-identical. Capture: `--watch folkhouse` (village 1 aged 80 local years on the live clock path, daylight, coloured by house with the leading houses list; an adult with a living child in a house at least 5 generations deep with the most ties toward it is selected; the house opens at 3 s, a living member of the tree is clicked at 8 s and 13 s, the pointer rests on a dead member at 18 s, colour by regard toward the house at 23 s; `--seconds 30` for a film). The same test proves the mind on the live map's first 8 villages and two villages aged 20 local years (2,668 people): (names) every label and house label equals `FolkName` and `FolkHouse`, with the id; in the view's source those functions are called only inside `FolkLabel` and `FolkHouseLabel`, and all 19 label calls build words; (card) mood equals `MoodOf`, every need row appears once at `Need`'s level with its wake level, the pressing first (1,298 pressing), and the remembered list equals the memory list filtered by still felt, strongest first (1,531 memories of 1,116 people), 0 wrong; (memory lines) 677 lines (657 fond, 20 painful, up to 4 for one person), each to a living person with the sign and row of the strongest felt memory about them, 0 wrong, 0 missing, 274 memories about the dead counted and none drawn, all 238 lines with both ends in view painted; (mood colour) 2,668 circle values equal `MoodOf` (village range -86 to 38), each step holds its values, the 126 very-low bars are exactly the very low in view; (happenings) 4 villages watched for 40 days on the new queue: of 2,401 events noted (median 13 a village-day, up to 38), every one accounted for once: 860 shown as marks, 1,440 out of view, 101 dropped and counted when the next day landed, 0 waiting at the end, 0 invented, 0 lost, 0 out of order, never over the cap; (read-only) the x64 run of three days alternates frames between regard and the mind (colour by mood, memory lines, the card read) and stays byte-identical. Capture: `--watch folkmind` (after 20 local years on the live clock path, the village of the adult who still feels memories about the most living people, then lowest felt sum; them selected with their card; lines family, regard, both, memories at 3, 5 and 7 s; colour by mood at 12 s; at 15 s the adult of the village's deepest house is selected, the house opens and the wheel zooms its tree to 8x; at 21 s the first person again and one whole local day passes, and again at 25 s, so named marks come through the queue; `--seconds 30` for a film). The same test proves the stories on two villages aged 20 local years stepped 14 days (x1 for 3, x16 for 5, x1 for 2, x64 for 4): (stories) 28 lists, 336 people listed, each recomputed by a second walk written in the test (memories, ties, households, children): every one fits its row with the same value and is the best fit not already listed, 0 wrong, 0 duplicates beyond the 14 marked "again", the 28 skipped rows (hungriest household: nobody unfed) had nobody fitting; (headline) 28 village-days, counts equal the day list by kind, the named deaths' name, age and cause equal the ledger, running totals equal the sum of the days since the rate was raised (up to 5 days), 0 wrong; (sentences) all 314 events with a doer name the doer first; (log) 58 people watched, 39 events, every event naming them since selection once, newest first, nothing else, 0 wrong, 0 missing, and two reselects start again at that day; (marks) 71 word boxes placed at the cap of 10, 0 overlapping pairs; (card) 6,798 need rows, 3,708 shown, exactly those with a mood weight or a meter, hidden counts right. Capture: `--watch folktour --seconds 90` (after 20 local years, the village of the strongest grief story, at the time of day whose sun stays highest over the slow part; a caption line names each segment: the village by doing; stories open and the grief row clicked; their card and lines; their house, the tree zoomed, the pointer on the nearest dead relative; regard lines and standing colours in the fitted view with the pointer on the most regarded; mood colours; days at x64 with the headline, then x1 back in daylight following them with their log). The same test proves the circles on two villages aged 20 local years and the live map's first 8, each stepped 40 days: (recomputation) on 40 village-days a second walk written in the test (every pair of the living, both regards, its own label propagation, parts and filter) gives the same circles and the same edge list, 0 wrong; a second build and a build in reverse village order give the same; (shape) every edge is close both ways, nobody is in two circles, circles plus those on their own sum to the living, 0 wrong; (identity) 6,265 day-to-day matches where an old circle kept more than half of it all kept their id, every carried id kept more than half of its members, and the 105 reported events (1 split, 2 merges, 76 new, 26 ended) equal those recomputed from membership, 0 wrong, 0 missing; (panel) 621 circle readings: size, houses, mean mood, hub, both leanings with their numbers, hungriest household, and warm and cold counts for 320 pairs of circles equal a brute-force walk of every directed pair, 0 wrong; (read-only) the saved bytes are identical before and after building every village's circles. What the circles look like, on the first day: in the aged villages (618 living) 63 circles of 3 to 14 (median 5), 39.5% on their own, 19 of one house (across households) and 44 of several; in the live villages (2,050 living) 75 circles of 3 to 9 (median 4), 82.3% on their own, 52 of one house and 23 of several. Over 40 days 61 of 71 aged and 126 of 144 live circles lasted throughout; those that ended lived a median 11 and 9 days. Soul leanings: the largest axis gap from the village mean is 391 for aged circles against 255 for random groups of the same sizes (200 draws each), beyond chance at 5% for 34 of 63; for live circles 346 against 320, 3 of 75, about chance. Capture: `--watch folkcircles2` (after 20 local years, the village with the most grudges between two circles, daylight, coloured by circle with the feud lines; the circles panel at 7 s; its first row clicked at 14 s; the bridge story's person selected at 21 s with their card; `--seconds 30`), and `folktour` gains a circles segment at 48 s and picks the strongest grief whose house is at least 3 generations deep. The same test proves the self on the live map's first 8 villages and two aged 20 local years: (sheet) for 2,768 people the card's sheet equals `FolkSheet` (inborn, now, mark, cost) for every stat, the reasons equal `FolkStatWhy` for the 1,345 stats below inborn, the calling equals `FolkCalling` (1,754 with one), the mood word `FolkMoodWord`, the need rows shown exactly the `felt` rows with labels, 0 wrong; a scan of `FolkNear.cpp` and `FolkView.cpp` finds the 34 stat reads only inside the card, stories, circles, colour, panel and legend functions; (esteem) for every third person, 3,122 lines matched by a second walk of the tie list, the esteem part of each equal to the tie's (1,941 with esteem), standing equal to the record, the 862 top esteemers and their 785 named deeds equal a brute-force ranking and memory walk, and in 96 painted views the 202 cores are exactly the warm lines with esteem in view, each as wide as its share, 0 wrong, 0 missing; (stat colour) 16,608 values over the six stats equal the sheet's points now (village range 1 to 13), each band and colour right; (visits) all 57 of the day's visits counted in the headline, naming both people and in the visitor's log; (panel) 714 circles' commonest calling and furthest stat equal recomputation; (read-only) the saved bytes are identical after reading all of it. Capture: `--watch folkself` (after 20 local years, the village whose worn story has the largest gap, daylight, coloured by Might then Wits, the stories panel scrolled to the new rows at 9 s, the worn person's card with the sheet at 14 s, the most esteemed with regard lines and esteemers at 20 s, colour by standing at 26 s; `--seconds 30`), and `folktour` gains a sheet segment at 21 s (the grief person's sheet, the village coloured by Might). The same test proves souls on the live map's first 8 villages and two aged 20 local years: (sheet) for 2,726 people every bar equals the stored soul and the three leanings are the three largest by magnitude; the village band (quartiles), mean, spread and range equal a brute force for 10 villages, 0 wrong; a scan of `FolkNear.cpp` and `FolkView.cpp` finds the 19 soul reads only inside the drawing and reading functions; (colour) 27,680 values over the ten axes equal the stored soul (range -935 to 942), bands and colours right; (panel) 10 villages' means, spreads, lean words, 60 furthest circles and houses and alikeness (.35 to .47, "mixed") equal recomputation; (trace) 61 daily samples in an aged village each equal that day's mean, and between days the sum moves by exactly the souls of the born minus the dead plus the day's changes to those alive on both days, taken from the simulation's own receipts (the `Drifted` hook, set only in the test, gathered through `Later`; drift landings and upbringing), and those receipts equal the living's souls measured directly, 0 wrong (23 born, 7 dead, 22,406 drift receipts; summed over axes and days, births and deaths moved the sum 58,928 thousandths and change in the living 7,375); the card's 27,260 inborn marks equal `Born` and its 5,633 moved lines equal `FolkDriftWords`, each on its own axis, 0 wrong;; another village starts the trace again; (kindred) 558 people's 4,464 lines equal a brute-force ranking; (read-only) a map advanced 60 days with the trace, panel, sheet, colour, stories and kindred read every day is byte-identical to one advanced alone. Capture: `--watch folksoul` (after 20 local years, the village whose least-like story is furthest, daylight, coloured by Warlike / Peaceful; at 5 s the soul panel opens and 300 local days pass (8 local years of 37 days), one a frame at a fixed time of day, so some of those frames fall in the dark, so the traces move; at 15 s the person least like their village with the card's soul sheet; at 21 s kindred lines; at 26 s colour by Good / Evil; `--seconds 30`), and `folktour` gains a souls segment at 52 s.

Cost on the CPU (this PC, best of three): walking a frame takes 0.0007 ms for a village of 254 and 0.007 ms for 2,045. Replanning at once (a visit starting) takes 0.11 ms (night) and 0.16 ms (day) for 254, 0.94 ms and 4.1 ms for 2,045. Spread over frames while people walk, no frame of the replan costs more than 0.12 ms for 254 and 0.62 ms for 2,045 (a day turn takes 8 frames, night 2). Building the picture each frame (projecting every disc, sorting, the triangles of discs and rims, the hover pick) takes 0.10 ms for 254 and 1.40 ms for 2,045; with a selected person's family lines and house rings 0.12 ms and 1.46 ms. With the selected person's regard lines and colour by regard toward them 0.13 ms and 1.50 ms, and with ten event marks as well 0.20 ms and 1.67 ms (the marks' words are drawn by the HUD and not in this number). Reading the tie list for a selection takes 0.003 ms (361 ties) and 0.02 ms (3,219 ties); colouring everyone by regard toward the person, once per person and day, 0.005 ms and 0.06 ms. With a house shown (best of three): building the tree takes 0.02 ms for a house of 9 in a village of 252 and 0.18 ms for a house of 10 in one of 2,041, 0.09 ms for the largest aged house (165 members); a frame with the house's ground lines and the tree panel takes 0.14 ms (252) and 1.89 ms (2,041), and 0.62 ms in the aged village of 561 with the 165-member house (151 nodes drawn). The tree is built only when the person, the day, a god act, the tie list or standing changes. The 6.0 to 6.5 ms of the earlier house take (2.0 ms before the house opened, 137-member house) was the tree panel's hollow nodes: the brush's `Ring` strokes about twenty feathered sides of six triangles each at any size, two rings for every dead node, 22,944 triangles for the 143 nodes of the largest aged house, which the canvas copies every frame. Nodes are now flat rings with as many sides as their size on screen needs (`DiscSidesPerPx`): 7,314 triangles for the whole panel, lines included. The drawing is now timed in parts (`DrawParts`: reading, circles and lines, marks tags and card, house panel, legend); in the mind take the whole close-view drawing was 0.6 to 1.3 ms, the house panel 0.10 to 0.17 ms of it, and ten named marks up to 0.9 ms. With the mind (best of three): reading the card for a selection takes 0.001 ms (254) and 0.007 ms (2,039); colouring everyone by mood, once per day, 0.012 ms and 0.13 ms; a frame with colour by mood, memory lines and ten event marks 0.18 ms and 1.69 ms. With the stories (best of three): building the list takes 0.09 to 0.14 ms for 254 and 1.27 to 1.54 ms for 2,039, once per day turn, memory or tie change (one build in the 90 s tour while the panel was open, four over three days at x64 in the test); every other frame the headline and log checks take under 0.0001 ms. In the tour (321 living) the whole close-view drawing was 0.83 to 1.74 ms a frame, 1.16 ms with the stories panel open. With circles (best of three): building them takes 0.13 ms for 254 (4 circles, 241 close pairs) and 1.35 ms for 2,039 (41 circles, 1,979 close pairs), once per day turn, tie change or god act; a frame coloured by circle with the close pairs and halos 0.11 ms and 1.49 ms. In the circles film (327 living) the whole close-view drawing was 0.54 to 2.97 ms a frame. With the self (best of three): reading the card with the sheet takes 0.002 ms (252) and 0.016 ms (2,036); the web with esteemers 0.006 ms and 0.023 ms; colouring by a stat, once per stat and day, 0.018 ms and 0.17 ms; a frame coloured by a stat with regard lines and esteem cores 0.12 ms and 1.89 ms. In the self film (387 living) the whole close-view drawing was 0.60 to 2.80 ms a frame. With souls (best of three): the village's souls take 0.09 ms (252) and 0.89 ms (2,036), once per day turn, living change or circle rebuild; the kindred search 0.013 ms and 0.13 ms, once per selection and day; the trace's daily look under 0.00001 ms a frame; colouring by a soul axis 0.001 ms and 0.006 ms; a frame coloured by an axis with kindred lines 0.12 ms and 1.61 to 1.89 ms. GPU time for drawing them is not measured.

Not there yet: no bodies or huts, no paths around obstacles or water, nothing walks between villages, and the fit is computed for flat ground at the village's height. Asking door to door stores no target, so an "asked" line shows only answers still in the village's event ring for today. In a large village the 14 px floor makes neighbouring discs overlap on screen in the fitted view (on the ground they never do). The wheel zooms about the aim, not the pointer. A busy day still drops some events that wait too long in the queue (101 of 2,401, counted). The hungriest-household story found nobody unfed in the test villages. Short regard lines to close neighbours can hide under the selection ring. The tree of a large house (over about 100 members) is wide and its nodes shrink to `TreeNodeMinU`; past `TreeNodes` the rest are counted, not drawn. Dead partners are not joined (the ledger keeps no partner), so a dead couple appears as two parents of the same children. Circles: in the live villages most people (82%) are on their own, because few stored ties are close both ways yet; a circle of one house still forms across its households (parents' and grown children's homes). The hub is the most regarded inside the circle, not necessarily the one who holds it together. The feud lines join circle centres, not the people who hold the grudges. A village's mean moves as people are born and die and as souls drift. History: there is no per-village count of asks (walks), only answers (given, refused); per 1,000 rates use today's living; at the fast rates the map is saved only when the slow clock path next lands a day; at the fast rates only the visited world's folk map is lived, other worlds catch up later; the history starts when watching starts and is not kept across visits or sessions. The panel's furthest houses can be small (3 living). People differ little today (stats 1 to 13 in the test villages, most 8 to 12), so colour by a stat is mostly the two middle steps. The deed names the strongest felt memory, which can be an older deed than the one that earned most of the esteem. The ground's founder mark was not seen in the aged villages (every founder had died); it is drawn from the same record as the tree's.
## First folk

Folk are the first people: each one is a stored individual with a mother, a father, an age, a body condition, a ten-axis SoulSketcher soul inherited from both parents, a skill in each trade, the studies they know and the materials they have handled. They live in villages founded on habitable sites of Haven. One step is one local day (Haven turns once every 10 Earth days, so its year is 37 local days). Each day their hunger, tiredness and cold move. A person only decides when a task ends, a need crosses its threshold or something happens at home: the options possible right now (`Content/Seed/Souls/folk-situations.json`) are weighed by how urgent their need is and the person's soul picks, with the same scorer the elk family uses. There are no jobs. Knowledge lives in heads: handling a material reveals its studies, a study spreads only by teaching, and when the last knower dies the village can no longer make that product (`folk-products.json`). Couples form by courting, fed couples have children, and people die of hunger, cold or a body that fails (injury, wear or sickness; see Bodies below).

### Live on the planet

Folk now live on the game clock. Landing on any world that has habitable sites founds one folk map per seed, world, geological age and star (sizes are the **Folk** properties on the Genesis actor: 40 villages of 250). The map advances one local day at a time as system time moves forward and never moves back: rewinding the sky does not undo lives. A large jump advances at most 8 local days per frame (`FFolkLaw::DaysPerFrame`) and catches up over the next frames. The map is saved to `Saved/SaveGames/Folk_<seed>_<world>_<age>_<star>.bin` whenever it catches up; a damaged or incompatible file is left untouched and the session runs unsaved. Automation and offscreen captures use isolated state and never touch these files.

**God acts.** `Content/Seed/Souls/folk-acts.json` lists what a god can give a village: **Meteor gift** lands 150 samples of Nickel iron on the village's exposed ground (what impacts carry here; a thrown asteroid will call the same act later), and **Plenty** puts 2,500 food units in the granary. An act changes a stock and nothing else: nobody is told what to do or what to know. Every act is logged (local day, village, act, amount) and saved; the same seed with the same log replays to identical bytes.

**Visit a village.** On the planet, **Up** flies to the nearest village. Inside a village:

- **Up / Down**: next or previous village.
- **Tab** opens the person journal; **Tab / Shift Tab** or **Right / Left** step through the living.
- **1** gives the meteor gift, **2** gives plenty (one key per row of the acts file, in order).
- **P** pauses, **J** reverses, **, .** and **[ ]** move the clock as elsewhere; **E / R** or the wheel zoom.
- **Esc** closes the journal, then leaves the village.

The village panel shows the habitat, the living, founders and births, deaths by cause, food in the granary and pantries, standing forage, beds, materials on hand and on the ground, each study with how many heads hold it, the products made, and the most recent events (births, deaths with cause, discoveries, lessons, products, god acts). The journal shows a person's id, age, sex, parents, partner, living children, three strongest soul axes by their pole words, best trades, studies known, what they are doing, and the SoulSketcher receipt of their last decision: what they picked, the runner-up, the margin and the reason. That receipt is stored on the person when they decide, not recomputed. The panel is rebuilt only when the village's day, the visited village, the person or the act log changes, and it walks only the visited village.

On the atlas, the **O** population layer also marks each village with its head-count and totals the folk on the planet.

Nothing is drawn for bodies or huts: what folk look like is not decided, so only real state is shown, as text and map marks.

Run **Godgame.Genesis.FolkLive** (in `Tools/Verify.ps1`). It lands on Haven and checks: founding, forward-only time, bounded catch-up equal to an unbounded advance, save, restore, orbit-and-return and identical continuation, a damaged save left untouched, the meteor gift opening a study (Aether reactive) that the same village never reaches without it, plenty saving a village from a famine built for the test (forage, granary and pantries emptied), identical bytes for the same act log and different bytes for another, every stored receipt against a fresh SoulSketcher `Evaluate`, and the costs below.

Measured 2026-12-19, same machine and build as below: one local day on the live path at 10,218 folk costs 1.57 ms (worst 1.71 ms); saving the map takes 5.8 ms for 1.25 MB. Rebuilding the panel and a journal costs 0.017 ms on average (worst 0.25 ms); a frame with nothing changed reuses it. All 250,060 decisions of a year matched a fresh `Evaluate`. A meteor gift opened Aether reactive in all 40 villages within two years; in the village checked, 40 people knew it against none in the control. Plenty on local day 49 in a starving woodland village: 0 starvation deaths in the next year against 10 in the control. `sizeof(FFolk)` is now 120 bytes (save format FOL3).

Offscreen stills (headless, `-RenderOffscreen`):

```powershell
python Tools\capture.py --editor "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" --world 3 --watch folk --size 1280x720 --output Saved\FolkCapture\take1
python Tools\capture.py --editor "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" --world 3 --watch folkatlas --size 1280x720 --output Saved\FolkCapture\atlas1
```

`folk` visits the first village, lets about 40 local days pass, gives a meteor gift and opens a working adult's journal. `folkatlas` shows the population layer over the villages.

Run **Godgame.Genesis.Folk** (it is in `Tools/Verify.ps1`). It checks SoulSketcher parity, a 10,000-person year, identical bytes for the same seed, save mid-year and continue, inherited souls, that souls change what people do, losing and re-teaching a product, and the cost below.

Measured 2026-12-19, Development editor `-game -nullrhi`, single thread, 13th Gen Intel Core i7-13700KF, seed 48217, one local year (37 days):

| Folk | Villages | ms per day | µs per person-day | Decisions per person per year | Bytes per person |
|---|---|---|---|---|---|
| 1,000 | 4 | 0.16 | 0.16 | 26.0 | 176 |
| 10,000 | 40 | 1.52 | 0.16 | 25.7 | 156 |
| 100,000 | 400 | 15.9 | 0.16 | 25.6 | 158 |

These rows were measured at 112 bytes per person, before the decision receipt; with it the cost is unchanged within noise (1.54 ms per day at 10,000). The 100,000 run found 400 distinct sites. Twenty years at 10,000 cost 1.53 ms per day. Living at each year's end: 9475, 9573, 9745, 9864, 9962, 10115, 10208, 10307, 10306, 10335, 10337, 10315, 10333, 10368, 10373, 10472, 10253, 10321, 10336, 9951. After 20 years: 6,393 births, 3,089 starved, 612 died of cold, 721 of age, 2,020 by mishap; 17 of 25 studies known somewhere. All balance numbers are a first pass.

`Content/Seed/Souls/soul-policy-v1.json`, `soul-policy-v1.cases.json` and `axes.json` are verbatim copies from `C:\dev\SoulSketcher\data\contracts` and `data` (SoulSketcher commit afbf8ce, 2026-11-11). Edit them there and copy again.

### Households and souls (2026-12-19)

People no longer starve beside food. A parent's food need now counts the children they feed, so a hungry child sends its parents to forage; tending a child is not offered while the child or household went unfed. A hungry person can ask: they walk their household, then up to six sampled neighbours, and each neighbour who has food to spare decides with SoulSketcher whether to give or refuse (situation `asked`). A hungry orphan's neighbour first decides whether to take the child in (situation `orphan`). A provider keeps 1.5 of their own rations when dependants eat from their pantry, and nobody forages a pantry past comfort. True famine still kills: the plenty check now empties a village's forage and stores and shows the gift saving it. Each everyday option carries a four-to-five-axis soul profile, so people whose souls match an option lean to it. The village feed shows food given, food refused and orphans taken in. Save format is now FOL4; `sizeof(FFolk)` is 128 bytes.

Before and after, 10,000 folk in 40 villages on Haven for 5 local years. Tags were tuned on founding salts 0 to 2; this table is the held-out salts 3 to 6, which were not run during tuning:

| Held-out salts 3-6 | Before (790e467) | After |
|---|---|---|
| Living at the end | 40,334 | 45,403 |
| Starved | 4,680 | 103 |
| Deaths per 1,000 person-years: starved / mishap / age / all | 23.9 / 10.0 / 1.4 / 35.3 | 0.5 / 10.8 / 1.4 / 12.7 |
| Starved: orphan / food in reach not gathered / foraged but short | 1,678 / 1,599 / 1,403 | 0 / 70 / 33 |
| Lean (top soul third over bottom third): forage, rest, raise-child | 1.01, 1.14, 1.01 | 1.23, 1.05 (1.84 when rest is not the only option), 1.17 |
| Lean: study, learn, teach, gather, make, court, build | 0.98, 1.09, 1.23, 1.28, 1.44, 1.06, 1.01 | 1.38, 1.54, 1.59, 2.32, 1.94, 1.88, 1.57 |
| Good villages, highest 5 against lowest 5 | starved 20.4 against 25.0 per 1,000 person-years | give when asked 89% against 50%; take in an orphan 100% against 23% |
| Bold villages, highest 5 against lowest 5 | not recorded | all four nearby sources explored by local day 5.5 against 12.2 |
| ms per local day | 1.57 | 1.85 |

Run the cohort lab (headless; about ten minutes for all seven salts):

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'C:\dev\Godgame\Godgame\Godgame.uproject' /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 '-abslog=C:\dev\Godgame\Godgame\Saved\Automation\folklives-lab.log' '-ExecCmds=Automation RunTests Godgame.Genesis.FolkLives' '-TestExit=Automation Test Queue Empty' -FolkLab -FolkLabSalts=0,1,2,3,4,5,6 -FolkLabYears=5
```

Without `-FolkLab` the test reports that it was skipped and passes (it is in `Tools/Verify.ps1`). Every line it writes starts with `Folk lab`: per salt and aggregate deaths by cause, every starvation death sorted by case (famine, orphan, food in reach not gathered, foraged but short, household empty while the village held food, scarce) with the responsible adult's last receipt, choice share and lean per option, and the five highest and lowest villages by mean `good` and `bold`. It also checks that the lab's hooks change nothing (identical bytes with and without them).

Still weak: rest is 43% of choices, close to the 45% bar; raise-child (1.17) and forage (1.23) lean less than the 1.25 aimed for; exploring (0.15%) and building shelter (0.26%) are rare because every village finds its four nearby sources within about two weeks and beds are rarely short; sharing into the granary is now nearly unused because asking replaced it. Some founders with an empty pantry start a product in their first week and starve (most of the remaining "not gathered" deaths). Founding salt 2 grows one village past what its forage carries, and it starves in year 5 even with blank souls. Souls cost lives: with every soul set to zero, 0 to 4 people starve per salt instead of 14 to 37, because hard souls refuse and proud souls ask less. SoulSketcher V1 weighs might, pure and xeno at 45, spirit and veng at 55 and war at 90, against 240 for bold; at a full soul and a full tag those axes move a 500-point option by 22 to 45 points, about the 35-point commitment margin (bold moves it by 120), so they shade choices only alongside stronger axes. Making them matter on their own is a SoulSketcher weight decision, not a Godgame one.

### Heredity, kinds and houses (2026-12-19)

**What a person inherits.** Every person carries two copies of every gene, one byte each: one copy drawn at random from the mother's pair and one from the father's, and each copy has a 1% chance to step by up to ±8 (integer steps from a seeded stream, so it is exact on every build). Each gene is expressed from its two copies by its dominance (`blend` averages, `high` or `low` wins), and each trait is the weighted sum of its genes, mapped to a multiplier. The nine traits each scale a rule that already existed: **strength** the yield of forage, gather and build; **stamina** tiredness per working day; **appetite** rations per day; **hardiness** cold and mishap risk; **ageing** the body's age (so adulthood, fertility years and the age-risk curve); **fertility** the chance of conceiving (mother's and father's multiply); **learning** lesson length and handling per study day; **deftness** days per product and skill gained making; **senses** the chance exploring finds a source. Rules read every trait through one function, `FFolkMap::Scale(person, rule)`. Trait bytes are expressed once at birth (and on restore) and stored on the person: 16 bytes each, one table lookup per read, against summing up to 10 genes per read. Founders draw each gene from their kind's mean and spread plus a per-village pool offset, as souls get a village culture. Every person also stores a **kind** and a **house**; each village keeps a ledger of its dead.

**The data files** (in `Content/Seed/Souls/`):

- `folk-genes.json`: `traits` rows (id, label, `high`/`low` words, `scales` = the rule it feeds, `min`/`max` of the multiplier; 1.0 is the baseline) and `genes` rows (id, label, `dominance`, `mutation` chance, `step`, and `weights` onto one or more traits, signed). The brawn gene feeds strength and appetite, so strength is not free. To add a trait, add a row naming a rule from the list above and give at least one gene a weight onto it; to add a gene, add a row with weights. Up to 16 of each.
- `folk-kinds.json`: `kinds` rows (id, label, `founders` = share of founders, `houseFrom` `father` or `mother`, `kinBar` 1 or 2, `poolSpread`, a `default` mean and spread and per-gene overrides) and `pairs` rows (`a`, `b`, `chance` of conceiving, `child` kind). A pair of different kinds that is not listed cannot conceive; the child's genes always mix gene by gene, whatever its kind. Production has one kind, Folk (kin bar 2: no parent, child, sibling, half-sibling, grandparent, aunt, uncle or first cousin is courted).

A bad row fails the load with the file, row and field, for example `folk-kinds.json: folk+orc: b: unknown kind orc`; nothing is clamped or skipped.

**What-if folders.** `FFolkRules::From("<folder>")` loads any folder under `Content/Seed` (a file the folder lacks comes from `Souls`), and the cohort lab takes `-FolkData=<folder>`. A "what if they were hardier" question is a data edit and no rebuild: copy `folk-kinds.json` into `Content/Seed/SoulsLab/Hardy/`, raise `frost` and `vigour`, and run:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'C:\dev\Godgame\Godgame\Godgame.uproject' /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 '-abslog=C:\dev\Godgame\Godgame\Saved\Automation\folklives-hardy.log' '-ExecCmds=Automation RunTests Godgame.Genesis.FolkLives' '-TestExit=Automation Test Queue Empty' -FolkLab '-FolkLabSalts=0,1,2' '-FolkLabYears=5' '-FolkData=SoulsLab/Hardy'
```

Lab folders already there: `SoulsLab` (two extra kinds, **stout**: strong, hungry, hardy, short-lived; **fey**: slight, frugal, frail, long-lived; a **mixed** child kind; folk+stout conceive at 0.8 with mixed children, stout+fey never), `SoulsLab/Wide` (founder spread 64 instead of 40), `SoulsLab/Flat` (every copy 128, no mutation: heredity inert) and `SoulsLab/Bad` (malformed on purpose).

**Houses.** Each founder starts a house named by their own id; a founding couple shares the house of the partner the woman's kind names. A child takes the house of the parent its kind's `houseFrom` names. The journal shows kind, house (founder id and living members) and the three most extreme traits by their words; the village panel shows the number of houses and the three largest. The ledger of the dead keeps id, mother, father, house, kind, born, died and cause, sorted by id: 26 bytes per death on disk (28 in memory), about 3.5 KB per year for a 10,000-person map. Courting checks the kin bar by comparing the two people's lineage (self, parents, grandparents: at most 7 × 7 ids), read from the living or the ledger by binary search. Save format is now FOL5; FOL4 files are refused and left untouched. `sizeof(FFolk)` is 180 bytes.

Run **Godgame.Genesis.FolkHeredity** (in `Tools/Verify.ps1`). Measured 2026-12-19, same machine:

- Mendel, through the production birth function: two parents each carrying one hidden copy of a dominance gene, 4,000 children per gene: the hidden expression shows in 25.6%, 24.7%, 26.2% and 24.8% (bounds 22% to 28%, about ±4 standard errors). In a living cohort where every founder carries one hidden copy: 22.5% of 773 children of two carriers (bounds 20% to 30%).
- Children resemble parents: child against mid-parent strength over a 5-year cohort, correlation 0.725 (1,984 children).
- Houses: 11,311 living trace to a founder through parents and the ledger with 0 bad steps; 2,970 partnerships, 0 within the kin bar; the courting check agrees with a full ancestor check on 15,896 sampled pairs.
- No dead trait: forcing each trait's genes low against high moves its rule in the right direction for all nine rows (one loop over the rows).
- Bad data: the `SoulsLab/Bad` folder and six in-memory mistakes each fail with the expected message.
- Same seed gives identical bytes; save, restore and continue is identical; `Valid()` holds; cost 2.05 ms per local day at 10,270 folk (best of three).

The lab section runs with `-FolkLab` (`-FolkLabSalts`, `-FolkLabColdShift`, default 10 °C colder, `-FolkLabKindYears`, default 30). Numbers were looked at on salts 0 to 2; this table is the held-out salts 3 to 6, which ran once:

| Held-out salts 3-6 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|
| Child against mid-parent strength (5 years) | 0.731 | 0.718 | 0.708 | 0.730 |
| Hardiness after 60 years, cold minus mild | +0.0021 | −0.0008 | +0.0024 | +0.0028 |
| Mean generation reached (max 4) | 2.08 | 1.98 | 2.11 | 2.09 |

| Kinds, 30 years, held-out mean of salts 3-6 | folk | stout | fey |
|---|---|---|---|
| Age deaths per 1,000 person-years | 7.8 | 18.3 | 2.0 |
| Mean age at death of age | 64.5 | 56.8 | 65.2 |
| Mean age at any adult death | 55.1 | 54.0 | 45.2 |
| Work yield factor (with skill and tools) | 1.83 | 2.29 | 1.43 |
| Rations per day | 0.94 | 1.10 | 0.79 |

Stout and fey never have children together; folk and stout children are all of the mixed kind, and every one of their genes holds one copy from each parent (exact or one mutation step). Fey die of age least and oldest, but as adults they die younger on average, because they are frail: mishap and cold kill them first.

Before and after on the production data, same cohort as the table above (10,000 folk in 40 villages, 5 years, held-out salts 3 to 6):

| Held-out salts 3-6 | Before (9a5a60e) | After |
|---|---|---|
| Living at the end | 45,403 | 45,367 |
| Births | 8,110 | 8,097 |
| Deaths per 1,000 person-years: starved / mishap / age / all | 0.5 / 10.8 / 1.4 / 12.7 | 0.5 / 10.8 / 1.5 / 12.8 |
| Choice share: rest / learn / forage / raise-child / teach | .431 / .173 / .154 / .088 / .080 | .431 / .173 / .155 / .087 / .081 |
| Orphans met / taken in | 60 / 33 | 214 / 101 |
| ms per local day (lab mean) | 1.91 | 2.26 (2.02 on the two quiet salts) |

With `-FolkData=SoulsLab/Flat` (every trait exactly 1.0) the lab reproduces the before column exactly, salt by salt: gene draws never move the day's dice.

Still weak: selection is barely visible. In 60 years only about two generations turn over, exposure is a fifth to a third of deaths, and hardiness also cuts mishap everywhere, so it rises in the mild habitat too (by +0.002 to +0.01 against the founders, in both habitats). Cold minus mild was positive on 3 of 4 held-out salts but small (mean +0.0016); a 15 °C colder habitat or a wider founder spread did not make it clearer on the tuning salts. "They evolve" will need longer runs or stronger cold, not a hidden term. Orphan cases tripled (unexplained so far; slow-ageing children staying young longer is the likely cause). Founding couples' house is chosen by the woman's kind. Every gene and kind number is a first pass.

Not covered yet: huts or any drawing beyond text and map marks, paths, travel or trade between villages, implants and surgery, adversaries or raids, first-pass balance only.

### Bodies (2026-12-19)

**What a body is.** A person is a body plan, a list of parts. Each part supplies one or more **capacities**: sight, hearing, moving, handling, breathing, blood, digestion, thought, speech and bearing young. A capacity combines its parts in one of two ways. In "mean", groups of parts back each other up: losing one eye halves sight. In "min", the weakest group decides: a ruined spine stops moving even with good legs. Each capacity scales named rules. For example, moving scales foraging, gathering, finding and building; blood scales every physical rule and tiredness; digestion scales rations. Rules read a capacity only through `FFolkMap::Scale(person, rule)`, which multiplies the trait factor by the capacity factor. No rule reads a part, and there is no code for any one part, capacity or plan. Breathing, blood and thought are fatal: a person dies only when one of them reaches zero. The ledger of the dead records the capacity and part that failed. The old `mishap` and `age` dice are gone: deaths from them are zero.

**A healthy body stores nothing.** Damage is a list of **marks** kept per village, sorted by person: who, day, part, kind (wound, scar, loss, bleed, wear, sick, immune), severity, and a spare row byte for later kinds such as an implant. A mark is 12 bytes. A person with marks has one flag bit set in `Flags`, and their capacities and rule factors are cached in a 76-byte entry that is rebuilt only when a mark lands or heals. `sizeof(FFolk)` stays 180 bytes. After a year at 10,000 folk about 2,800 marks sit on about 2,000 people.

**What happens to a body.**
- **Injury.** The task being done decides which parts are at risk (rows in `injuries`). Severity is skewed toward small hurts. A large injury also bleeds into the blood pool, and a very large one destroys the part.
- **Wear.** From an onset age, parts wear by rows in `wear`: heart, lungs, legs, eyes and ears. Pace-of-ageing and hardiness scale it. The old see, hear and walk less and tire sooner, and die when the heart wears out.
- **Sickness.** Illness comes from causes: a chill from being cold, flux from spoiled granary food, fever from an open wound. It rises over a few days, then heals. Chill and flux pass to the household and to a few sampled neighbours a day. Villages do not travel, so sickness never crosses between them. Sickness adds to the damage a part already carries, so a worn lung that catches a chill can fail. (The elk multiply instead; this is the one meaning that differs.)
- **Healing.** Wounds, bleeds and sickness heal over their days. Healing is faster for the hardy and for those resting, and much slower when unfed. Scars and losses stay.
- **The unable.** Someone whose moving or handling falls below its `unable` threshold is offered no work. They live on what the household and the asking and giving rules bring them; nothing is scripted.
- **Mending.** A god's act (row 3 in `folk-acts.json`) eases every wound, bleed and sickness in a village by 60% through the same `Give` path and act log. It never touches a decision.

**The bodies file.** `Content/Seed/Souls/folk-bodies.json`:
- **Add a part:** add a row to a plan's `parts`, with its supplies and weights, exposure, recovery days and optional group or sex.
- **Add a capacity:** add a row to `capacities`, with how it combines, whether it is fatal and which rules it scales. Every plan must then supply it. A capacity that scales nothing fails to load.
- **Add a plan:** add a row to `plans`, then name it in a kind row's `"plan"` in `folk-kinds.json`. Injury, wear and illness rows name parts by id, group or `*`, and must match a part in every plan.
- Loading fails with file, row and field named, for example `folk-kinds.json: folk: plan: unknown plan quadruped`.

`SoulsLab/Hearts` is a what-if folder with a second plan whose two hearts form one group. Its people lose a heart and live on at half blood, where the baseline dies. No code changed for it.

Gate: `Godgame.Genesis.FolkBody`, which takes seconds and is in `Tools\Verify.ps1`. It checks that:
- every part of the plan lowers exactly the capacities it supplies, and moves each rule they feed the right way (50 of 50, both sexes);
- each capacity forced low moves only its own rules, and a year at half capacity moves the recorded rule averages;
- wounds heal and scars and losses stay;
- dice deaths are zero, and every body death names a fatal capacity and a part;
- an outbreak stays in its village;
- the unable are never offered work;
- mending lowers deaths, and the same act log replays byte for byte;
- two hearts survive the heart loss that kills one heart;
- determinism, save and restore, and FOL5 refusal all hold;
- a day stays under the day budget (3 ms when bodies landed; see Ties for today's);
- ten malformed rows each fail with the right message.

Save format is FOL6.

The lab runs with `-FolkLab` (`-FolkLabSalts`, `-FolkLabYears`). Body numbers were tuned on salts 0 to 2. The tables below come from held-out salts 3 to 6, which ran once (10,000 folk in 40 villages, 5 years, log `Saved/Automation/body-heldout.log`):

| Held-out salts 3-6 | Before (247e29b, from the table above) | After |
|---|---|---|
| Living at the end | 45,367 | 45,681 |
| Births | 8,097 | 8,083 |
| Deaths per 1,000 person-years: starved / mishap / age | 0.5 / 10.8 / 1.5 | 0.55 / 0 / 0 |
| Deaths per 1,000 person-years: injury / wear / sickness | — | 6.99 / 3.00 / 0.64 |
| All deaths per 1,000 person-years | 12.8 | 11.2 |
| Choice share: rest / learn / forage / raise-child / teach | .431 / .173 / .155 / .087 / .081 | .430 / .171 / .165 / .082 / .078 |
| Orphans met / taken in | 214 / 101 | 480 / 266 |

| What failed (held-out, per 1,000 person-years) | |
|---|---|
| Wear: blood, heart | 2.97 |
| Injury: blood, a limb bleeding (hands, legs, feet, arms) | 5.66 |
| Injury: blood, other parts | 1.33 |
| Sickness: blood, wound fever after a bleed | about 0.6 |
| Wear: breathing, lung | under 0.02 |

| The unable, held out (10 per village made unable, 1 year) | Kindest five villages | Hardest five villages |
|---|---|---|
| Mean `good` | +267 | −249 |
| Alive after the year | 195 of 200 (0.975) | 182 of 200 (0.910) |
| Starved | 4 | 18 |

Hurt includes scars and wear, so at any time about a third of people carry a mark, and 0.13% are sick. One outbreak of the largest kind, salt 3, village 4, sick per day around its peak: 3,2,2,2,3,5,4,3,4,6,5,6,4,7,8,9,9,14,16,18,21,19,17,17,14,16,15,14,12,9,8,8,6,5,4,… down to 0.

Total deaths land at 11.2 per 1,000 person-years, inside the 10 to 16 aimed for and a little under the 12.8 before. Injury now does about two thirds of what the mishap dice did. Heart wear kills twice as many as the old age dice did. The 5-year cohort is mostly young founders, so wear will matter more in longer runs. Orphans doubled because injury deaths now fall on working-age parents.

Still weak:
- Sickness kills almost only through wound fever on top of a bleed. Chill and flux rarely kill healthy people, and flux kills nobody, because digestion is not fatal.
- Mending lowered all deaths in the gate's outbreak (control 305, mended 250; 22 villages fewer, 11 more) but not sickness deaths (12 against 15). A mending during the rise only lowers where the rise ends.
- People made unable by chance are rare (a handful per run), because moving and handling are "min" capacities and one lost leg leaves moving at half. The comparison above therefore makes them on purpose.
- Every body number is a first pass. Cost is 2.4 to 2.5 ms per local day at 10,000 (best of three; 2.05 before).

**Moving the elk onto the same data later.** The elk already mean the same things. `FBodyEvent` is a mark, `FOrganState::Capacity` is a part's state, and `FOrganKit` hearts are a group. A quadruped plan in `folk-bodies.json` could name the elk organs, with capacities for moving, breathing, blood and digestion scaling the elk rules. `FVitalBody::Evaluate` would then call `FolkEvaluate` over the elk's marks, and `FOrganKit` would become plan rows. Two things need care: the elk combine sickness by multiplying, and their rules are not yet read through one `Scale`. Their behaviour must not move, so it needs its own before-and-after gate. The module now builds without unity files, because several existing files share file-scope names.

### Ties (2026-12-19)

**Built on.** Regard as a running sum of remembered events that fades, as in RimWorld's opinion system and Crusader Kings' opinion modifiers. Preferring to learn from and ask the well regarded is prestige-biased learning (Henrich and Gil-White, 2001). Belief earned by a god's own acts, by what it did for people when they needed it, follows Black and White. Inheritance by an ordered list of heirs is the usual succession-law shape (Crusader Kings again); nothing else here is new.

**What a tie is.** A person's regard toward someone or something: another person, a house, their village, or a god. Regard runs from −1000 to +1000. It has two parts:
- a **base**, derived from kinship and never stored (partner 500, child 500, parent 400, sibling 250, same house 120, same village 40; the strongest row counts);
- a **stored part**, the running sum of what really happened between them, which fades back toward the base.

Only the stored part is kept: a sparse list per village, sorted by holder, like body marks. A tie is 16 bytes (holder, target, last day moved, strength, slot hint). A person holds at most 8; when full, the weakest leaves, and only for something stronger. Nobody holds anything at founding. After a local year at 10,000 folk there are about 1.8 ties a person (28 bytes a person); after five years about 2.0. A person with ties has one flag bit, and standing fits the old padding, so `sizeof(FFolk)` stays 180.

**What moves a tie.** Rows in `Content/Seed/Souls/folk-ties.json`, `events`, each naming something the simulation really does:

| Event | Who moves toward whom |
|---|---|
| food given when asked | the asker toward the giver (+160, `good` scales it), the giver toward the asker (+50) |
| food refused | the asker toward the one who refused (−140, `veng` scales it) |
| food taken from a pantry | the victim toward the taker (−420, `veng`) |
| a lesson | the pupil toward the teacher (+180, `auth`), the teacher toward the pupil (+60) |
| an orphan taken in | the orphan toward the keeper (+500), the keeper toward the orphan (+250) |
| partnering, a child born | partners toward each other (+300), parents toward the newborn (+150) |
| food put in the granary, fed from it | the person toward the village (+60, +30, `law`) |
| a god's act | each person it touches toward that god (see Gods) |

A row can also send a share of the move to the other person's house and to the village: people generalise from one member to the group. Nursing the sick has no row: nobody nurses anyone yet, so there is nothing real to count.

**Fading.** Each kind of target fades toward its base at its own rate a day, affection and grudges separately (`fade`). People: affection 2.0, grudges 1.2 a day. Houses and the village fade slower; belief fades at 2.0. Fading is computed when read, from the day the tie last moved, so an untouched tie costs nothing.

**Soul axes with real work** (all as data; SoulSketcher's weights and scorer are unchanged):
- `veng` (vengeful against forgiving): how hard a refusal or a taking lands, and how slowly grudges fade. A −500 grudge takes 268 days to fade for a forgiving soul and 947 for a vengeful one.
- `xeno`: how much warmth stays inside the house: positive regard toward housemates is multiplied by up to 1.5, toward outsiders by as little as 0.5.
- `auth`: how much another's standing weighs in whom a person learns from, courts and asks, and how much a lesson raises regard for the teacher.
- `spirit`: how strongly a god's act lands and how slowly belief fades.
- `good` and `law`: thanks for a gift, warmth from a lesson or a shared meal; the tags on taking food.

**What ties change.** No rule reads "friend", "enemy" or "leader": those are words the view puts on a number (`words`). Ties work in two places, both through the existing decision path:
- **Worth of an option** (`weights`): a tie adds worth to an option weighed about someone: give or refuse food to an asker, take in an orphan (regard for the dead parents counts), accept a lesson or a courtship from the one who offers. The village tie adds worth to putting surplus in the granary (+700 at full regard) and takes it from taking food (−400). SoulSketcher `Evaluate` then picks as before.
- **Whom a person tries first** (`seek`): asking for food, looking for a teacher or a pupil, courting, and choosing whom to take from. The score is regard plus standing (scaled by `auth`). Nobody asks someone they regard below −150. The kin bar on courting stays.

**Taking food.** A hungry adult can now take from another's pantry without asking: one option row, `take-food`, in the day situation, tagged against `law`, `good` and `pure` and toward `bold`. Only someone the taker already holds a grudge or a cool regard toward, never their own household, and only if the victim holds at least 5 days of food. The taker takes up to 3 days of their own rations and leaves the victim 2 days. The victim knows who did it and the grudge lands at once.

**Standing** is the sum of what others hold toward a person. It is refreshed per village at most every 8 local days, and only when ties moved. A house's standing is its living members' standing summed. The four most regarded people in a village are kept for the seek rows. The most regarded person is the village's leader in name only: no village-wide choice exists yet, and no rule branches on it.

**Heirs** (`heirs`). When someone dies, their food, tools and baskets go to the first heir in the rows' order: partner, then children (oldest first), then the oldest adult of the house, then the granary (food only; tools no heir can carry are lost). Half of the regard others held for the dead passes to a person heir (`regardShare`). A newborn starts with half of its parents' ties to houses, the village and gods, never to individual people (`upbringing`).

**Gods.** A logged god act now carries who acted: a god id, default 1, saved and replayed. Act rows move the ties of the people the act touches toward that god, scaled by their need at the time: food in a village lands by each person's food need (hard on the hungry, a tenth as hard on the fed), mending lands on those it eased, an ore gift lands lightly on everyone. Belief fades without acts and passes on by upbringing. It changes no decision yet and no act costs anything; what belief buys a god is the owner's next choice.

**How to add things.**
- **An event:** a row in `events` with `on` (given, refused, taken, lesson, takenIn, partnered, born, shared, granary, act), `holder` (doer or done), `toward` (other, house, village, god), `amount`, optional `axis` and `scale`, `house` and `village` shares; for acts, `act`, `need` (food, eased, none) and `low`.
- **An option weight:** a row in `weights` naming an option and worth per full regard toward the target (`regard`), the orphan's dead parents (`parents`), the target's standing (`standing`), the target's house (`house`), the village (`village`).
- **A seek row:** in `seek`, for ask, learn, teach, court or seize: `regard`, `standing`, `least`, `leaders`.
- **An inheritance rule:** an entry in `heirs.order` (partner, child, house with optional `adult`, granary). The granary must be last, so every death names one.
- Loading fails with file, row and field named, for example `folk-ties.json: thanks: on: unknown event gifted`.

`SoulsLab/NoTies` switches ties and taking off; it reproduces the held-out totals before ties exactly (living 45,681, 11.2 deaths per 1,000 person-years). `SoulsLab/NoInherit` is production with the inheritance share of regard at 0.

**Chronicle.** `-FolkChronicle=<village index|kindest|hardest>` (several joined with `+`) next to the FolkTies gate writes one village's run, season by season, to `Saved/Automation/chronicle-salt<S>-village<V>.txt`: births, deaths and causes, refusals and takings with the regard at the time, orphans taken in, partners, bonds and grudges begun, inheritances, the season's gifts and lessons, the three most regarded and what the village believes. It is built from the simulation's hooks, not the panel feed. Example:

```
UnrealEditor-Cmd.exe Godgame.uproject /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 -FolkLab -FolkLabSalts=0 -FolkLabYears=5 -FolkChronicle=kindest+hardest "-ExecCmds=Automation RunTests Godgame.Genesis.FolkTies" "-TestExit=Automation Test Queue Empty"
```

**Gate.** `Godgame.Genesis.FolkTies` takes seconds and is in `Tools\Verify.ps1`. It checks that nothing is stored at founding; one loop over every event row (each moves exactly the ties it names, the right way, and its axis scales it the right way, 17 of 17); one loop over every weighted option (a strong tie for against a strong tie against the same target moves its pick rate the right way, 9 of 9, through Shift and `Evaluate`); the cap; fading to base in the stated time; forgiving souls letting go sooner; belief (the same gift lands 275 in a hungry village and 40 in a full one, fades, is carried by children, stays with its own god across two villages, and the act log replays byte for byte); every death with belongings names an heir or the granary and food is conserved; determinism, save, restore and continue, `Valid()`, refusal of FOL6 files; a day under the day budget (`FolkLaw.DayBudgetMs`, 4 ms); eleven malformed files each fail with the right message. Save format is FOL7.

**Measured.** Tuned on salts 0 to 2; the tables come from held-out salts 3 to 6, run once (10,000 folk in 40 villages, 5 years; logs `Saved/Automation/ties-heldout.log`, `lives-heldout-ties.log`, `noties-heldout.log`).

| Held-out salts 3-6 | No ties (`SoulsLab/NoTies`) | Ties |
|---|---|---|
| Living at the end | 45,681 | 45,643 |
| Births | 8,083 | 8,058 |
| Deaths per 1,000 person-years: starved / injury / wear / sickness | 0.55 / 6.99 / 3.00 / 0.64 | 0.51 / 7.06 / 3.05 / 0.63 |
| All deaths per 1,000 person-years | 11.2 | 11.25 |
| Asked / given / refused | 38,904 / 24,290 / 10,332 | 71,925 / 58,309 / 4,917 |
| Surplus put in the granary (share-food) | 26 | 21,712 (5.6% of surplus choices) |
| Food taken | 0 | 761 |
| Known heads (studies known, summed) | 195,731 | 238,869 |
| Choice share: rest / forage / learn / teach / raise-child | .430 / .165 / .171 / .078 / .082 | .418 / .175 / .174 / .078 / .076 |

| Behaviour, held-out | |
|---|---|
| Give rate when asked by someone well regarded / a stranger / kin or warm | 0.999 / 0.767 / 0.979 (the resented are almost never asked: 6 times, never given) |
| Lessons taken from the most regarded tenth | 44% |
| Takers by `law` third, low / middle / high | 78% / 22% / 0% (living 23% / 54% / 23%) |
| Takers by `good` third, low / middle / high | 41% / 49% / 10% (living 22% / 54% / 23%) |
| Victims: cool regard / resented / stranger / well regarded | 80% / 13% / 4% / 0% |

| Structure that emerged, held-out | |
|---|---|
| Ties per person | 1.97 (31.5 bytes) |
| Share of positive regard toward one's own house | 0.41 |
| House pairs holding grudges both ways (160 villages) | 28; every sampled first wrong was a refusal of food, none a taking |
| Top person's share of village standing / top house's | 0.081 / 0.094 |
| Adult child's standing against the parent's (r) | 0.145 with the inheritance share, 0.151 without |
| Heirs' standing rank in the village at the end (0.5 is the middle) | 0.40 with the inheritance share, 0.29 without |

| Kindest five against hardest five villages (mean `good`), held-out | Kindest (+321) | Hardest (−297) |
|---|---|---|
| Takings per 1,000 person-years | 1.0 | 1.0 |
| Grudges begun per 1,000 person-years | 1.8 | 4.6 |
| Top person's share of standing | 0.078 | 0.092 |

Cost when ties landed: 2.92 to 2.95 ms per local day at 10,000 (best of three; 2.44 for the same year with ties off, measured in the same run). A regard read is about 50 ns, a tie move about 100 to 170 ns. With the mind on (2026-12-19) the same day costs 4.46 to 4.60 ms of work on one worker, and 3.05 to 3.17 with ties on and the mind off (`SoulsLab/NoMind`); villages now live in parallel, 0.65 ms of wall time on every worker; see Mind.

**What emerged, in words.** Giving more than doubled, because people ask those they are close to and the close give; refusals halved. Surplus now flows into the granary through the village tie (from 26 to 21,712). People learn mostly from the well regarded, so knowledge spreads faster (22% more known heads). Takers are lawless and hard souls and take from people they already resent or hold cool. Feuds between houses begin with a refused meal. Starvation did not rise.

Still weak:
- Inheriting regard lifts an heir's own standing (rank 0.40 against 0.29) but does not yet make standing run in houses: a child's standing barely follows the parent's either way. Standing comes mostly from what a person does (teaching, giving), and five years is short.
- Hard villages begin more than twice as many grudges, but on held-out salts they took no more often than kind ones (1.0 against 1.0 per 1,000 person-years; on the tuning salts 5.6 against 0.9). Takings are rare (761 in 214,626 person-years), so five villages a side is a small sample.
- Standing is not very concentrated (the top person holds about 8% of a village's). There is no village-wide choice yet to concentrate it.
- One tuning village (salt 2, village 24) starves in a winter after outgrowing its forage. It does so with ties off as well, about twenty days later.
- Nobody nurses the sick, so the sickness row is missing. The chronicle shows no belief because the lab makes no god acts.
- Every number in the ties file is a first pass.
- Ties add about 0.5 ms a day to 2.44: seeking a candidate about 0.15, the rest spread over event rows, offers, standing and the behaviour ties cause (more asks, gifts and lessons). The folk cost gates read one named budget, `FolkLaw.DayBudgetMs` in `Folk.h` (4 ms while the day ran on one thread; 1.5 ms since villages run in parallel). With the mind on they read about 0.65 ms on this PC (see Mind for the work per core and its own budget).
- The ties-off control must be named in full: `-FolkData=SoulsLab/NoTies`. A folder name that does not exist loaded the default rules without an error; fixed in the Mind step (a missing folder now fails with its name).
- With ties, some households grow past what the close view's old night limit allowed (ten people in 205,104 stood 0.09 m outside 22 m). `HomeReachM` in `FolkNear.h` is 24 until the close view derives that distance from the household's size.

**What a village-wide choice would need from standing.** The adversaries step will add the first choice a whole village makes (to flee, fight or pay). Standing already gives it what it needs without a new label: whose regard counts and by how much. A village choice could weigh each person's own pick by their standing, scaled by the listener's `auth` (so authoritarian souls follow the most regarded and egalitarian ones count heads), and the leader in name only would become the person whose pick weighs most. It would need standing refreshed on the day of the choice, a rule for when the most regarded disagree, and a row naming what a choice that goes against someone's pick does to their ties toward those who carried it.

### Mind (2026-12-19)

**Built on.** Needs are decaying motive meters, as in The Sims and RimWorld's needs. Mood is RimWorld's mood: a sum of need states and remembered "thoughts", each fading on its own clock. A memory that refreshes rather than stacks, with a repeat count, follows SoulSketcher's fork-stream canon ("repetition-gated nudge, never a rewrite"), so soul drift can read it next. Names from syllable tables keyed by a seeded hash are the usual procedural-name shape (Dwarf Fortress, Crusader Kings culture name lists). Nothing here is new.

**Needs are rows** (`Content/Seed/Souls/folk-needs.json`). Every option names a need row; the row's level (thousandths) scales the option's worth exactly as before, through SoulSketcher `Evaluate`. A row reads its level either from a **source**, an existing mechanic (food, rest, warmth, craft, neighbours, asker, care, constant), or from a **meter**, a stored 16-bit value on the person that rises each local day and is eased by things that really happen. A meter row has a rise per day, scaled by a soul axis, a trait (`EFolkScale`, to a power) and age bands; a condition it rises under (unpartnered, childless, household, alone); eases (an event from the one event list, or a finished act, with an amount; or a daily ease while a condition holds); and a wake level whose upward crossing is the existing "a need crossed its threshold" event, so people still decide on events. The three constants `KinUrgeQ`, `CuriosityQ`, `CareUrgeQ` are gone:
- **curiosity** rises while a person learns nothing new (learning trait squared, `spirit` axis), eased by a study, a lesson learned, a discovery, an exploration;
- **longing** rises for an unpartnered or childless adult (age bands from 16 to 42, `good` axis), eased by courting, partnering, a birth;
- **company** (new) rises every day and is eased by days spent beside someone (household, lessons either way, courting, raising, being fed) and by a new option, **visit** ("Keep company with someone"; whom: the `visit` seek row in `folk-ties.json`; it moves ties through the new `visited` event rows);
- **care** comes from the real child: its cold, and a newborn own child's need falling to nothing at the care age.

**Mood** is derived, never stored per person as truth: base 10, minus each unmet need times its row's mood weight (counted above the row's `from`), plus the feelings of the memories the person still feels. Every term is a whole point, so any change of mood closes exactly against its named causes (the gate checks this over two years for every seventh person of a village: 2,700 day-to-day steps, 0 unexplained). `FFolk::Mood` is MoodOf taken when the person last decided; it is saved and only read by the mood rows. Mood acts only through rows in `folk-mind.json` `mood`: a worth tilt per option at low and at high mood (rest +60 and visit +80 when low; teaching, courting, exploring, sharing more when high) and a factor on named rules through `FFolkMap::Scale` (foraging 0.92 low / 1.05 high; gathering, building, making 0.9 / 1.05). No break states. With no row, mood does nothing.

**Memory of one's own life.** A sparse list per village sorted by holder, at most 8 per person (`memory.cap`), flagged by bit 64 in `FFolk::Flags`, saved exactly. A memory is 12 bytes: holder, about whom (a person id, a study, a god, or 0), local day, row, signed feeling (−63..63) and a repeat count (0..7, "8 times or more"). Rows (`folk-mind.json` `memories`, 25 of them) name the event they form on, the holder, whom it is about, the feeling when fresh, `lasts` (local days until the feeling has faded to nothing; the memory stays as part of the story), `keep` (resistance to being pushed out; the lowest keep goes first, oldest first), an optional soul axis, `byRegard` (the feeling scales with the regard held before the event, so losing a loved child weighs more than a distant neighbour), and `tilt` rows that move named options while the feeling lasts (`same`: the task they were doing; hurt while foraging makes foraging worth −150 for a while, less for bold souls; going hungry makes keeping food worth more). Memories form from the one event dispatch that moves ties (`Happen`); the events it now carries, each fired where the thing happens: given, refused, taken, lesson, taken in, partnered, born, shared, granary, god act, bereaved (partner, child, parent, sibling, with the cause), orphaned, injured (with the task), fell ill, recovered (illness), unfed, discovered, became a parent, inherited, visited. A repeat refreshes and counts. Memory is the only place a feeling comes from; no timer makes anyone sad.

**Names** (`folk-names.json`): syllable tables per name table for given names (by sex) and house names; each kind row names its table. A name is derived from id, kind and sex; a house's from its founder's id. Nothing is stored and no rule reads a name (the gate scans the rule sources). `FolkNames.h` has the one function. The view, the feed, the panel, the chronicle and the life story write `Mira Velk #6602`.

**Receipts.** The journal (Tab) shows Felt needs, Mood, and a Remembers block (newest first, with day and what is still felt); each tie line names the newest memory about that person as its reason. `-FolkChronicle` now tells a season's new friendships together with what the holder remembers of the other, and the village's mean mood. `-FolkLife=<id|eldest|most-regarded|most-bereaved>` next to the FolkMind gate writes one person's whole life from the hooks to `Saved/Automation/life-salt<S>-<id>.txt`. The village also keeps every event of the latest day, unsaved, beside its 12-event ring (`FSettlement::LatestDayEvents`), for the view.

**How to add things.** A need: a row in `folk-needs.json` (`source`, or `meter` with `rise`, `axis`/`scale`, `trait`/`traitPower`, `ages`, `risesWhile`, `eases`, `wake`, `start`, `born`, `mood`). A memory: a row in `folk-mind.json` `memories` (`on`, `holder`, `about`, `kin`, `act`, `feeling`, `lasts`, `keep`, `axis`/`scale`, `byRegard`, `tilts`, `text`). A mood effect: a row in `mood.tilts` or `mood.rules`. A name table: a row in `folk-names.json` named by a kind. Loading fails with file, row and field named, for example `folk-mind.json: grieving: on: unknown event wept`; a `-FolkData` folder that does not exist now fails with its name.

`SoulsLab/NoMind` (needs rows that restate the old constants, no meters, mood, memories or visit) reproduces the held-out totals before this step exactly. `MindNoVisit`, `MindNoMemory`, `MindNoMood` and `MindLean` (no host-side visit rows) take one part away each, for the cost split.

**Gate.** `Godgame.Genesis.FolkMind` is in `Tools\Verify.ps1`. It checks the missing-folder failure; `BadMind` and 22 malformed cases; that NoMind is inert; one loop over every need row (11 of 11: rises, axis, wake, eases by event and by act, in range over a year); one loop over every memory row (25 of 25: event, holder, whom, scaled feeling, refresh and count, fade to zero at `lasts`, `byRegard`), the cap and who is pushed out; mood against hand-built sums, every mood row's direction, and mood receipts over a run; determinism, save, restore and continue day by day, FOL8 tag, a FOL7 file refused and untouched; names; the latest day's events (708 kept on a day when the rings held 462; saved bytes unchanged); cost. Save format FOL8 (leaders and the mean standing are saved now: deriving them on restore read a different living set and the restored run drifted).

**Measured.** Tuned on salts 0 to 2; the table is held-out salts 3 to 6, run once (10,000 folk in 40 villages, 5 years; `Saved/Automation/mind-heldout.log`, NoMind control `mind-nomind-heldout.log`).

| Held-out salts 3-6 | NoMind | Mind |
|---|---|---|
| Living at the end / births | 45,643 / 8,058 | 45,264 / 7,648 |
| Deaths per 1,000 person-years: starved / injury / wear / sickness / all | 0.51 / 7.06 / 3.05 / 0.63 / 11.25 | 0.53 / 6.97 / 3.03 / 0.65 / 11.17 |
| Lessons / known heads / made | 93,712 / 238,869 / 47,361 | 75,587 / 228,037 / 44,965 |
| Asks / gifts / refusals / takings / taken in | 71,925 / 58,309 / 4,917 / 761 / 118 | 73,384 / 58,805 / 4,571 / 606 / 137 |
| Ties per person / friendships begun / begun with a visit | 1.97 / 15,131 / 0 | 2.53 / 27,291 / 9,057 (33%) |
| Share of person-days lonely (company pressing) / grieving | 0 / 0 | 0.002 / 0.036 |
| Mood: mean, deciles 10..90 | none | 4.1; −8 −1 2 4 7 9 10 10 12 |
| Mood, kindest five villages / hardest five | none | 3.7 / 4.7 |

| Experience changes choices, held-out (tuning in brackets) | NoMind | Mind |
|---|---|---|
| Forage picks after being hurt foraging, against matched unhurt | 0.570 vs 0.540 | 0.462 vs 0.589 (0.467 vs 0.593) |
| Days until the hurt return to foraging, bold / timid | 3.7 / 4.8 | 4.5 / 6.3 (4.5 / 6.0) |
| Keep-food picks with a full pantry after going hungry, against matched | 0.958 vs 0.946 | 0.989 vs 0.933 (0.985 vs 0.929) |
| Study or learn picks by learning-trait third, low / mid / high | .190 / .188 / .189 | .158 / .163 / .170 |
| After losing a child: mood / rest share / forage share (others) | — / .221 / .308 | −15.6 (4.4) / .272 (.423) / .291 (.170) |

Per person: `sizeof(FFolk)` 196 (budget 256; meters 6, mood 2, a derived felt-until day 4); 12 bytes a memory; 2.7 memories a person after half a local year, 5.4 after a year and a half.

Cost: a day at 10,000 folk, best of three on a quiet machine. On one worker it is 4.46 to 4.60 ms with the mind against 3.05 to 3.17 for NoMind (five runs; 4.33 to 4.51 and 2.99 to 3.08 before the day was split, within about 0.1 ms of noise). That is the work per core, about 0.45 µs per person a day, and the gate logs it on its own line (`Folk mind cost one_worker`). Villages now live in parallel, so the wall time on this PC (24 logical cores) is:

| Workers | 1 | 2 | 4 | 8 | 23 (every worker) |
|---|---|---|---|---|---|
| Mind, ms per day | 4.50 | 2.33 | 1.25 | 0.79 | 0.65 |
| NoMind, ms per day | 3.11 | 1.63 | 0.88 | 0.61 | 0.50 |

Past eight workers it gains little: the ordered part is serial and the largest villages set the pace. Two budgets in `Folk.h` hold this (set 2026-12-19, when the day went parallel): `FolkLaw.DayBudgetMs` = 1.5 ms for the day as the game runs it, on every worker (every folk cost gate reads it), and `FolkLaw.DayWorkBudgetMs` = 6 ms for the same day on one worker, checked in `Godgame.Genesis.FolkMind`. The second is the work itself: many watched places share the cores, so a new behaviour states its one-worker cost.

**A day in two parts.** "Compute in parallel over independent partitions, commit shared effects in one fixed order", the shape of Unreal's own `ParallelFor` use in this module (`Canopy.cpp`, `PlanetMesh.cpp`, `Transplant.cpp`) and of job systems that replay a command buffer by sort key. The village part (`FFolkMap::Live`, then `Bear` for the births) runs every village at once with `ParallelFor`; a worker takes the next village not yet taken, so a village is never split, and everything it touches is that village's: its folk, marks, ties, memories, bodies (`FSettlement::Bodies`), its dice, and its share of the day (`FFolkDayPart`: counts, rule sums, listeners' writes). The deciding person's looked-up state is per thread (`FFolkMap::Here`). The ordered part runs on one thread, village after village: god acts before the day, then birth ids (each village gets the next range, so ids are those a one-village-at-a-time day gives), then each village's counts and rule sums and its listeners' writes. Anything that later crosses villages (travel, trade between villages, a god's act on several villages) runs in the ordered part. Hooks run at the moment they name, on the village's worker, and see exactly what a one-village-at-a-time day shows; a listener writes anything shared through `FFolkMap::Later`, which the ordered part runs in village order. `-FolkThreads=N` (or `FFolkMap::Threads`) sets the workers; 1 runs the same code inline. Proof: the history fingerprint above and all 71 held-out lab lines (mind and NoMind) are unchanged, the chronicles and lives of salt 3 are byte-identical, 98 runs at 1, 2, 4, 8 and 23 workers gave the same saved bytes, and `Godgame.Genesis.FolkMind` runs the same year on one worker and on every worker and compares the bytes, counts and rule sums. A rule sum is each village's day sum added in village order: the same at any worker count, different from the old order only in a double's last bits (no printed line changed).

Where a day goes (phase timers, one year from the cost founding; the timers themselves add about 1.8 ms, mostly in urgency, so read shares rather than sums): decision sites outside the parts below 19%, urgency 17% (57,000 option reads a day), SoulSketcher `Evaluate` 13% (7,500 a day), the rest of the day loop (eating, cold, chances) 15%, mood and memory tilts 7% (6,300), meters 6% (10,100), seeking 4%, work 4%, starting acts 3%, tie moves, memory forming, bodies, event dispatch, standing, visits, births and deaths 1 to 2% each. Against NoMind the mind adds mood and memory tilts (about 0.35 ms), meters (about 0.22), decision-site work around them (about 0.18), memory forming, event dispatch and tie moves (about 0.25) and the visit option's extra urgency, `Evaluate` and seeking (about 0.25). The what-if folders: without visits 4.02, without memories 4.11, without mood 4.45, without host-side visit rows 4.39.

The speed pass (history byte-identical: the cost lab's fingerprint of salt 3 after two local years at 10,000 folk stayed 3,058,488 bytes, SHA-1 `3852675346163F3A36C3AB5A4EC4CCBE4A5CB120`, and all 71 held-out lab lines were unchanged; the earlier log carries each twice) found no single large cost: a decision reads body age, marks, hunger and the shelter need once, and small header reads are inlined, for about 0.1 ms. Tried and dropped for no measured gain: a per-person cache of meter rises, a branch-free search of the sorted tie and memory lists (slower), a tighter option loop, and constant divisors inside `Evaluate` (0.04 ms). Run the lab with `-FolkCostOnly` (only the cost lab) or `-FolkCost` (after the gate) on `Godgame.Genesis.FolkMind`: per worker count (1, 2, 4, 8, every worker, or only `-FolkThreads=N`) it times the mind and NoMind, compares every run's saved bytes with the first, and prints the fingerprint.

Still weak:
- The work per core (one worker) is near 4.5 ms; parallel villages hide it on a many-core PC, not on a small one. A listener that writes shared state outside `FFolkMap::Later` would race; nothing checks that at compile time.
- Curiosity differs by learning third, but only by 8% (.158 to .170); people learn about a fifth less than with the old constant, because the meter sits lower on average than 450.
- Loneliness is rare (0.2% of person-days): the company meter is eased by most of village life, so visits come more from idle choice than from need.
- The kindest villages are slightly less happy than the hardest (3.7 against 4.7); not explained yet.
- Some injuries happen while resting (the body file gives rest an injury rate), which reads oddly in a life. (The self step words these as mishaps; see below.)
- Recovery fires for illness only; wounds that heal form no memory.
- Every number in the needs and mind files is a first pass.

### The self (2026-12-19)

Part 1 of the individual's self: standing that is earned, a stat sheet, and words the view reads. Ambitions, desires and souls drifting from repeated memories are part 2 and not built.

**Earned standing.** Prestige, as Henrich and Gil-White (2001) describe it, is deference people give freely to someone of valued skill or generosity, and it is not the same as liking. Here every event row in `folk-ties.json` may carry `esteem`: the share of a positive move toward the other person that is esteem.
- Esteem rows: `thanks` 0.8, `taught` 1.0, `sheltered` 0.6, `hosted` 0.15.
- Affection only: `helped`, `pupil`, `foster`, the pairing and birth rows, `visitor`.
- A tie keeps its whole regard, as before, plus the esteem part of it, stored as a share in the same 16 bytes (`FFolkTie::Share`). Both fade together.
- Standing is what others' esteem toward a person adds up to (`standing.counts: esteem`). Regard as a whole still decides whom people give to, visit and court.
- An heir receives `heirs.regardShare` of the regard held for the dead, and `heirs.esteemShare` of its esteem. The control `SoulsLab/NoSelf` sets `counts: regard`.
- There is no age rule for leaders. It is measured instead: no village's most regarded person was a child at the end of five years, before or after.

**The stat sheet** (`folk-stats.json`, `FolkSheet` in `FolkNames.h`) has six derived numbers: Might, Vigour, Finesse, Wits, Senses and Presence.
- Each row names traits and body capacities with weights.
- Inborn is the weighted mean of the trait multipliers. Now is inborn times the weighted mean of the capacities, so a mark only ever lowers it.
- Points are 10 at a multiplier of 1.0, `perUnit` per 1.0, shown within `range`. The sheet names the mark that costs most ("Vigour 9 of 10 (wear of age in the right lung)").
- The calling is the trade of a person's highest skill with a rank word ("a skilled brewer").
- No rule reads any of this; the FolkSelf gate scans the rule sources for it.

**Two new traits**, each one gene row (`mien`, `recall`) and one scale rule:
- `presence` scales the esteem a person's deeds earn;
- `memory` scales how long a memory's feeling lasts.

New gene rows roll on their own stream keyed by the gene's id (`shared: true` keeps the first ten rows on the village stream). Adding a row moves no other gene: checked against `SoulsLab/NoSelfGenes`, with 10,000 founders and none moved.

**Words.**
- Need rows carry `label` and `felt`; the context rows (craft, asker, neighbours, mentor) are not felt.
- The mood word comes from `mood.words` bands in `folk-mind.json` through `FolkMoodWord`.
- Event sentences carry amounts ("gave 3.0 food to").
- Memory rows about another person carry the other end's wording (`other`, with `{holder}`), read through `FolkRememberedBy`.
- A visit is a day event (`EFolkEvent::Visited`), so `LatestDayEvents()` carries it.
- The journal (Tab) gains Sheet and Calling lines. `-FolkLife` prints the sheet at the start (or at birth) and at the end.

**Four things seen in lives, fixed in data.** Each was measured before and after, held-out salts 3 to 6 over five years, before = `NoSelf`:

| | before | after |
|---|---|---|
| adults at full curiosity | 11.5% | 5.5% |
| child injury deaths per 1,000 child-years (6 to 13) | 15.4 | 0.1 |
| child injury deaths (under 6) | 9.8 | 0 |
| discovery share of memory slots | 38.7% | 34.0% |
| bereavement, pairing, taken-in memories still held | 100% | 100% |

- **Curiosity.** It is now also eased by visiting, teaching, a newborn in the house, a god's act and making things. 97% of those at full had learned nothing in a year. "First visit" and "a product new to its maker" would need a novelty rule, so the eases count every such event.
- **Child injuries.** The child injury row hit any part at severity up to 1, at the rate of exploring. Children were not doing adult tasks: almost all child injuries come while resting or between tasks. The row now hits mostly limbs, at severity 0.02 to 0.8.
- **Discoveries.** `keep` dropped from 400 to 200. Life memories were never pushed out.
- **"Hurt while resting".** That is the `any` injury row: a mishap at any moment without a task row. Memories and lives now word it as "going about the day" or "in a mishap", and name a task only when its own row applies. The hurt memory still lowers the worth of resting for a while; changing that would need a rule.

`NoSelf` keeps the old needs, mind and bodies files, so it reproduces the Mind step's history exactly.

**Teachers (report only).** The top tenth of teachers ask for food about four times as often as other adults: 0.96 against 0.27 asks a year (1.45 against 0.25 before). The most regarded teacher in salt 3 under `NoSelf` (Coredun Brookholt #6459) taught 49 times and asked 53 times, 2.65 times a season.

**Run it:**
- Gate: `Godgame.Genesis.FolkSelf`.
- Lab: add `-FolkLab '-FolkLabSalts=3,4,5,6' '-FolkLabYears=5'` for leaders, curiosity, memory slots, injuries and teachers.
- Lives against the control: `Godgame.Genesis.FolkMind` with `-FolkLab ... -FolkData=SoulsLab/NoSelf`.

**Measured** (held-out, five years, Souls against `NoSelf`):

| | Souls | `NoSelf` |
|---|---|---|
| births | 7,645 | 7,648 |
| injury deaths | 510 | 1,487 |
| wear deaths | 708 | 646 |
| sickness deaths | 100 | 138 |
| starved | 109 (0.50 per 1,000 person-years) | 113 |
| gifts | 51,925 | 58,805 |
| lessons | 71,076 | 75,587 |
| visits | 137,116 | 101,888 |
| ties per person | 2.48 | 2.53 |
| mood mean | 4.92 | 4.12 |

Standing correlates with the rest of the house at .125 against .155. A day at 10,000 folk costs 0.70 ms on every worker and 4.69 ms on one.

**Mood by village year** (`-FolkMoodYears=25` on the FolkSelf gate, held-out salts 3 to 6). Mood falls with the years: 4.9 in year 5, 2.4 in year 10, -7.3 in year 20 and -14.4 in year 25 (it was -18.0 in year 25 before the fix below). Two parts grow; memories, food, rest, longing and company stay small.
- **Warmth: true within today's rules.** It costs 0 mood points up to year 9, -7 by year 20 and -14 by year 25. Huts decay 8% a year, and building needs loose stone or wood on the ground, which is finite. Once a village has used it up, the share without a bed climbs: 0% in year 5, 6% in year 10, 55% in year 20, 71% in year 25. Bodies are barely cold (30 of 1,000), and nobody dies of exposure. Part of it is an artefact: the warmth need reads the village's share without a bed, so a person who has a bed feels it as much as one who has none. Fixing that needs a rule: a bed per household, or mood reading body cold only. Regrowing wood is also a rule.
- **Curiosity: an artefact, fixed in data.** Discoveries fell from 1.35 a person a year to 0.02, and lessons from 0.43 to 0.10: the village runs out of things to learn. The meter then had nothing left to ease it, and 64% of people sat at full from year 10. Fix: curiosity now rises more slowly with age (factor 1 under 14, 0.6 from 14, 0.3 from 30, 0.15 from 50), and visiting eases it by 60 (was 25). At full in year 25: 30% (was 64%). Mood cost: -3.9 (was -6.5).

**Child leaders.**
- The live founding: `-FolkLiveDay=750` founds the way `SettleFolk` does, at the planet's loaded date with ranges in place. That differs from the lab's founding at day 0 without ranges, so the two are different villages. At day 750 (year 21), no village was led by a child and no child was in a top four, counting by esteem or by regard.
- The lab over 25 years: counting by regard, children made 0 to 1.9% of top fours and led 0.6% of villages in year 25. Counting by esteem, none.

**How different people are.** Each trait's multiplier for the middle 80% of people spans about ±6% to ±9% around 1.0. Founders and those born in year 5 match. The spread comes from `folk-kinds.json` (`default: mean 128, spread 40` per copy, blended, `poolSpread 8`) under trait ranges of 0.6 to 1.5. That is why the stat deciles sit at 9 to 11 points.

Still weak:
- Gifts fell 12% and lessons 6%. More of the day goes to visits (+35%), which now also feed curiosity.
- A widow may pair again within days of a death; mourning that holds back courting would be a rule.
- Callings read alike: many long-lived adults end as master brewers.
### People who change and differ (2026-12-19)

People now change with what happens to them, have a say in whom they marry, differ more from birth, and sleep under their own household's roof.

**Souls drift (SoulSketcher's rule).** From `C:\dev\SoulSketcher\tools\validate_fork_stream.js`, lines 21 to 23 and 26:
- "mutation kinds are timescale-legal (immediate: context · shortTerm: mood/intent · longTerm: memory/loyalty/axis_drift); any axis_drift has |deltaQ| <= 15 (repetition-gated nudge, never a rewrite)"
- "RECEIPT CLOSURE (R24-style) ... == Σ shortTerm deltas"

What follows from it here:
- A memory row may carry `drift` entries (`axis`, `amount` within ±15, `from`) and must then name a `cause`. Drift applies only inside `Remember`, so a memory event is the only way a soul moves; no timer moves anyone.
- The repetition gate: an entry applies once the holder's memories of that row add up to `from` happenings (each memory's repeat count plus one). SoulSketcher does not say what the gate counts; this is my choice.
- Both sides can carry rows: what was done to someone (robbed, refused, fed, taken in, hurt, lost a child or partner, went hungry, a god's help) and habits (took, gave, taught, visited, hosted). No row moves Warlike or Peaceful; the conflict step brings them.
- A person stores an inborn soul and a current soul (`FFolk::Born` and `FFolk::Soul`, 10 axes of int16 each, so 20 more bytes). A child inherits from the parents' **inborn** souls. SoulSketcher does not say how inheritance treats drift; I chose inborn so that a life is not inherited.
- Upbringing is its own cause: each day of raising one's own child moves the child toward the raiser's current soul by `upbringing.share` of the gap, at most `upbringing.most` (2% and 3 points). SoulSketcher is silent on upbringing.
- Receipts: every drift fires the `Drifted` hook. Current minus inborn equals the sum of a person's drift receipts (gate: 1,021 of 1,021 people closed). The journal shows "born ... / now ..." and what moved it; `-FolkLife` names the moves season by season; the chronicle prints each year's village mean per axis and what moved it most.

**A say in courtship.** The courted person answers through the `courted` situation in `folk-situations.json` (`court` against `decline-suitor`), picked like a food request. Worth comes from regard and standing toward the suitor (`folk-ties.json` weights), their own longing, mood and memory tilts. A fresh loss tilts against it: while a partner's death is still felt, `lost-partner` tilts `decline-suitor` by +220 and `court` by -400, so the bereaved neither accept nor go courting soon. A refusal is the tie event `declined`: the suitor remembers "turned down", the decliner remembers "declined". Without the situation (the control), the old path says yes always.

**People differ more.** `folk-kinds.json`: gene spread 96 and pool spread 24 (were 40 and 8). The genes of survival keep spread 40: frost and vigour (hardiness), span (ageing), brood (fertility). At 96 wear and sickness deaths doubled (`SoulsLab/ChangeOldSpread`). Strength's range in `folk-genes.json` widened to 0.45 to 1.6.

**Homes and warmth.** `folk-land.json` says where beds belong: `household` (now) or `village` (as before). A person holds beds (`FFolk::Beds`, 4 bytes, saved). A couple shares their beds. Anyone without beds sleeps under their provider's roof (mother, father, keeper, up to two steps), else with a grown child or a sibling: kin take kin in. Cover is that household's beds against the people under its roof; the warmth need and the cold shield read it. Wood regrows on growing days toward what the habitat stands (`wood.regrowthPerYear` 1.0); stone does not.

**Run it.**
- Gate: `Godgame.Genesis.FolkChange` (drift rows, receipts, courtship answers, homes, wood, bad data).
- Lab: add `-FolkLab '-FolkLabSalts=3,4,5,6' '-FolkLabYears=25' -FolkChangeWhatIf` (Souls against `SoulsLab/NoChange`, plus `Hardship` with half forage and `Plenty` with double).
- Cost: `-FolkChangeCost`, optionally `-FolkChangeCostAgainst=SoulsLab/<folder>`.
- Lives: `Godgame.Genesis.FolkMind` with `-FolkLabSalts=3 -FolkLabYears=25 -FolkLife=most-vengeful+most-good`.

**Measured** (held-out salts 3 to 6; `NoChange` reproduces the earlier totals exactly).

Five years:

| | Souls | `NoChange` |
|---|---|---|
| births | 8,800 | 7,592 |
| starved | 199 (0.91 per 1,000 person-years) | 111 (0.51) |
| exposure deaths | 205 (0.94) | 0 |
| injury deaths | 565 | 549 |
| wear deaths | 767 | 683 |
| sickness deaths | 261 | 116 |
| lessons | 59,317 | 65,928 |
| gifts | 47,573 | 47,881 |
| takes | 767 | 607 |
| ties per person | 2.44 | 2.44 |
| mood mean | 5.02 | 5.65 |

Twenty-five years:

| | Souls | `NoChange` |
|---|---|---|
| starved per 1,000 person-years | 3.66 | 2.84 |
| exposure | 1.58 | 1.22 |
| wear | 9.39 | 10.42 |
| share without a bed, year 25 | 23% | 73% |
| mood, year 25 | -5.9 | -14.4 |
| Gini of household stores, year 25 | 0.31 | 0.49 |
| pairings / births | 22,321 / 49,852 | 18,715 / 43,287 |

- How much souls move: village means move little. Over 25 years the mean moved 16 points toward Xenophilic (on ±1000: visits and being fed) and 4 toward Good, against 5 or less from births and deaths. Over 25 years a single village moves up to 158 points on one axis, mostly from who is born and who dies. Single people move far: the most vengeful drift is +795 (robbed by one neighbour about 50 times), the most good +541.
- What limits it: the ±15 per happening and the gates. A person meets only a few drifting events a season, so the mean barely moves while individuals with a repeated story move a lot.
- Courtship: 41% of offers are declined in five years (91% by the freshly bereaved, 22% by others). The answer equals the pick every time (8,931 of 8,931). The bereaved pair again later than under always-yes: median 66 days against 43 over five years, 81 against 96 over 25 years. Pairings rise (4,823 against 3,383) and so do births (8,800 against 7,592); I did not trace why pairings rise.
- Traits: strength 10th/90th percentile 0.81/1.20 (was 0.94/1.06), learning 0.83/1.22. Village strength means span 0.92 to 1.11. Stat points: 10th percentile 7, 90th 14; 3 or fewer 0.5%, 18 or more 0.4%.
- The weakest strength tenth starves most over 25 years (4.5 per 1,000 against 2.8 for the strongest), and is given the most food by neighbours (56,000 gifts against 33,000). The strongest tenth teaches and leads more (31 leaders against 8). Under `Hardship` the weakest tenth starves at 74 per 1,000 against 35.
- Callings: 5.3 distinct per village (4.0 before). "Master brewer" still holds 85% of adults with a calling.
- Cost: a day at 10,000 costs 0.68 to 0.70 ms on every worker (NoChange 0.63 to 0.64; guard 1.5) and 5.38 to 5.77 ms on one worker across quiet runs (NoChange 4.67 to 4.79; guard 6.0). Household beds are most of the added cost: 0.59 of the 0.71 ms on one worker, timed against `SoulsLab/ChangeVillageBeds`. The one-worker margin to the guard is thin.

Still weak:
- Starvation over 25 years is higher than the control (3.66 against 2.84 per 1,000 person-years): more births, and the weakest starve more. Sickness deaths over five years doubled (261 against 116).
- A chronic thief can rob one neighbour for two years; the victim's soul moves, nothing else happens. That waits for conflict.
- Mood still falls with village age (5.0 in year 1, -5.9 in year 25), now mostly from the one in five without a bed: wood regrows but slowly.
- A tie to a house can flip and form again within days ("began to resent house X" twice).

### Intent and attempt (2026-12-19)

A person now notices, judges, chooses and tries, and a try can go well or badly. One check does all of it. Branch `claude/folk-rolls-20261219`; it was handed over at a checkpoint (see "Status by part" and "Left for the next builder").

**The check.**
- Code: `Source/Godgame/FolkRolls.h` and `FolkRolls.cpp`.
- Data: `Content/Seed/Souls/folk-checks.json`.
- The method is the d20 check of D&D with the four degrees of Pathfinder 2e:
  - a die plus a modifier against a difficulty;
  - ten or more over is a critical success, ten or more under a critical failure;
  - a natural 20 raises the degree one step, a natural 1 lowers it.
- An opposed check rolls both dice from one draw, so A against B is exactly the mirror of B against A.
- Types:
  - `FFolkChecks` holds the rows. `Find(ECheckUse)` returns one row per use, or null.
  - `Roll(Mod,Dc,Dice)` and `Read(Die,Mod,Dc)` give an `FCheckResult` (degree, margin, die).
  - `FCheckRow::Of(EDegree)` gives an `FCheckDegree`. Its fields are factors or points: yield, days, skill, harm, hurt, drift, sway, error.
- The modifier is `FFolkMap::Mod`: the row's weighted stat points from the sheet (`FolkStatPoints`; `(points - 10) / 2`, rounded down), plus the deed's trade skill (up to `skillMost` 8), plus `while` modifiers (for example a keeper on watch).
- `FFolkMap::Check` makes an unopposed roll; `Contest` makes an opposed one. Both draw from the village's own stream and fire the `Checked` hook.
- One law: a stat enters a deed through its check or through its scale, never both. A checked deed drops its trait, body and skill factors.
- A use with no row keeps the previous step's behaviour exactly.

**Where degrees become outcomes** (all in `Folk.cpp`):

| Function | What it reads |
|---|---|
| `Work` | forage, gather, study, make, build: yield, practice, harm |
| `Finish` | make, build, watch-learn |
| `Heal` | mend |
| `Lesson` | learn; the teacher's modifier lowers the learner's difficulty |
| `Watching` | watch-notice, watch-learn |
| `Decide` | notice: one roll a decision, read against each option's `dc` in the file's `notice` list, eased by `needEase` times urgency; judge: one roll per judged option, error points |
| `Answer` | persuade: sway points on the answerer's yes options |
| `Start` | take against guard; force against resist |
| `Trouble` | confront (fight against fight); drive against stand |
| `Drift` | hold: a soul push lands times the degree's `drift` |

Injuries from fights use the `fight` row in `folk-bodies.json`.

**Trouble, and how wrongs end (option C).**
- Memory rows marked `"wrong": true` in `folk-mind.json`: robbed, robbed by force, foiled thief, beaten, justice denied, driven off, kin wronged.
- `FFolkMap::Wronged` finds the strongest wrong still felt against a living person. It drives the options `confront`, `let-go` and `drive-off`, and the grudge need (not felt in mood: the memory already is).
- `watch-store` is `"prompted": true`: it is offered only while a felt memory tilts it, and it is asked first in `Decide`.
- Endings are tie events (`PaidBack`, `MadeGood`, `Rebuffed`, `Forgave`, `DrivenOff`). Each forms memory rows whose `ends` list closes the wrong and whose `drift` turns the soul:
  - paid back: toward Warlike and Vengeful;
  - made good: toward Forgiving, Good and Peaceful;
  - justice denied: toward Chaotic and Vengeful;
  - let go: toward Forgiving and Peaceful.
- Being beaten or beaten off tilts confront by -250 while felt (less for bold souls).

**Counts for the view.**
- `FSettlement::Today` counts, per village for the day just lived: requests for food, takings (stealth and force), foiled takings, confrontations, fights, and watches.
- It is zeroed when the village's day starts and is not saved.
- The gate checks it against the map's tallies.
- `FGodAct::FeltAfterDays` (1): `Give` applies an act at once, between days, so the next day is the first one lived with it.

**Lab folders** (`Content/Seed/SoulsLab/`):
- `NoRolls`: main's data with an empty checks file. It reproduces main exactly (the control).
- `RollsDeeds`: deed checks only.
- `RollsNotice`: deeds plus notice and judge.
- `RollsTrouble`: every check except persuade, hold and watch.
- `BadRolls` and `BadTrouble`: must fail to load (hold drift past SoulSketcher's ±15; a watch option without check rows).
- Every older control folder (`NoMind`, `NoTies`, `NoChange`, `MindNoVisit`) has an empty checks file.

**Tuning.** Tuned on salts 0 to 2 only; salts 3 to 6 were run as held out. The tuned numbers:
- deed yields: forage and gather success 1.6, critical success 2.3, failure 0.75, critical failure 0;
- learn difficulty 8;
- persuasion sway -60 / 0 / +40 / +90;
- hold critical success 0 (it used to reverse the push, which made a wrong made good push toward Evil);
- watch-store worth 200;
- the defeat tilt -250.

**Run it.**
- Gate: `Godgame.Genesis.FolkRolls`, in `Tools/Verify.ps1` after FolkChange. It checks:
  - degree shares within 5 standard deviations of the exact chances;
  - opposed mirroring, one draw per check, same seed same result;
  - modifiers as stated, and that every use rolls;
  - that the day counts add up;
  - 15 malformed-data cases and the two bad folders.
- Lab: `-FolkLab -FolkLabSalts=3,4,5,6 -FolkLabYears=5`.
- Cost by part: `-FolkRollsCost`.
- Lives: `Godgame.Genesis.FolkMind` with `-FolkLab -FolkLabSalts=3 -FolkLife=most-robbed+most-bereaved+most-regarded`.
- Chronicles: `Godgame.Genesis.FolkTies` with `-FolkLab -FolkLabSalts=3 -FolkChronicle=kindest+hardest`.

**Status by part** (the eight parts of the brief):

1. **Lodging on events: done** (commit `4292bab`). It is history-identical; `NoRolls` matches main.
2. **One check and one table: done and proven.**
   - 36 of 36 unopposed pairs within 5 standard deviations (worst 4.13).
   - 16 of 16 opposed pairs mirrored; one draw each; same seed same result.
   - 200 of 200 modifiers as stated.
3. **Deed attempts: done and proven.**
   - Food per forage day by Senses+Might tenth: 4.57 to 5.49.
   - Lessons per person-year by Wits tenth: 0.215 to 0.274 (`NoRolls` flat at about 0.26).
4. **Notice and judge: done and proven.**
   - Share not noticed by Senses tenth: 33% to 11%.
   - Judging error by Wits tenth: 96 to 69 worth points.
   - Audit 100%.
5. **Trouble with option C: done and proven.**
   - Confront per 1,000 decisions, low / middle / high third: Bold 0.20 / 0.31 / 0.57, Chaotic 0.16 / 0.31 / 0.58.
   - Over five years: 3,359 wrongs; endings: 424 paid back, 670 made good, 1,388 let go, 904 driven off; 154 still felt at the end.
   - Watching foiled 35 of 358 foiled takings. Fights hurt 722 people and killed none.
   - Materialist and Corrupt show no gradient: no trouble option leans on them.
6. **The mind rolls: done and proven** by the FolkChange drift-row test, which reads each hold degree through `Checked`.
7. **Initiative: not started.** It rides with ambitions.
8. **Upbringing wording: done** (`F.Raised`, 2 bytes).
9. **Cost: done but over the one-worker guard.** See below.

**Held-out results** (salts 3 to 6, against `NoRolls` = main):

| five years | Souls | `NoRolls` |
|---|---|---|
| starved | 74 (0.34 per 1,000 person-years) | 199 (0.91) |
| injury deaths | 654 | 565 |
| wear / sickness / exposure | 766 / 180 / 202 | 767 / 261 / 205 |
| births | 8,709 | 8,800 |
| lessons | 54,573 | 59,317 |
| asks / gifts / refusals | 65,652 / 47,607 / 5,770 | 65,609 / 47,573 / 5,904 |
| takings by stealth / force | 308 / 296 | 767 / 0 |
| visits | 97,226 | 156,474 |

- Twenty-five years: starved 3.03 against 3.66 per 1,000 person-years; injury deaths 3,450 against 3,402; fights killed 3.
- A century (salt 3) against the yardstick:
  - living 17,618 (17,285);
  - starved 22.1 per 1,000 person-years (24.8);
  - mood -10.4 (-10.6);
  - asks 3.79 million (4.27); refusals 0.45 million (0.81);
  - takings by stealth 8,118 (26,471).
- Callings: 6.8 distinct per village (5.4 under `NoRolls`), but "master brewer" still holds 85% of callings. That comes from product worth, not dice.

**Cost** (one worker, 10,000 folk, clean window, other load under one core):

| Part | ms per day |
|---|---|
| `NoRolls` | 5.55 |
| deeds | 5.63 |
| notice | 5.69 |
| trouble | 6.15 |
| all | 6.13 |

- Every worker: 0.71 to 0.77 (guard 1.5).
- The trouble part is the cost. A section probe put it in `Decide`: five more options are weighed every decision. Urgency for confront takes 0.15 ms a day, let-go 0.11, drive-off 0.05, take-by-force 0.06; the rest is notice and judge reads for those options. There is no hot spot; it is per-option work.
- The one-worker guard is 6.0 ms, and main was already at 5.99 in the FolkMind harness. In a clean full Verify on this branch that check reads 6.09 ms (every worker 0.71), so `Godgame.Genesis.FolkMind` fails on cost alone. Every other Genesis gate passes.

**Cost follow-up, 2026-12-20.** A villager now remembers the latest day a wrong or a reason to shun someone could still matter. Once that day arrives, three responses can be skipped together. While a response is possible the original memories still decide whom to confront, forgive or drive off. Only prompted options need the memory tilt before feasibility and notice. The deadline is rebuilt on load. A fixed person grew from 224 to 228 bytes of the 256-byte allowance. Save layout stayed FOLB (it is FOLC since the god's hand, 2026-12-26).

| 10,000 folk, best of three, ms per simulated day | One worker | One worker without mind | 23 workers |
|---|---:|---:|---:|
| Before, run 1 | 6.4176 | 3.7306 | 0.9264 |
| Before, run 2 | 6.2495 | 3.5614 | 0.8146 |
| Deadline and deferred tilt | 5.8908 | 3.5422 | 0.7444 |
| Also check shared requirements before scoring | 5.8844 | 3.5780 | 0.7665 |
| Same, Genesis suite | 6.0182 | 3.6538 | 0.7084 |
| Also rank in one pass, lab | 6.4572 | 3.6004 | 0.8574 |
| One pass, repeated timing during the NoRolls lab run | 5.8457 | 3.5735 | 0.7955 |
| One pass, Genesis suite | 5.6456 | 3.4286 | 0.7952 |
| One pass, Body and Mind recheck | 5.8589 | 3.5126 | 0.7395 |
| One pass, repeat suite | 6.2918 | 3.9436 | 0.7870 |
| Shared hunger, search and tilt checks, lab | 5.5786 | 3.4463 | 0.7134 |
| Shared checks, repeated timing during the NoRolls lab run | 5.4843 | 3.3733 | 0.6824 |
| Shared checks, Genesis suite | 5.4599 | 3.3670 | 0.6997 |

These are headless Development runs on an i7-13700KF, UE 5.8, 40 villages over 37 days. The timing always uses the standing rules, independently of the extra lab data. The 6.0 ms guard is unchanged. The recheck cost 0.567 µs per person-day. The margin is small and timing varies. One pass keeps the two leaders and the current commitment as each choice is scored, preserving tie order and avoiding a temporary ranking list. All ten shared SoulSketcher cases and 20,000 animal comparisons passed. The first one-pass lab timing missed the guard even though its subsequent worker sweep measured 5.6776 ms. During the full suite another process was building, and FolkBody missed its separate 1.5 ms guard at 1.5874. Rechecking both tests together passed, with FolkBody at 0.7706 ms.

After the repeat suite missed 6 ms, we grouped the remaining common checks. Hunger is read once after taking stock. The same threshold covers asking, stealing and taking by force. Waiting after an unsuccessful search blocks teaching, learning, visiting and courting together. A temporary bit per option identifies which options a memory can affect. The terms still add in their original order. The lab measured 0.539 µs per person-day.

On Genesis run `Godgame.Genesis.FolkMind` with `-FolkCost -FolkLab -FolkLabSalts=3,4,5,6 -FolkLabYears=5`, then repeat the lab with `-FolkData=SoulsLab/NoRolls`. All 71 held-out lines matched their earlier run in each case. Deaths from starvation, injury deaths, births and visits respectively were 74 / 654 / 8,709 / 97,226 with dice and 199 / 565 / 8,800 / 156,474 without. All 35 replay comparisons passed across 1, 2, 4, 8 and 23 workers. The 74-day salt 3 save had the same 3,459,919 bytes and fingerprint (`2adc17bf`) as before. The standing test also forces a second year of conservative memory scans and compares the serialized histories.

**Open design choices**
- Injury deaths are up 16% (deed harm from bad rolls plus fights). Lessons are down 8% and visits 38% (teach, learn and visit must now be noticed). Decide whether those notice difficulties are right.
- Materialist and Corrupt souls do not reach for trouble. If the owner wants them to, add their axes to the trouble options' `tagsQ`.
- Initiative, with ambitions.
- Be careful about two things:
  - `NoRolls` must keep reproducing main. Any new rule needs its use absent from `NoRolls`' checks file.
  - Bad-data cases in `FolkRollsChecks.cpp` replace exact strings in `folk-checks.json`: change the data, change the case.

## Day Zero · Let there be light

Press **B** at the Aurum star map before selecting a planet. The default 30-second flight starts inside a molecular cloud. Look for a brightening core, a rotating disk, glowing rock collecting in orbit and the gaps opening between bands of dust. A turquoise ring follows the selected world once its core forms. Choose a destination while the material is gathering, then follow it to the ground. The normal planetary controls take over on landing.

| During formation | Action |
| --- | --- |
| **G** | Sculpt the disk before the first landing. This holds the clock at the midpoint of accretion. |
| **1–6** or click a numbered button | Choose a world before the approach begins. **3** follows the new Haven. |
| **Space** | Pause or resume. Reduced motion starts paused. |
| **J** | Reverse or resume forward time. Returning to the start pauses there. |
| **Left / Right** or wheel | Seek backwards or forwards across the flight, including the transition to terrain. |
| **Home** | Restart the flight. |
| **Enter** | Finish formation and land at once. |
| **Esc / Tab** | Cancel and return to the original Aurum system. |
| **F2** | Hide or show the interface. |

On a controller, use the top face button at the star map to begin. During the flight the D-pad selects a world, the shoulders seek, and the bottom, left, top and right face buttons pause, reverse, land and cancel respectively.

After touchdown, use **Tab** to visit the new system map, then **B** to switch back to Aurum. Entering Day Zero again replays the origin of the same system. Each map retains its clock, mines and gardens in this session. Reseeding with **N** starts over. The flight clock only scrubs formation and the camera. It does not undo edits made in ordinary play.

### Sculpt the disk

Press **B**, then **G** while the system is forming. Select **3** to watch Haven's forecast. Try gathering blue grains in the outer disk, dragging the cluster toward the dotted orbit and flicking it inward. A gold marker estimates where the cluster's centre will coast if released now, assuming a clear path. Compare the forecast on **5** with **3**. Mass and ice move between worlds. The sea level estimate comes from the fraction of ice in the final mixture, so adding dry rock can lower it.

| Tool | Gesture |
| --- | --- |
| **Q** Gather | Hold the left button to condense nearby dust. Right reverses the force. |
| **W** Push | Sweep outward to open a gap. Right pulls. |
| **E** Throw | Press to pick up loose grains. Drag and release in motion to throw. Hold still to place gently. |
| **T** Time | Hold to advance assembly for the grains under the brush. Right over the same patch delays their capture and can draw them back. The global clock stays paused. |

Drag the radius and intensity sliders, or use the wheel and Shift + wheel. **Z** undoes the last stroke, up to ten. **R** restores the original cloud and clears undo history. **Space** resumes formation, **Enter** lands and **Esc** returns to Aurum while retaining the edited disk. You can reopen the tools until the first touchdown. After that, the system stays fixed to protect its terrain and local progress.

Keyboard aiming uses the arrows and **F** to cast. Brackets adjust radius. Hold Shift for intensity or inverse casts. On a controller use Menu to enter or resume, the left stick to aim, bottom face button to cast, shoulders to cycle tools, D-pad up/down for radius, left trigger for intensity or inverse casts, left face button for undo and View for reset.

The workshop operates on free rock and ice in the disk plane. Gas, planets and material already approaching a core at the start are protected. A grain joins the nearest orbital region by distance from the star. The time brush shifts capture dates within the formation interval. These edits define a revised origin and persist through timeline seeking. Use undo to reverse a stroke. The luminous background remains illustrative.

Run `python Tools/capture.py --world 3 --watch sculpt --size 1600x900 --seconds 16` for the scripted throw and descent. The shot drives the same brush as manual play. The formation and brush parameters are in `Source/Godgame/DayZero.h`. The Genesis surface test checks a matched 30 and 144 Hz pull, local capture and release, momentum, transfer of ice, conservation, undo, reset and landing on the edited worlds.

#### Launch a second moon

1. Press **B**, **G**, **3** at the Aurum map. Aim at a dense blue band outside Haven's orbit and press **V** to pin a well. Move your hand away and let the dust gather. **Shift + V** pushes material out.
2. Press **B** over another patch to pin a time bubble. At 75% intensity or above it freezes loose matter. Try **E** and drag the frozen grains, then release and press **X** near the bubble to lift it. The throw starts moving. Lower intensity slows time. **Shift + B** accelerates it up to fourfold.
3. Press **C** when the well shows grains ready. A core of rock and ice leaves the disk and travels to the selected world. If there are several wells, the densest core wins.
4. Drag and release, or adjust with **Left / Right** and launch with **Space**. Read the predicted outcome in the top right. The grey gaps and escape speeds leave the moon in hand. During flight **Space** pauses and **Esc** returns the core to the workshop.
5. Try each pull below. On an impact or breakup, **Esc** still works during the final lookout. Press **Enter** to explore or wait for the camera to hand over. After handover the result stays with the new system for this session. Press **I** on the affected world to return to the same lookout.

| Pull to try | Result on Haven | What to watch |
| --- | --- | --- |
| 20% | Direct impact | A flash and ejecta give way to a hot basin. Fly over the raised rim and inspect its resources. |
| 28% to 30% | Tidal breakup | Debris spreads into bands. Follow the descent to see them cross the sunset sky. |
| 94% | Stable orbit | A second moon changes the tides. Compare the turquoise curve with the gold curve for that shore on the same dates without Lyra. |

At the tide view **P** pauses, **J** reverses and **Space** replays. Use **4** to revisit tides from the surface. Worlds without liquid shores use a landfall instead.

The first close pass uses a bound orbit. Contact with the surface takes priority. A miss within the game's breakup limit of 2.44 host radii spreads into a ring. Both outcomes remove the extra moon and retain its ice and solids. The impact merges the volumes and uses the geology lab's excavation and ejecta profile in the terrain sampler. The glow fades with a 120-day time constant. The ring is a persistent band of material with animated fragments and a planetary shadow. Breakup, cooling and ring settling are artistic approximations. Individual fragments do not have collision physics.

**Afterlight.** At a predicted impact, press **F** (top controller button) to launch from a coastal viewpoint. **Space** at the same pull launches from orbit. Both resolve the same collision. During the coastal sequence Space pauses the clock and **Esc** restores the dust until the camera hands back control. The sequence advances the whole new system by five million years with a short sweep to local daylight. The original Aurum system keeps its own clock.

A seeded pre-impact survey estimates the fraction of ocean under the crater. Distance to the observation site attenuates the wave and sets its travel time. The offshore height is the incoming pulse. The height reached on land depends on the beach. A dry impact site produces no surge.

**Shallows.** Press **4** on a temperate planet for the tide view. **F** brings your hand to the beach. Hold the left mouse button and release over water. A stronger push sends a wider disturbance through the shallows. **P** pauses, **J** changes time direction. For the large-scale version, watch from the coast during an impact. The same solver handles all three situations.

One local grid of 88 × 56 water columns follows the active viewpoint. Cells cover 0.48 m near the hand, 3.6 m at a beach and 24 m in a tsunami. A fixed step moves water between neighboring columns using gravity, surface slope, water above the intervening sill, drag and an outflow limit. Open water receives tides and wind waves. During impact, the incoming sea also withdraws and delivers two pulses. Current slopes and changes in depth feed the shading, foam and lingering wet sand. The sea outside the patch retains its astronomical tide. Rules and units live in `Source/Godgame/Shallows.h`.

This is a shallow-water approximation with a capped deep-water speed. It models one surface height per column. It has no overturning waves, persistent flood damage, floating objects or sediment transport. River and lake formation remain part of the long-timescale watershed model. Leaving the patch or changing scale rebuilds the local water. Nearby rewind uses bounded checkpoints and re-simulation. Long seeks can discard older ripples.

For a repeatable close view, use `python Tools/capture.py --world 3 --watch ripple --size 1600x900 --seconds 8`. Genesis.Surface checks closed-basin volume, a dry barrier, a real coastal hand cast, pause, rewind, replay, flood and drainage.

Impact size controls the immediate atmospheric loss and the cooling dust. Geological activity replenishes some of the gas. Temperature, air and elapsed time govern a vegetation multiplier, then surviving wildlife recovers more slowly. The two HUD percentages are relative growth and abundance factors. A census of sampled native hare lineages checks for enough moist upland habitat on the far hemisphere. Lost lineages remain absent from local spawns on that planet. Migratory herds use the population multiplier when routes are rebuilt. The ecology is an approximation and does not simulate millions of years of individual births or evolution. See `Recovery` in `Source/Godgame/DayZero.h` for the game rules.

Record the shoreline with `python Tools/capture.py --world 3 --watch witness --size 1600x900 --seconds 30`. Add `--profile` to render the same route without PNG readback. It writes `Frames.csv` and the Unreal log. The interval column measures elapsed time between automation updates. Game, render and GPU counters can lag the current update. The shot uses a fixed timeline per frame, so movie duration is independent of hardware speed. Use `--watch moonfall` for the orbital comparison.

Record both paths with `python Tools/capture.py --world 3 --watch moonfall --size 1600x900 --seconds 28` and the same command with `--watch moonring`. Both recordings start with the same disk and frozen throw. Only the pull changes. The Genesis surface test exercises the two low passes, cancellation and a stable recast from the recovered material.

Up to eight fields keep their original radius and intensity while your hand moves. They run while sculpting and stay pinned when you leave and re-enter the workshop. Overlapping clocks multiply up to the speed limit. A frozen clock wins. **Z** also undoes field placement and removal. **R** clears the fields. On controller, click the right stick for a well or the left stick for a clock. Use the right trigger to condense and the D-pad to set the pull.

The launch is tangential. The preview uses a compressed orbit at map scale. Capture models gas drag by circularizing at the launch angular momentum. The period uses the host density and the moon's mass fraction. The moon uses the same orbital, eclipse and equilibrium tide calculations as native satellites. The sea response is stylized and capped at eight metres either side of the datum. The comparison holds all other edits fixed. One crafted moon fits in a new system on a host with a spare satellite slot. It lasts for this play session.

Run `python Tools/capture.py --world 3 --watch mooncast --size 1600x900 --seconds 28` for the full sequence. The Genesis surface test checks the frozen throw, independent gravity, field undo, transfer of solids and ice, launch rejection, cancellation, recasting and the live tide against a control with the moon removed.

### How the worlds form

The Aurum catalogue supplies six orbital regions, names, moons and starting planet profiles. The derived system uses its own seed. Its 2,700 gas parcels feed a star and 760 weighted parcels per region settle at different times. Their total sets the volume at the profile's reference density. Their distances set the final orbit through a weighted angular momentum estimate. Ice adjusts the sea datum, and mass affects initial heat. The model resolves the same packet history at any time, then uses the existing orbital, climate, terrain and ecology code for the resulting worlds.

This is a stylized formation model. Each region keeps one eventual planet, the paths and stellar ignition are approximations, and time and scale are compressed. The late forest is generated by the normal surface ecology. The flight does not simulate biological evolution. The rings in the sky are an artist's rendering of the material distribution. The planets, their orbits and their surfaces are playable.

`Source/Godgame/DayZero.h` contains the formation recipe. `Tools/PlanetMaterial.py` combines `Tools/Nursery.hlsl` with `Tools/Cosmos.hlsl` in M_Cosmos. To reproduce the film, run `python Tools/capture.py --world 3 --watch birth --seconds 30 --size 1600x900 --clean`. For a still with controls, omit `--clean` and `--seconds` and choose `--phase 0.32`. Use `--seed` for a different cloud. Godgame.Genesis.Surface checks 64 seeds, a reverse trip through the camera transition, cancellation and landfalls on all six worlds.

## The lantern herd

Choose **3** in the star system. After the five-second transfer to Haven, use **7** to seek a migrating herd near sunset, or finish the ordinary descent to meet the hares. Number keys change function inside the garden and observatory. Return to orbit first if needed.

| Control | In the world |
| --- | --- |
| **7** | Scout a moving herd at low sun and follow it from orbit. Fireflies gather over the meadow. The flush of light in the antlers follows the stride of each stag. A trip lasts 24 seconds. |
| **P** / **J** | Pause or reverse time. In twilight, J starts playback in the opposite direction, Space replays and Esc returns to orbit. The date stays at the last observed moment. |
| **F** | Enter divine touch. Point at nearby ground, hold the left button for up to 1.25 seconds and release. A golden hand blooms on fertile land. A blue hand makes a wave over water. F or Esc leaves the hand. F first releases the camera if tracking a herd. |
| **4** then **F** | From outside the garden, visit the tidal coast and follow the slope to the water. Where the sea has retreated, point farther offshore. |
| **F1** / **F2** / **F9** | Toggle detailed readings, hide the HUD for a photo, or reduce motion. F9 softens lightning and removes leaf motion and the camera turn in twilight. Motion and flashes can still occur. |
| **H** | Open the field guide in free flight. Esc closes it. Q quits from the guide. Tab returns to the system. |
| **W A S D**, wheel, right drag | Travel, zoom and turn. Left drag pans in free flight. Single-key controls in the lower bar, planet labels and garden care controls also respond to a click. |

The current planet supplies the sky, sun angle, moving animals, food availability and rainfall. Time of day and season influence the appearance of the landscape. The streaks high above the magnetic horizon are a stylised dust stream. Its intensity depends on the planet, the season and the number of bodies in the belt.

Divine touch applies real local moisture to nearby herbs on their next ecological step. The luminous flowers last about twelve seconds. They are temporary magic. Plant a lasting forest in the garden with 0. Within a touch session, rewind across a cast to see it close, or release again earlier to replace later casts. The hand retains 18 impulses and draws up to five recent ones. A plot retains its own finite history while loaded. Leaving the hand clears its effects and moving out of range can unload the plot. There is no permanent worldwide rewind or fluid dynamics simulation.

### Recording

From this project directory, direct the packaged game with the existing offscreen camera. Use a fresh output directory for each run. The camera uses a fixed 30 frames per second, independent of render speed. Add `--clean` to hide the interface. These three takes also mix the procedural bell voices with the same event timing as the player. Other takes remain silent.

```
python Tools/capture.py --world 3 --watch twilight --seconds 24 --clean
python Tools/capture.py --world 3 --watch blessing --seconds 8
python Tools/capture.py --world 3 --watch ripple --day 890.820091 --seconds 7
```

## Day IV · The heavens

Choose a world in the system. Once the planet opens, use the number row outside the garden. Haven (3) supports all six views. The telescope seeks a date and observing site on the same clock used for the seasons. A second search starts from the current date.

| Key | View | What to watch |
| --- | --- | --- |
| 1 | Lunar eclipse | The shadow of the planet crosses a cratered face. The atmosphere gives the eclipsed part a copper glow. |
| 2 | Solar eclipse | The observer moves onto the path of the shadow. The filter suppresses glare and the corona appears as the last sliver vanishes. |
| 3 | Amber moonrise | A nearly full moon emerges above the horizon. The atmosphere warms low-angle light. |
| 4 | Tides | Watch the foam move over a surveyed beach and read the local water height. |
| 5 | Sky chart | Gold labels mark planets. Blue lines link named figures in the background stars. The chart searches for a visible close pair. |
| 6 | Collision | Try a head-on encounter with the next orbit. X cycles partners. The experiment leaves the original worlds alone. |

P pauses, J reverses, Space replays and Esc returns to orbit around that planet. Tab returns to the system. The event camera stops at the end of a pass. To use the numbers for planting again, exit the event and open the garden with 0.

The star directions use the same inertial frame as the orbit display. Up to two moons use apparent size, phase, umbra and penumbra shading in the lower sky. A low-angle tint and corona are art directed. The sky chart exaggerates the brightness and angular size of distant planets. A close pair in the sky does not imply physical contact. The eclipse finder searches a finite interval for a central pass. Some worlds lack a moon or a liquid coast.

The local equilibrium tide combines the star and each moon. The mass proxy uses equal satellite density. The shore shader displaces submerged terrain up to a bounded local height and exposes the sloping bed below the old datum. This is a near-camera approximation. It does not transport ocean volume, simulate storm surge, move rivers, or alter ecological suitability. Garden and annual migration views keep their own presentation lighting.

Collision mode uses the existing two planet meshes, equal bulk density, radial gravitational approach, contact energy and a final sphere with combined volume. The incandescent front, ejecta and cooling are illustrative. No orbital perturbations or permanent geological changes are applied. The normal system uses prescribed orbits.

To record a full pass run `python Tools/capture.py --world 3 --watch lunar --seconds 14` from this folder. Substitute solar, rise, tides, chart or impact. Add --clean for an unobstructed frame or --day to change the search origin. Rebuild M_Cosmos with Tools/PlanetMaterial.py whenever Cosmos.hlsl changes. The editor recorder waits for pending shader compilation before taking frames.

## Day III · Forest succession

In the star system, choose **3** for Haven, **4** for Orison or **2** for Ochre. After the transfer press **0** on the number row. The first visit sets up a new forest history on that world. It replaces the decorative trees with a planted canopy while retaining the terrain, local ground cover and wildlife. Three shoots appear where native conditions are favourable. The camera rises as the forest grows. Worlds with no viable lineage can have bare ground.

| Key | Garden action |
|---|---|
| F | Open the lake and desert pair, or return to the garden from either bank. |
| 1 | Collect a seed from the dominant mature stand in the selected sector. The pouch holds one sample. |
| Tab | Return to the star system with the sample. Choose another planet and enter with **0**. It pauses on arrival with a seed. |
| 2 | Sow the sample on selected land. A successful planting empties the pouch. |
| 3, 4 | Toggle irrigation and compost independently. These affect the planet's whole forest history going forward. |
| 5 | Cycle extra warmth, cooling and natural temperature (+16, −16 or 0 °C). |
| 6, 7, 8 | Return to the planting site, see the planet, or inspect another occupied sector. |
| 9 | Repeat the camera rise from the current generation. |
| WASD, wheel or R / E | Pan or zoom into a free overhead view. The crosshair selects a regional planting site. |
| P, J | Pause or resume growth, or reverse its direction. Rewind stores the last 32 ten-year steps. |
| 0 | Leave garden controls and freeze the forest at its present age. The canopy stays visible on that world. |

Try **3 → 0**. Let Sunwood grow until it produces seed, then press **1**. Travel with **Tab → 2**, enter Ochre with **0** and plant with **2**. For a cooler, wetter trial, press **3** and **4** once each, then **5** twice. Resume with **P**, and use **9** for the climb. Try the same transfer without help in a fresh session.

### A pond in deep time

From the system choose **3** for Haven, then press **.** (period) in planet flight. The camera tracks a surveyed lake from orbit. **Space** dives to a founder cell and switches back to the pond on the next press. From the existing lake controls, **M** goes straight into the selected wet basin. The desert basin must have water first.

- The wheel or **R / E** moves between scales. **Home** pulls back to orbit over the same catchment.
- Time starts paused. **B** puts a fast time bubble around the sample and starts its clock. Press **B** again to release it to ordinary local speed. **P** pauses or resumes independently of the camera.
- **Esc** returns to the lake controls. **.** exits to planet flight. Revisit with **.** to inspect the same descendants. Progress is stored with the current garden in memory. Rebuilding the planet or garden resets its samples.

The planet camera hands off to a top-down optical view near the surface. Micron readings describe the field of view. The growing descendant is framed as a portrait. One wrapped patch per surveyed basin represents a larger population. It uses the native cell and organism rules, a site seed, local soil, rock, temperature, water depth and planetary air and light. The bubble affects the entire selected patch. Outside clocks hold while the lens is open. Local speed is 10 million years per second, or four times that inside the bubble, up to one billion years. Leaving the lens suspends that clock.

Plant-like production and grazing affect a normalized surface bloom. Its mats follow the actual wet footprint, its nutrient use and recycling feed back into the sample, and it contributes litter when garden time resumes. The bloom percentage indicates the strength of the simulated bloom. Actual visible coverage varies with water level and growth pattern.

Run `python Tools/capture.py --world 3 --watch pond --seconds 45 --size 1600x900` for the tour. It slows the first two seconds of the bubble to one third speed. The capture operates the same camera, bubble and pause controls. The Genesis surface check compares the accelerated run to an ordinary clock and a dry sample, verifies the return trip and tests the shoreline against a matched garden without the film.

### First steps on land

In the pond, press **F** to follow the lineage and **B** to start the bubble. The lens switches from the microscope to a surface camera once a descendant with a gut grows to 18 cm. Release the bubble with **B** for a slower look. Use the wheel to frame the animal, **P** to pause, **F** again to stop following or **Home** to return to orbit.

- **G** asks a mobile animal to head for the bank or return to the reef. It can also leave on its own if the grazing is worth the cost and it can stay wet.
- **J** requests a jump on the next step. A launch needs muscle, feet, enough size and stamina. A running animal can launch on its own. Broad fins can power a short flight if they generate enough lift for its load, the atmosphere and local gravity. Watch the stamina bar during a crossing.
- Food, respiration and inherited proportions set the lineage's growth. The camera follows one representative per basin. Its top-down route maps onto the live waterline and ground height. Travel uses compressed time and a simplified vertical arc. After a billion years, follow mode can still play movement without adding evolutionary epochs.

Run `python Tools/capture.py --world 3 --watch shorewalk --seconds 42 --size 1600x900` for a founder-to-shore replay. It changes time speed and requests a return trip. The organism chooses its first crossing and inherits its own anatomy.

### How a lineage changes shape and colour

In **Follow** mode, slow the bubble with **B** as the fins appear. The counts describe the inherited plan. Tiny fins add partial thrust, a foot must reach half development to bear weight and the same membranes can help lift a light enough body. The view shows successive descendants over many generations. Each successful adaptation takes 28 coast steps to grow into its new proportions. The microscope, Atlas and shore share the same developing spine. The Atlas history strip shows the mature plan for each acquisition with the pigment stores at that point.

- Rock, dissolved nutrients, available light and oxygen set a fictional pigment mix in the surface mats. A mineral-rich mix leans amber in low oxygen and rust in higher oxygen. Grazers take up the pigments with food. Prey pass on a reduced dose and meadow grazing shifts the mix toward green. Pigments fade between meals. The colours indicate a diet history, with an inherited base hue underneath.
- Green-rich meals can favour larger scraping structures, and a mineral-rich diet can favour shell development in a lineage with the corresponding organs. Cold favours inherited insulating filaments. The same coat costs energy in warm habitats.
- These are game rules in `BodyPlan.h`. The chemistry is a proxy for producer composition. Individual elements, a complete food web and a coat on every existing wildlife mesh are outside this experiment.

The **Genesis Surface** automation check follows Haven's founding cell, checks intermediate fin thrust and the order of the spine, and compares matched grazers on amber food, rust food and missed meals. It also compares the cost of insulation in cold and warm habitats.

### The Code of Life

On Haven (**3** from the system), open the pond with **.** and press **N**. The atlas copies the pond lineage using the same feeding ancestor as the Living Periodic Table. It samples 100 planted survey cells ordered by temperature, with one cell from each hundredth of the sorted survey. Multiple sites can share a biome. Every habitat starts with the same organism. Each has its own seeded stream for settlement and variation.

- Use **arrows** to inspect a site, **Space** to pause or replay, **End** to finish, **Home** to rewind. A cross means local extinction. Each portrait follows one occupied patch, switching to the largest family if that patch empties.
- **Enter** pauses and opens that site's tree. **Left** traces the parent at the previous sample. **Right** follows its first recorded child. **Up / Down** visit other populations at that time. **Esc** returns to the atlas, then back to the original pond. The atlas stays paused after inspection.
- Every tree begins with the same founder. Each point is an occupied patch at a sample, even if it has the same body as a neighbour. An edge follows actual inheritance through all intervening settlements. Gold traces the selection, cyan leads to living populations and grey indicates branches without living descendants. If the site died out, its last available sample is still accessible.

The body code fingerprints the inherited body plan. The stored dimensions, sockets and feeding preferences drive the simulation. A change in recent diet can alter pigments without altering this code. Lens size changes sight range. Fin area affects thrust. Pupil width, fin proportions and antenna length and fringing affect competition. Rainfall estimates current and suspended material, and light and current change the payoffs of those traits. Larger structures consume energy. These are stylised tradeoffs.

For a wide survey, each habitat uses a 5 by 3 patch grid, 1,000 representative steps of 100,000 years each and 10-million-year ancestry samples. Very short-lived branches can fall between samples. This is a time-compressed experiment under fixed local conditions. Each site evolves independently and no changes are written back to the pond.

Capture with `python Tools/capture.py --world 3 --watch genome --size 1280x720 --seconds 22`. The tour finds examples among the actual living populations. Genesis Surface checks the founder, parent links, census, trait tradeoffs and replay.

#### How to read the experiment

Watch dispersal, pick a striking animal, follow its parents, then compare a sibling or another habitat. A good test is to find two animals with the same form and fin count and check how far their fin sizes differ. Larger organs can be useful in one habitat and expensive in another. Local variation also comes from the site's random stream, so any single pair of portraits is descriptive evidence. The matched tradeoff tests isolate individual pressures.

| System | Direct inputs | Immediate effect | Longer feedback |
| --- | --- | --- | --- |
| Water and food | Sun, rain, soil, plant composition | Light, current, available meals | Grazing lowers cover until regrowth |
| Inheritance | Parent dimensions, mutation stream | New dimensions, attachments and movement | Energy and habitat fit affect settlement |
| Census | Reserves, cover, adjacent populations | Replacement, establishment or loss | Successful lineages supply nearby parents |
| Ancestry | Parent link and sample time | Inspectable portraits and branch history | Read-only, with no effect on survival |

The Genesis Surface acceptance checks enforce three design goals.

| Goal | Experiment | Reject the change if |
| --- | --- | --- |
| Common starting point | Compare all survey cells and first bodies | A site repeats or the founder differs |
| Meaningful organ tradeoffs | Change flow for a long blade and a broad paddle, then change light for two pupils | The ranking fails to reverse or variation vanishes from all surviving populations |
| Traceable ancestry | Compare a single advance with a frame-by-frame replay | A parent is missing, the patch census fails or the sampled tree changes |

#### Shared procedural anatomy

Use **End** in the atlas and inspect a portrait or open its ancestry with **Enter**. Red pulses mark hearts, lime sacs mark venom glands and turquoise buds mark the ability to regrow a fin. The lens shows inherited equipment and the current state of the damaged fin. The small grid omits internal detail.

An existing body acquisition or a mutation during eligible settlement can roll an internal change. The seeded roll can add, lose or leave a trait unchanged. The habitat weights later competition. Neighbouring patches compete to seed a new population, so an advantageous variant can still die out. An ancestry fork records actual descent. A new family label requires enough dietary divergence from the family founder. This is a gameplay proxy for divergence and does not test reproductive isolation.

| Trait | Prerequisite and benefit | Cost or limit |
| --- | --- | --- |
| Extra hearts | Muscle starts a pump. Up to three improve stamina recovery and competition in current. | Diminishing returns and upkeep for each extra heart |
| Venom glands | Jaws enable glands. Nearby prey drifts more slowly and a successful bite pays more for prey specialists. | Upkeep even where prey is scarce |
| Regrowth | Fin-bearing animals can recover lost thrust and lift after a hazard. Exposed populations get the largest competitive benefit. | Maintenance plus 24 energy-funded repair steps for the first left fin. Settlers start with that fin intact. |

The rules live in `Source/Godgame/OrganTraits.h`. The same kit can soften the stamina loss from cardiac injury in the vitality model. Existing elk keep their single heart. This experiment covers evolving pond and shore lineages and their transplants. It does not restore arbitrary missing limbs.

The Win64 survey reached 99 living sites after 100 million years. Of 1,403 occupied patches, 1,061 had extra hearts, 442 could regrow a fin and 8 had glands. Categories overlap. The sampled tree checksum was `FD694188` on both direct advance and replay. The three-byte kit originally increased an aligned shared body plan from 196 to 200 bytes. With the later sediment traits the plan occupies 204 bytes. The repair counter fits existing padding. The live animal is still 400 bytes and each fossil is 176 bytes. No separate organ actors or update queues are needed.

For the organ comparison, run `python Tools/capture.py --profile --world 3 --watch genome --size 1920x1080 --seconds 40` in each packaged build. See `../Tide/OrganCosts.csv` for the uncapped offscreen results. During evolution (frames 60–779), median update time went from 0.121 to 0.125 ms and p95 from 0.226 to 0.230 ms. Whole-frame intervals rose from 2.77 to 3.07 ms median and 4.50 to 5.07 ms p95. This is one run per build on an i7-13700KF and RX 7900 XTX. The runs include different evolved bodies and the later gallery favours organ examples, so the comparison cannot isolate the cost of drawing the organs alone.

#### The cost of complexity

From Haven (**3**, **.**, **N**), finish the atlas with **End**, use arrows to select a living population, then press **B** in the grid. To repeat the recording choose **046** on the original survey (body `8CDC3B7C`). This replaces the atlas experiment with three copies of the current line and leaves the pond unchanged. **Space** pauses or replays, **Left / Right** steps through time, **Home** restores the common founder, **End** finishes and **Esc** returns to the pond.

Each column contains 119 patches. A coloured dot represents one local population. The ring tracks a specimen from the most common combination of eye presence and digging ability. Its heart count and other details belong to that example. Percentages count all occupied patches. The three values above each portrait are light, surface food capacity and buried food capacity on separate scales.

The three fixed treatments in `Transplant.h` share the source temperature, minerals, food type and initial random seed. Surface food includes imported detritus so the flooded cave can support life without sunlight. Extra hearts cost energy. Current changes their competitive value. Below the light threshold in `BodyPlan.h`, optical range falls to contact range, leaving antennae useful. Suppression of eye development saves upkeep. An inherited pair of scoop claws extracts buried food according to claw size and sediment hardness. Extraction drains the local store. Renewal restores a fraction of the shortfall each step.

During these sediment trials, mutation can switch eye development and digging appendages on or off at eligible settlements. Neither roll reads the habitat. The existing transplant census weighs acquisition costs, food, contact sensing, current and competition. This experiment uses authored environments and compressed ecological time. It does not excavate terrain or write new species back to Haven.

Capture with `python Tools/capture.py --world 3 --watch depths --size 1600x900 --seconds 18`. The camera prefers a sighted founder when available, then ranks by heart count with antennae as the tie-breaker. Genesis Surface checks equal starting bodies, a dark control without deposits, spread, depletion and replay.

On the original Haven survey after 4.8 million simulated years, the reef had 3 eyeless populations and 5 diggers in 114 occupied patches. The twilight shelf had 2 and 82 in 98, and the cave had 64 and 73 in 79. Groups overlap. With the cave climate and founder held fixed across twelve paired settlement seeds, all twelve with buried food retained populations. All twelve without that food lost every population. The first control check assumed that some populations survived to the final census. The comparison now counts the frequency of diggers across all occupied census observations and tests final occupancy separately. This result applies to the current parameters and founder.

#### Laws of Scale

Cells, descendants and organ records share an immutable body plan until mutation or organ growth creates a new one. Each animal keeps its own diet, energy and growth state. The tree keeps parent indices, appearance and growth samples at the original cadence. It omits movement state, random streams and repeated organ logs. Mature settlers discard the dormant cells and plankton. Each habitat advances in chronological order with its own random stream. Workers join before the clock moves. A census evaluates each competitor once and stages changed patches until settlement is complete.

The atlas uses one transient texture for the grid. Each small portrait refreshes on a staggered 12-step cycle, with immediate updates for a new focus, selection, pause or finish. The large portrait animates every frame. Rewinding clears the cache. `GenomeLaw` in `Source/Godgame/Transplant.h` controls the refresh interval and worker batch size.

Run the extended CPU sweep from the project directory after packaging a Development build.

```powershell
& ../FirstLight/Windows/Godgame/Binaries/Win64/Godgame.exe /Game/Hearth/Genesis -unattended -nullrhi -nosound -LawsOfScale "-ExecCmds=Automation RunTests Godgame.Genesis.Surface" "-TestExit=Automation Test Queue Empty" "-abslog=$PWD/Saved/Logs/ScaleRun.log" | Out-Null
```

- `FaunaCPU` repeats Haven plots with 16 starting animals and 99 plants. It times 140 sequential ticks including terrain queries, food, predator decisions and rewind history. Weather changes between timed ticks. Wildlife runs at 10 Hz, giving each tick 100 ms to keep pace. A synchronous tick above 16.67 ms can still hitch at 60 fps.
- `AtlasCPU` repeats the 100 survey sites at 50 million years. It times steps 501–700 including 25 censuses and two archive writes. Each occupied patch represents a local population. Each step has 24 ms at normal atlas speed. The test checks each copy against the first group for final cover, energy, family, body code, births and losses.
- Both sweeps use independent plots. Loading, drawing and setup are excluded. Crowding, pathfinding between plots, and rendering thousands of bodies together need separate measurements. Use `python Tools/capture.py --profile --world 3 --watch genome --size 1920x1080 --seconds 40` for the actual 100-site atlas including rendering.

On seed 48217, two packaged Win64 Development sweeps on an i7-13700KF produced these 95th-percentile costs. Each range covers the two runs. The counts are starting populations. The normal wildlife lens has one local plot, with birth limits of 72 hares and four foxes.

| Simulation | Count | CPU per step | Steps over 16.67 ms across both runs |
| --- | ---: | ---: | ---: |
| Wildlife | 4,096 animals | 4.00–4.10 ms | 0 / 280 |
| Wildlife | 8,192 animals | 8.24–9.09 ms | 0 / 280 |
| Wildlife | 16,384 animals | 16.32–18.91 ms | 23 / 280 |
| Wildlife | 32,768 animals | 33.30–35.77 ms | 249 / 280 |
| Wildlife | 65,536 animals | 65.29–67.90 ms | 280 / 280 |
| Wildlife | 131,072 animals | 129.71–132.55 ms | 280 / 280 |
| Evolution | 1,382 occupied patches | 0.09–0.11 ms | 0 / 400 |
| Evolution | 88,448 occupied patches | 4.06–4.30 ms | 0 / 400 |
| Evolution | 176,896 occupied patches | 7.96–8.37 ms | 0 / 400 |

All 65,536-animal ticks met the 100 ms deadline. At 131,072 animals, 82 of 280 ticks missed it. A conservative initial planning budget is 4,096 individual animals across small plots sharing about 4 ms on a wildlife tick. The sweep does not establish a safe crowd size in one plot, where the existing nearest-neighbour search scans the other animals.

Before the organ update, all 100 final survey reports and the tree checksum `09F14353` matched the previous build. For this tree, estimated ancestry payload fell from 36.37 MiB (14,233 records of 768 bytes plus 117,279 acquired-organ entries of 232 bytes) to 3.60 MiB (176-byte records plus 6,474 archive-only body plans of 196 bytes). This excludes allocator slack and shared reference overhead. Live cell records fell from 272 to 88 bytes before shared plan storage.

Two matched offscreen runs per build at 1920×1080 on an RX 7900 XTX, D3D11, uncapped, measured frames 60–779 of the 1,200-frame genome tour. Median frame intervals went from 12.86 / 12.94 ms to 2.93 / 3.36 ms. The 95th percentile went from 15.41 / 15.25 ms to 4.79 / 5.45 ms. Median private process memory fell by about 326 MiB in both runs. This includes the engine and rendering allocations. The separate pond tour still has a 24.97 ms 95th percentile during a run that includes fast-forward. One three-habitat profile ended after frame 1,199 without the automation success marker. The comparison uses its successful rerun.

CPU sweeps (`../Tide/LawsOfScale.csv`) · Matched frame measurements (`../Tide/AtlasComparison.csv`) · Recorded atlas (`../Tide/Scale5/Genesis.mp4`)

#### One connected food web

On the surface of Haven, **F8** visits the shallows. **Left Shift + F8** tracks a nearby shark-like hunter. Pan, turn or zoom to stop following it. **F10** visits a rocky nesting colony. Use the same camera routes offscreen with `--watch shallows`, `--watch fangs` and `--watch rookery`.

- Fish chase prey or feed on submerged plants. Amphibians can forage on both sides of the waterline. They share the clay swimmer family, with flexible tails, fins, teeth and curling tendrils. Water depth follows the seabed up to 1.2 m below the surface. The opaque ocean still requires drawing bodies at the waterline. Free diving and underwater camera travel remain open.
- Local flyers search for food, flee danger, return to rest and can reproduce near their home nest. A colony uses up to five raised rock outcrops over sloping terrain. Each requires a sampled drop of at least 1.15 m over 8 m with space for the rock. These are local obstacles rather than permanent edits to the planet. Flight height follows the terrain and outcrops. Tree canopy collisions and aerodynamic lift are outside this model.
- The local ecology uses two inherited bytes for build and markings, with bounded build changes at birth, and a stored soul (`small-prey` or `small-hunter` in `fauna-souls.json`) for temperament: boldness is its bold axis, sociability its law axis. A young inherits its parent's soul with the kind's spread. Plot animals are individuals only while their plot is open; they are not saved. Within each body plan it influences fin size and swimming pace, tentacle or jaw reach, or wingspan, beak length and flight costs. The detailed ancestry lab has a separate genome. Three shared reduced meshes use the same volume builder as the walking herd. Moving appendages are drawn into the local wildlife batch.
- **Godgame.Genesis.ActiveWeb** checks the shoreline and then watches the colony for 16 simulated seconds. `ActiveCliff` reports the span range, maximum height, meals and landings. The offscreen log includes cumulative flight meals and landings alongside underwater feeding and crossings.

**Follow life.** Press Right or Left in a local habitat to follow the nearest animal, then cycle through individuals with either arrow. The card shows its current action, temperament, relative build and energy. Watch a wary animal break away before its bolder neighbour, then keep watch while danger fades. Social animals steer with nearby companions. A living pearl garden offers shelter. Local poses interpolate between 10 Hz ecology steps at up to 30 Hz. Reduced motion freezes the animation clock. These local traits are separate from the deep ancestry simulation.

**Living spine.** At Haven's shore, use Left Shift + F8 to track a swimming hunter. Ctrl + F8 cycles the local hunter population through open ocean, reef, underground river and the founding body. Rewind can undo the switch. This control transplants an already selected build into the current plot. It does not replace the terrain. All swimming fish now bend along a shared 24-link curve, with visible parts sampling the same local orientation. The biological segment count is separate from the rendering resolution. Swimmer contact follows the moving centreline.

For each course, begin with the same pelagic body plan and random seed. At each of 96 steps, compare the parent with four mutated offspring, retaining the lowest travel, upkeep, clearance and feeding cost. The route inputs in `AxialRig.h` specify straight travel, turns, opening width, feeding reach and light. The adaptive walk is a selection experiment, without a breeding population or a claim about elapsed geological time. The resulting dimensions affect the ordinary shore predator's contact, turn rate, acceleration, speed and energy use.

For a matched comparison run `Tools/capture.py` three times with `--world 3 --seconds 22 --size 960x720 --clean`, watch names `spineocean`, `spinereef`, `spineriver` and output folders ending in `SpineDocean`, `SpineDreef`, `SpineDriver` respectively. Use `python Tools/spine_reel.py ../Tide/SpineD ../Tide/LivingSpine.mp4` for the combined view when captures are in the sibling Tide folder. The first seven seconds interpolate the lineage at a common scale. The last fifteen follow one marked hunter from each build in the same shallows. The director selects a witnessed successful strike ten seconds into each hunt, so the movie illustrates movement and cannot estimate catch rates. The shore replay fingerprint is checked at each ecology step. ActiveWeb exercises 24 seeds per environment and tests course changes and rewind.

**Follow the head.** On Haven, Left Shift + F8 follows a swimmer. F7 toggles the hunter skeleton view while tracking. Tap F6 to push the tracked aquatic animal to camera right, or Left Shift + F6 for left. Press Ctrl + F8 to switch the lineage. The camera follows the animal, so watch its displacement against the seabed. The field keys are separate from the winter study.

The swimmer anchor is just behind the snout. Twelve samples store the change of heading along the body as a function of distance swum. Each step advances that history by propulsion only. A sideways impulse adds a decaying velocity, scaled by build, and translates the pose without advancing its stride. This is planar kinematic movement with collision rejection. It does not simulate fluid forces, torque, or free articulating bones. Seven swept discs follow the swimmer curve for reef and animal clearance. The disc envelope excludes fin tips. Land and amphibian locomotion retain their own poses.

To film the comparison use the same world, dimensions and three output suffixes as above with `--seconds 24` and watch names `wakeocean`, `wakereef`, `wakeriver`. For example, name the three take folders WakeCocean, WakeCreef and WakeCriver. Combine using `python Tools/spine_reel.py ../Tide/WakeC ../Tide/FollowTheHead.mp4`. The course is a local arrangement of coral obstacles for the study. The director surveys starting positions in the same course, scores movement and pursuit and applies one transverse impulse at three seconds. The second half replays the first with skins and checks all 120 simulated samples, including the bend history and external velocity. ActiveWeb also compares a pushed body with a stationary twin.

**Alarm on the reef.** Swimmers and amphibians share transient state inside the local rewind ring. Rushes, bites, kills and fleeing neighbours carry a direction and a fading warning. Sensing approximates a forward view and pressure or sound falloff. First Day and the shore use the same neighbour attenuation function. The shore uses the remaining strength to choose between looking, regrouping and bolting. A mature nursery lets prey duck under cover. A resting hunter still attracts attention.

Contact uses seven discs on a swimmer and four on an amphibian at the waterline. Dimensions follow the skin scale, including age. A strike can miss. A grip lasts 18 steps (1.8 seconds), with the victim struggling while energy moves into the hunter, litter and edible remains. Hungry rivals can contest the site or eat leftovers. The hold is exclusive. The discs approximate trunks and tails, leaving flexible fins and tendrils outside the contact shape. Land predation and the separate herd encounters still have their own timing.

**Trails and reactions.** F11 cycles full, reduced and hidden blood in the editor game. This changes drawing only. A tense animal can still sense a hidden trace. The local land encounter and shore use the same trauma rules. Blunt impacts can stagger without cutting. A grazing strike can let a swimming animal escape while the hunter recovers. Hard kicks and charges check footing and obstacles before displacing the target. The shore still transfers food during a sustained grip.

Each injured animal remembers up to five sites. Each encounter retains up to 96 deposits in units of the donor’s blood reserve. Wet deposits drift, dry ones wash out faster in storms, and replaced or expired volume goes into the dispersed balance. The strongest signal per 2.5 m cell enters the scent map. Hunters can search to 9 m. This local model uses a uniform breeze and current plus motion at shedding. It does not simulate fluid mass in the planetary water cycle. Trails are translucent screen projections of world positions. Expect imperfect foreground occlusion. Wound shading uses the existing skin vertices and the shore uses a fore/aft and left/right approximation for damage.

For a six-second take, use `python Tools/capture.py --world 3 --watch bloodwater --clean --seconds 6 --size 1280x720`. Use `bloodwaterclose` for the other camera. The half-speed study starts at striking distance with one fleeing fish and two hunters. Each camera checks an independent replay every 0.1 simulation seconds. In Unreal.log, `second=21` means the second hunter followed scent and `tracks` counts tracking steps across the group. Use `bloodland` or `bloodlandclose` for an already injured mother with two hungry wolves facing away. The `bloodscar` detail freezes the pose and advances trauma alone at 4×. These are arranged initial conditions and accelerated injury stages.

Review evidence on Haven (Development Editor, 1280×720 takes). Both water views agreed at all 30 samples. Hunter two followed scent for seven ticks before taking hold. The land pair took 15 search steps across both wolves when hungry and none at their starting full reserves. ActiveWeb, AnatomyActions and Surface passed before the final wide-camera change. Offscreen 1920×1080 profiles used `--clean --profile` without readback. After ten warmup frames the water median and p95 were 7.20 and 9.88 ms (two of 170 over 16.67 ms, concurrent headless tests). Land measured 8.45 and 11.13 ms (zero over) with the standard tracking camera. The custom land close-up refreshes the scene twice and is more expensive. The earlier wide camera that refreshed twice measured 29.27 ms median. These are short director studies. Review the terrain projection and coarse scar shading before extending the visuals.

**Filming the strike.** Run `Tools/capture.py` with `--world 3 --watch schoolhunt --seconds 30 --clean --size 1280x720`. Use `refuge` for nursery cover and `rivalhunt` for a second hunter within 5 m. Append `close` to each watch name for a tighter overhead shot. The director searches a bounded set of initial headings and hunter energy reserves at fixed daylight. It scores witnessed grips, takes the state 100 steps earlier and runs the normal simulation. It fails if no suitable view exists. The selected strike starts at 10 seconds. Each 30-second take checks 300 simulated samples against a second run including positions, activities, grip, fear, events and scrap state. Inspect `Hunt camera`, `Hunt replay` and `Shore replay matched` in Unreal.log. The response counts are plot-wide.

**Pearl garden.** At a living shore on Haven press F8, then gather two sea berry samples with F3 twice. Pan to choose the marked submerged host and press F4. Each nursery uses the field notebook inventory and draws remaining nutrients from local soil as it grows. Keep the mature nursery for 2.75 m of shelter from hunting or press F5 to send up to one food unit into depleted submerged forage within 10 m. This spends cover. Growth can resume in daylight while soil remains. The nearest mature nursery blooms first. Up to four beds live in each loaded plot. Leaving the plot unloads the beds with the rest of the local ecology.

For the automated demonstration use `python Tools/capture.py --editor $editor --world 3 --watch nursery --size 1600x900 --seconds 13`. This exercises the same actions through the simulation. The ActiveWeb test checks refused orders, spending, reversal, replay, nutrient accounting and a paired predator contact with and without cover.

For the shoreline performance comparison, use `--watch shallows --size 1920x1080 --seconds 10 --profile`. On this development machine the median wildlife update frame went from 7.89 to 3.91 ms of update work after adding a distance mesh and reducing small details. The 95th percentile of total frame intervals fell from 17.84 to 8.82 ms. The median interval rose from 4.00 to 4.70 ms. These are two 300-frame offscreen runs excluding ten warm-up frames. They exercise the idle shore, without an active bloom, and do not measure the entire planet.

Run the Development Editor command below with the test name **Godgame.Genesis.ActiveWeb** for a headless sweep. For an offscreen movie use `python Tools/capture.py --editor $editor --world 3 --watch shallows --size 1280x720 --seconds 12`.

Each ActiveWeb case places two edible plants per animal on sampled Haven ground. The radius grows with the square root of starting population. The single connected plot runs at 10 Hz. It uses live feeding, pursuit, flight, contact, terrain sampling, focus and rewind. The artificial starting densities omit tree obstacles and exceed normal breeding caps. Kills reduce the census. This measures local foraging logic separately from the detailed family combat, rendering, and distant population models.

Compare the 24-tick ActiveWeb summaries by seed and digest. ActiveSoak continues the 10,000 case for 300 more ticks. Plot memory counts retained arrays including snapshots, excluding temporary search grids and engine allocations. Rewind targets 16 MiB of snapshot data per plot, with one snapshot minimum and 300 maximum. ActiveShore checks underwater positions, feeding, kills, crossings and nutrient conservation over 12 simulated seconds.

Measured on the development machine with seed 48217 and NullRHI on 2026-12-17. The baseline used exhaustive queries. The indexed run used the same starting states. Values are milliseconds per simulation tick, with only 24 ticks per size. These are indicative timings.

| Starting animals | Baseline median | Indexed median | Indexed p95 | Animals after 24 ticks |
| ---: | ---: | ---: | ---: | ---: |
| 100 | 0.037 | 0.033 | 0.066 | 89 |
| 1,000 | 3.00 | 0.46 | 0.91 | 901 |
| 10,000 | 276.49 | 4.98 | 9.01 | 9,024 |
| 25,000 | — | 14.13 | 28.83 | 22,537 |
| 75,000 | — | 53.22 | 103.92 | 67,664 |

The first three digests matched across the change. The 10,000 case held 11 snapshots and peaked at 19.54 MiB of retained plot memory during the extension. The population fell to 5,052 by tick 324. Use the starting sweep for high-load comparisons.

#### Living world stress test

Use the Development Editor build of Godgame on Windows. The earlier packaged results above predate the batching change. From the project directory, run the same Surface test with the extended sweep enabled.

```powershell
$editor = 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
& $editor "$PWD/Godgame.uproject" /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 -LawsOfScale '-ExecCmds=Automation RunTests Godgame.Genesis.AnatomyActions+Godgame.Genesis.Surface' '-TestExit=Automation Test Queue Empty' "-abslog=$PWD/Saved/Logs/LivingWorld.log" | Out-Null
python Tools/capture.py --editor $editor --profile --world 3 --watch migration --size 1920x1080 --seconds 20
python Tools/capture.py --editor $editor --profile --world 3 --watch firstday --size 1920x1080 --seconds 32
```

Check the test completion markers. `LivingCPU` times the following work on Haven, seed 48217.

- **Range** repeats 32 routes with distinct herd keys. Each pass evaluates seasonal positions and population genetics across all routes. The 25 monthly samples include generation boundaries. Rewinding must recover the first census and distances.
- **Crossing** runs 960 steps at 20 Hz per independent 44-animal encounter. Terrain, opening positions and the stored souls are shared inputs, so every group is the same herd stepped on its own. The first field must reproduce the live day's positions and food. Larger batches must preserve the smaller batches’ outcomes. The timings exclude setup, solar inputs, camera and rendering.
- **Mixed** interleaves one sweep of 45,991 routes over 960 steps with 16 detailed crossings and 256 small food webs running at 10 Hz. The second run varies local, dry and wet weather across those plots and checks each nutrient budget. The starting animal column in the CSV counts detailed subjects for this row. Independent loads share a time budget. They do not trade animals or resources between patches.
- **Wildlife** and **atlas** use the existing 140-step food web and 200-step evolution tests described above. Owned bytes include tracked containers and their histories, excluding general engine memory and graphics. Timing percentiles use nearest rank.

The live camera still manages one local food web and one watched crossing. `HabitatSteps.h` schedules independent groups through Unreal workers while preserving order within each group. The larger counts are lab workloads. A dense gathering in a single area and continuous handoff between levels of detail remain unmeasured.

Measured results (`../Tide/LivingScale.csv`) on Windows 11, i7-13700KF, 32 GiB RAM, Unreal 5.8 Development Editor. The two original sequential wildlife sweeps missed 113 of 280 deadlines at 131,072 starting animals. All three batched sweeps met all 420 deadlines, with p95 times of 13.32, 22.01 and 14.00 ms. This load retained 4.08 GiB at just 140 history entries per plot. Rewind storage makes this a poor default.

The mixed tests used 328 to 346 MiB of tracked storage. Across three runs all 2,880 ticks met their 50 ms deadline. The final varied-weather run recorded 2,735 births, 2,903 kills and 36,064 meals in the smaller wildlife plots. The separate 128-crossing run reproduced 571 bites, 142 small animal deaths and zero herd losses in all three batched sweeps. Treat that as evidence of functioning interactions on this seed. The ecology still needs tests of sustained predator and prey balance.

Offscreen profiles use D3D11 on an RX 7900 XTX at 1920x1080, uncapped with VSync disabled. These measure the normal camera separately from the CPU stress test. Of 600 frames on the descent, 215 exceeded 16.67 ms, including 144 of the last 150.

The two original close-up profiles stalled at frames 549 and 551. A diagnostic repeat isolated a seasonal repaint on tick 548 that discarded the watched plot and took 146 ms to refresh. While the crossing owns that plot, automatic repaint now waits for free clock updates. Lighting and simulation time continue. Explicit repaints still run. This changes the input to the mixed test. In the first two batched runs, uniform and varied weather left 4,352 and 3,162 local animals respectively. The final run uses varied weather with the original plot preserved and ends with 2,820. The final crossing still matches the preceding run's positions, food and blood checksum. Maximum frame time fell from 225.5 and 232.3 ms to 29.7 and 17.8 ms. The p95 rose from 12.4 and 12.7 ms to 14.5 and 13.8 ms. The specific hitch is gone in both repeats.

### The Living Periodic Table

On Haven press **.** (period) and then **L** in the pond lens. This copies the sampled lineage. If it is still microscopic, the copy first grows through the same pond simulation to a feeding ancestor with muscle. Opening the comparison never advances the source pond. It needs three distinct habitats with edible plants in the actual terrain survey.

- **Space** pauses, resumes or replays. **Home** returns to the common ancestor. **Left / Right** step through 400,000 years at a time. **Esc** or **L** returns to the untouched lens.
- **D** restarts from that ancestor and cycles the food plants among the three sites. Temperature, soil, rock and light stay put. Press **D** again for the local diets.
- The bars show iron (Fe), sulfur (S) and silica (Si is the symbol for silicon) taken up by the named plant. They are game-scale indices, not chemical measurements. Plants support both grazers and the prey available to hunters. Rooted forms take nutrients directly. The same inherited feeding preferences can lead to different survival and anatomy in each habitat.
- Each dot represents a local population on a 17 by 7 habitat grid. The ring marks the population shown in the lens. If it disappears, the lens picks a representative of the largest living family. Brighter, larger dots show the leading family and its share of occupied patches appears below. Similar colours can recur. A family splits when inherited feeding preferences diverge far enough from their founding values. A family is not a formally classified species.

The simulation samples 4.8 million years in 480 steps. Every eight steps, neighbouring populations compete to establish offspring and replace others. Successful settlers inherit the source body and may vary their feeding budget. Existing parts can continue changing when all nine organ slots are filled. Bodies still use the pond adaptation and growth rules. Multiple real generations are compressed into each simulation step. The three regions are local experiments with no migration between them and no automatic release into the planet's wildlife.

Run `python Tools/capture.py --world 3 --watch inheritance --seconds 32 --size 1280x720` for the comparison. The Genesis Surface check runs both diet assignments and compares each patch on rewind.

### Carry a lake

From the star system choose **3** for Haven. Press **0** for the garden and **F** for the lake. This view starts with the forest clock paused. The hand locks to the basin you are looking at. Hold the mouse buttons away from HUD panels.

| Control | Effect |
|---|---|
| Hold left mouse | Siphon into your hand. Two seconds lifts a full basin. Release early to leave water behind. |
| Space | Carry the water through orbit to the other basin. Press again to return. F9 skips the flight. |
| Hold right mouse | Pour until you release, the hand empties or the basin fills. Spare water stays in the hand. |
| B | Open or close the Book of Life at a basin with resident elk. |
| Left / Right | With the book open, pause and trace a parent back toward the founder or return to the child. Play resumes the live view. |
| R | In the book, start or stop a recurring rain miracle. It affects both banks. |
| T | In the book, toggle 260 years per second. The same succession and breeding steps still run. |
| C | Follow the local herd from bank to bank, or switch back to the wide camera. Space releases follow. This control appears on connected pairs with wildlife. |
| P | Run or pause succession. Wide view runs at 40 years per second and follow runs at 13. Transferring water pauses growth. |
| J | Reverse or resume the garden clock. A continuous transfer or a decade costs one of the 32 snapshots. |
| F | Return to the garden. **3** there toggles extra rain for both banks. Press **F** again to revisit the sites. |

Try splitting the lake in half and growing both stands for 120 years. Compare with draining the entire source. A mature stand can send a seed with the water. It germinates on open ground once the pool reaches rooting depth. Ordinary forest succession decides whether it survives. Hot, dry sites can lose the water and the new stand. A bare site may need seed again even after rain returns.

The first visit resolves two small basins in the terrain, one in a lake-bearing catchment from the drainage survey and one in an arid region. The source starts full with mature native vegetation. The receiving bed starts empty. This creates a new starting point for garden rewind. Worlds without a suitable pair leave garden controls available. Each world keeps its own water and hand stock in its garden during this session. A new seed, geological era or luminosity rebuilds the garden.

Both beds have an irregular elliptical rim and a parabolic depth profile. A full bed holds about 13,134 cubic metres. Water settles to a horizontal level as its volume changes. Transfers conserve volume and the garden records net weather exchange separately. Rainfall, irrigation and temperature drive a simplified decadal water budget. Local soil moisture affects the forest model, which still represents vegetation by regional survey cells. Free pouring, river routing and permanent saves are outside this experiment. The local stores do not remove water from the separate Twin Worlds comparison.

The material uses a 192 by 192 map of projected trunks and crowns, rippled sky reflections and a bright edge in the shallows. These are approximate reflections. The ocean shares the sky treatment. The two lake surfaces use a volume model and the open coast retains its own shallow-water grid.

### Following the water

On Haven, empty the lake, fly across and pour. Press **C** to return to the herd and **P** to run the clock. Gold tracks elk and blue tracks wolves, from the original lake on the left to the desert on the right. Compare holding all the water, or pressing **J** and changing how much you move. The garden remembers the scout frontier, report and both positions along with each water and vegetation snapshot.

The initial survey prefers a dry basin connected by land using the seasonal migration pass checks. Each shore has a bounded breadth-first search order over the welded survey grid. Only terrain is precomputed. Below 1.1 m at home, scouts sample up to 14 of 96 cells per decade, repeating the sweep if necessary. A report requires at least 2.1 m of water and 12% cover in the other basin when sampled. The herd commits to a crossing even if water disappears before arrival. The two packs read the herd trail with a two-step delay. A dry arrival starts a fresh search after the packs catch up.

This is a multigenerational range shift for a resident herd in the lake experiment. Scouts are represented by survey visits. The markers show regional progress over ten steps. Near either shore, the seasonal migration renderer animates elk and wolves. The middle of the crossing is abstract. The annual migration atlas remains independent.

### The Cambrian Atlas

Open the wide system view, press **C**, then **B**, then **G**. The atlas follows the same clock and organisms as The Breath of Life.

- **1 / 2 / 3** inspect an ocean. Press the same number again for the overview. **Up / Down** cycle through its descendants in reading order. Branch 01 is the specimen in the planet lens.
- **S** toggles silhouettes. **Left / Right** scrub through time. **Space** pauses or replays. **G** or **Esc** returns to the planets.
- The lower strip records the body after each successful adaptation. A label marks the new ability at that step. Sight and swim speed are fractions of the normalized simulation map, with speed measured per simulation step. Guard is the fraction of hazard damage prevented. Atlas portraits use a common drawing scale for comparing anatomy. The planetary lenses also show nutrition-dependent size.

The microbial population passes on a segmented body plan. At the transition to larger organisms, each reference lineage supplies the water chemistry for 35 additional branches sampled from that population. A split can redirect part of the feeding budget. Siblings share a normalized opportunity to forage and advance independently. Their consumption does not feed back into the reference atmosphere.

Stored energy pays for adaptations. Each successful adaptation tests inherited variants against diet, shore conditions, minerals and upkeep. Segments can duplicate or fuse, moving or copying paired organs. Fin span, eye and foot pairs, jaw length, armor and electric organs affect the same movement, sensing, feeding and damage rules used on the shore. More tissue increases maintenance. The simulation has a finite vocabulary of abilities and a cap on adaptations. The portraits use procedural top-down geometry, including in Landfall and the native life survey.

Run `python Tools/capture.py --world 3 --watch cambrian --seconds 36 --size 1600x900` for the offscreen tour. The camera selects views and branches. It leaves the simulation outcomes to the seed. Structural counts in the log exclude pigment and markings. Different measurements can still produce similar silhouettes. See `Source/Godgame/BodyPlan.h` for the inheritance rules and `FirstTide.h` for the ability definitions.

### The Breath of Life

From the wide system view press **C**, then **B**. The survey starts on the selected orbit if it has a habitable sea, otherwise it looks outward and wraps to the first eligible orbit. The comparison needs three display globes and one habitable source. The name at the top identifies the source planet.

All three branches copy one cell, the initial food field and random stream, and the same terrain. The clock shows elapsed time from the transplant. The star, geological background and orbital date stay fixed. The control starts with the default atmosphere. The volcanic treatment starts with more reactive rock, methane and carbon dioxide and less oxygen. The oxygen-rich treatment also starts with a nutrient-rich ocean.

- **Space** pauses, resumes or replays a completed run. **R** restarts.
- **Left / Right** pause and step by 50 million years. Rewinding rebuilds from the common founder.
- **N** switches between oxygen histories and chemistry readings. **Esc** returns to the survey. The experiment leaves the parent system unchanged.

The oxygen plots share one scale from 0 to 45 percent. Size is a relative body scale with the founder at 1.00. Nutrients and reactive minerals are indices of local stocks. The globe tint illustrates the atmosphere. The lens shows the sampled lineage, including its most recent trait or current activity. A moving shore in the lens uses the same waterline that governs locomotion and hydration. One representative per branch can stall while its siblings continue to change.

The simulation uses the native life rules. Oxygen and air density affect energy yield. Warmer water reduces the oxygen available to the sample. Carbon dioxide supports light harvesters, methane affects light transmission, and both contribute to a local temperature offset. Nitrogen fills the remaining dry atmosphere. It has no independent nutrient cycle. Producers, consumers and mineral weathering alter the reservoirs. Larger bodies cost more to maintain. These are stylized game rules. The three treatments change several inputs together, so their size differences alone cannot isolate the effect of oxygen.

Run `python Tools/capture.py --world 3 --watch breath --seconds 36 --size 1600x900` for an offscreen replay. The camera opens the chemistry readout during the run. `Godgame.Genesis.Surface` also exercises the common founder, atmosphere bounds, nutrient feedback, isolated oxygen and feeding controls, deterministic replay and return to the system. See `Source/Godgame/BreathRules.h` for the starting conditions and rates.

### Native life

From the wide system view press **C**. Each lens shows one sampled lineage from its own planet. The label below the climate gauges describes the sample or the obstacle to starting life. Press **Left** or **Right** to rewind or advance geological time. Try rewinding, changing the star with **Up / Down**, then advancing again. **Home** resets the experiment.

Once per million years, each orbit records available moisture, air, temperature and light from the climate model. The orbital date alone gives no evolutionary progress. A warm enough ocean under an atmosphere accumulates opportunities at a rate set by the local conditions. Each planet has a seeded threshold. Short losses of habitat suspend life. After 60 consecutive million years of hostile conditions the sample goes extinct and a later ocean has to start over. Rewinding replays the retained conditions and discards the future. History lasts for the current system session.

The native sample uses the same cell, feeding, inheritance and shoreline rules as the microscope below. A group that earns enough food after upkeep can invest in cell bonds. Stored food pays for further traits at a limited rate. Feet let a lineage weigh the return from a damp meadow against recent reef meals, travel and dehydration. Air sacs lower the cost of crossing. A lineage can remain microbial, stop acquiring traits or stay in a productive sea.

The sample represents one possible lineage per world. The gardens, migrating herds and other surface wildlife still have independent populations. In free planetary flight **C** opens the separate common-founder comparison.

Run `python Tools/capture.py --survey --evolve --age 900 --seconds 21` to watch the system from formation to 900 million years at a fixed orbital date. The capture controls the clock and camera. The planets supply the outcomes.

### The First Tide

Choose **3** for Haven, then **C** in free flight. The usual planet camera dives to a sunlit ocean sample. At water level a 2D microscope takes over. **P** starts the transplant experiment. A copy of one fictional amoeba starts on every eligible world. Each sample uses its planet's climate at entry, including stellar flux, moisture and temperature. Returning to orbit discards the samples and leaves the parent planets and their gardens unchanged.

| Control | Under the microscope |
| --- | --- |
| **P** | Evolve, pause or resume. At 300 million years, reset to the same founder with the current shade settings. |
| **Left / Right** | Change the habitat under the lens. All colonies keep the same age. |
| **G** | Switch between the latest parent and the swimming colony. A gold ring marks the parent. |
| **Space** | Compare that parent to the original amoeba. |
| **Tab** | Compare all colonies and their recent energy sources side by side. |
| **K** | Shade or uncover the selected world. Try shading the brightest world before starting another run. |
| **F2 / Esc** | Hide the interface for a photo or return to orbit. |

The microscope follows a sample of up to 26 cells per world. Swimming prey move, algae stay put and consumed food takes time to return. Cells share a fixed trait budget between collecting light, grazing and pursuit. Offspring inherit their parent's allocation with a small transfer between traits. Feeding success decides which lineage divides and which loses its place at capacity. The labels describe the whole colony's recent energy intake. The portrait follows an individual, so its traits can differ from the colony's diet.

Each epoch represents half a million years of ecological change. The tree records sampled divisions, so lineage depth counts observed splits along one branch. Deep time is a game abstraction. Press **M** to continue a sample into Landfall. The rules live in `Source/Godgame/FirstTide.h`.

Run `python Tools/capture.py --world 3 --watch tide --size 1600x900 --seconds 42` for the descent, the colony and the comparison. The plural `--watch tides` still visits the tidal shore.

### Landfall

From Haven's free flight press **C**. Once the first cell comes into focus press **M** to follow the descendants from above. You can also run the microscope normally and press **M** from the 300 million year comparison. Starting early fast-forwards the remaining microbial history, including any shade you applied.

Each pool follows one representative lineage from its last successful parent. The same ancestry ledger records later adaptations. Each branch inherits a blend of the parent's traits and the colony's recent diet. Small seeded variations, wetness, energy and prerequisites determine which of 14 possible adaptations fill up to nine slots. The game samples another 600 million years, then keeps the creatures active at the final age.

| Control | In the top-down pool |
| --- | --- |
| **Left / Right** | Follow another world. All three continue together. |
| **N** | Show inherited traits, dates and other branches. Ready means the anatomical prerequisites are met. Selection also needs a free slot and enough ecological benefit. |
| **Tab** | Compare current body plans. |
| **Space** | Inspect the ancestral cell in place of the descendant. |
| **G** | Seek land or head back. Feet support crossing, air sacs slow water loss and rooted feeders remain attached. |
| **K** | Dry the shore or restore its normal moisture. Try this after a creature starts grazing on land. |
| **P / R** | Pause or resume, or replay from the same microbial parents under the original shore conditions. |
| **F2 / Esc** | Hide the interface or leave the experiment. |

The camera follows steering and pursuit on a two-dimensional map. The same moving waterline drives the terrain bands, hydration and gait. Each map represents a local feeding encounter and shoreline. The trial does not introduce persistent populations into the planetary wildlife simulation.

Run `python Tools/capture.py --world 3 --watch landfall --size 1600x900 --seconds 44` for the three descendants and a drought. `Godgame.Genesis.Surface` exercises descent records, split time steps, adaptation prerequisites, field stun, drought, pause and replay. The rules are in `Source/Godgame/FirstTide.h` and the movement and selection logic is in `Source/Godgame/Landfall.cpp`.

### The Book of Life

After transferring the water on Haven, press **B**, **C**, then **P**. The gold spark follows an elk from the founding family. When a generation turns over, a direct child takes priority, then another living descendant if one exists. The parent arrows trace one real path from the selected elk to the founder. The book shows both parents by ID. The line can end even if the herd survives.

To reproduce the long experiment, turn on **R** around year 220, then **T**. The rain miracle uses the existing irrigation supply for the first 20 decades in each 30-decade cycle, phased to the herd generation. It also affects plant growth outside the basins. Without this intervention the arid site can lose its entire herd. The garden's **3** control for continuous rain remains separate. For repeatable films from a fresh Haven run these from the project directory.

```
python Tools/capture.py --world 3 --watch lineage --size 1600x900 --seconds 42
python Tools/capture.py --world 3 --watch stay --size 1600x900 --seconds 15
```

Both sequences apply the same rain cycle at generation 22 and pause at generation 300. The second keeps the water in the original lake and compresses the first 220 years. Compare by generation. Each decade represents a new breeding cohort. The elk number in the book is a pedigree ID, unique within that branch. The chart is the herd mean, while the individual score and size belong to the selected animal.

Each cohort takes a share of actual reservoir volume and leaf cover. The water balance accounts for cumulative drinking separately from weather. Grazed biomass returns to the detritus pool over the decade. Refuge reserves approximate conditions across the rest of the range. The herd has no access to either basin in transit. Poor conditions reduce recruitment. At zero reserves the herd dies out. Wolves can remove breeders when they share the herd's route position. This is aggregate predation and there is no persistent injury model.

Two distinct parents contribute to each calf. Water thrift is their mean plus bounded random variation. Thrift reduces water demand and body size and lightens the coat. Low water selects for thrift, abundant water favours larger animals. This is a game rule, with the parameters in `Botany.h` and the mechanics in `Pedigree.cpp`. The 32-step garden rewind restores the birth ledger and trend by truncating records beyond the restored step. Its storage grows with births during a session. A rewind can reuse IDs on a new branch. No pedigree is saved across application restarts.

### The evolutionary arms race

On Haven, press **0** for the garden, **F** for the lakes, **B** for the Book of Life, then **W** to transplant both lineages. A living family and two or more elk breeders are required. Each eligible world receives the same live herd, plus the same 12 wolves generated from the two migrating packs at the time of transfer. The wolves have a founding gene distribution and a separate random stream. The lake only tracked them as groups before this point.

Try **Right** to visit Orison and **R** to run until the elk take the lead in a census. Use **Space** to compare both ancestors with the current leaders. The ancestors replace the portraits only. The hunt history always shows the current trial. **P** resumes or pauses both populations across all worlds. **Left / Right** change which world the camera and stop condition follow. **R** again disarms the automatic stop. A world can go all 2.4 million years without an elk lead.

Each column on the strip covers 2,000 generations or 20,000 years. Turquoise records the fraction of kills made by elk, coral the fraction made by wolves. A lead requires more than 54% of kills in that interval. A reversal requires an earlier wolf lead. Watch for a first lead followed by a long contested period. The two leaders act out the recent balance with a lunge and a dodge. Their movements illustrate the census and do not determine deaths.

**K** separates or reunites the groups on the selected world. While separated they still consume the same food stocks but cannot hunt each other. Changing contact clears the recent display until the next census and retains kills already made. **E** or **Esc** leaves the trial and restores the paused lake. For a comparison, reopen **W** from the same generation, select the same world and separate the groups before starting. **E** from the book runs the original elk trial with aggregate predator pressure.

#### What changes across generations

1. Plants and small game renew and both breeding groups consume them. The climate is sampled once. Only these two groups have individual breeders in this experiment.
2. Both groups assess the same living rivals. Jaw development and the resulting diet determine willingness to hunt. Group mass, the leader's reach and jaws, and inherited body shape affect the contest. The rules give founding wolves an advantage in pursuit and a preference for meat. Relative body mass favours the larger herd.
3. Each target's protection and leader cover can prevent a loss. Successful hunts exclude victims from breeding and deliver food next generation. Both sides can lose breeders in the same turn. Survivors limit recruitment, and a group with fewer than two parents cannot breed.
4. Each new body combines the genes of two surviving parents with bounded mutation. The shared traits appear as antlers or dorsal spines, insulation, heat sails or ear fans, leg reach and jaws. Leadership is reassessed every generation. Individuals from previous generations are discarded to bound memory.

The underlying rules are in `Source/Godgame/Botany.h`, `Radiation.cpp` and `Pedigree.cpp`. `PlanetMesh.cpp` builds both leaders in the same terrain scene. `GlobeChecks.cpp` compares identical groups with and without contact, checks kill accounting and split time steps, and replays the first lead. Use the same build to reproduce exact counts.

```
python Tools/capture.py --world 3 --watch rivals --size 1600x900 --seconds 44
```

The offscreen take moves the lake on Haven, advances to generation 22, then branches. It visits Orison with the stop condition armed, holds the first elk lead there for four seconds if one occurs during the visit, and tours the three worlds at the end.

#### Paired run on seed 48217

These figures come from the Win64 Development simulation. A census covers many generations, so its counts can exceed the number of breeders alive at once. In the comparison run the groups share the same food stocks and cannot hunt each other.

| World | Kills by elk | Kills by wolves | First elk lead | Intervals led by elk | Wolf leader defence with contact / separated |
| --- | ---: | ---: | ---: | ---: | ---: |
| Haven | 0 | 188,687 | None | 0 of 120 | 14% / 13% |
| Orison | 92,172 | 143,130 | 1.48 million years | 7 of 120 | 76% / 68% |
| Ochre | 22,616 | 90,328 | 2.36 million years | 3 of 120 | 81% / 81% |

The Orison stop landed on 1,210 kills by elk and 916 by wolves. Over the whole trial wolves still accounted for more kills on every world. Small differences in numeric results accumulate between the editor and Windows builds. These are outcomes for this seed and this set of game rules.

### Branching the family across worlds

On Haven, open the garden with **0**, then the basins with **F** and the Book of Life with **B**. Press **E** with at least two breeders and a living descendant. Every suitable planet gets a copy of the current cohort, including any unrelated mates. The parent arrows in the book only change which record you inspect. The transplant always starts from the living herd. To match the film, transfer all the water and let the migrants reach generation 22 before branching.

| Key | In the transplant trial |
| --- | --- |
| P | Start or pause all branches. Each generation represents ten years. The trial ends after another 2.4 million years. |
| Left / Right | Visit another world without changing the clock. |
| Space | Compare the highlighted elk at transplant with the current leader on the same terrain. |
| K | Remove or restore hunting packs on this world while the trial is still open. |
| E or Esc | Discard the experiment and return to the original book, paused. Press E again for another trial. |

Try a run with packs on Haven, then repeat with **K** before **P**. Each world starts with the same breeding pool and random seed. Compare antlers and herd cover at the end. The leader is chosen again every generation for local suitability and defence. Its cover blocks a share of the pack attacks that get through individual defences. The ability names describe the dominant adaptations. Their effects are continuous, so intermediate forms can use several traits at once.

Five inherited values shape the same elk mesh. Leg reach aids escape in open heat, antlers help with group defence in temperate habitats and large jaws help an animal fight back in cold conditions. Insulation and the heat sail influence climate fitness. Jaw development sets the dietary mix. The herd consumes two replenishing stocks, plants and prey. Their relative abundance affects which diets leave more offspring. Dependence on winter game, pack pressure and the trait costs are authored game assumptions. See `Evolution` in `Source/Godgame/Botany.h` and the selection rules in `Radiation.cpp` and `Pedigree.cpp`.

The trial samples each world's mean temperature and moisture once. It leaves geology, weather, other populations and the original lake timeline untouched. Prey and packs are aggregate pressures. Only the breeding herd has individuals. The trial keeps the founding specimen, descent flags and the current cohort. Detailed parent records stay in the original book. The animated portrait smooths between generations during fast forward. Pause to inspect the exact body.

```
python Tools/capture.py --world 3 --watch diverge --size 1600x900 --seconds 38
```

The capture moves the lake, advances the herd 22 generations, then visits each colony and compares the descendants with the original elk. The Genesis surface test checks the same family against a pack-free control, including split stepping, diet divergence, bounded storage and safe return to the book.

#### Seed 48217 at generation 240,022

The Windows Development run started with 22 elk descended from founder #6. The first column links to the packaged portraits. The diet column is the herd mean. Defence describes how many strikes the leader can deflect individually. Cover is the additional share of remaining strikes the leader can prevent for the group.

| Habitat | Leader | Meat | Defence | Cover | Births since transfer |
| --- | --- | ---: | ---: | ---: | ---: |
| Haven (`../Radiation/Haven.png`) | Crownwarden | 11% | 78% | 25% | 5,280,000 |
| Orison (`../Radiation/Orison.png`) | Rimefang | 91% | 67% | 21% | 5,067,249 |
| Ochre (`../Radiation/Ochre.png`) | Sunstrider | 52% | 86% | 28% | 4,320,000 |

The same Haven cohort without packs ended at 9% potential individual defence. This comparison includes both the changing value of antlers in the fitness rules and the effect of removing kills. Use the same executable for exact replays. The editor and standalone runs agreed on the three diets and differed slightly in the underlying numbers.

### Filming the lake

Run `python Tools/capture.py --world 3 --watch exodus --size 1600x900 --seconds 29` to film departure and arrival. The log records the terrain check, herd size, search and travel steps under `Trail`.

For a repeatable transfer, run `python Tools/capture.py --world 3 --watch oasis --size 1600x900 --seconds 18`. Use `--profile` for interval and update times without screenshot capture. Look for `Oasis frame=` in the log for both volumes, canopy fractions, nearby tree count and volume error. The controls and capture share the same gestures, clocks and travel code. See `Source/Godgame/Botany.h` for lake rules, `Oasis.cpp` for the transfer and site selection, `Blessing.cpp` for rendering and `GlobeChecks.cpp` for the comparison.

### Reading the garden

Each world's initial species and nursery are chosen from terrain, rainfall, soil, temperature and stellar flux at the first visit. Sunwood grows branching crowns and golden fruit. Veilbells open layered violet flowers and hang turquoise pods. Ember fans spread orange blades and prefer drier soil. The species catalogue and succession parameters live in Source/Godgame/Botany.h.

The area percentages show canopy cover weighted by eligible land area. Each established stand counts one species above its establishment threshold in a survey cell. Each cell can hold multiple species. Branches and individual trees provide a local view of regional canopy density. Their shapes change with growth. At planetary scale, the same field colours the surface. Variation in the number of nearby trees as the camera moves is expected.

The forest uses its own accelerated clock and daylight for observation. Growth uses a climate snapshot from the first visit, with changes from the garden controls. Moisture, nutrient availability, litter, crowding, shade and seed dispersal update together. The models for migrating herds and the local hare and fox food web remain separate. A transported seed carries a species between worlds. The hand cannot yet lift a mature tree. A garden survives travel within this session. Revisiting after changing the world's seed, star power or geological era may reinitialise it. Rewind covers forest and climate states on the current world, excluding travel and the seed pouch.

### Repeat the recordings

```powershell
python Tools/capture.py --world 3 --watch forest --seconds 21
python Tools/capture.py --world 4 --watch forest --seconds 21
python Tools/capture.py --world 2 --watch transplant --source-world 3 --seconds 18
python Tools/capture.py --world 2 --watch transplant --source-world 3 --aid rain --aid compost --aid cool --seconds 18
```

Use `--watch grove` to stay near the trees. The transplant camera starts after collecting a ripe seed and travelling through the system. No external assets or services are needed.

## Great migrations

Choose **3** in the system and let the transfer to Haven finish. **Y** selects a well-lit herd and descends from orbit. **Space** holds or resumes the descent, the wheel takes over zoom, and **X** cycles to the next herd. While tracking, **C** moves between the elk and their trailing wolves. **F** releases the camera and closes the map. **Home** returns to orbit. **P** pauses the calendar, **J** reverses it, and **[** or **]** jumps a quarter year and pauses. The camera can still move while paused.

**U** frames a corridor and advances a planetary year in 15 seconds. The calendar and solar declination change while the map keeps noon lighting over the middle of the route. Press **U** again to follow the selected herd under live lighting. At animal height the tracking camera slows the clock for a walking pace. The two travel modes change time for the whole system.

**O** cycles routes, herd populations, biomes, mineral exposure and off. The selected trail is gold with a dashed path ahead. The population layer counts migrating elk and wolves, and folk villages. It includes the far side of the planet in the total and suppresses overlapping labels. Biome and mineral glyphs sample visible land. These are regional surveys, so zoom closer to check individual deposits. The population layer also marks folk villages with their head-count (a rose mark) and adds the planet's folk total to the summary; see **First folk**.

### How it works

Source/Godgame/Migration.h defines groups and their preferences. Migration.cpp reuses the stitched survey from Geology.cpp and the orbit and temperature model. The route planner starts from the same orbital date for a given seed, stellar output and geological age, then scores land connections for latitude, elevation, forage, tree cover and precipitation. It samples relief between nodes every 2 km or less. Very small inlets, trees and stones may still intersect a traveller. Amber and frost elk favour different ranges. Their seasonal positions depend on tilt, orbital date, warmth and a species-specific delay. Two wolf packs follow each herd with a gap based on recent movement.

The population layer shows the selected herd's occupied trait groups and average water thrift. Use **Y**, then **O** to compare the count with the animals near the ground. **U** advances the calendar quickly. Each full local year represents one replacement generation. **J** rewinds it.

Each seasonal elk herd keeps 13 frequency bins for water thrift. A bin can retain a fraction of a member. The initial distribution, size tradeoff, water demand, selection score and mutation range come from the lake pedigree rules. Dryness uses rainfall at the route's starting grounds when the survey was built. Parents contribute according to that selection score. Offspring inherit their mean with a symmetric approximation of mutation. Frequencies remain fractional between generations so small variants can recover. This approximates breeding at fixed herd size and includes no individual birth ledger.

The game advances a herd on demand to the same date regardless of camera distance. A backward seek rebuilds the mix from its founder distribution. Dates before the survey epoch use the founders. Under fixed rainfall, long jumps stop when total frequency change falls below 1e-8 or after 256 generations. This bounds work and storage. Changing the star or geological age can rebuild the survey.

At ground level a permutation of the numbered herd slots assigns the exact rounded census to individuals. Each animal's thrift affects coat tint, scale, stride and how far it falls behind on a dry route. The route key and slot determine its lane and gait phase. These slots persist across zooms and represent descendants after a generation changes. Individual movement follows the route analytically. No hunger or injuries are written back from this view. Wolves still follow in packs. The lake pedigree, evolving pond, and local hares and foxes retain their own models.

Beyond half the detail distance (28 m), seasonal animals use 9 vertices per rounded part instead of 23. Gait and joint positions stay the same. The full-detail lake and evolutionary exhibits are unchanged.

**Measured on Haven, seed 48217.** The Genesis Surface test expands 6,958 elk across 32 routes and compares mean thrift with each census. Persistent frequencies and their clock use 112 bytes per herd, excluding route data and graphics. In the 1080p migration profiles (`../Tide/RangeLOD.csv`), Before is the previous game, After adds the trait distribution and Compact is the final build. One 540-frame offscreen Win64 Development run each on an i7-13700KF and RX 7900 XTX, D3D11, uncapped. All 19 route samples matched. Median ground frame intervals were 27.88, 33.05 and 22.92 ms. Orbit medians were 2.25, 2.49 and 3.89 ms. Background load can affect these single runs. Replay with `python Tools/capture.py --world 3 --watch migration --profile --size 1920x1080 --seconds 18`.

### Animal silhouettes

Run the Unreal automation test `Godgame.Genesis.Silhouettes` with the Development Editor build. From the project directory in PowerShell with UE 5.8 installed at its default location:

```powershell
& "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" (Resolve-Path Godgame.uproject).Path /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 -stdout -FullStdOutLogOutput "-ExecCmds=Automation RunTests Godgame.Genesis.Silhouettes" "-TestExit=Automation Test Queue Empty"
```

Check the automation result for success. The log prints the directory under `Saved/Silhouettes` containing the six individual PNGs and `Plate.png`. The plate fits each animal independently. Read across the top row for wolf, elk and reef strider, then across the bottom for fast swimmer, shelled crawler and blind cave animal.

`Source/Godgame/AnimalFamilies.h` defines three sets of paired joint limits and six review presets using the existing body plan and anatomy types. `AnimalSkin.cpp` builds the surface from the expressed joints. `AnimalPlate.cpp` checks for detached geometry and projects the triangles without lighting. This first review covers static outlines at high resolution. The live animal renderer, simulation and saves are unchanged. The second study below covers movement and reduced meshes.

### Grey clay and Wolf 1

The second study uses the same surface builder, the existing PackHistory replay and Unreal Geometry Processing. It runs in the Windows Development Editor automation lab. The regional migration renderer now uses this builder and motion rig for wolves and elk. Close animals use the review skin. Distant animals share cached walk poses at individual phases. The encounter and evolutionary portrait views retain their own presentation. The .den format is unchanged.

```powershell
$ue = "C:/Program Files/Epic Games/UE_5.8/Engine"
$project = (Resolve-Path Godgame.uproject).Path
& "$ue/Build/BatchFiles/Build.bat" GodgameEditor Win64 Development "-Project=$project" -WaitMutex
& "$ue/Binaries/Win64/UnrealEditor-Cmd.exe" $project /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 -stdout -FullStdOutLogOutput "-ExecCmds=Automation RunTests Godgame.Genesis.Clay" "-TestExit=Automation Test Queue Empty" -ClayFilm
```

Check for automation success. The log prints `Clay output` followed by a new directory under `Saved/Clay`. Use `python -B Tools/clay.py <take-directory> <new-output-directory>` to lay out the plates and encode the two-view movie with the existing capture encoder. Omitting `-ClayFilm` makes only stills, diagnostics and timing tables. The lab uses an offscreen D3D11 device on the local GPU even when the scene viewport runs with NullRHI.

- `Tools/ClayFounder.den` holds the same founding pair from the Surface test, with world 2 and seed 48217. The lab reports the original replay separately. The comparison plate restarts with the same first litter and uses the first paired breeding stream of `Godgame.Genesis.HabitatTrial` across all three habitats. Each pictured heir must trace back to Wolf 1 through 5,000 parent links. The 20 paired trials per climate report cohort means for living relatives, with an explicit survivor count and last generation. Exclude extinct lines from trait averages and count them separately. The final run can differ from historic recordings because .den stores a seed and cursor and replays the current rules.
- `Lineage.csv` reports the five normalized traits from the historical body records. These drive the land template's leg reach, trunk bulk, crown growth, jaw and frill. The template supplies joint layout. The record does not encode a new body family, limbs or locomotion. `AnimalFamilies.h` contains the review shapes. `AnimalSkin.h` holds the visual response coefficients. `AnimalSkin.cpp` smooths the skin and uses quadric simplification for both meshes.
- `AnimalMotion.cpp` binds each connected sole up the leg and solves contact, body sway and bend. The three gaits in `AnimalMotion.h` represent rest, walking and the fastest preview cycle. The swimmer uses undulation. Their rates are review settings, independent of in-game speeds. Ground ticks move with the stance. The film cuts between gait samples. `Motion.csv` measures contact translation and height error in model units (100 per reference trunk), and counts upper limb triangles below 20% of rest area over 60 samples per gait. These checks cannot certify every camera angle or rule out all self-intersections.
- `Timing.csv` records 48 measured frames after ten warm-ups per case. The CPU column measures a single shared pose and normal update. GPU timestamps cover the indexed draw, one shared shadow map and floor at 1280 by 800, with no display or frame cap. The six and 296 instance grids reuse that one pose and shadow map. The benchmark excludes game simulation, ordinary scene rendering, mesh creation, upload, synchronization and file I/O. It measures the lab workload only. Cold build times are in the automation log. `Costs.csv` gives medians and 95th percentiles.

### What a body can do

In Landfall and the cave survey, each representative follows one moving food target. The pool approximates sound from prey motion and scent from distance. A chemical trail or ripple gives an imperfect bearing. A dark-adapted hunter without a cue searches the pool. Dense antenna fringes can light nearby water when it is dark enough and the eyes can use the light. The light costs energy and does not power photosynthesis.

Teeth interrupt one escape stroke. A venom gland prolongs the slow after contact. An electric field can stun from farther away, at a cost and with a recharge interval. Digging claws extract buried food from finite sediment in the cave survey. Jumping and powered flight use launch size, foot and fin development, gravity, air density and stamina.

The gene reserve is the existing energy store that pays for adaptations. A rasp matched to a plant diet or jaws matched to a prey diet redirect more surplus into growth. Recovery takes priority. The Landfall log reports the cumulative food contribution as foodGP. This reserve is separate from the crossing animals' lifetime GP.

- In **Landfall** (Haven, **C**, then **M**), the shared gut develops sensory feelers. Length and fringe set touch range in darkness. A mature grasping jaw can catch moving food beyond ordinary bite reach. The animal stops and spends energy while the pincers close. Losing reach, alignment, energy or the organ can abort the hold. A longer claw closes more slowly. Fin area and injury affect cruising and burst swimming.
- In **Wild Horizons** (Haven, **Y**, then **R**), a bold adult with antlers can turn a visible pursuit into a charge. It must cover 0.76 m facing the threat at a forward speed of at least 1.7 m/s. The momentum bonus scales with speed squared up to 4.6 m/s. A stagger, injury or sidestep can spoil contact. The usual combat rules resolve the wound and recovery.

The crossing uses the migration herd's existing size and slot rule for antlers. Antler inheritance is still open. Landfall follows a representative body and a moving food target. The grey clay models are a separate review of the body plans.

`Godgame.Genesis.AnatomyActions` compares the same encounters with parts removed, injured or changed. `Tools/Verify.ps1` runs it with `Godgame.Genesis.Surface`. Search for `Affordance`, `Encounter` and `Landfall` in the log for the controlled trials and free runs.

### Wild Horizons

On Haven press **Y** for a migration and **R** for a day with one family on the crossing. The gold chevron marks the calf, turquoise marks the mother and numbered coral chevrons identify the wolves. The pack panel shows each wolf’s action and target or reason for retreat. **F1** adds the field map. White dots are herd members, green squares are forage, grey rings are obstacles and coral rings mark the prey under pursuit. Rays show potential sight of a calf-sized target. The map is an observer aid.

**Space** pauses or replays. **Left / Right** scrub. **W** wards the wolves for 20 accelerated seconds. Rewinding and casting again replaces later wards. **Home** clears wards and returns to birth. **End** finishes the day. **V** clears interventions and restarts the same crossing; the animals keep their stored souls, so it replays the same day. **Esc** restores the previous date and herd view.

#### Individual fights and field journals

Press **J** to open the journal. It follows the last animal struck and starts on the calf. **Tab** cycles through the family, pack and other herd members. A cream ring marks the selection. Toggle **J** off and on to go back to automatic tracking. **F1** switches to the field map. Pause with **Space**, rewind with **Left** and compare an intervention with **W**. The same watch and herd run with the panel closed.

The fight reuses the migration’s animals, the limb capacities from `Vitality.h`, the contact and soul rules in `FirstDay.h` and the fixed steps in `FirstDay.cpp`. The observer never schedules a fight. For a repeatable capture run `python Tools/capture.py --world 3 --watch firstday --souls 8 --size 1280x720 --seconds 24`.

**Commit → resolve → recover.** A nearby wolf can commit to a bite. A defending adult can commit to a kick. The opponent stays fixed during preparation. The strike checks range and sight again at contact. A miss still costs effort and recovery time. An earlier stun can cancel a pending attack. Simultaneous actions resolve in stable local slot order. A kill leaves edible stock only once.

**Local injury and whole-body state.** Contact direction selects one of four limbs in the existing anatomy. A bite can tear tissue and cause bleeding. A kick can bruise a limb and produce more immediate shock. Pain, blood loss and daze slow travel in addition to the limb impairment. Daze shortens vision. Stun and unconsciousness stop actions. Shock can wear off, bleeding slows as the wound clots and severe blood loss can kill. There is no artificial heart damage per hit. These are game values in accelerated time.

**What an individual remembers.** Each of the detailed animals retains eight compact events, newest first in the observer panel. Records contain a step, event, counterpart, body part, type, state and severity. Text is resolved only for display. Changing the past rebuilds these alongside the rest of the observation. Bonds come from the range records: a young's mother is its range parent, a wolf's packmates are its range pack. There are no cast places: whoever is a young with a living mother follows, nurses and hides; whoever keeps a young guards it or leaves; every other elk grazes, charges or flees; every wolf hunts when its soul and hunger say so. All of them choose through the same SoulSketcher rows (`fauna-souls.json`) as the far-away range. Recent danger, remembered prey and practice are drawn from the encounter. A nearby calf that perceives its mother land a defensive kick remembers her as a protector. This adds the same shelter preference that active shielding provides. The two bonuses never stack. There is no general relationship graph, long-term knowledge store or offscreen combat journal.

#### Stalking and the local food web

On Haven press **Y** then **R** for the crossing. **P** follows the lead wolf and opens its journal. Use **Tab** to follow another animal, **P** to return to the family, **Space** to pause, **Left** to rewind and **V** to restart. Record the same encounter with `python Tools/capture.py --world 3 --watch stalk --souls 20 --size 1280x720 --seconds 30`. The camera changes observation only.

Watch the editor chase with soul set 20 (`../Tide/Focus-Hare-20.mp4`) and the Windows pack with soul set 1 (`../Tide/Focus-Pack-01.mp4`). In the chase clip, look around 10 to 11 seconds for the miss and the hit on Hare 7, then 13 seconds for the next stalk. Identical starting snapshots replay within each build. The editor and packaged Windows runs can diverge even at the same temperament setting.

At entry, every live hare and fox in the loaded ecology plot joins the detailed migration subjects. The original survey grid caches terrain. Moving beyond it samples new ground on demand. The roster and local vegetation are captured at entry. Each animal keeps its plot ID, position, heading, energy, focus, age-based scale and stride. The renderer skips the corresponding frozen plot mesh. The encounter owns movement, sight, sound, interruptions, feeding, wounds, deaths and recent events for these subjects. Each carcass has one finite stock. The outside food web stays at its existing level of detail. Closing the crossing parks the most recent hunt in memory. Reopen the same route to resume it. The regional census keeps its own clock.

Hunters consider perceived prey, its size relative to their own, likely meal, injuries, distance, nearby defenders and commitment to an earlier target. A hungry wolf can switch from a guarded calf to an easy hare. A fed one may ignore both. Foxes use the same approach and contact rules without a pack partner. Smaller predators can also become prey. The hunter weighs their relative size and jaws. Packmates are excluded. A smaller hunter can drop its approach to flee.

Stalking trades speed for concealment. Cover depends on nearby live forage, height and distance. Slow approaches build practice. A bush can hide the quarry too, so the hunter can keep low toward a remembered position. Sprinting and lunging expose it. Close contact still gives it away. Cautious foragers (by the bold axis of their stored soul) run sooner after detecting a threat. Bolder ones may stop to watch. The observer sees a crouched silhouette with narrow gaps in the mesh while stalking. The bands can be visible at close range. The stealth percentage measures detection range reduction separately from this visual cue.

`FirstDay.h` holds the foraging rules. `FirstDay.cpp` resolves the decisions and `PlanetMesh.cpp` draws the animals. `Godgame.Genesis.Surface` compares a fed and hungry hunter, a bold and cautious forager, open and covered approaches, a close catch, food transfer and replay. The earlier outcomes below predate the local food web.

#### Animal focus

In the hunt view, **Tab** follows the next subject and shows its current effort, strongest practiced skill, ready focus and core. **N** at the end of a rotation opens another day with the same individuals, wounds, resources and experience. **Home** returns to birth. **Space** at the end replays the recorded span. Rewinding restores both reserves and training.

- `AnimalFocus.h` sets all rates in local seconds. Awake activity can transfer core to ready. Quiet rest speeds up transfer and restores core up to a quarter of capacity. Sleep can restore the whole reserve over several nights. Recovery depends on food.
- A subject can spend on sprinting, endurance, stealth, sight, hearing, striking, dodging or grip. Practice builds from actual expenditure, including unsuccessful efforts. General training grows both reserves. Practice in the particular channel adds a larger bonus with diminishing returns.
- A strike still needs contact. Focus can overcome an alert runner's dodge or cause a critical impact. The contact model uses relative volume as a mass estimate, wind, food, tissue resistance and limb condition. Overwhelming critical impacts can cause immediate blood loss. The injury ledger models the existing organs and limbs. It has no distinct throat target.
- The ambient ecology uses the same reserves for pursuit and escape. Its offspring receive bounded, seeded variation in the skills their parent used. Practice, spent units and exhaustion stay with the parent. The lineage view carries the pair into a regional breeding population. Distant census populations do not maintain individual focus.

#### Wolf 1 and the family line

Windows family film (`../Tide/Wolf1-Windows.mp4`) and editor family film (`../Tide/Wolf1-Editor.mp4`) both start at the crossing. The Windows pair raised three pups. The editor pair raised two. Their starting hunts differed. The Surface check reopens the saved family, compares the recorded traits, visits each parent and follows related parents back to Wolf 1.

On Haven press **Y**, then **R**, and **P** to watch the wolves. At any point in the hunt press **L** to follow the first wolf and its mate. The first visit pins their current condition. A later visit opens the saved family. **Esc** returns to the hunt. Another **Esc** parks the crossing while the game stays open.

- **Space** pauses the automatic journey. **Left / Right** steps one year during the founding pair's life, then one generation. **Up / Down** jumps 250 generations. **Home** returns to Wolf 1. **End** advances to generation 5,000 or the end of the line.
- **Tab** cycles through living relatives in the displayed generation. **A / B** visits either parent, including parents outside the family. Numbers identify individuals within this family record.
- The first years are an annual simulation of the two adults from the crossing. The founders arrive at age two. Food reserves, unhealed injuries, focus practice, the local supply of game, cover and climate affect their prospects. The view shows the first surviving litter growing up. The founder can die before breeding.
- At larger time scales each step represents a breeding cohort. The existing migration pack, two-parent recruitment, habitat response, mutation and procedural anatomy supply the generation model. A few representative foraging encounters replace continuous physical combat. Selection rewards successful foraging. Each inherited aptitude comes from one of the two parents with variation related to that parent's practice. Skills start fresh. The graph shows the share of family members specializing in each skill. Each animal contributes its most practiced skill, with inherited aptitude breaking ties. Wide intervals combine all relatives in the interval. A relative may have only one related parent.
- A separate `Saved/SaveGames/Pack_<seed>_<world>_<variant>.den` file for each world stores versioned founder inputs (now the founders' whole souls, format 2) and a timeline cursor. Opening the file reconstructs the family. It does not store the terrain, every encounter or the whole solar system. Automated movies use a fresh family without accessing the player's slot.

Record a fresh timeline with `python Tools/capture.py --world 3 --watch bloodline --souls 1 --size 1280x720 --seconds 36`. The founding hunt uses the existing stalk camera. `PackHistory.h` holds family rules and units. `PackHistory.cpp` owns the life history, playback and save format.

#### A contested carry

When a small animal is exposed, a hunter with enough jaw strength, wind and leg function can attempt a grip. A nearby guard who is already kicking the other hunter, recovering, withdrawing or too hurt to stand firm leaves an opening. The attack takes 0.30 local seconds. Range, visibility, facing and ownership are checked at contact. A successful grab occupies both animals. The carrier heads for home and its packmate can follow or turn on a pursuer. Carrying grants no food or gene points.

A parent who detects the carrier weighs pursuit against personal danger. Leg function, pain, fatigue and the parent’s temperament affect the chase. A landed defensive blow, a ward, collapse, a struggling calf, exhaustion or a blocked route can end the hold. At the den the wolf sets the calf down. A four-second respite prevents an immediate second grab. Bites still follow ordinary recovery rules. Press **J** to see the pickup and release, **Space** to pause and **W** to intervene.

A significant wound can stagger either side. This cancels a pending action and briefly stops movement while preserving awareness. The delay scales with injury. A short period of steady footing prevents repeated small strikes from keeping a conscious animal locked in place. Severe shock can still stun or incapacitate it.

The Unreal Surface checks include escape during preparation, a defensive interruption, a stunned movement lock, consciousness recovery, uninjured heart after a fatal bleed, bounded history and matching rewind. The setup tests use flat local terrain and deliberately close opponents. The crossing survey uses the actual streaming plot and the herd's stored souls; the 20 replays after it are identical, because souls no longer change between viewings. Before the shared food web, a matched close encounter with a committed guard carried the calf 2.67 m with a fit parent and 7.41 m with both of the parent’s forelegs disabled. The fit parent pursued. The injured one could not.

In the earlier 32-second editor recordings, the first grab began around 11 seconds. Distances below are cumulative travel by a loaded carrier, excluding the reach of the pickup. Current sets can produce different outcomes as wolves can choose other prey.

| Haven | Editor Development | Windows Development | End of observation in both builds |
| --- | --- | --- | --- |
| Set 8 | 1 carry, 0.70 m | 2 carries, 2.61 m | Mother pursued. Calf alive, mother dead. |
| Set 20 | 2 carries, 4.92 m | 2 carries, 4.66 m | No pursuit. Mother alive, calf dead. |

The earlier fight and pursuit results below are historical.

| Before carrying was added, Haven | Editor Development | Windows Development |
| --- | --- | --- |
| Set 8 | Five bites, three kicks, three misses. Calf died. | Five bites, three kicks, three misses. Calf died. |
| Set 9 | Two bites, two kicks, one miss. Calf survived with 77% blood. | No bites, one kick, one miss. Calf survived. |

Rewind matched inside each build. The above numbers are observations from one crossing. Timing and limb selection can diverge across builds. The journal is limited to this local experiment and does not persist in the regional patient ledger.

#### Earlier pursuit comparison

To revisit these temperament sets with the current rules, use `python Tools/capture.py --world 3 --watch firstday --souls 3 --size 1280x720 --seconds 20` and repeat with `--souls 5`. The normal observation takes 48 seconds. The capture compresses it into 20 seconds.

Side-by-side Windows capture (`../Tide/Wild-Horizons.mp4`) shows the two families at the same time. Watch the split around seven seconds. The pack pursues two different animals on the left and one animal from two angles on the right.

| Haven, Windows Development | Set 3 | Set 5 |
| --- | --- | --- |
| Calf | Sought cover twice | Bolted three times |
| Mother | Withdrew twice | Stood three times |
| Time with at least one wolf pursuing | 11.80 s | 33.40 s |
| Mother on alert | 23.25 s | 43.70 s |
| Outcome | Both survived | Both survived |

The comparison varies the whole set of temperaments. It cannot isolate a single axis. Matched rewind checks passed within both builds. The editor and packaged runs diverged. In the editor Surface test the mother in set 5 died. Do not assume cross-build equivalence. The next reproducibility check is to compare starting survey inputs and the first differing movement step across builds.

#### The smallest useful loop

**Sense → choose → commit → spend time and resources → observe the result → remember.** Each decision asks whether the current action can continue, whether something more urgent has happened and what the subject can actually do. Rest, digestion and watching a dependent should not require the same faculties as running. Only model details that change an outcome the player can observe.

1. **A body has limits.** Anatomy supplies capability, injury reduces it, and a need gives it purpose. Wanting to run does not guarantee mobility.
2. **Information has a source.** Distinguish what is visible now from a remembered hazard. Attention can be divided. A memory has an owner and a lifetime.
3. **Intent can survive interruption.** Looking for food, walking toward it, taking a bite and digesting are different things. Keep an activity while it is useful. Change course for danger, invalid targets or a better opportunity.
4. **Duration matters.** Charge effort and transfer real quantities as work happens. A half-finished meal delivers only what was consumed. A stopped action makes no further transfers.
5. **Actions have physical requirements.** Locomotion uses support or propulsion, feeding uses a mouth, and manipulation uses an available appendage. Let compatible activities overlap. A later action should pay for a new verb by adding a distinct constraint or consequence.
6. **Experience changes the individual.** Practice, wounds, sleep debt and recent alarms belong to the subject. Inheritance supplies the starting body. Related individuals can develop differently.
7. **Relationships change priorities.** The same danger can trigger flight in a calf and interception in its caregiver. The outcome must depend on whether the caregiver actually reaches the threat.
8. **Show the cause.** A player should be able to predict the effect of removing a resource or impairing a capability, rewind and try it. An intent caption explains a decision and never drives it.

| Reusable activity | What must be true | What changes as time passes |
| --- | --- | --- |
| Observe and focus | A sensory channel and a detectable cue | Confidence, recent alarm, target location |
| Travel | A reachable destination and usable propulsion | Position, exertion and skill. Walk, run and sprint trade speed for cost. Swimming, flying and burrowing require different media and anatomy. |
| Consume and provide | Reach, usable food or water, receiver capacity | Transfer between source and body, losses, satisfaction |
| Rest and recover | Enough safety to disengage | Fatigue falls, alertness changes and wounds can heal |
| Work and manipulate | Reach, suitable body part, material and time | Progress toward a changed world. A dig displaces soil. Construction consumes material. |
| Compete and protect | A perceived opponent and something at stake | Closing distance, deterrence, retreat, exhaustion or injury |
| Learn and remember | An observable event or practice | A bounded change in future choices or ability |

Jumping is a short commitment within travel. Fighting combines closing distance, attention, exertion and contact. Parenting is a relationship that changes many choices. This table describes design principles. The first playable example implements a subset.

#### What the watch actually models

**Perceive danger → choose a response → spend energy and time → reassess.** A wolf can see several elk and change targets. Size, nearby visible adults, mobility, distance and commitment affect its choice. A packmate within calling distance can share a contact. One hunter can cut across the projected escape path when both pursue the same target. The second wolf changes the odds only when it closes in. Each wolf has its own hunger, pursuit reserve and bite recovery. A kill has one finite food stock, and each wolf earns local gene points on the amount it actually consumes.

**The herd can interrupt a meal.** The local group includes the focal family and up to 22 other elk sampled from the selected migration. Other elk graze, move along the route, respond to neighbours and become possible prey. They draw from the same finite forage as the mother. Ridges, obstacles, tall vegetation, light, hearing and recent contacts affect detection. A detected wolf can interrupt grazing before it attacks. Alertness outlasts contact. The mother can counter one approach at a time. The other wolf can get through. A bite checks reach, facing, closing speed, hide and bone resistance. Injuries affect the limb on the contact side and can prevent further movement.

**Temperament changes a decision.** This uses a small adaptation of the Soul Sketcher approach. Stable route and member IDs seed boldness, order and care on bipolar scales. The mother weighs holding her ground against escape. The calf separately weighs running against hiding behind the mother. Wolf boldness affects how much pressure deters it. No inherited pack strategy, autonomous pack formation or persistent gene-point spending is simulated here.

**Scope.** The nursery is a replayable local snapshot with metre terrain samples and a fixed starting roster. The initial family and wolf pair have authored starting offsets. Regional migration uses its existing route and census. Grazing, wounds, deaths and practice during the watch stay local. Steering probes can get stuck and do not plan long paths. The 0.05 second steps use accelerated game rates. The planet’s sun affects sleep and sight. There is no starvation death, thirst, individual plant evolution or independent biological clock.

**Checks.** Genesis Surface compares twelve sets of temperaments, deterministic rewind, ward expiry, an incapacitated mother, a visible limping straggler, extreme hide resistance, cover loss, feeding and the conservation of meat and gene points. The artificial close-contact tests isolate the decision from the outcome on the actual crossing. These are examples, not population statistics.

### Anatomy field notes

On Haven press **Y** to follow a seasonal herd and **Enter** to focus on an elk. A gold marker identifies the subject. Inspecting the herd costs no permanent individual records. The first change marks the selected slot.

| Controls in the anatomy view | Result |
| --- | --- |
| Left / right | Follow another elk in this herd |
| Up / down | Select the heart, lungs, stomach or one of four legs |
| N | Cycle the family seed before the first mark on this route |
| W | Wound the selected organ or leg |
| D | Apply Ash bloat when the stomach is selected, otherwise Mist fever |
| A | Remove the lower part of the selected leg |
| B | Bless the elk, clearing current wounds and illnesses while retaining scars and limb loss |
| [ / ] | Rewind or advance three system days and pause, or one local year during family review |
| K | Start Homecoming on a marked animal, or fly again from the current date |
| Tab | Cycle the parent and its surviving offspring after the return |
| P / J | Toggle pause or reverse the clock |
| Enter / Esc | Return to tracking |

Try wounding one leg, applying Mist fever and stepping through recovery. The lung condition clears in nine days. A leg wound takes 24 days to settle and leaves a scar. Ash bloat clears in six days. These are fictional game conditions triggered by the player. Each vital organ limits available stamina. The legs convert that stamina into mobility, affecting gait and lag behind the herd. The seasonal route still carries the animal forward even at zero mobility.

Only changed animals store dated events. Rewinding hides future events. Changing a subject in the past replaces its later events. A record lasts 14 local years from its first event, after which the slot represents a healthy successor. The closed record remains available to rewind. Each route has room for 12 records of 32 events each, including closed records. This history lives in the current session's cached survey and is lost on survey regeneration or restart. The first event also fixes the adult’s water thrift. See `Source/Godgame/Vitality.h` for the anatomy and recovery rules.

#### Faces and environmental stress

Use `python Tools/capture.py --world 3 --watch portrait --souls 2 --seconds 12 --size 1280x720 --clean` for a tracking view of the mother from seconds 1 to 22 of First Day. The encounter runs normally. The camera follows her with a cutaway to a feeding herd member when available. The detailed activity view uses feeding, alarm, effort and rest to pose the face. Migrating herds use gait and injury. Cached distant walkers retain the painted eyes.

The Surface automation test emits `RangeStress` at 30, 60 and 90 local simulation seconds for identical starting food webs under local weather, drought and rain. Losses count energy depletion separately from predation. These animals have no direct thermal or drowning damage in this test.

`PlantStress` covers one isolated stand per species at 65% cover for 24 ten-year succession steps and 12 recovery steps. Each control uses its species’ preferred temperature and light with adequate moisture. Treatments independently set −12 °C, 44 °C, no rain or sustained root saturation. Flooding here represents saturated soil, without submergence or erosion. Zero lost_step means no local loss during exposure. Outside seeds cannot arrive. These are deterministic game scenarios, not real-world tolerances.

#### Ice age on Haven

Open the migration atlas with **Y**, then **F6**. **P** pauses, **J** reverses direction, **X** changes corridor, **C** follows the wolves when present, and **Home** restarts playback. **F6** or **Esc** leaves the experiment. This is a reversible projection of the active migration survey. It leaves the live calendar and family records alone.

The default experiment cools the world by 32 °C over 48 generations and holds it there through generation 3,000. Playback accelerates after cooling. The bar measures film time. Climate is the global change, range is annual temperature at the herd, and insulation shows mean coat traits for elk then wolves. Pale coats visualize insulation. The close views animate representative members of the current census.

Each corridor starts at its current location and nominal population. Herds compare reachable stops using forage, rainfall, water, tree shelter, thermal stress and travel costs. Wolves follow their herd and depend on its numbers. Coat frequencies change by selection and adjacent-class mutation using the shared thermal cost from the evolution model. Numbers are rounded estimates. Fewer than two breeders means local extinction. Routes do not exchange migrants. The climate offset affects terrain and biomes during playback. Rainfall and shelter are sampled at the start, with a fixed seasonal temperature swing. There is no glacier flow or global water redistribution.

Run Unreal automation test `Godgame.Genesis.IceAge` in the Genesis game map for paired unchanged and cooled surveys. `IceSurvey` logs totals, summed travel in km and expected exposure losses for the indicated generation only. Recruitment, predation, travel and carrying capacity also change counts. `IceRoute` logs initial and final cooled ranges with zero-based indices. Rules are in `Source/Godgame/Winter.h`. Capture with `python Tools/capture.py --world 3 --watch iceage --seconds 30 --size 1280x720`.

#### The World Remembers

On a populated migration survey press **Y**, then **F7**. **F7** also works during the ice age. Winter runs through generation 3,000 as before, then temperatures recover over another 12 generations. The local observation opens after the thaw. The selected corridor is retained if wolves survived there. Otherwise the survey chooses the corridor with the largest surviving pack, breaking ties by survey order. The observation follows up to 22 elk and six wolves from that census.

Wait for a drink, then press **R** to divert the stream. **P** pauses, **J** reverses playback, **C** changes distance, **Home** resets the field and **Esc** leaves. **L** reruns the same elapsed interval with calls and parent following toggled, including any diversion. Rewind before the diversion and press **R** to replace its date. At the end of the 44-second observation, reverse or reset to continue.

Gold diamonds mark unsuccessful visits and tracking wolves. Teal marks elk that drank from the new channel. Counts by call and parent describe the source of the first successful lead, not the number of messages. Short-lived prints form trails for the wolves. Sighting a bank updates personal memory, a failed visit invalidates older evidence and curiosity determines how long an animal investigates before searching. Calls come only from nearby animals that drank. A calf can observe a nearby parent. Social information is delayed at least one simulation tick.

The stream is a local fork added to the terrain sample for the experiment. It uses the river surface material and a single active channel. The diversion does not reroute the global watershed. Individuals are representative slots on this visit. The experiment does not change saves, breed new social traits, run combat or retain personal knowledge across visits.

Capture with `python Tools/capture.py --world 3 --watch memory --seconds 26 --size 1280x720`. The film diverts at nine simulated seconds. The `Godgame.Genesis.IceAge` automation check compares 12 matched local layouts with and without social information on the same corridor. `MemoryTrial` reports cumulative unsated animal-seconds in dry_s and the mean time from diversion to a first drink in wait_s, capped at observation end for the animals still searching. Tune the local rules in `Source/Godgame/RiverMemory.h`.

For the default day-zero Haven survey the film follows range 21. The paired trials vary initial location within the group and curiosity, keeping the regional climate, route and census fixed. In the 12 layouts, 223 of 264 elk reached the new bank and drank without social information. With sharing enabled, 263 drank, including 202 whose first lead was a call and 12 whose first lead was a parent. All 22 reached water in 1 of 12 solo runs and 11 of 12 social runs. Mean capped wait fell from 22.90 to 16.62 simulated seconds. These are deterministic results for a single refuge. The scene represents 44 seconds at ten decision steps per second, compressed into 26 seconds of footage.

**River performance.** On Windows 11, i7-13700KF and RX 7900 XTX, Unreal 5.8 Development Editor running offscreen in game mode, D3D11 Epic 1920×1080, VSync off and uncapped. The 780-frame `-HearthProfile` run uses the memory capture path without screenshot writing. Its accelerated camera timeline does not measure 26 seconds of real-time input. There are 22 elk and six wolves at 10 simulation steps per simulated second. On the initial build, 25 intervals exceeded 16.67 ms including a 324 ms hitch when the entire terrain was invalidated. Refreshing tiles near the banks brought the worst diversion interval down to 46.7 and 37.9 ms in two runs. Both runs had 17 intervals over budget, 13 in the opening 32 frames. Median intervals were 6.96 and 7.01 ms, p95 was 14.02 and 14.30 ms. Startup and preparation are separate. See `../Tide/Remember/Performance.csv`.

The IceAge test logs `MemoryOpen` for projection startup and `MemoryStep` for 440 forward and reverse steps per pass. Four-second checkpoints keep reverse replay bounded within this local observation. The field high-water estimate includes group, signs and checkpoint array capacity, excluding transient copies, allocator overhead, the regional census and graphics. Rewind and diversion replay use the same action rules. Individual separation, hearing and scent still scan nearby candidates by iterating the local group or its signs, so multiplying the number of animals in the same patch can cost more than linear time.

**Storage and retention check.** Run `Godgame.Genesis.IceAge` with `-HearthProfile` on the Genesis game map to include 20 open, divert, reverse, replay and leave cycles. The development test checks that weak handles to both session objects expire before collecting garbage. It logs `RetentionSample` after settling between visits, with explicit full collections at visits 0, 1, 10 and 20 only. The estimated global UObject count and process working set cover the entire editor. `RetentionOrbit` measures the CPU vertex and index array capacities in section zero of surface tiles as the player returns to the solar system. Reopening the planet must populate the meshes again. Profiling forces synchronization and collection, so use the separate frame benchmark for gameplay timing.

The capture script normally verifies the exported movie before removing the temporary source sequence it created. Use `--keep-frames` only when source frames are needed. The take manifest records the raw directory and frame count. Rendered exports and developer captures are separate from saved animal records.

#### Homecoming

On Haven use **Y**, **Enter**, then choose a family seed with **N** before pressing **W**, **K**. On a fresh survey, one tap selects seed 2, two taps select 3 and three select 4. These are alternative histories on the same terrain. The seed locks when a subject is marked. The camera follows the marked elk, leaves the herd, advances about four local years and returns at the closest matching rotation. The clock pauses for review. Gold numbers mark the selected animal. Teal numbers identify nearby family members. **Tab** follows each living calf, including adults who have dispersed. **[** and **]** return to the parent and step through local years. **Enter** closes the book.

Each marked elk has annual opportunities to breed. Mobility at the start of the season, health at birth and route dryness affect recruitment. Calves inherit a blend of both parents' water thrift and a small mutation, using the same rule as the lake pedigree. Drought and predation can cost a calf its first year. Each marked adult also faces seasonal risk. Injury adds predation risk, and poor water thrift increases drought exposure. Death ends future breeding. The camera seeks a living offspring if available. The card shows up to three dated entries from the route record, prioritizing losses. Dates are years since the first mark. The family ledger is rebuilt on an intervention. Its dated records let distant herds skip individual ticks and allow deterministic rewinds. Newborns occupy existing herd slots, grow near a parent and disperse into formation. The aggregate census remains a population estimate. Survival is sampled, with no individual combat replay during skipped years. Only marked subjects produce their own tracked branches. History lasts for the session and resets when the migration survey is regenerated.

Capture with `python Tools/capture.py --world 3 --watch homecoming --souls 2 --size 1280x720 --seconds 24`. Repeat with seeds 3 and 4. For actual frame intervals add `--profile` and use `--size 1920x1080`. Use `--phase 1` without a duration for the return portrait. The Surface automation test checks identity, scar recovery, offspring membership, inherited traits, selection and replay.

Homecoming renders the migrating grazers and hunters with body-relative markings. The existing inherited water-thrift trait influences pigment and markings alongside a stable variation from the route and animal identifiers. Recorded calves blend the two parents’ identifier variations with their own and lose much of their spotting as they mature. The diet estimate samples five sites over the preceding 18 local days along the migration route. It combines the minerals in local rock with the uptake of the local food plant, attenuated for hunters. This is a range-level proxy for meals. No individual feeding history or new genetic record is stored.

The walking skin uses the same rest coordinates on animated vertices and cached poses. The two extra UV sets store forward position, height, lateral position and the pattern. Cached poses receive their individual pigment and signed pattern from primitive data slots 0–3. Positive patterns use fur strokes, negative patterns use staggered scale highlights. These are surface effects. Rebuild the shared planet material with `Tools/PlanetMaterial.py` after changing the shader includes.

For a controlled lighting comparison append `--clean --lighting study` to the 24-second Homecoming capture. This repeats the journey in four six-second passes under noon sun, low sun, a thunderstorm and an aurora. The recorder directs the local sky and times the flashes for repeatability. For one continuous flight choose `--lighting noon`, `gold`, `storm` or `aurora`. Omit the lighting option to use the simulated sky. Frame profiles use the same camera and lighting options without writing screenshots.

For an offscreen example run `python Tools/capture.py --world 3 --watch anatomy --size 1280x720 --seconds 6`. In this capture the elk has a wounded left foreleg, a missing right foreleg and Mist fever. A blessing is applied two thirds of the way through.

### Offscreen recordings

Run from the project directory. Use a fresh output folder for each take.

```powershell
python Tools/capture.py --world 3 --watch migration --seconds 18
python Tools/capture.py --world 3 --watch year --seconds 15
python Tools/capture.py --world 3 --watch wolves --seconds 6
```

Use `--watch migration --phase 1` for a ground still, or choose `--watch biomes`, `--watch minerals` or `--watch population`. Use `--clean` to hide the HUD. To verify a build after changing the Genesis actor's reflected properties, rebuild the editor, cook the maps again and run Godgame.Genesis.Surface on the packaged player.

## Ecology and the first habitats

Choose **3** and wait for the transfer to Haven. Press **L** to visit wildlife, **K** for a caldera, **B** for a storm or **G** for the aurora. **Home** returns to orbit. For a crater, press **T**, wait for impacts, then **2** to enter the bombarded history and **I** to look across a basin. Press **T** again for the pair. Bookmarks depend on the current world. A dry, completely frozen or inactive world may lack suitable sites.

At low altitude, the survey shows the mineral associated with the local ground, its relative exposure, the available forage type and the animal suited to that habitat. The readout describes regional suitability. Actual plants, outcrops and hares are discrete placements. Salt, clay and river sediment in water are survey readings only. The catalogue in Source/Godgame/Habitats.h defines colors, food, tree density, hare varieties and placement rates.

**Study local materials**  Choose **3** for Haven. In planetary orbit or on the mineral layer, **Q** searches the sunlit terrain for a rich exposed vein and opens Field Notes at the outcrop. For plants, press **L** and then **Q**. Near the ground **Q** toggles the notebook, **Left / Right** cycle through materials present and **Enter** collects one sample from the nearest available source of that kind. Buttons also accept clicks. Sample twice to reveal two properties, the trades that value them and their potential products. Press **J** to rewind the collection and its discoveries together. Return to forward time to sample again. In the help screen **Q** still quits.

The 18 materials in `Source/Godgame/Matter.h` share studies across habitats. For example, a gilder and an artificer see different uses for gold sand, while copper also supports the artificer's wire. The notebook describes possibilities. There are no working professions, crafting or persistent research yet. Sample counts, discoveries and depletion belong to the current patch. Leaving it far enough to regenerate the plot resets them. Outcrops, loose stones, delta clay and standing timber have finite sample stocks without mesh removal. Plants share edible growth with grazers and can regrow. One plant sample removes a quarter of a full plant and transfers those nutrients into the collection.

For offscreen stills use `python Tools/capture.py --world 3 --watch prospect` or `--watch materials`. Both take two samples from real sources. The latter starts at the wildlife bookmark.

### Mining and material research

Choose **3** in the orrery for Haven. Once in planetary view, press **9** to fly past Luma to a belt rock, **8** for a moon where available, or **Down** for a planetary excavation. From high altitude Down seeks exposed ore first. You can also use **Q** from orbit and **M** while Field Notes is open.

During the guided flight **Space** pauses or resumes and **Enter** skips to the landing. Reduced motion skips the flight. At Belt 0001 leave the view centred and press **Space** to bore towards the star. Once through, press **S** to float back into the tunnel and look out at the light.

| 3D view | Result |
| --- | --- |
| **WASD**, **Q / E**, wheel | Fly relative to the camera, move down or up in view, or advance in steps. Hold **Shift** for speed. |
| Right drag | Turn the camera to aim the centre ring. |
| **Enter** or left click | Extract the first exposed cell under the ring within 38 m. |
| **Space** | Start or stop boring along the sight line. The camera follows the drill. |
| **J** | Reverse the last site action and return to the landing point. |
| **Home** | Reorient at the landing, replaying the final approach on asteroids. |
| **M** | Open the survey of this same volume for probes, sorting and fabrication. |
| **C / N** | Change body type or cycle through the current planet's moons or the belt rocks. |
| **Esc / Tab** | Return to the planet or open the orrery. |

**Survey controls**

| Control | Result |
| --- | --- |
| Arrows or click | Aim in the vertical slice. A click attempts a cut immediately. |
| **Enter** | Remove one exposed cell. Continue down the shaft, skipping open space. |
| **Z / X** | Move between the 11 slices of the same volume. |
| **A** | Send a mining probe or recall it. Movement, manual digging, undo or changing sites ends its order. |
| **Space** | Sort the pending batch into host, primary material, exotic concentrate and tailings. |
| **R / F** | Choose a trade, then make a batch. Both outputs compete for the same feedstock. |
| **C / N** | Cycle body type, then step through the selected planet's moons or the system's individual belt rocks. |
| **J** | Undo the last local change, including its mass transfers. Each site keeps up to 128 actions. |
| **Esc** or **M** | Leave the survey and resume 3D control. Remote gas collection returns to the planet. |

A section spans 49.5 by 16.5 by 27 metres. The world seed controls an exotic name, colour, two trade properties, recovery and local rock density. Site coordinates vary the ore seams and caves. The field catalogue supplies the main ore. Ground samples in the notebook are separate small amounts exposed above this bulk deposit. Gold marks richer primary material. Coloured specks mark traces. Connected chambers light up when breached. A probe picks an exposed cell in the selected slice, favouring ore and trace yield with a travel cost. Its route can pass through adjacent slices. Manual and automatic work use the same extraction code.

Only the active section expands to individual cells. Visited workings retain cuts and site-local stocks in memory until exit. Nearby openings within 56 metres of an existing site reuse it. The planet height mesh reflects openings from above, including breached caverns. The 3D view restores underground passages from the same cells when you reopen the site. Closing a changed mine restarts the local wildlife rewind buffer. The survey holds the normal game clock. A planetary time reversal does not undo mining.

The guided transfer uses the current orbital positions and holds system time. The planet and moon use streamed surface tiles surrounding a local 3D volume. Each moon has one excavation site. The entire small asteroid fits in one volume, so you can enter from any side and emerge into space. The 3D camera tests its path against the exposed triangles. There are no ship colliders or structural collapse yet. Distant belt markers and moon silhouettes keep their coarse shapes. Aurum's outer plasma and a hypothetical black hole's accretion disk use remote collection. The disk is a what-if exercise outside the orrery. These compartments have finite stocks and no interbody transport. Products are measured in kg. No crewed flight, walking in tunnels, working trade NPCs or persistent saves yet.

Run `python Tools/capture.py --world 3 --watch flight --seconds 21` for the guided transfer and bore. Use `rock`, `moonwalk`, `dig3d` or `tunnel` for stills. Travel and shaping rules live in `Source/Godgame/CelestialTerrain.h`. The surface test checks first contact, drilling to open space, stock, return visits, undo and host restoration.

Run `python Tools/capture.py --world 3 --watch mine --seconds 6` for the probe after a seven-cut bore, sorting and fabrication. Other views include `quarry`, `moonmine`, `belt`, `corona` and `disc`. The quarry view excavates a separate stepped pit at the prospect bookmark. Rules live in `Source/Godgame/Strata.h`. The Genesis surface test checks world and moon access, 64 belt seeds, cave breaches, matching manual and automated cuts, mass conservation, revisits and reversal.

**Watch the food web**  At **L**, press **Z** to cycle between local weather, drought and sustained rain. This changes the water reaching these plants. The clouds above still follow planetary weather. **P** pauses and **J** reverses or resumes time. The patch remembers 300 steps. Each sample uses one step alongside the ten simulation steps per second. Born, grazed and caught are cumulative events. Forage measures how full the edible plants are.

Soil feeds grain and fruit, hares graze and flee, and foxes hunt. Well-fed animals can reproduce. Dead plant matter, animal losses and metabolic waste return nutrients to the soil through decay. Rain, local storms and sunlight affect plant water. One nutrient unit equals the edible growth of one full plant. Rules and population caps live in Source/Godgame/Ecology.h. The local simulation runs at 10 steps per second within 34 m of its centre, up to 30 m above ground. Moving more than 16 m from that centre starts a new patch from habitat placements. Distant hare and fox populations do not persist.

Hot provinces select individual peaks. The default cone spans up to 12.8 km across the base and about 1.38 km across its rim. **K** looks across the slope and the survey reads the targeted summit. The glow is concentrated inside the bowl and along fractures. Activity falls with geological age. The vents are procedural features, without plate motion or simulated lava flow. Moist outer slopes can have cinderfruit and ash hares. Fresh impact scars have exposed nickel iron. As scars weather, a moist site can become a crater grove. A lake held above sea level in a scar gets its own classification. Clouds are suppressed in the geological inspection view to keep basins readable.

The Genesis actor's Geology settings include volcano height in metres, nominal spacing and cone radius in kilometres, and rim radius as a fraction of cone radius. Detail controls bloom and the local shadow span in metres. The shadow map projects nearby life geometry toward the sun, refreshing when the light or camera moves far enough. Distant trees keep softer ground contact. Cloud shade is a drifting noise field driven by the same clock as the clouds. Lightning follows branching paths with seeded repeat strokes. A strike lights the scene through the sky material and does not generate an independent shadow map.

Capture from this directory with `python Tools/capture.py --world 3 --watch wildlife`. For a 14-second drought and recovery trial use `python Tools/capture.py --world 3 --watch ecology --seconds 14`. This cycles the same local weather control at 2 and 7 seconds. Substitute `volcano` or `crater` for the other field views. The crater capture runs the bombarded branch to the final epoch. The capture reports failure if no matching location exists.

## Watersheds and night light

Choose **3** for Haven. After the transfer, open Twin Worlds with **T** and press **F** for a fixed view over a river system on the natural planet. Space pauses or resumes, Left and Right step ten million years, and Home replays. A backward step can take a moment while the survey rebuilds from the seed. Press F again to see both planets, or **1** or **2** to fly over either history. Use `python Tools/capture.py --world 3 --watershed --seconds 10` for the regional film and paired Survey.csv.

The watershed shows channel flow in blue, inland water in turquoise and fertile deposits in green. Relief and widths are exaggerated. The overlay counts samples in view. Survey.csv counts samples across the planet, including the other branch. Each count describes cells, so a winding river contributes many. The maximum incision is accumulated cutting at one site, including material that may later be replaced.

Outside the lab, **G** visits the aurora and **B** visits the storm. The seed sets a palette and the stellar wind cycle shifts the colors. Cloud detail, bolt tint, dusk, and ground mottling vary with the world or event. A moving wash lights exposed crowns and open ground. Trunks stay dark and distant trees fade into the air. Surface lighting is stylized. Contact shading is built into the terrain tiles and the sky material approximates colored light without tracing shadows from each flash.

## Day Two · Skies

Launch the packaged game and press **3** for Haven. Once the camera reaches planetary orbit, **B** moves to a vantage near the storm front and **G** looks toward the darker magnetic pole. These are camera bookmarks recalculated from the current weather and terrain. They stop guided flight and leave the clock alone. Use right drag to look up, **P** to freeze or resume the sky, **J** to reverse time, the brackets to change season, and **Home** to return to orbit. A starved or frozen atmosphere can leave the storm view clear. The HUD shows relative air retention, magnetic field, storm and auroral strength for the planet. These are unitless estimates, not local probabilities.

The Sky group on the Genesis actor controls wind strength and period, the magnetic tilt and oval bounds, the temperature range for convection, front location, radius and speed, rotation playback, lightning rate and thunder volume. After changing the defaults, restart Play. Existing orbit recipes supply the remaining inputs.

| Input | Effect in the simulation | What to compare |
|---|---|---|
| Stellar flux, ocean datum, ice and vapor | Available moisture and heating constrain convection | Compare Haven with dry Vesta or frozen Nacre |
| Radius, heat blanket and exposure to stellar flux | Estimated air column changes haze and the strength of weather | Compare the sky on Haven and Morrow |
| Spin, interior activity and molten fraction | A proxy for dynamo strength changes the magnetic signal | Advance geological age and revisit the same orbit |
| Stellar wind, distance and magnetic latitude | Charged particle activity changes the oval's extent and brightness | Compare the night sky through a wind cycle |
| Date and season | A drifting front moves in body coordinates. The same clock drives clouds, flashes and curtains | Pause a flash, resume, then reverse the clock |

The current model uses a single broad convergence zone on each world. Warm, wet air and a daytime lift estimate feed it. This is a visual weather approximation. Rain shafts do not yet refill rivers, lightning does not damage terrain, and cloud shading does not simulate fluid transport. The oval is shown on the night hemisphere with folded light curtains near the surface. Thunder uses a delayed synthesized sound during forward local playback. Silent captures do not record it.

For repeatable shots use `python Tools/capture.py --world 3 --watch storm --seconds 7 --clean` or replace `storm` with `aurora`. The camera stays put while the planet advances at its normal local rate. Add `--day`, `--age` or `--power` to compare climates. For orbit, omit `--watch`. The Godgame.Genesis.Surface automation check covers sky validation, wind removal, dry worlds, clock reversal and both viewpoints on every planet.

## Genesis

Choose a planet from the Aurum system. In planetary orbit, press Space for the guided descent. Space pauses and resumes the route, and after landing Space reverses it. For free exploration use the wheel or R / E to change altitude, WASD to move along the sphere and right drag to change the view. Home restores the starting view. N regenerates the planet with the next seed. H opens controls. V travels to the separate Hearthmere sandbox. G returns from the village to the default planet.

In the editor open Godgame.uproject and press Play on /Game/Hearth/Genesis. Geometry appears at runtime. The Genesis actor exposes seed, radius, sea level, relief, continent frequency, vegetation density, tile detail and flight controls. The default is an Earth-sized sphere with radius 6,371 km. Render scale varies with height. World distances and the altitude readout are measured in metres before conversion to render coordinates.

The generator in Source/Godgame/PlanetMesh.cpp evaluates one function on 3D unit directions. Six cube faces share their edges. The quadtree refines cells close to the viewer. Integer face, level and tile coordinates key cached geometry. Meshes use a nearby double-precision origin and reuse components. The same field determines land, water, ground clearance and woodland placement. Trees and low plants appear at local detail levels. The air, sea shading, cloud colors and stars are visual approximations. Tools/Cosmos.hlsl is the source for the custom material node in M_Cosmos. Tools/PlanetMaterial.py updates it in Unreal.

This is a flight and terrain milestone. The camera samples terrain height, without walkable collision or sleeping simulation entities. The vegetation is visual geometry. There can be visible transitions when detail tiles change. Sky and ocean are shaded surfaces. Weather follows the planetary clock. The city is a separate map. Changing maps resets the visit.

**Review.** Run `python Tools/capture.py --planet --seconds 18 --size 1600x900` to record the whole flight. Add `--clean` to hide all UI. For one surface portrait use `python Tools/capture.py --planet --phase 1 --clean`. Phase runs from 0 (orbit) to 1 (forest floor). Add `--seed 48218` to compare another planet. Tools/Verify.ps1 checks both scenes using the Unreal Editor game target without a renderer. It does not measure frame rate.

## Aurum system

The game opens above a moving solar system. Hover near a world and scroll in, or press a number to fly directly. Haven is 3. The single camera moves from the system to a planet, then down to 2.8 metres of clearance above land, ice or water. The star and planet sizes and moon separations are exaggerated in the wide view. The selected globe uses the first terrain grid's samples on approach. The renderer changes to body-fixed terrain coordinates at about 4.35 planetary radii above the surface.

| Control | Effect |
|---|---|
| 1–6 or click a planet | Track it, approach and descend |
| Wheel or hold R / E | Zoom toward or away from the target, including across the planetary handoff |
| Space | Start, pause or resume guided travel. Press again after landing to return |
| Right drag in wide view | Change the orbital viewing angle |
| P / J | Pause the celestial clock or reverse its direction |
| Left / right square bracket | Step a quarter of the selected planet's year, then pause |
| Comma / period | Change the selected body's axial tilt by five degrees, from 0 to 90 |
| C in the wide view | Toggle the comparison strip, where gold indicates internal activity and cyan indicates moisture |
| Left / right in overview | Change geological age by 250 million years |
| Up / down in overview | Change the star's luminosity by 15 percentage points |
| Home in overview | Reset age, star power, day, view, time direction and tilts |
| Tab or M | Switch between planetary flight and the system. Exiting the map restores the original Genesis planet |

Aurum has six worlds, seven moons and 1,250 seeded belt rocks. Select an orbit on the Genesis actor to edit eccentricity, initial mean anomaly, inclination, axial tilt, rotation period and moons. The Orbits group controls star mass in solar units, belt extent, count, seasonal amplitude and time scale. The main clock runs at five Earth days per second in the wide view. Guided transfer and descent hold the orbital date fixed. Free planetary exploration runs at one local rotation per three real minutes. The comparison strip holds the date and uses illustrative lighting and spin to compare planets. Day changes and geological ageing are independent. Entering the system discards the separate Twin Worlds experiment. N in flight generates a new seed and resets the system on next entry.

OrbitMotion.cpp solves elliptical two-body motion from absolute time. Planet years scale with orbital size and star mass. Moons follow authored periods around their hosts and appear at their physical angular sizes in the local sky. Asteroids share a dynamic mesh and follow separate paths. Mutual perturbations, impact detection, eclipses and moon landings are outside this model. The sun is a projected luminous disc in the wide view.

Temperature uses distance-dependent stellar flux, retained interior heat and a greenhouse offset. The fixed spin axis changes the local sun's latitude through each year. The resulting hemispheric heating difference changes local temperature, frost, moisture and vegetation suitability. Geological water transport advances separately in Twin Worlds. Its climate uses the selected planet and date. A visible rain shaft does not instantly change a catchment. Surface tiles update periodically and when you change seasons. Crossing a season can visibly replace vegetation. The local sky and sunlight move continuously. The HUD names the northern season, including when the camera is in the south.

Use the existing native offscreen capture tool from this directory.

- `python Tools/capture.py --tour 3 --seconds 20` records a full system-to-ground flight. Replace 3 with any planet number.
- `python Tools/capture.py --system --seconds 12` follows the orbits. Add `--day 90` for a particular starting date.
- `python Tools/capture.py --world 4 --day 34` captures a planetary portrait. Add `--phase 1` for the surface.
- `python Tools/capture.py --survey --age 1400 --power 0.7` captures the comparison strip.

The Genesis.Surface automation test checks orbital closure, tilt and heating, lunar motion, belt reversal, camera alignment, all six landings and returns. Genesis.Costs measures CPU calls without GPU timing.

## Twin worlds

Press **T** from Genesis. Space pauses or resumes, Left and Right rotate both planets, and Home replays the experiment. Press **1** or **2** to explore that planet at the current epoch using the normal flight controls. T returns to the paused pair. Press T or Esc in the comparison to return to the original seed. Change seeds with N from flight. Each new seed has its own impact schedule.

Run `python Tools/capture.py --epochs --seconds 18` for the paired timelapse, or `python Tools/capture.py --epochs --phase 1` for the final portrait. The Geology group on the Genesis actor sets the survey resolution, uplift and erosion rates, impact count and sizes, weathering and timing. Set these before play. The default follows 100 steps of 10 million game years each. The camera makes one full turn for comparison.

The survey tracks 55,298 locations across one stitched sphere. Both copies share terrain, slow uplift and settling, downhill sediment transfer and a common water cycle. Prevailing winds carry moisture inland from oceans and lakes. Lifting air rains on exposed slopes and ridges shelter their lee. Runoff converges into rivers, removes rock and deposits silt at the coast. Fertile deposits fade when supply stops. The right planet alone receives 64 seeded impacts. Each excavates a bowl and deposits the displaced material near its rim. The short gold circles locate visible impacts. Rust tones fade as exposed rock weathers. Both planets retain their initial water volume. Above sea level, inland basins store water and spill at their low rim. Losses and outflow return to the common budget. The remaining volume sets sea level, treating depressions below that datum as ocean. Fine terrain in flight interpolates changes from the survey. Percentages use the survey's area weights, so they can differ from a count of rendered pixels.

These are game rules. The model omits tectonic plates, atmospheric escape, heat transport, individual water particles and biological succession. Highland area includes land over 1,800 metres above the current sea. All percentages use total planet area. The capture tool exports paired readings to `Survey.csv`. The moist lowland estimate counts land below 1,200 m with a moisture index above 0.52 and a frost index below 0.71. It is a possible habitat filter. The marked fraction counts sites whose remaining impact mark exceeds 0.2, including those underwater. The water and rock residuals use mean equivalent metres over the globe.

## Hearthmere

For development open Godgame.uproject, load /Game/Hearth/Hearthmere and choose Play. Select the Hearthmere - First Light actor to change gravity inputs, local time rates, mana costs, construction requirements, and teaching and walking speeds. The level contains a single island with ten fixed villager slots and eight stones. Keep the identity and health list lengths at ten. The island should stay at world origin.

### First minute in the village

- **1 Hand**. Let Nim work, carry stones to the rune circle yourself or recruit more builders by dropping people near stones. Put villagers by the completed guild. Ori teaches them to heal and they provide more mana.
- **2 Sling**. Pull away from the destination to aim. Hold Shift when releasing to stack a volley. Space launches it. A quick flick in Hand mode throws as well.
- **3 Mend**. Hold still to heal or pull away and release for a traveling burst.
- **4 Still / 5 Haste**. Place one clock field, or click in it with the same power to remove it. Try the mill.
- **6 Recall**. Hold to retrace the selected bodies' motion. They keep current possessions, health and knowledge. Committed stones stay in the building.
- **R** rewinds the whole simulation by up to 18 seconds. Releasing branches the timeline. **S** slows the world. **P** pauses. Drag under the time readout for daylight.
- Right drag to orbit, arrows to pan, wheel to zoom, Home to recenter. **F1** opens the guide. In the guide, N restarts the level and Q quits.

## Implementation

Source/Godgame contains the live game. Hearth.h defines state and tuning. Island.cpp assembles the level, Life.cpp runs 60 Hz rules, Hand.cpp handles interaction, Hud.cpp draws the HUD, and HearthChecks.cpp exercises the level in Unreal Automation.

Content/Seed/Grove.bin contains original geometry converted from our earlier experiment, with additional water geometry. Each section starts with a 16 byte space-padded ASCII key, three little-endian float32 pivot coordinates in Unreal cm, int32 material slot and int32 vertex count. The unindexed triangle list stores local float32 XYZ and sRGB RGBA bytes per vertex. Horizontal coordinates are -Z and X of the original, elevation is Y. Seed PNGs are our hand and seals. Content/Hearth contains the Unreal materials and level. The Tools scripts record asset creation and are not needed on launch. No Three.js code runs in the game.

This is a small gameplay experiment. Physics uses Chaos sphere sweeps against terrain and architecture with simplified landings and a shore boundary. Moving bodies do not collide with each other or all decorative foliage. Local Recall retraces motion only. Clock fields affect activity rather than isolated causal histories. The 18-second history copies small snapshots and is not designed for a planetary population. Names, starting duties, resource positions and the teaching rule are authored. Open-ended research, a procedural planet, permanent saves and large-scale simulation are future work.

## Offscreen review

From the project directory run `python Tools/capture.py` for a still, or `python Tools/capture.py --seconds 8 --showcase --orbit` for an MP4 plus a still. Use `--size 1920x1080 --hour 17.4 --clean` to inspect late afternoon light without the HUD. Clean mode also hides the current HUD-drawn spell overlays. Omit --showcase for ordinary village activity. Default output is a fresh timestamped folder under the adjacent Captures directory.

The tool uses the packaged Windows Development game. Pass --editor with the path to UnrealEditor-Cmd.exe to target the compiled project instead. Build the appropriate target after changes. This is a fresh standalone session, with no input sent to any interactive window. Unreal needs a GPU for -RenderOffscreen. -nullrhi is only useful for simulation checks. The script requires Python 3.11+ and, for silent H.264 video, FFmpeg on PATH or imageio-ffmpeg.

By default the tool compares exported stills with their sources, decodes the movie to check the frame count, writes `take.json`, then removes only that take's temporary PNG sequence. Failed exports retain their frames under `Saved/HearthTakes`. Use `--keep-frames` for lossless editing or individual frame inspection. The manifest includes the build hash, dimensions, frame count and take ID. Its `raw` field is the retained folder path or `null`. Existing WAV files are left in place. Use `--profile` to collect timings without generating PNGs.

Godgame.Media.Offscreen uses the live world's 60 Hz Step twice per captured frame. The pause indicator reflects automation owning the simulation clock while it waits for image writes. Use the footage for visual review, never to infer real-time performance. The eight-second showcase puts a slow field over Nim, queues two stones, releases them, casts a traveling heal, and switches the field to haste.

## License

[MIT](LICENSE): use it, change it, ship it, and keep the copyright notice. Unreal Engine itself is not included and stays under
Epic's own terms.
