"""Render a GodgameStoryLabV1 report as one offline page."""
import argparse
from html import escape
from itertools import groupby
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


def timeline(sample):
    if not sample:
        return "<p>No sample saved for this ending.</p>"
    names = {p["role"]: p["name"] for p in sample["people"]}
    parts = [f'<p>Run {int(sample["run"])}</p>',
             '<div class="filters"><label><input type="checkbox" class="open">'
             ' Only what a god would have seen</label>'
             '<label><input type="checkbox" class="all"> Include side events</label></div>']
    for day, beats in groupby(sorted(sample["beats"], key=lambda b: (b["day"], b["n"])),
                              key=lambda b: b["day"]):
        parts.append(f'<div class="day"><strong>Day {int(day)}</strong><ol>')
        for beat in beats:
            flags = []
            if not beat["open"]:
                flags.append("Hidden")
            if beat["false"]:
                flags.append("False belief")
            if not beat["mattered"]:
                flags.append("Side event")
            actor = beat["who"] or names.get(beat["role"], words(beat["role"]))
            line = sentence(actor, beat["text"] or words(beat["option"]))
            badges = "".join(f"<small>{flag}</small> " for flag in flags)
            parts.append(f'<li data-secret="{int(not beat["open"])}" '
                         f'data-side="{int(not beat["mattered"])}">{badges}{escape(line)}</li>')
        parts.append("</ol></div>")
    parts.append('<p class="empty">No events to show.</p>')
    return "".join(parts)


def detail(variant, outcome, roles, choices, runs):
    count = int(outcome["count"])
    label = escape(outcome["label"])
    parts = [f'<p class="kicker">{escape(variant["label"])} · {count} of {runs}</p>',
             f'<h2>{label}</h2>']
    if not count:
        return "".join(parts) + "<p>No runs ended this way.</p>"
    parts.append('<h3>What set these runs apart?</h3>')
    if not outcome["why"]:
        parts.append("<p>No distinguishing choices reported.</p>")
    for row in outcome["why"]:
        actor = roles.get(row["role"], words(row["role"]))
        line = sentence(actor, row["text"] or words(row["option"]))
        if row["pole"]:
            line = f'{line.rstrip(".")} because they were {row["pole"].lower()}.'
        parts.append(f'<div class="choice">{escape(line)}'
                     f'<b>{comparison(row, count, runs)}</b></div>')
    if outcome["chain"]:
        parts.append(f'<h3>Most common path · {int(outcome["chainCount"])} of {count}</h3>'
                     '<ol class="chain">')
        for step in outcome["chain"]:
            role, _, option = step.partition(":")
            actor = roles.get(role, words(role))
            text = choices.get((role, option)) or words(option)
            parts.append(f'<li>{escape(sentence(actor, text))}</li>')
        parts.append("</ol>")
    else:
        parts.append("<p>No path recorded.</p>")
    sample = next((s for s in variant["samples"] if s["run"] == outcome.get("sampleRun")
                   and s["outcome"] == outcome["id"]), None)
    parts.append("<h3>One story</h3>")
    parts.append(timeline(sample))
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
    order = {}
    choices = {}
    for variant in variants:
        for outcome in variant["outcomes"]:
            order.setdefault(outcome["id"], len(order))
            for row in outcome["why"]:
                if row["text"]:
                    choices[row["role"], row["option"]] = row["text"]
    label = escape(lab["label"])
    parts = ['<!doctype html><html lang="en"><meta charset="utf-8">',
             '<meta name="viewport" content="width=device-width,initial-scale=1">',
             f'<title>{label} · Story lab</title><style>{CSS}</style><body><main>',
             f'<header><div class="kicker">Godgame &nbsp; / &nbsp; Story lab</div>'
             f'<h1>{label}</h1><p>{int(lab["days"])} days &nbsp; · &nbsp; {runs} runs per version'
             f' &nbsp; · &nbsp; {float(lab["seconds"]):g} seconds</p></header>',
             '<h2>What came of it?</h2><p>Choose an ending to see why it happened.</p>']
    panels = []
    for i, variant in enumerate(variants):
        # A sample can name people specific to this version.
        local_choices = choices.copy()
        for sample in variant["samples"]:
            for beat in sample["beats"]:
                text = beat["text"].removeprefix(beat["who"] + " ")
                if text:
                    local_choices.setdefault((beat["role"], beat["option"]), text)
        outcomes = sorted(variant["outcomes"], key=lambda o: order[o["id"]])
        marker = ' <small>Unchanged</small>' if not variant["set"] else ""
        parts.append(f'<section><strong>{escape(variant["label"])}</strong>{marker}'
                     '<div class="bar" aria-hidden="true">')
        buttons = []
        for outcome in outcomes:
            j = order[outcome["id"]]
            key = f"v{i}o{j}"
            color = f"hsl({(165 + j * 137.508) % 360:.1f} 56% 67%)"
            count = int(outcome["count"])
            name = escape(outcome["label"])
            parts.append(f'<span title="{name} · {count}" style="background:{color};flex:{count}">'
                         f'<em>{j + 1}</em></span>')
            buttons.append(f'<button style="--ink:{color}" aria-controls="{key}" '
                           f'aria-pressed="false"><i>{j + 1}</i><span>{name}</span>'
                           f'<b>{count}</b></button>')
            panels.append(f'<article id="{key}" hidden tabindex="-1">'
                          + detail(variant, outcome, roles, local_choices, runs) + "</article>")
        parts.append(f'</div><div class="counts" style="--cols:{max(1,min(len(order),5))}">'
                     + "".join(buttons) + "</div></section>")
    return "".join(parts + panels + [measures(variants), f"</main><script>{JS}</script></body></html>"])


JS = """
const buttons = document.querySelectorAll('button');
function select(button, move) {
  for (const item of buttons) {
    const panel = document.getElementById(item.getAttribute('aria-controls'));
    panel.hidden = item !== button;
    item.setAttribute('aria-pressed', String(item === button));
    if (move && item === button) {
      panel.focus({preventScroll:true});
      panel.scrollIntoView();
    }
  }
}
for (const button of buttons) button.onclick = () => select(button, true);
document.querySelectorAll('.bar span').forEach((segment, i) => {
  segment.onclick = () => buttons[i].click();
});
select([...buttons].find(b => Number(b.querySelector('b').textContent)) || buttons[0], false);
for (const panel of document.querySelectorAll('article')) {
  const open = panel.querySelector('.open');
  if (!open) continue;
  const all = panel.querySelector('.all');
  open.onchange = all.onchange = () => {
    for (const day of panel.querySelectorAll('.day')) {
      for (const event of day.querySelectorAll('li')) {
        event.hidden = (open.checked && event.dataset.secret === '1') ||
                       (!all.checked && event.dataset.side === '1');
      }
      day.hidden = !day.querySelector('li:not([hidden])');
    }
    panel.querySelector('.empty').hidden = !!panel.querySelector('.day:not([hidden])');
  };
  open.onchange();
}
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
main{max-width:1080px;margin:auto;padding:36px 24px}
header{border-bottom:1px solid var(--line);padding-bottom:20px}
.kicker{font-weight:700;font-size:13px;letter-spacing:.09em;text-transform:uppercase;color:var(--accent)}
h1,h2{font: bold clamp(32px,5vw,54px)/1.12 Georgia,serif;margin:8px 0}
h2{font-size:29px;margin-top:24px}
h3{font-size:19px;margin:26px 0 8px}
p{margin:4px 0;color:var(--muted)}
section,article,.metrics>div{background:var(--card);border:1px solid var(--line);
 border-radius:14px;padding:15px 20px;margin-top:12px}
small{display:inline-block;border-radius:5px;padding:2px 6px;font-weight:600;
 font-size:12px;background:var(--tint);color:var(--accent);vertical-align:middle}
.bar{display:flex;margin:10px 0 8px;border-radius:6px;overflow:hidden}
.bar span,i{color:#101718;text-align:center;font:bold 12px/22px system-ui}
.bar span{min-width:0;overflow:hidden;white-space:nowrap;container-type:inline-size;cursor:pointer}
.bar em{font-style:normal}
@container (width < 18px){.bar em{visibility:hidden}}
.counts,.metrics{display:grid;gap:8px;grid-template-columns:repeat(var(--cols),minmax(0,1fr))}
button{cursor:pointer;font:inherit;font-size:14px;color:inherit;background:none;
 display:flex;align-items:center;gap:6px;border:1px solid var(--line);text-align:left;
 border-radius:8px;padding:7px;min-height:44px;overflow-wrap:anywhere}
button:hover,button[aria-pressed=true]{background:var(--tint);box-shadow:inset 0 0 0 2px var(--accent)}
i{background:var(--ink);flex:none;width:22px;border-radius:50%}
button b{margin-left:auto;font-size:17px}
article{padding:28px;scroll-margin:12px}
article:focus{outline:none}
article h2{margin-top:6px}
.choice{padding:10px 0;border-bottom:1px solid var(--line)}
.choice b{display:block;font-size:14px;color:var(--accent);margin-top:5px}
ol{list-style:none;padding:0;margin:0}
.chain,.filters{display:flex;flex-wrap:wrap;gap:12px 26px}
.chain li{position:relative;background:var(--paper);padding:12px;border-radius:8px;
 width:205px;max-width:100%;font-size:15px}
.chain li+li:before{content:'→';position:absolute;left:-21px;color:var(--muted)}
.filters{margin:10px 0;font-size:15px}
label{cursor:pointer;padding:6px 0}
input{width:18px;height:18px;vertical-align:middle;accent-color:var(--accent)}
.day{border-top:1px solid var(--line);padding:14px 0}
.day:not([hidden]){display:grid;grid-template-columns:86px 1fr}
.day strong{color:var(--accent)}
.day li{border-left:3px solid var(--line);padding:3px 12px;max-width:70ch}
.day li+li{margin-top:6px}
[data-side="1"]{color:var(--muted)}
.metrics{grid-template-columns:repeat(auto-fit,minmax(min(100%,260px),1fr));font-size:14px}
dl{display:grid;grid-template-columns:1fr auto;color:var(--muted);gap:4px;margin-bottom:0}
dd{text-align:right;margin:0}
@media(max-width:900px){.counts{grid-template-columns:repeat(3,minmax(0,1fr))}}
@media(max-width:640px){
 main{padding:20px 12px}
 section,article{padding:14px}
 .counts{grid-template-columns:repeat(2,minmax(0,1fr));gap:5px}
 button{padding:5px;font-size:13px}
 .chain{gap:22px}
 .chain li{width:100%}
 .chain li+li:before{content:'↓';top:-22px;left:12px}
 .day:not([hidden]){display:block}
 .filters{gap:0}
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
