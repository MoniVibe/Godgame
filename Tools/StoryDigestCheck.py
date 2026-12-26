"""Run with Python. Pass an optional HTML path to keep the synthetic report."""
import sys
sys.dont_write_bytecode = True

from html.parser import HTMLParser
from pathlib import Path
import unittest

from StoryDigest import render


AWKWARD = '"<smith>" & \'friends\' </script><img src=x>'
LONG = "A rumour about " + "a very distant village " * 30 + "beyond the hills."
ENDINGS = [("alone", "Sole ruler"), ("shared", "Joint rule"), ("flight", "Exile"),
           ("strings", "Puppet king"), ("vacant", "Empty throne")]


def fixture():
    lab = dict(schemaKind="GodgameStoryLabV1", sheet="test", label="The twin emperors",
               days=180, runs=100, seconds=8.4, variants=[],
               cast=[dict(role="kin", label="The brother"), dict(role="worker", label="The smith")])
    for name, label, counts in [
            ("rich", "Double the purse", [12, 53, 7, 27, 1]),
            ("as-written", "The original pact", [31, 45, 8, 16, 0]),
            ("open", "Both know the smith", [5, 76, 4, 9, 6])]:
        variant = dict(id=name, label=label, set={} if name == "as-written" else {name: True},
                       outcomes=[], samples=[], measures=dict(
                           beats=2500, connected=.72, falseBeliefs=35, actedOnFalse=18,
                           dealsKept=54, dealsTwisted=12, dealsBroken=6, deaths=40,
                           raids=9, distinctChains=23))
        lab["variants"].append(variant)
        for run, ((ending, title), count) in enumerate(zip(ENDINGS, counts)):
            here, elsewhere = min(count, 24) / (count or 1), 6 / (100 - count)
            why = dict(role="kin", option="withhold", text="The brother kept the smith to himself.",
                       axis="good", pole="Cruel", here=here, elsewhere=elsewhere,
                       lift=here / elsewhere)
            path = ["kin:wanted-power", "kin:withhold", "worker:refused-the-order"]
            variant["outcomes"].append(dict(id=ending, label=title, count=count,
                why=[why] if count else [], chain=path if count else [],
                chainCount=count // 2, sampleRun=run))
            if not count or run == 2:
                continue
            beats = []
            for n, (day, text, visible, mistaken, mattered) in enumerate([
                    (1, "asked the court for a new heart.", True, False, True),
                    (3, "kept the smith to himself.", False, False, True),
                    (3, "heard " + AWKWARD, False, False, False),
                    (5, "sent riders to an abandoned forge.", True, True, True),
                    (6, LONG, True, False, False)]):
                beats.append(dict(n=n, day=day, role="kin", who="Ivo", option=f"act{n}",
                                  text="Ivo " + text, axis="good", pole="Cruel", margin=3, cause=n-1,
                                  open=visible, false=mistaken, mattered=mattered))
            variant["samples"].append(dict(run=run, outcome=ending, beats=beats,
                people=[dict(role="kin", name="Ivo", soul="Cruel", end="Alive")]))
        if name == "rich":
            variant["outcomes"].reverse()
    return lab


class Structure(HTMLParser):
    def __init__(self, page):
        super().__init__()
        self.tags = {}
        self.stack = []
        self.feed(page)
        self.close()

    def handle_starttag(self, tag, attrs):
        self.tags.setdefault(tag, []).append(dict(attrs))
        if tag not in ("meta", "input"):
            self.stack.append(tag)

    def handle_endtag(self, tag):
        assert self.stack.pop() == tag, tag


class DigestCheck(unittest.TestCase):
    def test_structure(self):
        page = render(fixture())
        tree = Structure(page)
        self.assertFalse(tree.stack)
        tags = tree.tags
        self.assertEqual(len(tags["section"]), 3)
        targets = [b["aria-controls"] for b in tags["button"]]
        self.assertEqual(len(set(targets)), 14)
        self.assertEqual(targets, [a["id"] for a in tags["article"]])
        self.assertLess(page.index("The original pact"), page.index("Double the purse"))
        self.assertEqual(tags["button"][0]["data-index"], tags["button"][4]["data-index"])
        self.assertIn("24 of 31 here · 6 of 69 elsewhere", page)
        self.assertIn("The brother kept the smith to himself.", page)
        self.assertIn("Run 0", page)
        self.assertEqual(page.count("No sample saved"), 3)
        self.assertEqual(len(tags["nav"]), 1)
        self.assertIn("Sole ruler <b>−19", page)
        self.assertIn("8.4 seconds", page)
        self.assertIn("Ivo (the brother)", page)
        self.assertLess(page.index("The whole story"), page.index("What set these"))
        public = page.split("What a god would have seen</h3>")[1].split("</div>")[0]
        self.assertNotIn("<em>", public)
        self.assertIn("False belief", public)
        self.assertIn("72.0%", page)
        self.assertEqual(len(tags["details"]), 22)
        self.assertIn("False belief", page)
        self.assertIn("<em>", page)
        self.assertIn(LONG, page)
        self.assertNotIn("kin:withhold", page)

    def test_empty_and_long_path(self):
        lab = fixture()
        for variant in lab["variants"]:
            variant["outcomes"].append(dict(id="unused", label="Never happened", count=0, why=[]))
        outcome = lab["variants"][1]["outcomes"][0]
        outcome["chain"] *= 9
        page = render(lab)
        self.assertNotIn("Never happened", page)
        self.assertIn("Full path (27 steps)", page)
        self.assertIn('class="extra"', page)

    def test_escape(self):
        lab = fixture()
        lab["label"] = lab["cast"][0]["label"] = AWKWARD
        lab["variants"][0]["outcomes"][0]["label"] = AWKWARD
        page = render(lab)
        self.assertNotIn(AWKWARD, page)
        self.assertIn("&quot;&lt;smith&gt;&quot; &amp; &#x27;friends&#x27;", page)
        tags = Structure(page).tags
        self.assertNotIn("img", tags)
        self.assertEqual(tags["script"], [{}])
        self.assertFalse(any("src" in a or "href" in a for group in tags.values() for a in group))

    def test_no_comparison(self):
        lab = fixture()
        lab["variants"][0]["outcomes"][0]["count"] = 100
        self.assertIn("100 of 100 here</b>", render(lab))


if __name__ == "__main__":
    if len(sys.argv) == 2 and sys.argv[1].endswith(".html"):
        Path(sys.argv.pop()).write_text(render(fixture()), encoding="utf-8")
    unittest.main()
