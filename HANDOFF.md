# Handoff to Codex: Godgame (Genesis)

Written 2026-12-20 by the Claude session that directed this work from 2026-12-19. It hands custody of the project to Codex. Facts here were checked against the repository at `main` = `4963eab` on the day of writing; where a number comes from a builder's report and was not rerun, it says so. Treat anything dated as evidence to confirm, not as an instruction.

## 1. Read in this order

1. `AGENTS.md` in this repository: the owner's vision in his words, the sheet every individual carries, "Intent and attempt", the ten laws, build and working rules. It governs. This file never overrides it.
2. This file: where things stand, what is in flight, what to do next, how the work was checked.
3. `README.md`, only the sections you need. It is the running record of every system with its measured results: `## First folk` and its subsections (the villagers), `## Folk up close` (the close view), `### Animal souls and hunts` under `## Persistent grazing ranges`.

## 2. What the owner asked for, in his words

- "an mmorpg simulator where the players are god ... all made of individuals, all under the players' hand... no illusions or scripted behaviors, all should be nuanced per soul sketcher more or less."
- "a sort of aquarium/tamagotchi galaxy to vibe with, throwing asteroids filled with resources at them, blessing them during their times of need, open portals for demons to invade and test them"; "like black and white 2, but a more open world sandbox"; "a 3d version of worldbox"; "a de-abstracted spore".
- On looks: "primitive circles abstracting a baseline humanoid ... dont delve into what they look like, simply their logic."
- On the night's focus: "focus on the individual itself, ambitions and desires maybe, stats and needs definitely, memory, family, dynasty and loyalties", and "emergent individuals, their bands, groups, businesses".
- On how things happen: "those things, like all things, should pretty much emerge per how an entity rolls its intent and how it rolls its attempts", by "a sort of dnd dice roll weighed by their stats for activities, and a sort of the same dnd dice roll but for their mental stuff too, learning and ideological decisions alike".
- Latest (2026-12-20): "proceed with creative freedom, use a few subagents. mind the performance and no illusions or scripted behaviors."

The owner is a solo developer who does not read code. He gives the vision; the director decides the numbers and engineering and reports in player words.

## 3. Where everything is

| Thing | Place |
|---|---|
| Repository | `C:\dev\Godgame\Godgame` (Unreal Engine 5.8, C++, one module `Source/Godgame`) |
| Remote | `origin` = `git@github.com:MoniVibe/Godgame.git` (private). `main` = `origin/main` = `4963eab` |
| Engine | `C:\Program Files\Epic Games\UE_5.8\Engine` |
| Beside the checkouts (must stay there) | `C:\dev\Godgame\FirstLight` (packaged player), `C:\dev\Godgame\Tide`, `C:\dev\Godgame\Radiation` (films, stills, measurements the README links with `../`) |
| SoulSketcher (the one soul system) | `C:\dev\SoulSketcher` (`data\axes.json`, `data\contracts\soul-policy-v1.json`, reference scorer `toys\soul-policy.js`) |
| The owner's own old concept notes | `C:\dev\Tri\_mainline\godgame-main\Docs\Concepts` (2025, read-only; mine for intent, ignore their engine details and numbers; `AGENTS.md` lists the ones that matter) |

Three checkouts, one field each. Never edit another lane's files; say what you need from it.

| Lane | Checkout | Files it owns |
|---|---|---|
| Villagers' simulation | `C:\dev\Godgame\Godgame` (main checkout) | `Folk*.h/.cpp` except `FolkNear*`, `Soul.*`, the line builders in `FolkView.cpp`, data in `Content\Seed\Souls\folk-*.json`, lab folders in `Content\Seed\SoulsLab` |
| Close view | `C:\dev\Godgame\Godgame-view` (git worktree) | `FolkNear*`, `FolkNearHistory.cpp`, `FolkNearChecks.cpp`, the view hooks in `FolkView.cpp`, `Genesis.*`, `HearthCapture.cpp`, `Tools\capture.py`, README `## Folk up close` |
| Animals | `C:\dev\Godgame\Godgame-fauna` (git worktree) | `Fauna.*`, `RangeLife.*`, `FirstDay.*`, `Ecology.*`, `Vitality.*`, `Migration.h`, `PackHistory.*`, `Fauna*Checks.cpp`, `Content\Seed\Souls\fauna-souls.json`, README animal sections |

Each checkout has its own `Binaries`, `Intermediate` and `Saved`. Never copy those between checkouts.

## 4. State at handoff

### 4.1 Landed on `main` (`4963eab`), each with a standing test

Villagers (about 10,000 on the planet Haven in 40 villages; one fixed record of 224 bytes of a 256 budget per person):

| System | What is real | Test |
|---|---|---|
| Lives | hunger, foraging, making, asking a neighbour for food, the neighbour's soul answering | `Godgame.Genesis.Folk`, `FolkLive`, `FolkLives` |
| Heredity | two copies of every gene, eleven traits, kinds as rows, houses | `FolkHeredity` |
| Body | a 26-part plan, capacities, wounds, three illnesses, age, every death names what failed | `FolkBody` |
| Ties | up to 8 ties a person (regard and earned esteem), heirs, belief in a god as a tie | `FolkTies` |
| Mind | needs as rows, mood, up to 8 memories, names | `FolkMind` (also holds the cost budgets and the one-worker-against-all-workers identity) |
| Self | a derived six-stat sheet and a calling; words for real numbers, no rule reads them | `FolkSelf` |
| Change | inborn and current soul both stored; souls drift only from memory rows and upbringing, each with a receipt; answered courtship; household beds; wood regrows | `FolkChange` |
| Close view | click, follow, family and regard lines, circles of friends, stat and soul sheets, a village history panel, all villages in a table, day rates to x16384 where every day is a real `Advance` | `FolkNear` |

Animals: every range elk and wolf is an individual with a stored, inherited `FSoul`; the close-up day reads those records; no cast seats; a far-away hunt is an encounter between named animals; one temperament system; a tested door for villagers (`FRangeMap::Within`, `Threats`, `Take`). Test: `Godgame.Genesis.FaunaSouls`.

Standing set in `Tools\Verify.ps1`: 15 tests on the Genesis map (`Surface`, `AnatomyActions`, `ActiveWeb`, `RangeContinuity`, `Folk`, `FolkLive`, `FolkLives`, `FolkHeredity`, `FolkBody`, `FolkTies`, `FolkMind`, `FolkSelf`, `FolkChange`, `FolkNear`, `FaunaSouls`) and `Godgame.FirstLight` on Hearthmere.

Result of the last full run by the director on `4963eab`: 14 of 15 pass and FirstLight passes. The one failure is `FolkMind`'s one-worker cost budget (6.48 ms against 6), which fails on the previous `main` too by measurement noise: 5.99, 6.24 and 6.48 ms in clean windows, with identical saved bytes (3,146,526) and identical decisions (272,976). The budget is spent; it is not a regression of the last landing. Winning it back is the first part of the step in flight (4.2).

### 4.2 In flight when this was written

Two Claude builders were still writing. **Do not edit these two checkouts until the custody log (section 11) says the lane is released.** Their uncommitted work belongs to the step described here.

**Villagers' lane: "intent and attempt" (the dice step).** Checkout `C:\dev\Godgame\Godgame`, branch `claude/folk-rolls-20261219`, three commits ahead of the old main (`4292bab` lodging on events, `fab9db1` one check for deeds, notice, judgement, trouble and the mind, `733d233` tuned checks and daily village counts) plus uncommitted edits in six files. The branch has not been merged with the view and fauna landings (11 commits behind `main`). The specification is `AGENTS.md`, "Intent and attempt". The brief, in order:

1. Lodging decided on events (a death, a pairing, a hut built or lost), not searched every day; history identical; one-worker cost back near 4.8 ms.
2. One check function and one table of check rows (`Content\Seed\Souls\folk-checks.json`): a die, the stats and skill the row names, a difficulty, four degrees of success (d20 with Pathfinder 2e degrees is the named source), an optional opposing check. A stat enters a rule through a check or through a scale, never both.
3. Attempts for the deeds that exist (foraging, making, building, mending, teaching, learning, working something out, taking from a pantry against its keeper). A mishap is the critical failure of the deed in hand.
4. Notice (a Senses check) and judge (a Wits check on worth) before SoulSketcher chooses; `FSoulPolicy::Evaluate` unchanged; the stored "why" still re-checks exactly.
5. Trouble as options anyone may intend, never a feature: watch one's store, confront a taker, drive someone off, take by force; confrontations are opposed checks whose losing degrees are body events; memory rows that move Warlike and Peaceful; how a wrong ends decides which way the wronged person turns.
6. The mind rolls the same way: learning by watching, persuading, holding or yielding when a memory would move the soul.
7. Initiative if it fits; otherwise it rides with ambitions.
8. Wording: a soul moved by upbringing must not read "things now forgotten".

Its acceptance:

- A control folder `Content\Seed\SoulsLab\NoRolls` reproduces the old main's held-out five-year totals exactly (salts 3 to 6, default rules, commit `5f98328`): living 46,803, births 8,800, starved 199, injury 565, wear 767, sickness 261, exposure 205, lessons 59,317, heads 184,365, made 43,060, asks 65,609, gifts 47,573, refusals 5,904, takes 767, taken in 233, visits 156,474.
- A new standing gate `Godgame.Genesis.FolkRolls` in `Tools\Verify.ps1`.
- Degree shares match exact probabilities; stats now change yield, learning and callings (85% of callings were "master brewer"); which soul axes change what people pick, by tercile, before and after; confrontations by the soul tercile of whoever starts them; grudges ended against grudges left.
- The century yardstick again (section 6.1).
- Saves and determinism (new save tag, old refused untouched, one worker against every worker identical).
- Cost on every worker and on one worker, from a clean window, with the control beside it.
- It also owes the view lane three small things: a per-village daily count of requests for food, a per-village daily count of takings, and one stated rule for which day a god's act takes effect.

**Animals' lane: follow-up.** Checkout `C:\dev\Godgame\Godgame-fauna`, branch `claude/fauna-souls-20261219` at `4963eab` plus uncommitted edits in ten files. Five points:

1. Caution has no cost, so herds only grow warier (mean bold from -134 to about -600 in 20 years with wolves, flat without). Charge it: time watching and fleeing is time not grazing (the vigilance and foraging trade-off, Lima and Dill 1990; Laundre et al. 2001). Then 100-year trajectories with and without wolves. Report what happens; do not tune it to happen.
2. A wolf's soul changes nothing far away (hunting share by wolf soul third 0.81, 0.81, 0.84). Give the far hunt the press or withdraw choice the close-up day already has, through the same rows.
3. Antlers are decided by an animal's index in a list (`Victim % RangeRules.CrownInterval`). Make sex a stored fact that antlers follow.
4. A per-head risk table: encounters and kills per 1,000 animal-steps by age, wound, leanness and soul third (kills per encounter are nearly equal for wounded and sound, 0.548 and 0.538).
5. Honest costs: both timings best of five. The builder's table says 0.028 ms a range-year before and 0.046 after, first day 56.5 ms unchanged; the director's clean run read 0.0633 ms and 72.5 ms. Absolute cost is near 2 ms per simulated year for all 32 ranges and is accepted.

**View lane: idle, released to Codex now.** Checkout `C:\dev\Godgame\Godgame-view`, branch `claude/folk-history-20261219`, equal to `main`. Its `Binaries` predate the fauna landing; rebuild before running anything. Work waiting for it is in section 7.

## 5. How to build, run and check

Build (always with the mutex; lanes never compile at once):

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' GodgameEditor Win64 Development '-Project=C:\dev\Godgame\Godgame-view\Godgame.uproject' -WaitMutex -MaxParallelActions=4
```

Standing check (from the checkout you built):

```powershell
& 'C:\dev\Godgame\Godgame-view\Tools\Verify.ps1'
```

One test headless, with a literal log path:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' 'C:\dev\Godgame\Godgame-view\Godgame.uproject' /Game/Hearth/Genesis -game -unattended -nullrhi -nosound -nop4 '-abslog=C:\dev\Godgame\Godgame-view\Saved\Automation\run.log' '-ExecCmds=Automation RunTests Godgame.Genesis.FolkMind' '-TestExit=Automation Test Queue Empty'
```

The villagers' lab rides on the same test. Flags used on 2026-12-19 and listed in the README: `-FolkLab`, `-FolkLabSalts=3,4,5,6`, `-FolkLabYears=5`, `-FolkData=SoulsLab/<folder>` (a what-if or control folder), `-FolkLife=most-vengeful+most-good` (writes life stories to `Saved\Automation`), `-FolkChronicle`, `-FolkChangeWhatIf`, `-FolkChangeCost`, `-FolkThreads`. The lab prints lines `Folk mind lab heldout salt=N <data> ...`. Tuning uses salts 0 to 2; salts 3 to 6 are held out and must not be tuned against.

Films and stills are rendered offscreen by `Tools\capture.py` (watches for the close view include `folkself`, `folksoul`, `folkdrift`, `folkhistory`, `folktour`); see README `## Folk up close`.

Rules that are not optional (the owner's, also in `AGENTS.md`):

- **Headless only.** Never open a visible editor or game window, never send real mouse or key input, never capture the desktop. Tests use `-unattended -nullrhi`.
- **Literal absolute paths** in every command that writes, moves or deletes. No `~`, `%TEMP%`, `$env:`, relative paths or globs as write targets. A wrong expansion has wiped this PC twice.
- **Memory.** 32 GB PC. Before starting an Unreal process confirm at least 4 GB of RAM and of commit are free; wait if not.
- **Timings only count in a quiet window.** With another lane building or testing, cost checks fail on identical work (measured: one worker 8.96 ms and all workers 1.76 ms under load against 5.99 and 0.72 ms clean; the control arm slowed by the same factor). Sample the process list during a timed run and compare the control arm before believing a cost number.
- Never stop a process you did not start. Never delete folders to make room.

### How each step was checked before it reached `main`

Keep this bar. A builder's summary is not proof.

1. Merge `main` into the lane's branch in the lane's checkout (snapshot first if the tree is dirty).
2. Rebuild.
3. Run the whole standing set on both maps.
4. For a rules change: run the held-out lab, and run the step's control folder (the new rules switched off) and confirm it reproduces the previous step's totals exactly. Every step ships such a control: `NoTies`, `NoMind`, `NoSelf`, `NoChange`, and next `NoRolls`.
5. Confirm the saved bytes are identical on one worker and on every worker, and identical with the view on and off.
6. For the view: every figure on screen equals an independent recomputation (the `Folk near ... wrong=0` lines), and look at the rendered stills and film frames yourself.
7. Read one village chronicle or one life story and ask whether a person would believe it. Starving beside food, a 13-year-old as the most regarded villager and a man robbed 51 times who never answers were all found this way.
8. Report dull or bad results as they are. Nothing is tuned to look lively.

## 6. What the evidence says

### 6.1 A century (the yardstick for every rules step)

One planet, default rules, salt 3, 100 years (`Godgame.Genesis.FolkMind` with `-FolkLab -FolkLabSalts=3 -FolkLabYears=100`, 91 seconds, on `5f98328`; log `C:\dev\Godgame\Godgame\Saved\Automation\century-salt3.log`). The test's own five-year starvation assertion fails at this length; that is expected for this diagnostic.

| | Value |
|---|---|
| People | about 10,000 at the start, 17,285 living at the end |
| Births, deaths | 64,713 and 57,428 |
| Starved | 40,276, which is 24.8 per 1,000 person-years (under 1 in the first five years) and 70% of all deaths |
| Other deaths | wear 9,955, injury 4,203, sickness 2,191, cold 803 |
| Mood | mean -10.6 (about +5 early) |
| Food requests | 4,265,038 asked, 1,764,604 given, 813,273 refused, 26,471 takings |
| Lessons | 190,314, about half the early rate per person-year |

Reading: villages neither die out nor grow. They fill their land in about a generation and then sit at the edge of famine for good. Nothing raises what the land feeds and nobody can settle new land.

### 6.2 Two failure modes by terrain (30 years, seen in the villages table)

- Woodland villages have beds and starve: village 04 lost 172 of 328 people in one year.
- Coast, steppe and highland villages have full granaries (the Coast village reached 58 food a head) and no wood: 45 to 85% of their people have no bed.

One side has wood and the other food, and villages never meet. Nobody designed that. It is the opening for trade and for leaving to settle.

### 6.3 Souls

- One person can turn far: a man robbed 51 times by one neighbour went from +23 to +640 Vengeful (life story `life-salt3-4588`).
- A village barely turns: the largest mean move in 25 years was 16 points (builder's figure, not rerun). Most people meet too few soul-shaping events, and nothing warlike exists to do until the dice step lands.
- Animals: young resemble their parents (correlation 0.60 on bold, 0.70 across axes, 0.00 for shuffled pairs); removing the wolves gives boom and crash, 6,958 to 12,664 to 1,732.

### 6.4 Cost

About 0.7 ms a day for 10,000 villagers on all 23 workers (budget 1.5) and about 6 ms on one worker (budget 6, spent). All 32 animal ranges cost about 2 ms per simulated year. The close view's GPU time has never been measured.

## 7. What to do next, in order

The director's ranking, given to the owner on 2026-12-19 and not disputed. Each step is one brief to one builder in one lane, with a control folder and a standing test.

1. **Land the dice step** (4.2). It is the keystone: until it lands stats change nothing, every deed succeeds, six of ten soul axes steer almost nothing, and a robbed person cannot answer.
2. **A way out of hunger** (villagers' lane). Three parts, each an option people intend and a deed that can fail, never a scheduled feature:
   - a hungry household leaves and founds a village on free land;
   - villages meet: travel, strangers, and wood for food between a woodland village and a coast village (6.2). This is also where Xenophobic and Xenophilic first mean something;
   - knowledge that feeds: a discovery such as planting, storing or herding raises what the land carries.
   Acceptance: the century run again. Starvation per 1,000 person-years falls well below 24.8, the planet's population passes the old ceiling by spreading, and the saved history shows who left, why, and what became of them.
3. **Villagers meet the living planet** (villagers' lane, using the animals' door): hunting the real herds with `FRangeMap::Within` and `Take`, wolves from `Threats` as a real danger, winters. This is "challenged by adversaries" built from what exists.
4. **The god's hands** (view and villagers' lanes): bless, curse, throw an asteroid, open a portal. A god's act changes the world or a creature's situation and never writes a decision into a creature (law 6). Today there are two acts: a meteor of nickel iron (key 1) and plenty (key 2).
5. **Ambitions and groups**: initiative plus the four desires from the owner's notes (status, wealth, power, knowledge); households, bands and workshops as what their members add up to; trade and businesses as deeds people intend.

Leave for later: races beyond the one kind, implants, magic, how folk look, and more panels. The close view is ahead of the simulation.

Work waiting for the view lane (released now):

- The villages table's "soul" column does not name the axis it shows; villages on the planet's far side have no visible dot; one legend line in the history panel is cut off; the "living" label is clipped by the table.
- After the animals' landing, the first-day film setup in `HearthCapture.cpp` still assumes the old cast (`Life[2..3]` are wolves, true only when two wolves choose to hunt), and the V key in `Genesis.cpp` with its `ChangeSouls` loop now only restarts the same day. Clean both and correct the README wording.
- When the dice step lands: show a check's outcome and a confrontation where it happens, and chart the new daily counts in the history panel.
- History is kept only while watching; it is not saved across visits.

## 8. Known debts

- The one-worker cost budget is spent (4.1).
- A robbed person cannot answer back until the dice step lands.
- 85% of callings are "master brewer".
- Drift words read "things now forgotten" where the cause was upbringing.
- Starvation in the five-year lab rose from 111 to 199 and 205 deaths from cold are new since personal warmth and wider differences.
- Esteem is concentrated in very few people (one teacher 5,692, about half a village 0).
- Trust or resentment toward a house can form twice within days.
- "Longing for something new" repeats for decades.
- No memory row moves Warlike or Peaceful yet.
- Studies stall at 17 of 25.
- Hares and foxes are individuals only while their plot is open; they are not saved.
- The ten villagers on the old Hearthmere island are still scripted.
- Animal souls are inherited as the parents' mean plus a wide spread (`inheritSpreadQ` 700), not through genes as the folk are.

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
- No engineering, number or taste questions: decide, then report in player words.
- Flag an obvious mistake once, in one line starting "Flag:".
- State separately what a test proved, what you saw in a picture, and what he has accepted.
- No player build per landing; rebuild his player only when he wants to try it.

## 10. Git

- The workspace rule (`C:\dev\AGENTS.md`): the owner does not do git. An agent commits on the branch of the lane it works in. Merging to `main`, pushing, and creating or removing branches and worktrees belong to the main Claude session unless the owner tells you, in his own words, that custody includes them.
- If he does, keep these safety rules: fetch before push; never force-push or rewrite pushed history; never `reset --hard`, `clean`, `checkout --` or `stash drop` over uncommitted work; stage by explicit path, never `git add -A`; before a merge, branch switch or worktree removal, snapshot uncommitted work to a `backup/wip-<date>` branch; before deleting a branch prove it is merged (`git log main..<branch>` empty).
- One branch per step, named for the step. Commit at every point that builds.
- Existing branches: `claude/folk-rolls-20261219` (in flight), `claude/fauna-souls-20261219` (in flight), `claude/folk-history-20261219` (equal to `main`); `claude/folk-change-20261219` and `claude/folk-soulview-20261219` are fully merged; `backup/wip-mind-20261219` and `backup/wip-house-20261219` are superseded snapshots. None has been deleted; deleting is not required.

## 11. Custody log

Add a dated line when a lane changes hands. A lane without a "released" line still has a Claude builder writing in it.

- 2026-12-20 01:40. View lane (`C:\dev\Godgame\Godgame-view`): released to Codex.
- 2026-12-20 01:40. Villagers' lane (`C:\dev\Godgame\Godgame`): Claude builder still writing the dice step. Not released.
- 2026-12-20 01:40. Animals' lane (`C:\dev\Godgame\Godgame-fauna`): Claude builder still writing the follow-up. Not released.

## 12. Evidence on disk

| What | Where |
|---|---|
| Film and stills of a village's 30 years, the history panel and the villages table | `C:\dev\Godgame\Godgame-view\Saved\FolkCapture\history5`, `history5-stills` |
| Earlier close-view films and stills (stat sheet, soul sheet, drift, tours) | `C:\dev\Godgame\Godgame-view\Saved\FolkCapture\self2`, `soul2`, `drift2`, `tour-self1`, `tour-soul1` and their `-stills` folders |
| The century run | `C:\dev\Godgame\Godgame\Saved\Automation\century-salt3.log` |
| Life stories | `C:\dev\Godgame\Godgame\Saved\Automation\life-salt3-*.txt` |
| The director's check logs | `C:\dev\Godgame\Godgame-view\Saved\Automation\review-change-souls.log`, `review-change-nochange.log`, `review-history-mind.log`; `C:\dev\Godgame\Godgame-fauna\Saved\Automation\review-fauna-genesis.log` |

These folders are not in git. Do not clean `Saved` folders whole: the README and this file link into them.
