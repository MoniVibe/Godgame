"""Lay out native Unreal clay captures and assemble a two-view motion reel."""
import argparse
import csv
from pathlib import Path
import shutil
from statistics import median, quantiles
import subprocess
from capture import encoder, verify_movie

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("take", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
src, out = args.take.resolve(), args.output.resolve()
ffmpeg = encoder()
out.mkdir(parents=True, exist_ok=False)


def run(*cmd):
    subprocess.run([ffmpeg, "-hide_banner", "-nostdin", "-loglevel", "error", "-n", *cmd],
                   check=True, creationflags=subprocess.CREATE_NO_WINDOW)


def label(text, x, y, size=23, bold=True, color="242424"):
    face = "segoeuib" if bold else "segoeui"
    return (f"drawtext=fontfile='C\\:/Windows/Fonts/{face}.ttf':text='{text}'"
            f":fontsize={size}:x={x}:y={y}:fontcolor=0x{color}")


with (src/"Timing.csv").open() as file:
    records = list(csv.DictReader(file))
names = list(dict.fromkeys(r["Animal"] for r in records))
with (src/"Lineage.csv").open() as file:
    family = list(csv.DictReader(file))
if len(names) != 9 or len(family) != 4:
    raise ValueError("Incomplete clay take")

for path in ("Timing.csv", "Motion.csv", "Lineage.csv"):
    shutil.copyfile(src/path, out/path)
medians = {}
with (out/"Costs.csv").open("w", newline="") as result:
    table = csv.writer(result)
    table.writerow(["Animal", "LOD", "Instances", "TrianglesEach", "Samples",
                    "PoseMedianMs", "PoseP95Ms", "DrawMedianMs", "DrawP95Ms"])
    for name, lod, count in dict.fromkeys((r["Animal"], r["LOD"], r["Instances"]) for r in records):
        group = [r for r in records if (r["Animal"], r["LOD"], r["Instances"]) == (name, lod, count)]
        cells = [name, lod, count, group[0]["Triangles"], len(group)]
        for metric in ("PoseMs", "DrawMs"):
            data = [float(r[metric]) for r in group]
            cells.extend([f"{median(data):.4f}", f"{quantiles(data, n=100, method='inclusive')[94]:.4f}"])
        table.writerow(cells)
        if count == "1":
            medians[name, lod] = f"{float(cells[5]):.2f}  /  {float(cells[7]):.2f}"


def plate(filename, title, sub, tiles, cols, size):
    w, h = size, size * 5 // 8
    inputs, filters, layout = [], [], []
    for i, (name, suffix, caption) in enumerate(tiles):
        inputs.extend(["-i", src/f"{name}-{suffix}.png"])
        filters.append(f"[{i}:v]scale={w}:{h}:flags=lanczos,pad=iw:ih+54:0:0:color=0xf8f8f8,"
                       + label(caption, 15, h+15, 22) + f"[p{i}]")
        layout.append(f"{i % cols * (w+5)}_{i // cols * (h+59)}")
    filters.append("".join(f"[p{i}]" for i in range(len(tiles))) +
                   f"xstack=inputs={len(tiles)}:layout={'|'.join(layout)}:fill=0xf8f8f8,"
                   "pad=iw+56:ih+126:28:108:color=0xf8f8f8," +
                   label(title, 30, 16, 40) + "," + label(sub, 32, 69, 21, False, "545454"))
    run(*inputs, "-filter_complex", ";".join(filters), "-frames:v", "1", out/filename)


titles = {r["Name"]: ("Wolf 1    /    Founder" if int(r["Generation"]) == 0
          else f"{r['Name']}    /    G {int(r['Generation']):,}") for r in family}
for view, tag in enumerate(("Side", "ThreeQuarter")):
    plate(tag+".png", "Godgame    /    Grey clay", "Body study    +    " +
          ("Side profiles" if not view else "Three-quarter views") + "    /    Individually framed",
          [(n, f"R-0-{view}-000", titles.get(n, n)) for n in names], 3, 704)
    plate("Lineage"+tag+".png", "Wolf 1    /    Three futures", "Same camera scale    /    Haven and two first-litter transplants    /    5,000 generations",
          [(r["Name"], f"R-line-0-{view}-000", titles[r["Name"]] + f"     /     {float(r['DegreesC']):.1f} C") for r in family], 2, 880)
for j in range(3):
    tiles = [(n, f"{level}-0-1-000", titles.get(n, n)+"    /    "+quality+"     "+medians[n, quality])
             for n in names[j*3:j*3+3] for level, quality in (("R", "Review"), ("H", "Herd"))]
    plate(f"Detail{j+1}.png", "Review    /    Herd", "42,000 vs 3,200 triangles    /    Median CPU pose and GPU draw in ms per frame    /    Single animal",
          tiles, 2, 816)

if (src/f"{names[0]}-R-film-0-0-000.png").exists():
    parts = []
    rate = 30
    for i, name in enumerate(names):
        inputs, filters = [], []
        expected = 0
        for gait, repeats in enumerate((1, 3, 6)):
            for view in range(2):
                stem = f"{name}-R-film-{gait}-{view}-"
                frames = len(list(src.glob(stem+"???.png")))
                if frames <= 0:
                    raise ValueError(f"Missing gait {stem}")
                inputs += ["-framerate", str(rate), "-i", src/(stem+"%03d.png")]
            expected += frames*repeats
            action = (("Hover", "Cruise", "Burst") if name == "Fast swimmer" else
                      ("Stand", "Walk", "Sprint"))[gait]
            filters.append(f"[{2*gait}:v][{2*gait+1}:v]hstack=inputs=2,"
                           f"loop=loop={repeats-1}:size={frames}:start=0,setpts=N/{rate}/TB,"
                           "pad=1280:540:0:84:color=0xf8f8f8," +
                           label(f"{i+1:02d}     /     "+titles.get(name, name), 30, 23, 33) + "," +
                           label(action.upper(), "w-tw-32", 30, 22) + "," +
                           label("SIDE", 30, 502, 17) + "," + label("THREE-QUARTER", 670, 502, 17) +
                           f"[g{gait}]")
        filters.append("[g0][g1][g2]concat=n=3:v=1:a=0,format=yuv420p")
        part = out/f"{i+1:02d} {name}.mp4"
        run(*inputs, "-filter_complex", ";".join(filters), "-r", str(rate), "-c:v", "libx264",
            "-crf", "15", "-preset", "fast", "-movflags", "+faststart", part)
        verify_movie(ffmpeg, part, expected)
        parts.append((part, expected))
    playlist = out/"Clips.txt"
    playlist.write_text("".join(f"file '{p.name}'\n" for p, _ in parts))
    film = out/"Clay.mp4"
    run("-f", "concat", "-safe", "0", "-i", playlist, "-c", "copy", "-movflags", "+faststart", film)
    verify_movie(ffmpeg, film, sum(v for _, v in parts))

    # Compare matching phases with the same framing as the individual movies.
    group = out/"WolfFamily.mp4"
    inputs, filters = [], []
    for i, row in enumerate(family):
        idx = names.index(row["Name"])
        inputs.extend(["-i", parts[idx][0]])
        filters.append(f"[{i}:v]crop=640:400:0:84,pad=640:458:0:0:color=0xf8f8f8,"
                       + label(titles[row["Name"]], 24, 415, 24) + f"[p{i}]")
    filters.append("[p0][p1][p2][p3]xstack=inputs=4:layout=0_0|644_0|0_462|644_462:fill=0xf8f8f8,"
                   "pad=1324:1020:20:80:color=0xf8f8f8," +
                   label("Wolf 1    /    Three futures", 22, 18, 36) + "," +
                   label("Individually framed", "w-tw-22", 32, 20, False))
    run(*inputs, "-filter_complex", ";".join(filters), "-c:v", "libx264", "-crf", "15",
        "-pix_fmt", "yuv420p", "-movflags", "+faststart", group)
    verify_movie(ffmpeg, group, parts[0][1])
