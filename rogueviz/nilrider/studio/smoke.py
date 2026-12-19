"""Check a --qa build on a private Windows desktop with throwaway saves."""
import argparse
import csv
import json
from fractions import Fraction
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

import private_run
from capture_slice import extract

KEYS = {"esc": 27, "enter": 13, "space": 32, "back": 8, "down": 274, "right": 275, "end": 279,
        "up": 273, "left": 276, "home": 278, "tab": 9, "F1": 282, "F6": 287, "F8": 289, "F9": 290}


def encode(script):
    for op in script.split():
        if "=" in op:
            yield op.replace("=", " ")
        else:
            yield "key " + str(ord(op) if len(op) == 1 else KEYS[op])


def check(app, cwd, script):
    (cwd / "qa.txt").write_text("\n".join(encode(script)) + "\n", encoding="ascii")
    log = cwd / "qa.log"
    try:
        private_run.run([str(app), "-r", "1280x720", "-mvol", "0", "-svol", "0"], cwd, 110)
        assert log.read_text(encoding="utf-8").splitlines()[-1] == "done"
    except Exception:
        if log.exists():
            print(log.read_text(encoding="utf-8", errors="replace")[-600:])
        raise


def smoke(app, assets):
    with TemporaryDirectory(prefix="nil-check-") as temporary:
        cwd = Path(temporary)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", cwd / "DejaVuSans-Bold.ttf")
        for track in (2, 9, 10):
            check(app, cwd, f"t {track % 10} enter track={track} goal_cases=")
        # Menu and live input cases include the exact accidental combinations
        # from the recording. Inject only into this process's private SDL state.
        check(app, cwd, """
            panel=1 lang=1 mouse=0 depth=0 focus=99 esc panel=1
            down focus=116 enter panel=2 focus=49 s focus=50 w focus=49
            3 panel=6 preview=3 focus=99 esc panel=2 focus=51 esc panel=1 focus=116
            q panel=7 enter panel=1 up focus=108 l lang=0 l lang=1
            t 3 enter panel=0 track=3 zero= ready=1 centered=1
            hold=97 wait=4 release=97 advanced=80 ready=0
            hold=119 release=119 centered=0 c centered=1
            hold=119 release=119 r panel=0 ready=1 centered=1 zero= replay=0
            hold=276 wait=4 release=276 advanced=80 ready=0
            esc panel=1 focus=99 miss=113 focus=99 click=1 panel=1
            hover=116 focus=116 click=1 panel=2 click=3 panel=1
            hover=282 click=1 panel=5 click=3 panel=1
            r panel=0 zero= esc panel=1 r panel=0 zero= replay=0
            hold=275 release=275 ready=0 r ready=1
            coast=3000 space paused=1 checkpoint=
            t panel=2 focus=51 0 panel=6 preview=10 same= track=3
            esc panel=2 focus=48 esc panel=0 paused=1 same= depth=0
            hold=98 v panel=0 revs=1 release=98 review=1 paused=1 earlier=
            checkpoint= wait=4 same= F1 panel=5 esc panel=0 same= review=1
            hold=97 release=97 paused=0 review=0 revs=1
            hold=98 release=98 review=1 revs=2 space paused=0 review=0
            space paused=1 esc panel=1 enter panel=0 paused=0
            esc t 1 enter panel=0 track=1 ready=1 depth=0
            """)
        # This test inspects one known archive. Earlier starts, rewinds and
        # retries now leave their own runs even without pressing F8.
        assert list((cwd / "Captures").glob("*/complete.txt"))
        (cwd / "Captures").rename(cwd / "navigation-runs")
        check(app, cwd, """
            enter panel=0 ride=3000 advanced=29500 space paused=1 checkpoint=
            F9 hud=1 F9 hud=2 F9 hud=0 F8 library=1 same=
            esc panel=1 tab replay=1 enter practice=0 space paused=1 right
            enter practice=1 unranked=1 paused=1 F8 captures=1
            hold=97 release=97 r paused=1 practice=1 esc practice=0 replay=1 paused=1
            F6 geo=0 F6 map=1 . ,
            r replay=1 esc panel=1 same= paused=1 replay=0 esc panel=0 same=
            h panel=4 l lang=0 focus=49 1 replay=1 end paused=1 left home right position=1000
            l lang=1 replay=1 paused=1 position=1000 g panel=3 l lang=0 esc panel=0
            replay=1 paused=1 position=1000 F6 F6 map=1 l lang=1 map=1
            esc panel=4 focus=49 same= replay=0
            esc panel=0 same= paused=1 space paused=0
            esc tab replay=1 esc panel=1 enter panel=0 replay=0 paused=0
            t 2 enter track=2 esc o screen=0 k esc esc screen=1
            m planning=1 click=3 panel=0 planning=1 esc F1 esc l lang=0 l lang=1 t 1 enter map=0
            stairs=1 wait=3 stairs=0 wait=3
            """ + " ".join(
                f"t panel=2 {i % 10} panel=6 preview={i} enter track={i} esc g panel=3 "
                "esc focus=103 esc panel=0 F6 geo=0 F6 map=1 F6 map=0 geo=1" for i in range(1, 11)
            ) + """
            space paused=1 checkpoint= esc h 1 replay=1 track=1 space enter practice=1
            t h panel=0 practice=1 esc practice=0 replay=1 end F6 F6 map=1
            esc track=10 replay=0 panel=4 same= paused=1 esc panel=1 focus=104
            esc panel=0 same= space paused=0 r track=10 panel=0
            """)
        folder = min((cwd / "Captures").glob("*-auto"))
        meta = json.loads((folder / "track.json").read_text())
        assert meta["samples"] >= 29500 and meta["track"] == "Trying to be horizontal"
        assert list((cwd / "Captures").glob("*-practice/complete.txt"))
        cut = extract(folder, 250, 2250, Fraction(60), None)
        with (cut / "frames.csv").open(encoding="ascii") as f:
            frames = list(csv.DictReader(f))
        assert len(frames) == 120 and frames[-1]["time_ms"] == "2233"
        check(app, cwd, "h 1 replay=1 end esc replay=0 panel=4 esc panel=1")
        for archive in (cwd / "Captures").iterdir():
            if archive != folder:
                archive.rename(cwd / archive.name)
        data = folder / "samples.csv"
        with data.open("r+b") as f:
            f.seek(-8, 2)
            f.write(b"x")
        check(app, cwd, "t 3 enter space checkpoint= h 1 replay=0 track=3 same= paused=1 panel=4")
        check(app, cwd, " ".join(
            f"t {i % 10} enter track={i} coast=120 advanced=100 space paused=1 checkpoint= F8 "
            f"h 1 replay=1 track={i} end advanced=100 esc replay=0 paused=1 same= esc panel=0"
            for i in range(1, 11)
        ))
        print("Passed: navigation, rewind, restart, 10 tracks, projections, replay boundaries, export, reload and corrupt data.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("qa_exe", type=Path)
    parser.add_argument("--assets", type=Path)
    args = parser.parse_args()
    smoke(args.qa_exe.resolve(), args.assets or args.qa_exe.parent)
