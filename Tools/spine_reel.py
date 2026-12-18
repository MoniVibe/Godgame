"""Assemble the three uncut Living Spine takes at normal speed on Windows."""
from pathlib import Path
import argparse
import json
import math
import os
import re
import subprocess

from capture import FPS, encoder, verify_movie


def make_reel(prefix, output):
    exe = encoder()
    cmd = [exe, "-nostdin", "-hide_banner", "-loglevel", "error", "-n"]
    views, fx, builds, origins = [], [], set(), set()
    wake = "Skeleton and skin matched" in Path(str(prefix) + "ocean", "Unreal.log").read_text(encoding="utf8", errors="replace")
    duration, portrait = (24, 0) if wake else (22, 7)
    marker = "Skeleton and skin matched 120 samples" if wake else "held=1"
    for i, (name, title, color) in enumerate([
        ("ocean", "Open ocean", "71dcf2"),
        ("reef", "Coral reef", "ffbb83"),
        ("river", "Underground river", "c7afff"),
    ]):
        root = Path(str(prefix) + name)
        info = json.loads((root / "take.json").read_text())
        log = (root / "Unreal.log").read_text(encoding="utf8", errors="replace")
        rows = [dict(re.findall(r"(\w+)=([\w.]+)", line))
                for line in log.splitlines() if "Spine route=" + name + " " in line]
        if (not rows or info["frame_count"] != duration * FPS or info["fps"] != FPS
                or info["size"] != [960, 720] or rows[-1]["gen"] != "96"
                or marker not in log or "Result={Success} Name={Offscreen}" not in log):
            raise ValueError(f"Not a completed {duration}-second spine take: {root}")
        builds.add(info["build"])
        origins.add((rows[0]["genome"], rows[0]["seed"]))
        cmd += ["-i", str(root / "Genesis.mp4")]
        views.append(f"[{i}:v]scale=640:480:flags=lanczos[v{i}]")
        fx.append(f"drawbox=x={i*640+22}:y=123:w=40:h=4:color=0x{color}:t=fill")
        fx.append(f"drawtext=fontfile=georgia.ttf:text='{title}':fontsize=32:x={i*640+78}:y=109:fontcolor=0x{color}")
        if wake:
            row = rows[-1]
            text = f"{row['rings']} segments     {float(row['length']):.2f}x length     {float(row['steer']):.2f}x turn rate"
            fx.append(f"drawtext=fontfile=segoeui.ttf:text='{text}':fontsize=23:x={i*640+24}:y=676:fontcolor=0xd3e5e8")
            continue
        for j, row in enumerate(rows):
            start = .65 + math.sqrt(int(row["gen"]) / 96) * (portrait-1.6) if j else 0.
            end = .65 + math.sqrt(int(rows[j+1]["gen"]) / 96) * (portrait-1.6) if j+1 < len(rows) else duration
            text = f"{row['rings']} segments     {float(row['length']):.2f}x length     {float(row['steer']):.2f}x turn rate"
            fx.append(f"drawtext=fontfile=segoeui.ttf:text='{text}':fontsize=23:x={i*640+24}:y=676:fontcolor=0xd3e5e8:enable='gte(t,{start})*lt(t,{end})'")
    if len(builds) != 1 or len(origins) != 1:
        raise ValueError("The build, seed and founder must match")
    title = "Follow the head" if wake else "The living spine"
    fx.append(f"drawtext=fontfile=georgia.ttf:text='{title}':fontsize=46:x=24:y=20:fontcolor=0xfff3d4")
    if wake:
        phases = [(a + offset, b + offset, stage + "   /   " + cue)
                  for stage, offset in [("SKELETON", 0), ("SKIN", 12)]
                  for a, b, cue in [(0, 3, "PURSUIT"), (3, 4.2, "SIDEWAYS PUSH"), (4.2, 12, "RECOVERY AND CHASE")]]
    else:
        phases = [(0, 1.3, "ONE ANCESTOR"), (1.3, 7, "96 GENERATIONS   /   3 HABITATS"),
                  (7, 17, "SAME SHALLOWS   /   PURSUIT"), (17, 22, "SAME SHALLOWS   /   STRIKE")]
    for start, end, phase in phases:
        fx.append(f"drawtext=fontfile=segoeuib.ttf:text='{phase}':fontsize=22:x=w-tw-26:y=37:fontcolor=0x81e8ce:enable='gte(t,{start})*lt(t,{end})'")
    fx.append("drawbox=x=24:y=81:w=1872:h=1:color=0x35525d:t=fill")
    for x in (638, 1278):
        fx.append(f"drawbox=x={x}:y=160:w=4:h=480:color=0x091923:t=fill")
    caption = ("Same chase replayed with skin at 12 seconds     /     Sideways push at 3 and 15 seconds" if wake
               else "Length and turning multipliers relative to the ancestor     /     Traits sampled every 12 generations")
    fx.append(f"drawtext=fontfile=segoeui.ttf:text='{caption}':fontsize=19:x=24:y=734:fontcolor=0x88a9b4")
    graph = ";".join(views) + ";[v0][v1][v2]hstack=inputs=3,pad=1920:780:0:160:0x091923," + ",".join(fx)
    cmd += ["-filter_complex", graph, "-c:v", "libx264", "-crf", "17", "-preset", "fast",
            "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(output)]
    subprocess.run(cmd, check=True, cwd=Path(os.environ["WINDIR"]) / "Fonts",
                   creationflags=subprocess.CREATE_NO_WINDOW)
    verify_movie(exe, output, duration * FPS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    make_reel(args.prefix.resolve(), args.output.resolve())
