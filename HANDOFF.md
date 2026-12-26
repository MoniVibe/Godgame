# Handoff to Codex: Godgame (Genesis)

## Haven ground contact and mouth holds, 2026-12-20

Local changes on top of `a17e7c86`. On seed 48217 use `--world 3 --watch wolfkin --wolf 278638876 228 --seconds 22` and check the bite around 6.3 s and rest after 16 s. The offscreen clip showed #228 pressing hare #29 to the ground, the hare rolling and kicking before death, then the wolf resting beside it. The head and shoulder reach still look long at full extension. Parent evacuation and corpse transport have simulation checks only.

The opening site uses seasonal route distance instead of the rearmost elk. Stopped bodies retain the impact time in the stationary leg's `DepartS`. During live pressure, `Meal` refers to a living target with matching ID. The same ID on a dead target identifies the body being handled. Only successful consumption sets `Fed`. The GRAE layout is unchanged. Existing saves that already resolved death remain resolved.

`FirstDay.cpp` uses symmetric grips for captures, dependent rescue and carcass retrieval. The carrier owns the movement, the other body retains its own living or dead state. A dropped body settles back to its original slot. A detailed visit can inherit a trail bite. Closing a detailed visit settles positions and outcomes and ends any ongoing grip. Later travel remains coarse. `StrideWork.h` estimates carried mass and movement work using the existing food reserve. No ragdoll solver runs.

Checks in `Saved/Automation` include `codex-continuity-contact1.log` through `contact7` (contact4 stopped at a compiler error). The first full run `codex-continuity-jaws.log` stopped because the elk family lookup also indexed a wolf pup. The corrected rerun is `codex-continuity-jaws2.log`. Check individual results before relying on the process exit code. The earlier contact runs exposed a hide bypass, missed grip handoff coverage and tests that assumed a surviving calf or compared distances to reacting elk. The revised checks compare each wolf's location directly, test early re-entry independently and preserve deaths through reload.

All 26 Genesis tests passed in `codex-continuity-jaws2.log`. The process monitor detected no concurrent build or other editor during the rerun. The rest transition measured 0.000010 m of drift for each body. With a fit parent the carrier travelled 2.45 m, with an injured parent 8.34 m. The ten-year range run measured 208.50 ms. The detailed day took 373.64 ms, up from 299.99 ms in the earlier run with a different outcome. Three of five thousand-year runs with wolves still lost all foxes. See README for the controls.

Next, profile the detailed movement and perception loops under identical encounter conditions, inspect a naturally occurring carry in motion, measure foot contact on uneven ground and compare render cost with the four paw probes. The headless timing checks exclude rendering.

## Haven feeding and gait, 2026-12-20

From 1087d33. Use a fresh Haven at seed 48217. After four years, **G 32.240 Enter** finds a migrant in range 04. The watched and unwatched histories agree through the death at step 195 and following #1055. For an opening chase and rest, use `--world 3 --watch wolfkin --wolf 278638876 228 --seconds 22`. For a later crossing, use `--wolf 94546791 244 --wolf-seconds 61.6 --seconds 9`. **E** shows the local fox and hare records.

`Trail.cpp` extends the same saved positions after the site alarm. A hungry hunter can follow recent grazing marks. Families can return home, and moving prey can trigger a stationary hunter. A new leg can be interrupted once. Site cover slows broader pursuers, and the pack leaves meat it cannot process in the handling window. Travel and reserves carry across interruptions. Production saves write GRAE. The map clock, direct jumps, day steps and reloading must agree. The patch-scale search remains coarse between events. Detailed encounters still use the local simulation and settle back to the range.

`FoxCohort` tracks birth identities across annual migration. See the paired table in README. The earlier century had 687 births and 27 survivors. The new century had 717 births and 17 survivors. The additional food did not remove predation. Of 716 births with adequate follow-up, 579 reached maturity. Only two kits starved. Among 44 settlement deaths in the first independent interval, 43 had no meat that interval. Two of five draws retain foxes at year 1,000 with wolves and five of five do without them. No repopulation, reserved refuge or minimum density. Do not assume survival on a new geography. A trial increasing reproduction from adult surplus led to 874 births but 395 starvation deaths and one occupied range. It was rejected.

`Gait` checks the procedural rigs, signed distance cycles, planted feet, ground contact and recovery. Wolf and elk meshes use cached walking, running, standing and folded poses. Hares and foxes have simpler paired and alternating motion. No downloaded assets. The pose timing check and headless cost exclude rendering.

Local evidence under `Saved/Automation` includes `codex-continuity-before.log` and trials a through k. The selected run corresponds to i. `codex-continuity-verified.log` ran the 26 Genesis tests. FaunaSouls failed because its manually seeded comparison roster lacked the orbital interval for GRA4. The fixture now uses the production settlement path. All six in `codex-continuity-compat.log` and the separate Hearthmere FirstLight test passed. After the final small gait and zero-distance return changes, all ten affected tests passed in `codex-continuity-release.log`, including the original paired centuries. The ten millennium runs precede those last presentation and counter changes. They include 100 century samples and 50 century control arms. Other CPU activity overlapped the run. The decade cost rose to 213.62 ms from 144.18 ms. The detailed 960 steps took 299.99 ms versus 299.25 ms.

Next, profile the repeated approach and sign scans under a quiet load. Investigate the first independent meal and the concentration of surviving lines in very few ranges. Track age-specific exposure and food access before changing fertility again.

## Haven passing encounters, 2026-12-20

From 9284894 with the pursuit and ground scent contributions d261c37 and 7143a18. On a fresh Haven at seed 48217, advance four years, then **G 11.260 Enter** to find a migrant and its family. In herd view press **R** for detailed movement. Continue after 48 seconds with **N** or **Space**. Merely observing a wolf preserves the unwatched outcome. The detailed encounter changes history.

`Trail.cpp` solves the first alarm crossing along pairs of feeding paths during the hour after the opening hunt. It shares strike, handling and consumption logic with the opener. Rebuilding pending events uses the saved paths. The trigger only offers a perception check. Each participant gets one reactive burst before the final site check. No recursive search on a replaced path. The remainder of the month still travels with the range. Travelling encounters use patch cover and mean pace. The detailed encounter checks the next three cells, segment clearance and up to seven headings. It cannot solve a maze.

`RangeLife.cpp` writes GRAD. Previous GRA4 through GRAC readers remain. A location has a local expiry and cannot restore a target lock. Switching ranges clears local coordinates. Leaving the detailed encounter resumes at its exit time and location. `BloodField.cpp` samples movement into a local ground grid. Marks can be lost to rain, distance, local crowding, the 768-mark limit or ending the encounter. Only unexpired perceptions return to the range. Test the live paths with Biosphere, Pursuit, Scent, WolfLens and FaunaCost.

The short-escape trial in `codex-eco-c.log` lost the original fox population by year 30. Scoring the risk of an armed rival and breaking off races with no closing speed left 27 foxes at year 100. At year 1,000 only the original draw retained foxes with wolves, down from three draws previously. All five wolf-free controls retained them. No population floors or scripted rescue. The first cost census misclassified later kills. The corrected check reconciles recorded opening and passing strikes with every kill before settlement. In the original century wolves killed 245 foxes, including 202 on passing encounters. Fox births fell from 1,727 to 687. Next measure breeding adults, survival per animal-year, effort, food and lost opportunities by age. Separate competition from direct predation before tuning. Profile the hunter-by-resident path scan before increasing encounter frequency.

The first Surface run failed. The test repeated one 48-second founder snapshot 20 times. Following consecutive days instead exposed a pursuit that could stall just above walking pace. Dropping route selection during stalking did not fix it. Treating a glance as proof the hunter was spotted broke the brush test. Both changes were reverted. The final version allows a spent hunter to recover after a failed burst and uses the same open-ground pursuit speed and wind calculation against small prey in both encounters. The plot pack fed on the first day. The live 48-second encounter carried 79 remembered locations across re-entry.

UE 5.8 Win64 Development Editor, final module 3d9ccd3d04d4. Low memory caused automatic compiler retries during the full rebuild. `Saved/Automation/codex-eco-verified.log` passed all 24 Genesis checks including FaunaCost. `codex-eco-hearthfinal.log` passed FirstLight. The cost run recorded 144.18 ms per ten years across 32 ranges and 299.25 ms for 960 detailed steps with 101 bodies. The monitor saw no other editor or cl/link process. Other CPU activity overlapped the detailed timing. A quieter run before the final pursuit adjustment took 143.22 and 301.32 ms. The previous savanna results were 109.12 and 261.72 ms. All 100 paired century checkpoints matched the previous run of these rules. The scent stress case read every step at 1.581 µs per animal-step for 64 animals with up to 768 tracks. Normal sampling is every eighth step.

Offscreen Development review at 1280×720 used module 0ea560374ef2 before consolidating the two identical pace expressions in FirstDay. Sampled the nine-second take of #222 starting at 117.3 seconds and the daylight family panel for #260 and daughter #509. A tree can block the camera at the start of the pursuit. Herd spacing is still tight and straight travel can cut across scenery. Human play and packaged frame cost remain open.

## Haven living savanna, 2026-12-20

Integrated from `5cefb0a` through `08a0d00`. On fresh Haven seed 48217, use **Y**, **L**, then **G 01.228 Enter** at the start for a wolf with a pursuit. Use **−** and **=** for seconds, minutes and hours. At year five try **G 14.370 Enter** for a migrant with a child. The older #233 example belongs to an earlier survey. The family check also follows a surviving descendant of #231 after his death.

`Migration.cpp` reconstructs the herd and its terrain and trunk sight lines. `Trail.cpp` carries the relative positions of wolves and small residents, resolves pursuit, feeding, travel and a second check for danger at the end of the site search. `RangeLife.cpp` writes GRAC and imports prior grazing formats. `FirstDay.cpp` handles short, detailed encounters. `AirVision.h` governs hunting flyers in the existing ecology plots. The wolf observer advances the same range history at all three rates. **R** explicitly simulates local outcomes and can change it. Travel still samples hunts by grazing interval, uses a mean pursuit pace and patch cover, and does not continuously solve collisions with individual obstacles. Animals can still pass close between checks. The travelling herd does not carry each elk's alert history.

The first fast-wolf trial left no delayed escapes. Revised small-body speeds restored them. The Surface regression expected a grazer to flee backwards immediately. It now checks that the animal pivots, then moves away while the bold peer watches. A still of #426 showed a grazer next to a wolf after both settled. Rechecking at the site produced 277 retreats. A matched test removes the new grazer flights by moving the threats away. The subsequent diet census missed carrion intake by grazers that died before winter. The test now verifies the intake itself (month 10) and reports the year-end count separately (zero). Some compile actions were automatically retried after low memory. The Development Editor build succeeded.

The release run in `Saved/Automation/codex-sav-sites.log` passed 22 Genesis tests including FaunaCost. `codex-sav-hearth.log` passed FirstLight. The run monitor detected no overlapping compiler or second editor. Headless costs rose from 81.54 to 109.12 ms per ten years across Haven and from 1.726 to 2.699 µs per subject-step in the detailed encounter. Placement took 16.45 ms for all 32 routes and 7,342 travellers. Different rosters limit attribution. These are simulation measurements, not frame rates.

The millennium controls changed materially when residents gained a second chance to flee. Before that change, the original draw first lost foxes at year 564 with wolves and 880 without. It now loses foxes at year 342 with wolves and retains 259 without them at year 1,000. Across five draws the current counts of surviving fox populations are three with wolves and five without. No rescue, replacement or protection was applied. Next, separate competition for food from direct predation and inspect long gaps between approaches. Profile sight and spacing before increasing sampling frequency.

Offscreen review covered the family panel for #370 and daughter #673 on range 22 and sampled frames of the #228 pursuit of hare #29. A tree can briefly hide the chase, herd warning counts fluctuate, and wolves travelling together can look tightly aligned. Human play and packaged performance remain open.

## Haven nutrition and introductions, 2026-12-20

Integrated from `2f565e4` through `6eceaa2`. On fresh seed 48217 at year four, use **G 32.233 Enter** and **E**. The two observatory captures show a migrant hare in range 04 at 1280×720 and a migrant fox in range 23 at 960×540. The fox is close to an elk in the smaller capture. Visual review covered stills only.

`Diet.h` governs digestion. `RangeLife.cpp` writes GRAB, reads GRA4 through GRAA and applies the pack’s pooled meat at ration time. `Trail.cpp` runs opportunistic feeding, inheritance and litter. Small animals can try the other food, while active hunting still follows the body plan. Litter represents a fraction of small remains and unused browse. The observatory reports reference meals.

Development build succeeded. Local `Saved/Automation/codex-diet-release.log` covers 19 Genesis checks and `codex-diet-light.log` covers FirstLight. The earlier `codex-diet-b.log` had zero qualifying paired gifts over one year. The check now searches up to five years, found two transfers and verified both debits. All 50 PackLab century summaries matched `codex-diet-c.log`. The release timing samples for FaunaCost preceded observed external CPU bursts during later checks. No compiler, linker or second editor overlapped the measurements.

See README for the 13 introduction runs in FaunaCost. Next, separate geography from founder variation by moving the same lineage between sites. Measure which food shortages and assimilation costs explain failure. Planetary transplantation, foreign biochemistry and new hunting anatomy remain open.

## Earlier Haven habitat and dispersal, 2026-12-20

Integrated from `4fa42cf` through `ba5cdb3`. Follow a wolf, press **E**, switch residents with **Tab** and browse with the arrows. Try seed 48217 in year four with **G 13.312 Enter**. Range totals show last settled sunlight, arrivals and departures. Home patch fit is the inherited multiplier applied to browse efficiency and site choice. It is not a survival probability.

The live crossing now grows residents from actual births and immigration. Elk can expand and wolf packs can establish additional dens. The detailed day admits all qualifying nearby animals. GRAA retains older imports. `TrailHabitat.h` holds the habitat law. The annual choice uses surveyed land gaps, local food per competitor and SoulSketcher. It debits travel reserves, assigns a fresh local number and preserves birth identity. The camera follows that identity. Local kin controls do not search other ranges. Small animals can move between ranges once. This is coarse annual travel and monthly use of home patches, with no border defence or continuous inter-range pathfinding.

Local experiment logs in Saved/Automation document failures. In `codex-hab-a.log`, foxes were gone by year 20 and a wolf range peaked at 50. The travel test also exposed zero-distance junctions. Settlement now costs energy even at a shared node. In `codex-hab-f.log`, foxes lasted two centuries but were gone at 300. The hearing rule let a still resident betray itself at herd speed. Using actual quarry velocity with sheltered margins in `codex-hab-g.log` left 178 foxes at year 300, alongside 265 wolves and 5,491 elk. All 50 century summaries matched the optimized release. No replenishment or survival floors.

Development build passed. `codex-hab-release.log` records 19 successful Genesis checks and `codex-hab-light.log` records FirstLight. No competing editor, compiler or linker appeared during the checks. Other CPU load varied. See README for timings. Offscreen 1280×720 showed hare #192 on range 02, born #152 on range 13. The 960×540 view showed fox #2 on a sheltered edge. No packaged player rebuild or manual playtest.

Next measure the cost of local searches as ranges grow, and investigate the persistent shift toward smaller, shorter-striding hares with matched habitat controls. Treat the observed survival on five draws as evidence for this geography only.

## Overnight Haven work, 2026-12-20

Integrated from `c6ccb00` through `a8f50d2` with GPT-6.3 Astra low workers. In Haven, follow a wolf and press **E** for the local observatory. Try seed 48217, year six, **G 21.512 Enter**. The wolf moved from range 21 to 07. The check continued to descendant #639 after his death. The observatory follows an individual in the original range while the wolf travels. Tab changes species and 1 / 2 visit living kin.

GRA9 adds inherited stride with a speed and upkeep tradeoff, learned alarm, caregiver and feeding memory. Small residents walk toward remembered sites and young can approach a caregiver. Rejected an instant scavenging payout. A hungry survivor must reach leftovers and finish feeding. One year produced 43 paid trips, 1,239 learned alarm increases and 1,056 changed strides at birth. Save checks cover the chase, strike, feeding and scavenging journey. The same history survives observation, stepping and jumping.

Development build passed. Local logs in Saved/Automation are codex-night-release.log (19 Genesis successes) and codex-night-light.log (FirstLight passed). All 50 matched century summaries agreed with codex-night-b.log after skipping empty scavenging windows. No measured speedup. Ten years across 32 ranges took 48.56 ms versus 42.02 previously. The detailed day rose to 108.76 ms from 90.94. No concurrent editor, compiler or linker observed, though other workloads were active. Offscreen stills checked at 960×540, 1280×720 and 1720×720. Moved the badge below the animal and checked the final small and standard views. No packaged build or human playtest.

Next investigate small-animal dispersal through existing range connections. Fixed local places prevent recolonisation. Foxes fell to 88 at year 100 and 63 at year 300 in the original draw. Keep the removal controls and avoid rescue spawns. The monthly crossing models short encounters and feeding sites in a moving corridor. Continuous terrain travel between intervals, seasonal territories and new body plans are open work. Profile the detailed day under quieter conditions.

## Earlier handoff

Written 2026-12-20 by the Claude session that directed this work from 2026-12-19. It hands custody of the project to Codex. This is the final revision: both builders that were still writing have stopped at a checkpoint, their work was checked and is on `main`, and all three lanes are released (section 11).

The code state described and checked here is merge commit `4bbe3c9`; the commit that carries this revision adds only this file and `AGENTS.md`. Where a number comes from a builder's report and was not rerun by the director, it says "reported". Treat anything dated as evidence to confirm, not as an instruction.

## 1. Read in this order

1. `AGENTS.md` in this repository: the owner's vision in his words, the sheet every individual carries, "Intent and attempt", the ten laws, build and working rules. It governs. This file never overrides it.
2. This file: where things stand, what to do next, how the work was checked.
3. `README.md`, only the sections you need. It is the running record of every system with its measured results: `## First folk` and its subsections (the villagers; the newest is `### Intent and attempt`, written as a handover), `## Folk up close` (the close view), `### Animal souls and hunts` under `## Persistent grazing ranges` (also written as a handover).

## 2. What the owner asked for, in his words

- "an mmorpg simulator where the players are god ... all made of individuals, all under the players' hand... no illusions or scripted behaviors, all should be nuanced per soul sketcher more or less."
- "a sort of aquarium/tamagotchi galaxy to vibe with, throwing asteroids filled with resources at them, blessing them during their times of need, open portals for demons to invade and test them"; "like black and white 2, but a more open world sandbox"; "a 3d version of worldbox"; "a de-abstracted spore".
- On looks: "primitive circles abstracting a baseline humanoid ... dont delve into what they look like, simply their logic."
- On focus: "focus on the individual itself, ambitions and desires maybe, stats and needs definitely, memory, family, dynasty and loyalties", and "emergent individuals, their bands, groups, businesses".
- On how things happen: "those things, like all things, should pretty much emerge per how an entity rolls its intent and how it rolls its attempts", by "a sort of dnd dice roll weighed by their stats for activities, and a sort of the same dnd dice roll but for their mental stuff too, learning and ideological decisions alike". On who reaches for trouble: "largely the souls, mainly the warlike, bold, chaotic, materialist and corrupt axes".
- 2026-12-20: "proceed with creative freedom, use a few subagents. mind the performance and no illusions or scripted behaviors." Then: "make a handoff for codex to take custody" and "let them reach a natural checkpoint, then handoff".

The owner is a solo developer who does not read code. He gives the vision; the director decides the numbers and engineering and reports in player words.

## 3. Where everything is

| Thing | Place |
|---|---|
| Repository | `C:\dev\Godgame\Godgame` (Unreal Engine 5.8, C++, one module `Source/Godgame`) |
| Remote | `origin` = `git@github.com:MoniVibe/Godgame.git` (private); `main` is pushed |
| Engine | `C:\Program Files\Epic Games\UE_5.8\Engine` |
| Beside the checkouts (must stay there) | `C:\dev\Godgame\FirstLight` (packaged player), `C:\dev\Godgame\Tide`, `C:\dev\Godgame\Radiation` (films, stills, measurements the README links with `../`) |
| SoulSketcher (the one soul system) | `C:\dev\SoulSketcher` (`data\axes.json`, `data\contracts\soul-policy-v1.json`, reference scorer `toys\soul-policy.js`) |
| The owner's own old concept notes | `C:\dev\Tri\_mainline\godgame-main\Docs\Concepts` (2025, read-only; mine for intent, ignore their engine details and numbers; `AGENTS.md` lists the ones that matter) |

Three checkouts, one field each. Never edit another lane's files; say what you need from it.

| Lane | Checkout | Files it owns |
|---|---|---|
| Villagers' simulation | `C:\dev\Godgame\Godgame` (main checkout) | `Folk*.h/.cpp` except `FolkNear*`, `FolkRolls.*`, `Soul.*`, the line builders in `FolkView.cpp`, data in `Content\Seed\Souls\folk-*.json`, lab folders in `Content\Seed\SoulsLab` |
| Close view | `C:\dev\Godgame\Godgame-view` (git worktree) | `FolkNear*`, `FolkNearHistory.cpp`, `FolkNearChecks.cpp`, the view hooks in `FolkView.cpp`, `Genesis.*`, `HearthCapture.cpp`, `Tools\capture.py`, README `## Folk up close` |
| Animals | `C:\dev\Godgame\Godgame-fauna` (git worktree) | `Fauna.*`, `RangeLife.*`, `FirstDay.*`, `Ecology.*`, `Vitality.*`, `Migration.*`, `PackHistory.*`, `Fauna*Checks.cpp`, `Content\Seed\Souls\fauna-souls.json`, README animal sections |

Each checkout has its own `Binaries`, `Intermediate` and `Saved`. Never copy those between checkouts. All three sit on `main`'s commit, each on its own lane branch. The view checkout's `Binaries` were last built from an older commit: rebuild before running anything there.

## 4. State at handoff

### 4.1 What is on `main`, each with a standing test

Villagers (about 10,000 on the planet Haven in 40 villages; one fixed record per person inside a 256-byte budget):

| System | What is real | Test |
|---|---|---|
| Lives | hunger, foraging, making, asking a neighbour for food, the neighbour's soul answering | `Godgame.Genesis.Folk`, `FolkLive`, `FolkLives` |
| Heredity | two copies of every gene, eleven traits, kinds as rows, houses | `FolkHeredity` |
| Body | a 26-part plan, capacities, wounds, three illnesses, age, every death names what failed | `FolkBody` |
| Ties | up to 8 ties a person (regard and earned esteem), heirs, belief in a god as a tie | `FolkTies` |
| Mind | needs as rows, mood, up to 8 memories, names | `FolkMind` (also holds the cost budgets and the one-worker-against-all-workers identity) |
| Self | a six-stat sheet and a calling | `FolkSelf` |
| Change | inborn and current soul both stored; souls drift only from memory rows and upbringing, each with a receipt; answered courtship; household beds; wood regrows | `FolkChange` |
| Intent and attempt (checkpoint) | one d20 check with four degrees for deeds, notice, judgement, trouble, persuasion and holding firm; watching a store, confronting, driving off and taking by force as options anyone may intend; how a wrong ends turns the soul; lodging decided on events | `FolkRolls` |
| Close view | click, follow, family and regard lines, circles of friends, stat and soul sheets, a village history panel, all villages in a table, day rates to x16384 where every day is a real `Advance` | `FolkNear` |

Animals: every range elk and wolf is an individual with a stored, inherited soul and a stored sex; the close-up day reads those records; no cast seats; a far-away hunt is an encounter between named animals in which the elk, its mother and the wolves each choose through their souls; caution costs food when grass is short; one temperament system; a tested door for villagers (`FRangeMap::Within`, `Threats`, `Take`). Test: `Godgame.Genesis.FaunaSouls`. Diagnostic, not in the standing set: `Godgame.Genesis.FaunaCost` (costs, the wolves-removed experiment, a century of elk and wolf counts).

Standing set in `Tools\Verify.ps1`: 16 tests on the Genesis map (`Surface`, `AnatomyActions`, `ActiveWeb`, `RangeContinuity`, `FaunaSouls`, `Folk`, `FolkLive`, `FolkLives`, `FolkHeredity`, `FolkBody`, `FolkTies`, `FolkMind`, `FolkSelf`, `FolkChange`, `FolkRolls`, `FolkNear`) and `Godgame.FirstLight` on Hearthmere.

### 4.2 The director's last full check (on `4bbe3c9`, clean window, no other build or test running)

- Rebuilt; 15 of 16 Genesis tests pass and FirstLight passes. Every close-view proof line reads 0 wrong.
- **The one failure is `FolkMind`'s one-worker cost budget: 6.02 ms against 6.0.** On every worker it is 0.72 ms against 1.5. This is a real, small overrun, not noise alone: the control without the dice reads about 5.5 ms (reported; the previous `main` read 5.46 in the director's clean run the same night), and the trouble options add about 0.5 ms. The budget was not weakened. Fixing it is the first job in section 7.
- The control `SoulsLab/NoRolls` reproduces the previous `main` exactly on the held-out lab (salts 3 to 6, five years): living 46,803, births 8,800, starved 199, exposure 205, injury 565, wear 767, sickness 261, lessons 59,317, heads 184,365, made 43,060, asks 65,609, gifts 47,573, refusals 5,904, takes 767, taken in 233, visits 156,474.
- Saved bytes are identical on one worker and on every worker (3,148,091).
- The animals' checkpoint was checked the same way one commit earlier (`fdc73bc`): all 16 tests of that build passed, including `FaunaCost`, and FirstLight passed.

### 4.3 The dice step: where it stopped

The README section `### Intent and attempt (2026-12-19)` is the handover: what the check is called, where each degree becomes an outcome, what each lab folder switches, what was tuned and on which salts, status by part, what is left. Status against the eight parts of its brief:

| Part | Status |
|---|---|
| 1. Lodging decided on events | done; history identical |
| 2. One check, one table (`folk-checks.json`) | done and proven (36 of 36 degree-share pairs within 5 standard deviations, opposed checks mirrored, one draw each) |
| 3. Attempts for existing deeds | done and proven |
| 4. Notice and judge before SoulSketcher chooses | done and proven; the stored "why" still re-checks 100% |
| 5. Trouble as options, and how a wrong ends | done and proven |
| 6. The mind rolls the same way | done and proven through the drift-row test |
| 7. Initiative | not started; it rides with ambitions |
| 8. Upbringing wording | done |

Held-out five-year results, run by the director (dice on, against the control):

| | Dice on | Control (`NoRolls`) |
|---|---|---|
| starved | 74 | 199 |
| injury deaths | 654 | 565 |
| wear, sickness, cold | 766, 180, 202 | 767, 261, 205 |
| births | 8,709 | 8,800 |
| lessons | 54,573 | 59,317 |
| asks, gifts, refusals | 65,652, 47,607, 5,770 | 65,609, 47,573, 5,904 |
| takings by stealth | 308 (plus 296 by force, reported) | 767 |
| visits | 97,226 | 156,474 |

Reported by the builder, not rerun: people who start a confrontation, per 1,000 decisions by soul third (low, middle, high): Bold 0.20, 0.31, 0.57; Chaotic 0.16, 0.31, 0.58. Of 3,359 wrongs in five years, 424 were paid back, 670 made good, 1,388 let go, 904 ended with someone driven off, 154 were still felt. Fights hurt 722 people and killed none in five years. A century: starvation 22.1 per 1,000 person-years against the yardstick's 24.8, so the hunger ceiling of section 6.1 remains.

### 4.4 The animals' follow-up: where it stopped

The README section `### Animal souls and hunts` says where the hunt, the choices and the law fields live and how to rerun each measurement. Against the five review points:

| Point | Status |
|---|---|
| 1. A price for caution | done and measured: when grass cannot feed the herd, the wary go unfed more often. Reported: without wolves the herd's mean bold rises from -134 to +470 in 100 years; starvation per 1,000 elk-steps is 24.1 for the cautious third, 14.7 middle, 12.7 bold |
| 2. Wolves choose to press or back off far away | done, through the same rows as the close-up day. Reported: wolves almost never back off (45 of 3,200 cautious, 0 of 6,035 bold), and no wolf dies of wounds |
| 3. Sex and antlers as a stored fact | done and proven: one byte, drawn at birth from the seeded stream; only females bear young; antlers follow from "adult bull" in far hunts, the day and the herd drawing. The record is 45 bytes; the range save format is 4 and format 3 is refused untouched |
| 4. Who is taken, per head | done. Reported: chosen per elk met: young 0.54, adult 0.085, old 0.155; wounded 0.72 against sound 0.16; lean 0.19 against fed 0.17. Once chosen the kill rate barely varies (0.47 to 0.58): the selection is in the choosing |
| 5. Honest costs | done: both timings are best of five |

**Wolves die out, in every version.** The director ran the same century count (`Godgame.Genesis.FaunaCost`) on three commits. Elk and wolves alive on all 32 ranges:

| Year | Before animal souls (`5f98328`) | First souls landing (`4963eab`) | Checkpoint (`fdc73bc`) |
|---|---|---|---|
| 0 | 6,958 and 384 | 6,958 and 384 | 6,958 and 384 |
| 10 | 7,893 and 54 | 6,048 and 83 | 5,199 and 65 |
| 20 | 1,630 and 9 | 1,423 and 10 | 2,413 and 9 |
| 30 | 1,749 and 12 | 1,347 and 0 | 1,294 and 0 |
| 40 and after | about 1,300 and 0 | about 1,300 and 0 | about 1,300 and 0 |

So the die-out is older than the souls work and was hidden because nothing had run animals for a century. Once the wolves are gone the elk settle near 1,300, a small herd living at the edge of starvation. This is the first job in the animals' lane (section 7).

Cost of a range year in the director's clean runs with the same instrument: 0.025 ms before souls, 0.042 ms after the first landing, 0.056 ms at the checkpoint. All 32 ranges together cost under 2 ms per simulated year. The first day (44 animals, 960 steps) read 50.6, 55.7 and 47.9 ms: no slower.

## 5. How to build, run and check

Build (always with the mutex; lanes never compile at once):

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' GodgameEditor Win64 Development '-Project=C:\dev\Godgame\Godgame\Godgame.uproject' -WaitMutex -MaxParallelActions=4
```

Standing check (from the checkout you built). It stops at the first failing test, so while the cost budget is over, run the tests by name as below to see the rest:

```powershell
& 'C:\dev\Godgame\Godgame\Tools\Verify.ps1'
```

Tests by name, headless, with a literal log path:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'C:\dev\Godgame\Godgame\Godgame.uproject' /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 '-abslog=C:\dev\Godgame\Godgame\Saved\Automation\run.log' '-ExecCmds=Automation RunTests Godgame.Genesis.FolkMind+Godgame.Genesis.FolkRolls' '-TestExit=Automation Test Queue Empty'
```

The villagers' lab rides on `Godgame.Genesis.FolkMind`. Add `-FolkLab -FolkLabSalts=3,4,5,6 -FolkLabYears=5`, and `-FolkData=SoulsLab/<folder>` for a what-if or a control. It prints `Folk mind lab heldout salt=N <data> f_lives living=... births=... starved=...` (one line per salt for the data under test and one for `NoMind`); sum the four salts. Other flags in the README: `-FolkLife=most-robbed+most-bereaved+most-regarded` (life stories into `Saved\Automation`), `-FolkChronicle=kindest+hardest` (on `FolkTies`), `-FolkRollsCost`, `-FolkChangeWhatIf`, `-FolkChangeCost`, `-FolkThreads`. Tuning uses salts 0 to 2; salts 3 to 6 are held out and must not be tuned against. `-FolkLabYears=100` on one salt is the century yardstick.

Films and stills are rendered offscreen by `Tools\capture.py`; see README `## Folk up close`.

Rules that are not optional (the owner's, also in `AGENTS.md`):

- **Headless only.** Never open a visible editor or game window, never send real mouse or key input, never capture the desktop. Tests use `-unattended -nullrhi`.
- **Literal absolute paths** in every command that writes, moves or deletes. No `~`, `%TEMP%`, `$env:`, relative paths or globs as write targets. A wrong expansion has wiped this PC twice.
- **Memory.** 32 GB PC. Before starting an Unreal process confirm at least 4 GB of RAM and of commit are free; wait if not.
- **Timings only count in a quiet window.** With another lane building or testing, cost checks fail on identical work (measured: one worker 8.96 ms and all workers 1.76 ms under load against 5.99 and 0.72 ms clean; the control arm slowed by the same factor). Even clean, the one-worker figure of identical code moved between 5.46 and 6.48 ms across one night. Sample the process list during a timed run, compare the control arm, and take the best of several runs before believing a cost number.
- Never stop a process you did not start. Never delete folders to make room.

### How each step was checked before it reached `main`

Keep this bar. A builder's summary is not proof.

1. Merge `main` into the lane's branch in the lane's checkout (snapshot first if the tree is dirty).
2. Rebuild.
3. Run the whole standing set on both maps.
4. For a rules change: run the held-out lab, and run the step's control folder (the new rules switched off) and confirm it reproduces the previous step's totals exactly. Every step ships such a control: `NoTies`, `NoMind`, `NoSelf`, `NoChange`, `NoRolls`.
5. Confirm the saved bytes are identical on one worker and on every worker, and identical with the view on and off.
6. For the view: every figure on screen equals an independent recomputation (the `Folk near ... wrong=0` lines), and look at the rendered stills and film frames yourself.
7. Read one village chronicle or one life story and ask whether a person would believe it. Starving beside food, a 13-year-old as the most regarded villager, a man robbed 51 times who never answered and wolves that never last were all found by looking, not by a green test.
8. When a result looks wrong, measure the versions before it with the same instrument before blaming the newest change.
9. Report dull or bad results as they are. Nothing is tuned to look lively.

## 6. What the evidence says

### 6.1 A century of villagers (the yardstick for every rules step)

One planet, default rules before the dice step, salt 3, 100 years (`Godgame.Genesis.FolkMind` with `-FolkLab -FolkLabSalts=3 -FolkLabYears=100`, on `5f98328`; log `C:\dev\Godgame\Godgame\Saved\Automation\century-salt3.log`). The test's own five-year starvation assertion fails at this length; that is expected for this diagnostic.

| | Value |
|---|---|
| People | about 10,000 at the start, 17,285 living at the end |
| Births, deaths | 64,713 and 57,428 |
| Starved | 40,276, which is 24.8 per 1,000 person-years (under 1 in the first five years) and 70% of all deaths |
| Other deaths | wear 9,955, injury 4,203, sickness 2,191, cold 803 |
| Mood | mean -10.6 (about +5 early) |
| Food requests | 4,265,038 asked, 1,764,604 given, 813,273 refused, 26,471 takings |
| Lessons | 190,314, about half the early rate per person-year |

Reading: villages neither die out nor grow. They fill their land in about a generation and then sit at the edge of famine for good. Nothing raises what the land feeds and nobody can settle new land. With the dice on, the builder reports 17,618 living and 22.1 starved per 1,000 person-years: the ceiling is unchanged.

### 6.2 Two failure modes by terrain (30 years, seen in the villages table)

- Woodland villages have beds and starve: village 04 lost 172 of 328 people in one year.
- Coast, steppe and highland villages have full granaries (the Coast village reached 58 food a head) and no wood: 45 to 85% of their people have no bed.

One side has wood and the other food, and villages never meet. Nobody designed that. It is the opening for trade and for leaving to settle.

### 6.3 Souls and feuds

- One person can turn far: before the dice step a man robbed 51 times by one neighbour went from +23 to +640 Vengeful and could do nothing about it.
- With the dice step a refused request becomes a feud. Life story `C:\dev\Godgame\Godgame\Saved\Automation\life-salt3-3830.txt`: Lorek Underbarrow turns Edilara Westwell away, catches her at his store, is robbed by force, fights her and wins, is faced by her kinsman and makes it good, and is still feuding with her house five years later, more Vengeful than he was born (+604 to +745).
- A village barely turns: the largest mean move in 25 years was 16 points before the dice step (reported). Whether trouble now moves a village is not measured.
- Animals: young resemble their parents (correlation 0.60 on bold, 0.70 across axes, 0.00 for shuffled pairs); removing the wolves gives boom and crash, 6,958 to about 12,660 to about 1,300.

### 6.4 Cost

About 0.72 ms a day for 10,000 villagers on all 23 workers (budget 1.5) and 6.02 ms on one worker (budget 6.0, over). All 32 animal ranges cost under 2 ms per simulated year. The close view's GPU time has never been measured.

## 7. What to do next, in order

**Wildlife families, 2026-12-20.** Codex has merge and push custody for Godgame. GRA8 saves small animals’ inherited build, markings, feeding sites and alarm timing. GRA4 through GRA7 still load. See README “Wildlife on a live crossing” for controls and evidence. On a fresh Haven enter **Y**, **L**, advance five years with **Space**, then use **G 13.374 Enter**. **Tab** shows living descendants. **F** steps to the next feeding ground and **P** resumes.

The previous `3f138cc` result left 36 of 128 foxes at year 100. The initial inherited-body experiment `codex-evo-a.log` lost every fox by year 30 despite passing five tests. Removing wolves alone also failed in four of five draws in `codex-evo-b.log`. Parents could target their own dependent young, local movement drew animals to the centre, fleeing hunters used a slower gait, and grazing was effectively unlimited on a crowded patch. The standing Biosphere check now includes inheritance, parent-paid transfers, delayed flight, save validation and century persistence. FaunaCost also counts deaths, compares five pairs with and without wolves, and extends the original geography to year 300.

The corrected contact rule uses both body sizes in trail and detailed hunts. In separate offscreen captures, #225 took hare #25, #229 missed the early bite on fox #1, and the canopy adjustment cleared the previously blocked view of #260 on range 04. The wolf view reports the quarry’s true build, response and parent when known. The first integrated test run `codex-evo-final.log` failed WolfLens because a migrating sire did not also have a duplicate number on an earlier range. `codex-evo-lens.log` passed after separating the live duplicate lookup from the migrant lookup. No animal was inserted to satisfy either check.

The final runs in `Saved/Automation/codex-evo-release.log` and `codex-evo-release-light.log` passed all 19 Genesis tests and FirstLight. The two integrated runs agreed on all 50 century histories. No concurrent compile, link, second game or heavy external engine load was sampled during timings. Ten years across 32 ranges took 42.02 and 43.00 ms. The detailed 960-step day took 90.94 and 90.68 ms. The original draw reached 100 foxes after a century and 72 in year 300. See README for the paired results.

Next, investigate local extinctions and competition for space. Currently only other residents of the same kind can fill a vacant small-animal slot, and home sites are relative to the herd. Compare connected ranges with the existing removal controls before adding inter-range dispersal. Preserve stable parent identity across moves. The monthly trail still approximates a short sprint. Detailed **R** encounters can change history and use terrain and injuries. The packaged player has not been rebuilt.

**Codex checkpoint, 2026-12-20.** The numbered briefs below record the starting state at `98c0a1e`. Villager performance and wolf persistence are together on main at `3d21bfb`. The first combined check passed all 17 Genesis checks including FaunaCost, FirstLight, the five-year controls and the 50 wolf histories. Villagers took 5.5198 ms per day on one worker. The two notes below describe the preceding separate checks.

- Villagers, item 1, passed all 16 Genesis tests in `Godgame`. The one-worker day fell from 6.2495–6.4176 ms to 5.4599–5.5786 ms across the three final runs. Wrong and avoidance deadlines, shared hunger and search checks, filtering memory tilts and single-pass SoulSketcher ranking preserve the dice stream. Both five-year comparisons reproduced all 71 logged rows, and 35/35 replays agreed. Fixed person size is 228/256 bytes. See the README for intermediate misses under variable load. Keep the timing limits and repeat after integration.
- Animals, item 2, passed in `Godgame-fauna`. No combination survived the original food rules. With revised pasture and feeding, Haven had wolves on 2/32 ranges after 100 years without either pack change, 8 with movement, 4 with breeding pairs and 23 with both. Four fresh draws ended at 24, 21, 21 and 22. At year 300 the original draw still had 217 wolves on 21 ranges. Removing every wolf left zero and elk rose from 6,958 to 12,927 before falling to 5,925. The fauna README records the settings, a migrant's family, costs and limitations.
- The owner's close view request starts with following a real wolf and its descendants. See README “Following a wolf and its family” and the new standing test `Godgame.Genesis.WolfLens`. GRA6 reads older save formats. Earlier omissions are flagged and no dead wolf is replaced by whoever occupies its slot. Migration uses the day encounter's arc, hearing, flight and neighbour alarm rules. The detailed encounter retains cover and sustained pursuit. Next review the camera and herd spacing in play, then carry on with the village close view in item 3. Standalone packages still need rebuilding.

Each item is one brief to one builder in one lane, with a control folder and a standing test. The first three are small and can run at once, one per lane.

**First, one per lane:**

1. **Villagers: bring the one-worker day under 6.0 ms.** The builder's own cut: offer confront, let go and drive off only to people who hold a felt wrong, by storing a "felt wrong until" day beside `FFolk::FeltUntil`, so the nineteen in twenty without a wrong skip those options. Pass: the held-out totals of the "dice on" column in 4.3 are unchanged, `NoRolls` still reproduces its column, and `FolkMind` passes in a clean window, best of several runs.
2. **Animals: make wolves last.** Find why packs die out within 30 to 40 years in every version (4.4): candidates are too few pups for the losses, pack food tied to one range, and no movement between ranges. The choice between wolves moving between ranges and a breeding pair per pack is the owner's kind of choice: build both as lab options, run the century count for each, and show him the two results side by side in plain words. Then find the elk's balance point under lasting wolf pressure. Pass: wolves alive on most ranges at year 100, the wolves-removed experiment still shows boom and crash, and nothing is scripted to keep them alive.
3. **View: catch up with the simulation.**
   - Show a check's outcome and a confrontation where it happens, and chart the daily village counts the dice step added (`FSettlement::Today`: requests, takings by stealth and by force, foiled takings, confrontations, fights, watches). `FGodAct::FeltAfterDays` states when a god's act counts.
   - The villages table's "soul" column does not name the axis it shows; villages on the planet's far side have no visible dot; one legend line in the history panel is cut off; the "living" label is clipped by the table.
   - The first-day film setup in `HearthCapture.cpp` still assumes the old cast (`Life[2..3]` are wolves, true only when two wolves choose to hunt), and the V key in `Genesis.cpp` with its `ChangeSouls` loop now only restarts the same day. Clean both and correct the README wording.
   - History is kept only while watching; it is not saved across visits.

**Then, the director's ranking, given to the owner on 2026-12-19 and not disputed:**

4. **A way out of hunger** (villagers' lane). Three parts, each an option people intend and a deed that can fail, never a scheduled feature:
   - a hungry household leaves and founds a village on free land;
   - villages meet: travel, strangers, and wood for food between a woodland village and a coast village (6.2). This is also where Xenophobic and Xenophilic first mean something;
   - knowledge that feeds: a discovery such as planting, storing or herding raises what the land carries.
   Pass: the century run again. Starvation per 1,000 person-years falls well below 22, the planet's population passes the old ceiling by spreading, and the saved history shows who left, why, and what became of them.
5. **Villagers meet the living planet** (villagers' lane, through the animals' door): hunting the real herds with `FRangeMap::Within` and `Take`, wolves from `Threats` as a real danger, winters. This is "challenged by adversaries" built from what exists, and it needs item 2 first.
6. **The god's hands** (view and villagers' lanes): bless, curse, throw an asteroid, open a portal. A god's act changes the world or a creature's situation and never writes a decision into a creature (law 6). Today there are two acts: a meteor of nickel iron (key 1) and plenty (key 2).
7. **Ambitions and groups**: initiative plus the four desires from the owner's notes (status, wealth, power, knowledge); households, bands and workshops as what their members add up to; trade and businesses as deeds people intend.

Leave for later: races beyond the one kind, implants, magic, how folk look, and more panels. The close view is ahead of the simulation.

## 8. Known debts

Villagers:

- The one-worker cost budget is over by a hair (item 1 of section 7).
- **Materialist and Corrupt souls show no lean toward trouble**, because no trouble option carries those axes in its `tagsQ`. The owner named both among the axes that should reach for it, so this is owed, not optional.
- Being driven off barely holds: in the life story of 6.3 a man is driven off by a woman and robbed by her the same day.
- Injury deaths are up 16% in five years (654 against 565) from bad rolls on deeds and from fights. Lessons are down 8% and visits down 38%, because teaching, learning and visiting must now be noticed; nobody has decided whether those notice difficulties are right.
- Initiative is not built.
- 85% of callings are "master brewer"; that comes from what products are worth, not from the dice.
- Esteem is concentrated in very few people (one teacher 5,692, about half a village 0).
- Trust or resentment toward a house can form twice within days.
- "Longing for something new" repeats for decades.
- Studies stall at 17 of 25.
- The ten villagers on the old Hearthmere island are still scripted.

Animals:

- Wolves die out (item 2 of section 7).
- Wolves almost never back off, so a wolf's soul still matters little far away; no wolf ever dies of wounds, which suggests healing is too fast.
- Lean elk are barely favoured as prey: leanness adds little exposure.
- Animal souls are inherited as the parents' mean plus a wide spread (`inheritSpreadQ` 700), not through genes as the folk are.
- Antlers are not shed and regrown by season.
- Four `Surface` checks set the body of the founding mother they assume (`StagedDamScale`, `StagedDamFood`): a staged scene inside a test, labelled as such.
- Hares and foxes are individuals only while their plot is open; they are not saved.

## 9. The owner: rulings, open items, how to report

Rulings the director made from the owner's words (they stand unless he says otherwise):

- Two copies of every gene. Kinds may mix when their pair row allows it.
- Belief in a god is a tie like any other.
- Nobody is appointed chief; the leader is whoever the ties point at.
- Souls shift only from events with a cause, never a timer; hardship changes a person for good, and how a wrong ends decides the direction.
- Old saves may stop loading; refuse them cleanly, never migrate.
- Folk look like circles until he says otherwise.

Open, with the working default. He passed over both when asked; do not ask again unless he raises them:

- Should miracles cost belief? Default: no cost yet.
- A shared galaxy has one clock. Default: rewind becomes a local time bubble a god casts; whole-galaxy rewind and year-skips stay solo.

Reporting to him:

- Next action first. Short numbered steps. Plain words. At most one question. No time estimates.
- Never make "go and play it" the next action. Send a film, stills, a chronicle or a life story.
- No engineering, number or taste questions: decide, then report in player words. Where a choice is his, show the options side by side with their measured results.
- Flag an obvious mistake once, in one line starting "Flag:".
- State separately what a test proved, what you saw in a picture, and what he has accepted.
- No player build per landing; rebuild his player only when he wants to try it.

## 10. Git

The owner explicitly gave Codex full Godgame custody including merges and pushes on 2026-12-20. The exception below applies to this project.

- The workspace rule (`C:\dev\AGENTS.md`): the owner does not do git. An agent commits on the branch of the lane it works in. Merging to `main`, pushing, and creating or removing branches and worktrees belong to the main Claude session unless the owner tells you, in his own words, that custody includes them.
- If he does, keep these safety rules: fetch before push; never force-push or rewrite pushed history; never `reset --hard`, `clean`, `checkout --` or `stash drop` over uncommitted work; stage by explicit path, never `git add -A`; before a merge, branch switch or worktree removal, snapshot uncommitted work to a `backup/wip-<date>` branch; before deleting a branch prove it is merged (`git log main..<branch>` empty).
- One branch per step, named for the step. Commit at every point that builds.
- Existing branches, all fully merged into `main`: `claude/folk-rolls-20261219` (checked out in the villagers' checkout), `claude/fauna-souls-20261219` (animals' checkout), `claude/folk-history-20261219` (view checkout), `claude/folk-change-20261219`, `claude/folk-soulview-20261219`. `backup/wip-mind-20261219` and `backup/wip-house-20261219` are superseded snapshots. None has been deleted; deleting is not required.

## 11. Custody log

- 2026-12-20. Godgame merge and push authority transferred to Codex. Joined performance and wolf persistence, then extended close observation to a migrant's family and local herd alarm. Star Survivors was a read-only visual reference.

Add a dated line when a lane changes hands.

- 2026-12-20 01:40. View lane (`C:\dev\Godgame\Godgame-view`): released to Codex.
- 2026-12-20. Animals' lane (`C:\dev\Godgame\Godgame-fauna`): the Claude builder stopped at a checkpoint; checked and merged as `fdc73bc`. Released to Codex.
- 2026-12-20. Villagers' lane (`C:\dev\Godgame\Godgame`): the Claude builder stopped at a checkpoint; checked and merged as `4bbe3c9`. Released to Codex.
- No Claude builder is writing in any checkout. Every working tree was clean when this was written.
- 2026-12-20. Codex took custody at `98c0a1e` on the existing villager, animal and close-view branches. The first two tasks are the one-worker budget and the century wolf collapse (§7). Keep the view unchanged for these comparisons. Merge, push and cleanup remain with Claude.
- 2026-12-26. The owner asked Claude for the god's hand (Black & White 2 play). `Vale*` files, `FolkHands.cpp`, `Content/Seed/Land` and `Content/Hearth/Land` are Claude's lane; see `docs/GODS_HAND.md`. Claude merges and pushes this work. Biology and evolution stay as they are on the owner's word.
- 2026-12-26. Story lab: `FolkStory*`, `Content/Seed/Stories`, `Tools/StoryDigest*.py`, `docs/STORY_LAB.md`. Codex builders, directed and landed by the main Claude session, in the main checkout. Open: `Godgame.Genesis.Surface` fails three survey checks when it runs in one process after `FolkGods` and `Land` (also without the story lab); it passes in the split groups. `Tools/Verify.ps1` runs everything in one process, so expect that failure there until it is fixed.
- 2026-12-26. Same lane, next step: the other village. `FolkGods.*` and `folk-gods.json` are Claude's too.

## 12. Evidence on disk

Local Codex evidence in each checkout's `Saved/Automation` folder, 2026-12-20

- Villagers — `codex-baseline-a.log` and `codex-baseline-b.log` cover the original. The `codex-folk-*.log` and `codex-rank-*.log` files cover intermediate versions, including timing misses. Final runs are `codex-shared-b.log`, `codex-shared-norolls.log`, `codex-shared-full.log` and `codex-shared-hearth.log`. Compare `life-salt3-3837.txt` against the earlier `life-salt3-3830.txt` for both sides of the same feud.
- Animals — `wolf-final.log` contains the 50 paired lab runs and extended history. `wolf-recheck.log` records the corrected validation tests and old FolkMind timing. `wolf-hearth.log` covers FirstLight. The last `codex-wolf-account.log` reruns FaunaCost, FaunaSouls and RangeContinuity with a global count including deaths from wounds, all three passing.

| What | Where |
|---|---|
| Film and stills of a village's 30 years, the history panel and the villages table | `C:\dev\Godgame\Godgame-view\Saved\FolkCapture\history5`, `history5-stills` |
| Earlier close-view films and stills (stat sheet, soul sheet, drift, tours) | `C:\dev\Godgame\Godgame-view\Saved\FolkCapture\self2`, `soul2`, `drift2`, `tour-self1`, `tour-soul1` and their `-stills` folders |
| The century of villagers | `C:\dev\Godgame\Godgame\Saved\Automation\century-salt3.log` |
| Life stories and chronicles from the dice step | `C:\dev\Godgame\Godgame\Saved\Automation\life-salt3-*.txt`, `chronicle-salt3-village22.txt`, `chronicle-salt3-village30.txt` |
| The director's check of the dice step | `C:\dev\Godgame\Godgame\Saved\Automation\review-rolls-genesis.log`, `review-rolls-souls.log`, `review-rolls-norolls.log`, `review-rolls-firstlight.log` |
| The director's check of the animals | `C:\dev\Godgame\Godgame-fauna\Saved\Automation\review-fauna2-genesis.log`, `review-fauna2-firstlight.log` |
| The century of wolves on the two earlier versions | `C:\dev\Godgame\Godgame-view\Saved\Automation\wolves-century-4963eab.log`, `wolves-century-5f98328.log` |
| The director's check of the view | `C:\dev\Godgame\Godgame-view\Saved\Automation\review-history-mind.log` |

These folders are not in git. Do not clean `Saved` folders whole: the README and this file link into them.
