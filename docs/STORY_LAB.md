# The story lab

A machine that makes stories out of people, not a list of stories. One data sheet states a setting: villages, a few key
people with their souls, what they lack, what they know, what lies hidden where. The simulation lives it. The lab lives the
same sheet a hundred times on different dice and says what came of it, how often, and why.

The first sheet is `twin-emperors`: two brothers rule a wealthy village as one man. One of them is dying. A clever magister
could make him a heart. The only smith who could forge what it needs is known to the healthy brother alone.

## What it must never become

- **A sheet states day 0 and nothing after it.** No field anywhere names a later day, an event, a stage or an ending. What
  happens is what these people do. The loader refuses unknown fields.
- **No code names a person, a role, a thing or a sheet.** Code knows wants, facts, ways, deals and seats. A second, unrelated
  sheet must run with no change to C++.
- **Tags describe, they do not drive.** "Sick", "puppet" and "demon" are rows: a mark on the body, a push on the soul, whose
  soul is asked. No rule reads "if puppet then...".
- **Nothing is known unless somebody knows it.** People act on what they believe. What is true is read from the world and is
  only used to settle attempts and to score the lab.
- **One of everything.** Choices are `FSoulPolicy::Evaluate`. Attempts are `FFolkChecks`. Regard is the ties. Wounds, sickness
  and death are the body. Feelings are memories. The people are the villagers of `FFolkMap`, never a second cast.

## Sources

| Part | Taken from |
| --- | --- |
| Wants pursued through prerequisites | goal-oriented action planning, backward chaining (Orkin, F.E.A.R., 2006) |
| Who knows what, by whom, and how it goes wrong | *Talk of the Town* (James Ryan, 2015): beliefs with a source, that can be mistaken, withheld and lied about |
| Secrets as holds over people | *Crusader Kings III*: secrets, hooks, schemes and their discovery |
| Choices from character | SoulSketcher, already in the project |
| Telling a history from its causes | *Dwarf Fortress* legends, and story sifting (Ryan; Kreminski, 2019) |
| Explaining an outcome | lift: how much commoner a choice is in the runs that ended this way than in the rest |

## The parts

**Fact.** Something that can be true: a person has a tag, a person has a craft, a thing lies at a place, a thing is in someone's
hands, a person did a deed to a person, a seat is shared. `True(Fact)` reads the world; no fact is stored as true.

**Belief.** A person, a fact, whether they hold it true or false, who told them (or that they saw it), the day. People may believe
what is false and may not know what is true. Beliefs spread by asking, telling, seeing (a Senses check when the deed is not
open) and by lies.

**Want.** A person, a goal about somebody or something, why (the beat that gave rise to it) and how badly. Wants come from
want rows: a condition on what the person *believes*, and a soul that cares. Kinds of goal: be without a tag (me, or one I
hold dear), have a thing, hold a seat alone, free somebody, harm somebody, keep a fact hidden, riches.

**Way.** A row lists the needs behind a goal. `without:ailing` needs `thing:heart`. The heart requires `craft:heartwright` and
`thing:spring`. The spring requires `craft:forge` and `thing:hammer`. Knowing where the hammer lies opens an expedition.
A smith with the hammer can start work at once. A heartwright with the hammer still needs the spring. A person chains back through the ways to the first need that is not met
**as far as they know**. That need is what stands in their way today.

**Move.** What a person can do about an unmet need: ask around, ask, pay, threaten, take somebody's child, use a secret, go
themselves, send others, steal, make, wait. Moves are SoulSketcher options. A move that is not possible is not weighed; how
well each fits the moment is its worth; who they are decides. The one asked decides the same way: tell, keep it to themselves,
lie; accept, name a price, refuse; and when the work is done: make it true, put strings in it, spoil it, keep it.

**Deal.** Who asked, who does it, what, for whom, the pay or the hold, the price named, and how it ended: kept, twisted, broken.
A deal gives the doer a want of their own. That is how one man's failing heart becomes a raid on a ruin.

**Hold (leverage).** Never a stored flag. I hold you while I keep your child, know what you must hide, or have what you need.

**Seat.** A place of power, who sits in it, and the one name the village knows. What is done from it is felt toward that name.
It commands nobody by itself: each person ordered weighs the order by their regard for that name, their soul and the pay.
The seat rotates through its listed holders. A dead or deposed holder loses their turn. The holder can abstain.
The proposal stays private unless seen. Only an executor's assent and sufficient grain move the stores. Regard goes to the
public name even when a different holder made the proposal.

**Nature.** What a made thing really is: true, flawed, with strings in it, or with something else in it. A nature gives tags when
the thing is used. For a story choice the actor keeps their knowledge, abilities and judgement. The chooser uses their own soul with temporary
tag effects, or their living master's soul. Removal ends the effect. Neither stored soul changes. Spotting a nature is a check.
The log counts choices redirected by an effect separately from people who received one.

## A day

After `FFolkMap::Advance` has lived the day, in one fixed order, on the story's own dice (keyed by village and day):

1. **Look.** Tags work on bodies through the map's own marks. New beliefs from open deeds; checks to notice hidden ones.
2. **Seats.** Whoever sits today rules, on ruling days.
3. **Want.** Each key person due today finds their wants and picks one, then the need in its way, then a move.
4. **Work.** Deals and journeys that end today end: a check, wounds, a thing made or found, a nature chosen, a promise kept or not.
5. **Tell.** Between people who meet, by regard.

Story activity is bounded to the sheet's contacts. Each is an existing villager located again by resident id after every day.
The fixed person record and the map's save path are unchanged. A body effect tracks its contribution to merged wear on
the actual part. Removing it leaves ordinary ageing intact. A fatal Look precludes treatment in Work.

A person consults their own beliefs. An unreported death leaves a distant lead available until news or a failed meeting.
A move has one candidate, chosen by regard among known contacts. A missing lead prompts a question in that same order.
Only the answerer consults their information. A remote approach and a delivery each cost travel time. The recipient and
custody are checked again at handoff. A dead carrier leaves the item at their site. Meetings pass news known before Tell.

The same request to the same person for the same beneficiary and terms sleeps after a refusal. Changed terms, a new
hold, a material change of regard or fresh evidence can open another move. Only one order for a unique thing can be open.
The price stays in escrow until delivery or refund. A broken commission blocks repeat orders until a new lead. A released
child and an exposed secret lose their leverage. A failed workpiece can be remade within the attempts budget.

A **beat** records the day, actor, action, target, margin, main cause and any other enabling beats.
An axis earns credit only if zeroing it changes the pick with the same options and worths. Otherwise the axis is empty
and the pole field describes the moment, such as price, fear, regard, need, habit or a sole choice. A death names its
ledger cause. Untreated wear can lead back to a blocked want. An unrelated death has no invented predecessor.

## Files

| File | Holds |
| --- | --- |
| `Content/Seed/Stories/story-rules.json` | tags, crafts, things, natures, ways, wants, deeds, numbers |
| `Content/Seed/Stories/story-choices.json` | every option and situation, in SoulSketcher's catalogue shape, each with its words |
| `Content/Seed/Stories/<sheet>.json` | one setting, its outcomes to count, and its variants |
| `Source/Godgame/FolkStory.h`, `.cpp` | the mechanics |
| `Source/Godgame/FolkStoryChecks.cpp` | `Godgame.Genesis.StoryLab`: the rules' tests and the lab |
| `Saved/Lab/Story/<sheet>.json` | what the lab found (not in git) |
| `Tools/StoryDigest.py` | turns that into one page to read |

A **sheet** has `id`, `label`, `days`, `runs`, `villages`, `cast`, `things`, `places`, `seats`, `knows`, `outcomes`, `variants`.

- `cast`: a role id, its village, how to pick the villager (adult, sex, a parent with a living child, child of another role, same
  house and age as another role), soul axes and spread, crafts, tags, purse and regard. A stat selects the strongest
  eligible resident on that existing stat. Twins and siblings share parent ids. Missing founder parents get sorted
  records in the village's ledger of people abroad. Twins also share a birth day and must still meet their age filter.
- `knows` lists day-zero beliefs. The audience `*` means everyone, `-` means no outside report. Own crafts and
  possession are first-hand. An object’s `where` names a place or a holder. An omitted location leaves it unmade.
- `outcomes` tests each row's `all` list against the final world. Prefix a fact with `!` to require its absence.
  Use `did:actor:verb:other` for a deed and `knows:role:fact` for a belief. A prior refusal alone cannot prove
  continued secrecy. The first matching row gives the primary column. Specific consequences precede ordinary
  recovery. An empty last row is the fallback. The automation log records every match for every run. A death
  outside story injury or the illness takes the separate `interrupted` column, even if other rows also match.
- `variants` changes exactly one scalar leaf in the day-zero fields. Paths are dot-separated with zero-based array
  positions. Each patched sheet passes the full loader. The lab reuses the founding map and run keys and logs
  the first differing beat against the corresponding unchanged run.

## What the lab writes

```json
{ "schemaKind":"GodgameStoryLabV1", "sheet":"twin-emperors", "label":"...", "days":180, "runs":100, "seconds":0,
  "cast":[{"role":"...","label":"..."}],
  "variants":[{ "id":"as-written", "label":"...", "set":{},
    "outcomes":[{"id":"...","label":"...","count":0,
      "why":[{"role":"...","option":"...","text":"...","axis":"good","pole":"Evil","here":0.0,"elsewhere":0.0,"lift":0.0}],
      "chain":["role:option"], "chainCount":0, "sampleRun":0}],
    "measures":{"beats":0,"connected":0.0,"falseBeliefs":0,"actedOnFalse":0,"dealsKept":0,"dealsTwisted":0,"dealsBroken":0,
      "deaths":0,"raids":0,"distinctChains":0},
    "samples":[{"run":0,"outcome":"...","people":[{"role":"...","name":"...","soul":"...","end":"..."}],
      "beats":[{"n":0,"day":0,"role":"...","who":"...","option":"...","text":"...","axis":"...","pole":"...","margin":0,
        "cause":-1,"also":[],"open":true,"false":false,"mattered":true}]}] }] }
```

The lab counts each earlier choice once per run and excludes the defining act. `why` ranks the largest positive
differences in incidence between this outcome and the other runs. These associations are descriptive. `chain` is the commonest line of causes from a want to this ending. One sample per
outcome. `false` marks a choice made on a belief that was not true. `open` says whether people around could see it: what a
watching god would have seen. The connected fraction counts the union reached through `cause` and `also` from
the outcome and actual consequences, including injuries, deliveries, broken promises and executed rulings.
Overlapping paths count once. The log gives the open count and the size of this union.

## Running the lab

Run `Godgame.Genesis.StoryLab` through the project's Genesis headless automation command. The default discovers
all sheets in `Content/Seed/Stories`. Use `-StorySheet=twin-emperors`, `-StoryVariant=as-written` or `-StoryRuns=10`
for a shorter run. A filtered run replaces that sheet's output. Run without filters for the complete comparison.
The standing test includes a separate household fixture, malformed input, worker replay, the no-story save comparison,
body wear in both orders, refused orders and contradictory endings. The option survey varies souls and legal menus
and checks selection rates against the per-million limits in the rules. The survey measures reachability under
varied conditions. The cohorts measure what people actually did in this setting.

## Done when

1. `Godgame.Genesis.StoryLab` passes and is in `Tools/Verify.ps1`; every other standing test still passes.
2. A map with no story lives byte for byte as before.
3. The same sheet and dice give the same beats on one worker and on all of them.
4. Every run ends `Valid()`, with nobody made or lost.
5. Twin emperors: at least six different endings in a hundred runs, none over 60%; every story ending has a chain back to a want. Count interruptions separately.
6. One changed line moves the counts the way a person would expect, for at least six variants.
7. At least 60% of beats are on a chain that mattered. Some choices are made on false beliefs.
8. A second sheet with nothing in common with the first runs with no C++ change.
9. A hundred runs of a sheet take well under a minute on this PC.

## Measured on 2026-12-26

The Genesis lab ran 45 local days for each paired key 0 through 99. Each of the two villages had 48 founders.
The six named contacts came from those residents. The original sheet and ten single-leaf changes produced
1,100 valid histories. The headless run took 0.069 s for the original hundred and 0.615 s for all eleven
cohorts including analysis, excluding engine startup and writing the file.

All 28 standing Genesis tests passed in two headless processes. StoryLab ran immediately before Surface,
with the other 26 in the second process. In one combined process Surface failed three survey checks. Running
FolkGods, Land and Surface alone reproduced the same failures. StoryLab restores the range cache on exit.

The original hundred produced ten distinct story endings. The largest primary group was 42 ousters.
Seven runs had an intervening death. Of 3,248 beats, 2,968 contributed to consequences (91.4%).
Only 1,036 of those 2,968 were open (34.9%). There were 48 choices on mistaken beliefs and six choices
redirected by an active effect. Across the eleven cohorts, 11,247 of 31,913 contributing beats were open (35.2%).
The separate survey made 12,000 decisions per menu. The 51 option entries across 12 menus won between
1.86% and 91.42% of trials, inside the authored limits. These rates include changes in which options are available.

### Primary outcomes per hundred

Each run appears once. Spring, hammer and trip require a dead patient and a recorded spring delivery,
hammer recovery or expedition departure respectively. Secret requires the patient to have died and the
magister still to lack a withheld lead at the end. Death covers the remaining uncured deaths.
An unrelated death takes priority as an interruption. The maker keeping the heart and the unresolved
outcome both had zero primary cases throughout.

| Setting | Ousted | Bound | Spirit | Flawed | Sound | Spring | Hammer | Trip | Secret | Death | Interrupted |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| As written | 42 | 1 | 4 | 1 | 5 | 9 | 10 | 9 | 5 | 7 | 7 |
| Kind brother | 23 | 4 | 4 | 1 | 12 | 19 | 15 | 10 | 1 | 3 | 8 |
| Honest magister | 43 | 2 | 3 | 1 | 4 | 12 | 7 | 9 | 6 | 7 | 6 |
| No outside referral | 39 | 0 | 0 | 0 | 0 | 1 | 23 | 5 | 0 | 25 | 7 |
| Public referral | 51 | 4 | 5 | 1 | 5 | 13 | 8 | 6 | 0 | 1 | 6 |
| Smith has hammer | 44 | 4 | 1 | 0 | 13 | 9 | 0 | 0 | 5 | 17 | 7 |
| Deadly ruin | 42 | 0 | 1 | 0 | 0 | 0 | 0 | 40 | 5 | 7 | 5 |
| Hostile brother | 52 | 2 | 1 | 1 | 2 | 7 | 5 | 5 | 10 | 12 | 3 |
| Empty neighbouring granary | 43 | 1 | 3 | 1 | 4 | 11 | 13 | 9 | 3 | 7 | 5 |
| Warlike patient | 39 | 1 | 4 | 1 | 7 | 9 | 9 | 10 | 6 | 6 | 8 |
| Magister distrusts the brother | 41 | 0 | 0 | 0 | 0 | 3 | 24 | 13 | 6 | 6 | 7 |

### Overlapping outcomes

Read the next three outcome columns independently. They count all matching facts across the hundred histories, even
when another consequence took priority. A sound heart can coexist with an ouster.

| Setting | Alive after treatment | Sound heart | Brother took sole rule | Expeditions started |
| --- | ---: | ---: | ---: | ---: |
| As written | 18 | 8 | 45 | 107 |
| Kind brother | 37 | 18 | 25 | 132 |
| Honest magister | 21 | 11 | 45 | 117 |
| No outside referral | 0 | 0 | 42 | 75 |
| Public referral | 38 | 13 | 53 | 131 |
| Smith holds the hammer | 37 | 27 | 47 | 0 |
| Deadly ruin | 1 | 0 | 44 | 144 |
| Hostile brother | 14 | 5 | 53 | 93 |
| Empty neighbouring granary | 19 | 5 | 45 | 117 |
| Warlike patient | 19 | 9 | 42 | 110 |
| Magister distrusts the brother | 1 | 0 | 44 | 99 |

For example, changing only the magister's Good axis increased sound hearts from 8 to 11.
Counting only primary sound hearts gives 5 and 4 because other consequences take precedence.

The resident remains 228 fixed bytes. Each contact has 792 bytes of fixed lab state plus dynamic collections
and text. Across 20 repetitions the plain and story days measured 0.06435 and 0.10626 ms on one worker,
0.04963 and 0.10269 ms with the usual pool. The difference per contact per day was 6.99 and 8.84 microseconds
respectively. These comparisons include changed village behaviour as well as the ordered story step.

### Where the paired histories first diverged

For each change, compare the first pair of runs where the action or the people in a beat differed.
The columns show the next beat in each history. A different actor can appear when the original actor stays idle.

| Change | Run | Day | As written | After the change |
| --- | ---: | ---: | --- | --- |
| Kind brother | 0 | 5 | Ardmar wants the crown | Aewen threatens Toreek for the spring |
| Honest magister | 1 | 17 | Aewen threatens Toreek | Aewen offers him coin |
| No outside referral | 0 | 3 | Ardmar gives Aewen a lead | Ardmar has no lead |
| Public referral | 0 | 3 | Aewen asks Ardmar about a smith | Aewen threatens Toreek directly |
| Smith holds the hammer | 0 | 11 | Toreek leaves to find the hammer | Toreek starts the spring |
| Deadly ruin | 0 | 15 | Toreek recovers the hammer | Toreek fails to recover it |
| Hostile brother | 0 | 1 | Aewen undertakes the commission | Ardmar wants the crown |
| Empty neighbouring granary | 0 | 1 | Ivoost proposes sharing stores | Ivoost proposes aid to the neighbours |
| Warlike patient | 1 | 1 | Ivoost asks for a heart | Ivoost threatens Aewen for it |
| Magister distrusts the brother | 0 | 3 | Aewen asks Ardmar | Aewen asks Ivoost |

### What a god misses in run 99

With every cause visible, Ivoost proposes a grain levy on day 1. Ardmar carries it out under Ivoost's name.
Ivoost seeks a cure, offers coin and wins Aewen's agreement. On day 3 Aewen turns to Ardmar, who
names Toreek as the smith. Aewen requests a spring on day 5. Toreek accepts on day 9 and sets out on day 11.
Ardmar wants sole rule, challenges his brother and expels him on day 13. Toreek recovers the hammer
on day 15 and starts the spring on day 16. Ardmar's proposal for aid stalls on day 18 when he cannot
meet Ivoost. That same day Toreek finishes a sound spring and sends it to Aewen. It arrives on day 22.
Aewen starts the heart on day 23 and delivers it sound on day 25. Ivoost uses it and recovers on day 26.

With only open beats, Ardmar carries out a levy in Ivoost's name on day 1. Toreek leaves on day 11.
Ardmar challenges and ousts Ivoost on day 13. Toreek recovers the hammer on day 15 and delivers a spring
on day 22. Aewen delivers a heart on day 25. Ivoost uses it and recovers on day 26. Nothing public shows
that the brother who took the crown supplied the lead that made the cure possible.

In run 76 Ardmar gives a false lead. Aewen threatens the patient himself over the missing spring before
discovering the error. A later lead reaches Toreek. The hammer returns on day 24. Aewen secretly binds
the heart on day 34. The patient recovers the next day. The public delivery and recovery reveal no binding.
On day 37 Ivoost challenges Ardmar and fails. The timing alone cannot tell us if the binding changed that choice.

## Not in it yet

Journeys delay story work. They do not remove anyone from village chores or move a household. Story control affects
story choices only. Ordinary courtship, work and village decisions still use the stored soul. Saving a story with the game,
player presentation, ongoing wages, businesses and more than two villages remain outside this lab. The ordered step runs
immediately after each call to advance the ordinary map one day.
