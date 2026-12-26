"""Render a GodgameStoryLabV1 report as one offline page."""
import argparse
from math import gcd
from html import escape
from collections import Counter
import re
import json
from pathlib import Path


def words(key):
    return key.replace("-", " ").replace("_", " ")


def sentence(actor, text):
    text = text.strip()
    if actor and not text.casefold().startswith(actor.casefold()):
        text = f"{actor} {text}"
    return text if text.endswith((".", "!", "?")) else text + "."


def comparison(choice, count, runs):
    # The lab reports shares within each group. Recover the nearest whole run.
    def frequency(share, total):
        return f"{round(share * total)} of {total}"

    result = frequency(choice["here"], count) + " here"
    if runs > count:
        result += " · " + frequency(choice["elsewhere"], runs - count) + " elsewhere"
    return result


def narration(beats, people, roles):
    # Introduce even a person mentioned before their first action.
    names = {p["name"]: p["role"] for p in people if p["name"].strip()}
    first = Counter(name.split()[0] for name in names)
    pattern = re.compile(r"\b(?:" + "|".join(map(re.escape, sorted(names, key=len, reverse=True))) + r")\b")
    seen = set()

    def introduce(match):
        name = match.group()
        short = name.split()[0]
        if first[short] > 1:
            short = name
        role = roles.get(names[name])
        if name in seen or not role:
            return short
        seen.add(name)
        return f"{short} ({role[:1].lower() + role[1:]})"

    parts = []
    paragraph = []

    def flush():
        date = f"Day {start}" if start == end else f"Days {start}–{end}"
        parts.append(f'<p><b>{date}</b> ' + " ".join(paragraph) + "</p>")
        paragraph.clear()

    for beat in beats:
        day = int(beat["day"])
        if paragraph and (day - start >= 4 or len(paragraph) >= 4):
            flush()
        if not paragraph:
            start = day
        end = day
        line = sentence(beat["who"], beat["text"] or words(beat["option"]))
        if names:
            line = pattern.sub(introduce, line)
        flags = "<small class=wrong>False belief</small> " if beat["false"] else ""
        text = escape(line)
        paragraph.append(flags + (text if beat["open"] else f"<em>{text}</em>"))
    if paragraph:
        flush()
    return "".join(parts) or "<p>No events to show.</p>"


def story(sample, roles):
    if not sample:
        return "<p>No sample saved for this ending.</p>"
    beats = sorted(sample["beats"], key=lambda b: (b["day"], b["n"]))
    parts = [f'<p>Run {int(sample["run"])}</p><div class="stories">']
    for public, heading in [(False, "The whole story"), (True, "What a god would have seen")]:
        visible = [b for b in beats if not public or b["open"]]
        parts.append(f"<div><h3>{heading}</h3>")
        if not public:
            parts.append('<p class="key"><em>Slanted</em>: nobody around could see it.</p>')
        parts.append(narration([b for b in visible if b["mattered"]], sample["people"], roles))
        side = [b for b in visible if not b["mattered"]]
        if side:
            parts.append(f"<details><summary>Side events ({len(side)})</summary>")
            parts.append(narration(side, sample["people"], roles) + "</details>")
        parts.append("</div>")
    return "".join(parts) + "</div>"


def path_cards(outcome, sample, roles, choices):
    chain = outcome["chain"]
    if not chain:
        return "<p>No path recorded.</p>"
    # The most frequent path may differ from the saved run. Only use its
    # margins and visibility when the steps actually match in sequence.
    beats = iter(sample["beats"] if sample else [])
    matched = []
    for step in chain:
        beat = next((b for b in beats if b["role"] + ":" + b["option"] == step), None)
        if not beat:
            matched = []
            break
        matched.append(beat)
    keep = {0, len(chain) - 1}
    reasons = {r["role"] + ":" + r["option"] for r in outcome["why"]}
    if matched:
        candidates = [i for i, b in enumerate(matched) if i not in keep and
                      (not b["open"] or b["margin"] > 0 or b["false"])]
        candidates.sort(key=lambda i: (not matched[i]["false"], matched[i]["open"],
                                       chain[i] not in reasons, matched[i]["margin"] or float("inf")))
        keep.update(candidates[:3])
    else:
        keep.update([i for i, step in enumerate(chain) if step in reasons][:3])
    parts = [f'<h3>Most common path · {int(outcome["chainCount"])} of {int(outcome["count"])}</h3>']
    if len(chain) > 5:
        parts.append(f'<details class="expand"><summary>Full path ({len(chain)} steps)</summary></details>')
    parts.append('<ol class="chain">')
    for i, step in enumerate(chain):
        role, _, option = step.partition(":")
        text = matched[i]["text"] if matched else choices.get(step)
        line = text or sentence(roles.get(role, words(role)), words(option))
        fold = ' class="extra"' if len(chain) > 5 and i not in keep else ""
        mark = "<small>Hidden</small> " if matched and not matched[i]["open"] else ""
        if matched and matched[i]["false"]:
            mark += "<small class=wrong>False belief</small> "
        parts.append(f'<li value="{i+1}"{fold}>{mark}{escape(line)}</li>')
    return "".join(parts) + "</ol>"


def ink(index, count):
    """Even hues, far apart for neighbours in a bar; hues that lie close differ in lightness."""
    step = next(k for k in range(max(1, round(count * .38)), count + 2) if gcd(k, count) == 1)
    place = index * step % count
    return f"oklch({(.86, .74, .64)[place % 3]} .125 {(175 + 360 * place / count) % 360:.1f})"


def detail(variant, outcome, roles, choices, runs):
    count = int(outcome["count"])
    sample = next((s for s in variant["samples"] if s["run"] == outcome.get("sampleRun")
                   and s["outcome"] == outcome["id"]), None)
    parts = [f'<div class="kicker">{escape(variant["label"])}</div>',
             f'<h2>{escape(outcome["label"])}</h2>', story(sample, roles),
             f'<h3>What set these {count} of {runs} runs apart?</h3>']
    if not outcome["why"]:
        parts.append("<p>No distinguishing choices reported.</p>")
    for row in outcome["why"]:
        line = row["text"] or sentence(roles.get(row["role"], words(row["role"])), words(row["option"]))
        pole = f' <small>{escape(row["pole"])}</small>' if row["axis"] and row["pole"] else ""
        parts.append(f'<div class="choice">{escape(line)}{pole}'
                     f'<b>{comparison(row, count, runs)}</b></div>')
    parts.append(path_cards(outcome, sample, roles, choices))
    return "".join(parts)


MEASURES = [
    ("connected", "Events that mattered"), ("beats", "All events"),
    ("distinctChains", "Different paths"), ("falseBeliefs", "False beliefs"),
    ("actedOnFalse", "Acts on false beliefs"), ("dealsKept", "Deals kept"),
    ("dealsTwisted", "Deals twisted"), ("dealsBroken", "Deals broken"),
    ("deaths", "Deaths"), ("raids", "Raids"),
]


def measures(variants):
    parts = ['<footer><h2>Is it noise?</h2><div class="metrics">']
    for variant in variants:
        parts.append(f'<div><b>{escape(variant["label"])}</b><dl>')
        for field, label in MEASURES:
            value = variant["measures"][field]
            number = f"{float(value):.1%}" if field == "connected" else f"{int(value):,}"
            parts.append(f"<dt>{label}</dt><dd>{number}</dd>")
        parts.append("</dl></div>")
    return "".join(parts) + "</div></footer>"


def render(lab):
    if lab.get("schemaKind") != "GodgameStoryLabV1":
        raise ValueError("schemaKind: expected GodgameStoryLabV1")
    variants = sorted(lab["variants"], key=lambda v: bool(v["set"]))
    runs = int(lab["runs"])
    roles = {r["role"]: r["label"] for r in lab["cast"]}
    labels = {}
    choices = {}
    for variant in variants:
        for outcome in variant["outcomes"]:
            labels.setdefault(outcome["id"], outcome["label"])
            for row in outcome["why"]:
                if row["text"]:
                    choices.setdefault(row["role"] + ":" + row["option"], row["text"])
        for sample in variant["samples"]:
            for beat in sample["beats"]:
                if beat["text"]:
                    choices.setdefault(beat["role"] + ":" + beat["option"], beat["text"])
    active = {o["id"] for v in variants for o in v["outcomes"] if o["count"]}
    order = [key for key in labels if key in active]
    label = escape(lab["label"])
    parts = ['<!doctype html><html lang="en"><meta charset="utf-8">',
             '<meta name="viewport" content="width=device-width,initial-scale=1">',
             f'<title>{label} · Story lab</title><style>{CSS}</style><body><main>',
             f'<header><div><div class="kicker">Godgame &nbsp; / &nbsp; Story lab</div>'
             f'<h1>{label}</h1></div><p>{int(lab["days"])} days · {runs} runs per version'
             f' · {float(lab["seconds"]):.1f} seconds</p></header>',
             '<nav aria-label="Endings">']
    for j, key in enumerate(order):
        color = ink(j, len(order))
        parts.append(f'<div style="--ink:{color}"><i></i>{escape(labels[key])}</div>')
    parts.append('</nav><div class="row headings"><span>Version</span>'
                 '<span>Choose a count to read the story</span><span>Biggest changes in runs</span></div>')
    baseline = {o["id"]: int(o["count"]) for o in variants[0]["outcomes"]} if variants else {}
    panels = []
    best = (-1, "")
    for i, variant in enumerate(variants):
        outcomes = {o["id"]: o for o in variant["outcomes"]}
        parts.append(f'<section class="row"><strong>{escape(variant["label"])}</strong><div class="bar">')
        moves = []
        for j, key in enumerate(order):
            outcome = outcomes.get(key)
            count = int(outcome["count"]) if outcome else 0
            delta = count - baseline.get(key, 0)
            if delta:
                moves.append((delta, key))
            if not count:
                continue
            target = f"v{i}o{j}"
            tip = f'{escape(labels[key])} · {count} of {runs}'
            parts.append(f'<button style="flex:{count}" data-index="{j}" aria-controls="{target}" '
                         f'aria-label="{tip}" title="{tip}" aria-pressed="false">{count}</button>')
            panels.append(f'<article id="{target}" hidden tabindex="-1">'
                          + detail(variant, outcome, roles, choices, runs) + "</article>")
            if i == 0 and any(s["run"] == outcome.get("sampleRun") and s["outcome"] == key
                              for s in variant["samples"]):
                score = len(outcome["chain"])
                if score > best[0]:
                    best = (score, target)
        changes = []
        for delta, key in sorted(moves, key=lambda pair: -abs(pair[0]))[:2]:
            sign = "+" if delta > 0 else "−"
            changes.append(f'{escape(labels[key])} <b>{sign}{abs(delta)}</b>')
        summary = " · ".join(changes) or ("Unchanged sheet" if not i else "No change")
        parts.append(f'</div><div class="moves">{summary}</div></section>')
    return "".join(parts + [f'<div id="stories" data-first="{best[1]}">'] + panels +
                   ["</div>", measures(variants), f"<script>{JS}</script></main></body></html>"])


JS = """
const buttons = [...document.querySelectorAll('button')];
const legend = document.querySelectorAll('nav div');
function select(button, move) {
  document.querySelector('article:not([hidden])')?.setAttribute('hidden','');
  document.querySelector('button[aria-pressed=true]')?.setAttribute('aria-pressed','false');
  const panel = document.getElementById(button.getAttribute('aria-controls'));
  panel.hidden = false;
  button.setAttribute('aria-pressed','true');
  if (move) {
    panel.focus({preventScroll:true});
    window.scrollBy(0,panel.getBoundingClientRect().top-document.querySelector('nav').offsetHeight);
  }
}
for (const b of buttons) {
  const item = legend[b.dataset.index];
  b.style.background = item.style.getPropertyValue('--ink');
  b.onclick = () => select(b,true);
  b.onmouseenter = b.onfocus = () => item.classList.add('lit');
  b.onmouseleave = b.onblur = () => item.classList.remove('lit');
}
if (buttons.length) select(buttons.find(b => b.getAttribute('aria-controls') ===
  document.getElementById('stories').dataset.first) || buttons[0],false);
"""


CSS = """
:root{color-scheme:light dark;--paper:#f7f6f0;--card:white;--text:#202e32;--muted:#53646a;
 --line:#d9deda;--accent:#126b60;--tint:#e2f0eb}
@media(prefers-color-scheme:dark){
 :root{--paper:#151c20;--card:#20292e;--text:#f4f3eb;--muted:#bac8ca;
 --line:#405055;--accent:#89e2cb;--tint:#24403d}}
*{box-sizing:border-box}
body{margin:0;background:var(--paper);color:var(--text);font:16px/1.45 system-ui;
 overflow-wrap:anywhere;font-variant-numeric:tabular-nums}

main{max-width:1440px;margin:auto;padding:16px 3%}
header,.bar,.chain{display:flex;align-items:center}
header{justify-content:space-between;flex-wrap:wrap}
.kicker,.headings{font-size:12px;font-weight:700;color:var(--accent);letter-spacing:.06em;text-transform:uppercase}
h1,h2{font: bold 32px/1.15 Georgia,serif;margin:4px 0}
h3{margin:18px 0 8px}
p{margin:6px 0;color:var(--muted)}
nav{position:sticky;top:0;z-index:1;background:var(--paper);display:grid;
 grid-template-columns:repeat(4,1fr);gap:4px 10px;padding:10px 0;border-bottom:1px solid var(--line)}
nav div{display:flex;align-items:center;gap:6px;font-size:13px}
.lit{background:var(--ink);color:#111;border-radius:6px}
i{background:var(--ink);color:#111;height:15px;width:15px;text-align:center;border-radius:50%;flex:none}
.row{display:grid;grid-template-columns:19% 46% 1fr;align-items:center;gap:14px;
 padding:6px 0;border-bottom:1px solid var(--line)}
section{font-size:14px}
.moves{font-size:12.5px;color:var(--muted)}
.moves b,button{white-space:nowrap;font-weight:bold}
.moves b,.choice b,.stories b{color:var(--accent)}
.bar{border-radius:5px;overflow:hidden}
button{border:0;padding:0;min-width:calc(1ch + 3px);height:29px;color:#111;font:700 12px system-ui;cursor:pointer;
 box-shadow:inset 1px 0 #0003}
button:is(:hover,:focus-visible,[aria-pressed=true]){box-shadow:inset 0 4px #111,inset 0 -4px #111}
article,.metrics>div{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:22px;margin:14px 0}
article:focus{outline:none}
.stories,.metrics{display:grid;grid-template-columns:1fr 1fr;gap:28px}
.stories p{margin-bottom:14px;line-height:1.6;color:var(--text)}
.stories b{white-space:nowrap;font-size:14px}
.stories em{color:var(--muted)}
.stories .key{font-size:13px;color:var(--muted);margin-bottom:8px}
small{display:inline-block;border-radius:5px;padding:1px 5px;font-weight:600;
 font-size:12px;background:var(--tint);color:var(--accent);vertical-align:middle}
.wrong{color:#542608;background:#ffd9a5}
summary{cursor:pointer;color:var(--accent);font-weight:600}
.choice{padding:8px 0;border-bottom:1px solid var(--line)}
.choice b{display:block;font-size:14px}
.chain{align-items:stretch;flex-wrap:wrap;gap:10px;padding:0;list-style-position:inside}
.chain li{background:var(--paper);border-radius:8px;padding:10px;font-size:14px;flex:1 1 180px}
.chain li::marker{color:var(--accent);font-weight:bold}
.expand:not([open])+.chain .extra{display:none}
.metrics{gap:10px}
.metrics{grid-template-columns:repeat(auto-fit,minmax(min(100%,260px),1fr));font-size:14px}
dl{display:grid;grid-template-columns:1fr auto;color:var(--muted);gap:4px;margin-bottom:0}
dd{text-align:right;margin:0}

@media(max-width:1100px){
 nav{grid-template-columns:repeat(3,1fr)}
 .row{grid-template-columns:20% 45% 1fr;gap:8px}
 button{font-size:10px}
}
@media(max-width:780px){
 h1,h2{font-size:26px}
 .stories,.row{display:block}
 nav{grid-template-columns:repeat(2,1fr);max-height:26vh;overflow:auto}
 nav div{font-size:12px}
 .headings span:not(:nth-child(2)){display:none}
 .bar{margin:5px 0}
 button{height:34px}
 article{padding:14px}
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("lab", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    try:
        data = json.loads(args.lab.read_text(encoding="utf-8-sig"))
        page = render(data)
    except (ValueError, KeyError, TypeError, OSError) as error:
        parser.error(f"{args.lab}: report: {error}")
    args.out.write_text(page, encoding="utf-8")


if __name__ == "__main__":
    main()
