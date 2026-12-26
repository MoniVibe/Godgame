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

**Way.** A row that says a goal is met by some needs: `without:sick` by `thing:heart`; `thing:heart` by `craft:heartwright` and
`thing:hammer`; `thing:hammer` by going where it lies. A person chains back through the ways to the first need that is not met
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
Those who share a seat take turns and give rulings that touch the real granary, the real people and the village next door.

**Nature.** What a made thing really is: true, flawed, with strings in it, or with something else in it. A nature gives tags when
the thing is used. Whoever is ruled by a tag has their choices weighed with their master's soul. Spotting a nature is a check.

## A day

After `FFolkMap::Advance` has lived the day, in one fixed order, on the story's own dice (keyed by village and day):

1. **Look.** Tags work on bodies through the map's own marks. New beliefs from open deeds; checks to notice hidden ones.
2. **Seats.** Whoever sits today rules, on ruling days.
3. **Want.** Each key person due today finds their wants and picks one, then the need in its way, then a move.
4. **Work.** Deals and journeys that end today end: a check, wounds, a thing made or found, a nature chosen, a promise kept or not.
5. **Tell.** Between people who meet, by regard.

Only people the story has touched are stepped. Whoever is asked, hired, robbed or told becomes one of them.

A **beat** is one line of what happened: day, who, what, about whom, the soul axis that settled it, the margin, and the beat
that caused it. Causes make a chain from an ending back to a want. A beat with no chain to anything that mattered is noise,
and the lab counts it.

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
  house and age as another role), soul axes and how far the dice may move them, stats' stand-ins only where the map has none,
  crafts, tags, purse, regard for others.
- `knows`: who believes what on day 0, true or false.
- `outcomes`: rows tried in order; the first whose conditions hold at the end names the run. They read the end state and are
  never read by the simulation.
- `variants`: an id, a label, and `set`: paths in the sheet and their new values. One changed line is one variant.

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
        "cause":-1,"open":true,"false":false,"mattered":true}]}] }] }
```

`why` is the few choices with the largest lift. `chain` is the commonest line of causes from a want to this ending. One sample per
outcome. `false` marks a choice made on a belief that was not true. `open` says whether people around could see it: what a
watching god would have seen.

## Done when

1. `Godgame.Genesis.StoryLab` passes and is in `Tools/Verify.ps1`; every other standing test still passes.
2. A map with no story lives byte for byte as before.
3. The same sheet and dice give the same beats on one worker and on all of them.
4. Every run ends `Valid()`, with nobody made or lost.
5. Twin emperors: at least six different endings in a hundred runs, none over 60%; every ending has a chain back to a want.
6. One changed line moves the counts the way a person would expect, for at least six variants.
7. At least 60% of beats are on a chain that mattered. Some choices are made on false beliefs.
8. A second sheet with nothing in common with the first runs with no C++ change.
9. A hundred runs of a sheet take well under a minute on this PC.

## Not in it yet

Saving a story with the game, showing any of it to the player, wages, businesses, and more than two villages. The step sits in
the ordered part of the day so that all of these can come later without moving it.
