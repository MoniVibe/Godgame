"""Capture a new offscreen take of the native Godgame development build."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import uuid

PROJECT = Path(__file__).resolve().parents[1]
PLAYER = PROJECT.parent / "FirstLight/Windows/Godgame"
FPS = 30


def encoder():
    exe = shutil.which("ffmpeg")
    if not exe:
        import imageio_ffmpeg
        exe = imageio_ffmpeg.get_ffmpeg_exe()
    return exe


def verify_movie(ffmpeg, movie, expected):
    # Decode the finished file before releasing the only lossless frame sequence.
    check = subprocess.run([ffmpeg, "-nostdin", "-v", "error", "-xerror", "-nostats",
                            "-progress", "pipe:1", "-i", str(movie), "-map", "0:v:0",
                            "-f", "null", "-"], check=True, capture_output=True, text=True,
                           creationflags=subprocess.CREATE_NO_WINDOW)
    fields = dict(line.split("=", 1) for line in check.stdout.splitlines() if "=" in line)
    if fields.get("progress") != "end" or int(fields.get("frame", 0)) != expected:
        raise RuntimeError(f"Incomplete movie, keeping source frames for {movie}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, choices=range(121), default=0, metavar="0..120",
                        help="0 for a PNG only, otherwise also make a 30 fps MP4")
    parser.add_argument("--size", default="1600x900")
    parser.add_argument("--hour", type=float, default=9)
    parser.add_argument("--showcase", action="store_true", help="Cast, sling, heal and hasten")
    parser.add_argument("--orbit", action="store_true")
    parser.add_argument("--clean", action="store_true", help="Hide HUD including screen-space effects")
    parser.add_argument("--output", type=Path, help="New directory for this take")
    parser.add_argument("--editor", type=Path, help="Use UnrealEditor-Cmd.exe -game with the compiled project instead")
    parser.add_argument("--planet", action="store_true", help="Capture Genesis flight instead of the village")
    parser.add_argument("--years", type=int, choices=range(1,51), help="Years to advance in year or before observing wolfkin")
    parser.add_argument("--wolf", type=int, nargs=2, metavar=("BIRTH_ROUTE_KEY","BIRTH_ID"), help="Select a recorded birth for wolfkin")
    parser.add_argument("--wolf-kin", type=int, help="Follow child N, or living descendant N for a negative index")
    parser.add_argument("--wolf-seconds", type=float, help="Advance real simulation seconds before following a wolf")
    parser.add_argument("--observe", choices=("grazers","hunters"), help="Open the wolf view's local observatory")
    parser.add_argument("--wolf-daylight", action="store_true", help="Advance the planet to the brightest local hour for this wolf")
    parser.add_argument("--remove-wolves", action="store_true", help="Apply the live wolf removal at the start of the year view")
    parser.add_argument("--profile", action="store_true", help="Render without screenshot readback and write per-frame timings")
    parser.add_argument("--keep-frames", action="store_true", help="Retain the source PNG sequence after export")
    parser.add_argument("--lighting", choices=("noon","gold","storm","aurora","study"), help="Homecoming visual review only. Study repeats the flight in four lighting rigs.")
    parser.add_argument("--souls", type=int, choices=range(1,101), default=1, metavar="1..100", help="Temperament or family seed")
    parser.add_argument("--phase", type=float, default=0, help="Start fraction from orbit (0) to ground (1)")
    parser.add_argument("--seed", type=int)
    parser.add_argument("--epochs", action="store_true", help="Compare the two Genesis histories")
    parser.add_argument("--system", action="store_true", help="Show the Aurum planetary survey")
    parser.add_argument("--world", type=int, choices=range(1,10), help="Visit an orbit from the survey")
    parser.add_argument("--power", type=float, help="Stellar luminosity multiplier from 0.1 to 4")
    parser.add_argument("--age", type=float, help="System age in millions of years, 0 to 10000")
    parser.add_argument("--tour", type=int, choices=range(1,10), help="Start at star and fly to planet number")
    parser.add_argument("--day", type=float, help="Orbital date in Earth days")
    parser.add_argument("--evolve", action="store_true", help="Time-lapse the survey from formation to --age")
    parser.add_argument("--survey", action="store_true", help="Show the comparison strip")
    parser.add_argument("--watch", choices=("land","landsheet","landtwo","landrival","landnew","landday","landdusk","landnight","landclose","landwide","landhud","landfire","memory","iceage","homecoming","firstday","portrait","stalk","bloodline","depths","genome","inheritance","shorewalk","pond","cambrian","breath","birth","sculpt","mooncast","witness","moonfall","moonring","twilight","oasis","exodus","lineage","stay","diverge","rivals","tide","landfall","blessing","ripple","lunar","solar","rise","tides","chart","impact","storm","aurora","wildlife","rookery","fangs","nursery","bloodwater","bloodwaterclose","bloodland","bloodlandclose","bloodscar","wakeocean","wakereef","wakeriver","spineocean","spinereef","spineriver","schoolhunt","schoolhuntclose","refuge","refugeclose","rivalhunt","rivalhuntclose","shallows","prospect","flight","rock","moonwalk","tunnel","dig3d","mine","quarry","belt","moonmine","corona","disc","materials","ecology","anatomy","migration","year","wolves","wolfkin","forest","grove","transplant","biomes","minerals","population","volcano","crater","folk","folkatlas","folkcircles","folkcircleshouse","folkcirclesfar","folkfollow","folkhover","folkweb","folkhouse","folkmind","folktour","folkcircles2","folkself","folksoul","folkdrift","folkhistory"), help="Visit a weather or habitat site")
    parser.add_argument("--source-world", type=int, choices=range(1,10), help="Harvest a ripe seed here before transplanting")
    parser.add_argument("--aid", choices=("rain","compost","warm","cool"), action="append", default=[])
    parser.add_argument("--watershed", action="store_true", help="Watch a fixed region in Twin Worlds")
    args = parser.parse_args()
    if args.watershed:
        args.epochs=True
    if args.evolve and (not args.survey or args.world or args.seconds==0 or args.phase):
        parser.error("--evolve needs --survey, a positive --seconds duration and no world or phase")
    if args.years and args.watch not in ("year","wolfkin"):
        parser.error("--years requires --watch year or wolfkin")
    if args.remove_wolves and args.watch!="year":
        parser.error("--remove-wolves requires --watch year")
    if (args.wolf or args.wolf_kin is not None or args.wolf_daylight or args.observe) and args.watch!="wolfkin":
        parser.error("Wolf options require --watch wolfkin")
    if args.wolf and not (0 <= args.wolf[0] < 2**32 and 0 < args.wolf[1] < 2**31):
        parser.error("Expected a route key and positive birth ID")
    if args.wolf_kin is not None and not 0 < abs(args.wolf_kin) < 2**31:
        parser.error("Expected a nonzero relative index")
    if args.lighting and args.watch!="homecoming":
        parser.error("--lighting requires --watch homecoming")
    if args.lighting=="study" and (not args.seconds or args.seconds%2 or args.phase):
        parser.error("The four-part study needs an even number of seconds and phase zero")
    if args.souls!=1 and args.watch not in ("firstday","portrait","stalk","bloodline","homecoming"):
        parser.error("--souls requires --watch firstday, portrait, stalk, bloodline or homecoming")
    if args.watch and (not args.world or args.survey or args.tour or args.epochs or (args.phase and args.watch not in ('migration','birth','sculpt','homecoming'))):
        parser.error("--watch requires --world and its own camera")
    if bool(args.source_world) != (args.watch=="transplant") or (args.source_world and args.source_world==args.world):
        parser.error("transplant requires a distinct --source-world")
    if args.aid and args.watch not in ("forest","grove","transplant"):
        parser.error("garden aid requires a forest, grove or transplant take")
    if len(set(args.aid))!=len(args.aid) or {"warm","cool"}.issubset(args.aid):
        parser.error("Choose each aid once and a single temperature direction")
    if args.wolf_seconds is not None and (args.watch!="wolfkin" or not 0 <= args.wolf_seconds <= 86400 or args.wolf_daylight):
        parser.error("--wolf-seconds requires wolfkin and 0 to 86400 seconds without --wolf-daylight")
    if args.watch=="crater":
        args.epochs=True
        args.phase=1
    if args.tour:
        if args.world or args.survey or args.epochs:
            parser.error("--tour is a separate camera path")
        args.world = args.tour
    if args.day is not None or args.survey:
        args.system = True
    if args.world or args.power is not None or args.age is not None:
        args.system = True
    if args.system:
        args.planet = True
        if args.epochs and not args.world:
            parser.error("Select --world to compare epochs for a system planet")
        if args.age is not None and not 0 <= args.age <= 10000:
            parser.error("--age must be between 0 and 10000 Myr")
        if args.power is not None and not 0.1 <= args.power <= 4:
            parser.error("--power must be between 0.1 and 4")
    if args.epochs:
        args.planet = True
    if not 0 <= args.phase <= 1:
        parser.error("Expected --phase between 0 and 1")
    scene = "Genesis" if args.planet else "Hearthmere"
    w, h = map(int, args.size.lower().split("x"))
    if not (640 <= w <= 3840 and 360 <= h <= 2160 and w % 2 == h % 2 == 0 and 0 <= args.hour < 24):
        parser.error("Use even dimensions from 640x360 through 3840x2160 and an hour from 0 to <24")
    count = max(1, args.seconds * FPS)
    exe = args.editor.resolve() if args.editor else PLAYER / "Binaries/Win64/Godgame.exe"
    saved = (PROJECT if args.editor else PLAYER) / "Saved"
    if not exe.is_file():
        raise FileNotFoundError(exe)
    ffmpeg = encoder() if args.seconds and not args.profile else None
    if not args.profile and shutil.disk_usage(saved.parent).free < count * w * h * 4 + 512_000_000:
        raise RuntimeError("Not enough space for this take's frames. Reduce --size or --seconds.")
    uid = uuid.uuid4().hex
    frames = saved / "HearthTakes" / uid
    if frames.exists() or frames.is_symlink():
        raise FileExistsError(frames)
    out = (args.output or PROJECT.parent / "Captures" / (time.strftime("%Y%m%d-%H%M%S-") + uid[:6])).resolve()
    out.mkdir(parents=True, exist_ok=False)
    log = out / "Unreal.log"
    cmd = [str(exe)]
    if args.editor:
        cmd += [str(PROJECT / "Godgame.uproject"), "-game"]
    cmd.append("/Game/Hearth/" + scene)
    if args.planet:
        if args.system:
            cmd.append("-StarAtlas")
            if args.watch:
                cmd.append(f"-WatchSky={args.watch}")
                if args.years:
                    cmd.append(f"-RangeYears={args.years}")
                if args.wolf:
                    cmd.extend([f"-WolfHome={args.wolf[0]}", f"-WolfNative={args.wolf[1]}"])
                if args.wolf_kin is not None:
                    cmd.append(f"-WolfKin={args.wolf_kin}")
                if args.wolf_seconds is not None:
                    cmd.append(f"-WolfSeconds={args.wolf_seconds}")
                if args.wolf_daylight:
                    cmd.append("-WolfDaylight")
                if args.observe:
                    cmd.append(f"-TrailScope={args.observe}")
                if args.remove_wolves:
                    cmd.append("-RemoveWolves")
                if args.watch in ("firstday","portrait","stalk","bloodline","homecoming"):
                    cmd.append(f"-SoulSet={args.souls}")
                if args.source_world:
                    cmd.append(f"-HarvestWorld={args.source_world}")
                cmd.extend("-Garden"+aid for aid in args.aid)
            if args.tour:
                cmd.append("-SystemFlight")
            if args.survey:
                cmd.append("-SurveyStrip")
                if args.evolve:
                    cmd.append("-EvolveSurvey")
            if args.day is not None:
                cmd.append(f"-SystemDay={args.day}")
            if args.world:
                cmd.append(f"-VisitOrbit={args.world}")
            if args.power is not None:
                cmd.append(f"-StarPower={args.power}")
            if args.age is not None:
                cmd.append(f"-StarAge={args.age}")
        if args.epochs:
            cmd.append("-TwinWorlds")
            if args.watershed:
                cmd.append("-Watershed")
        cmd.append(f"-PlanetPhase={args.phase}")
        if args.seed is not None:
            cmd.append(f"-PlanetSeed={args.seed}")
    if args.lighting:
        cmd.append("-HearthLighting="+args.lighting)
    cmd += ["-RenderOffscreen", "-unattended", "-NoSound", "-NoSplash", "-nop4", "-windowed",
            "-ForceRes", f"-ResX={w}", f"-ResY={h}", "-NoVSync", "-NoScreenMessages",
            f"-HearthTake={uid}", f"-HearthFrames={count}", f"-HearthHour={args.hour}",
            "-ExecCmds=Automation RunTests Godgame.Media.Offscreen", "-TestExit=Automation Test Queue Empty",
            f"-abslog={log}"]
    if args.profile:
        cmd[cmd.index("-ExecCmds=Automation RunTests Godgame.Media.Offscreen")] = "-ExecCmds=t.MaxFPS 0,Automation RunTests Godgame.Media.Offscreen"
    for name in ("clean", "orbit", "showcase", "profile"):
        if getattr(args, name):
            cmd.append("-Hearth" + name.capitalize())
    print(f"Taking {count} frames in {out}", flush=True)
    result = subprocess.run(cmd, cwd=exe.parent, creationflags=subprocess.CREATE_NO_WINDOW,
                            stdout=subprocess.DEVNULL, timeout=180 + count * 3)
    report = log.read_text(encoding="utf-8", errors="replace")
    if "Failed to compile Material /Game/Hearth/" in report or result.returncode or "Result={Success} Name={Offscreen}" not in report or f"Hearth capture complete: {count} frames" not in report:
        raise RuntimeError(f"Unreal capture failed, inspect {log}")
    if args.profile:
        rows = [dict(field.split("=", 1) for field in line.partition("FrameCost ")[2].split())
                for line in report.splitlines() if "FrameCost frame=" in line]
        if [int(row["frame"]) for row in rows] != list(range(count)):
            raise RuntimeError("Incomplete frame profile")
        with (out / "Frames.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
            writer.writeheader()
            writer.writerows(rows)
        print(out)
        return
    if args.epochs:
        rows = [dict(pair.split("=", 1) for pair in line.partition("Geology ")[2].split())
                for line in report.splitlines() if "Geology Myr=" in line]
        if not rows or len(rows) % 2:
            raise RuntimeError("Missing paired geology readings")
        with (out / "Survey.csv").open("w", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerow(["million_years", "planet", "impacts", "land_pct", "highland_pct",
                             "moist_lowland_pct", "marked_pct", "sea_m", "water_error_m", "rock_error_m",
                             "river_cells", "lake_cells", "delta_cells", "lake_km3", "max_incision_m"])
            for i, row in enumerate(rows):
                if int(row["side"]) != i % 2 or row["Myr"] != rows[i - i % 2]["Myr"]:
                    raise RuntimeError("Unmatched epochs in capture")
                writer.writerow([row["Myr"], "AB"[i % 2], row["hits"], row["land"], row["high"],
                                 row["moist"], row["scar"], row["sea"], row["water_error"], row["rock_error"],
                                 row["river_cells"], row["lake_cells"], row["delta_cells"], row["lake_km3"], row["max_incision_m"]])
    for i in range(count):
        path = frames / f"view_{i:05}.png"
        with path.open("rb") as f:
            head = f.read(24)
        if head[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", head[16:24]) != (w, h):
            raise RuntimeError(f"Unexpected resolution or missing image: {path}")
    poster = count - 1 if args.epochs else min(count - 1, 2 * FPS if args.showcase else count // 2)
    stills = [(poster, out / (scene + ".png"))]
    if args.epochs and count > 1:
        stills.append((0, out / "Start.png"))
    for index, image in stills:
        source = frames / f"view_{index:05}.png"
        shutil.copyfile(source, image)
        if image.read_bytes() != source.read_bytes():
            raise RuntimeError(f"Image copy failed, keeping source frames for {image}")
    sound = frames / "Chimes.wav"
    if ffmpeg:
        audio = ["-i", str(sound), "-c:a", "aac", "-b:a", "96k"] if sound.is_file() else ["-an"]
        subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-xerror", "-n", "-framerate", str(FPS),
                        "-i", str(frames / "view_%05d.png"), *audio, "-frames:v", str(count), "-c:v", "libx264",
                        "-preset", "fast", "-crf", "16", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
                        str(out / (scene + ".mp4"))], check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        if not args.keep_frames:
            verify_movie(ffmpeg, out / (scene + ".mp4"), count)
    with (PROJECT / "Binaries/Win64/UnrealEditor-Godgame.dll" if args.editor else exe).open("rb") as f:
        build = hashlib.file_digest(f, "sha256").hexdigest()
    (out / "take.json").write_text(json.dumps(dict(build=build, arguments=sys.argv[1:], size=[w, h], fps=FPS,
                                          frame_count=count, poster=poster, raw=str(frames) if args.keep_frames else None,
                                          take_id=uid, chimes=sound.is_file()), indent=2))
    if not args.keep_frames:
        if frames.resolve(strict=True) != frames:
            raise RuntimeError(f"Unexpected capture directory, keeping frames in {frames}")
        for i in range(count):
            (frames / f"view_{i:05}.png").unlink()
        if not any(frames.iterdir()):
            frames.rmdir()
    print(out)


if __name__ == "__main__":
    main()
