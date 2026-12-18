"""Exercise the recording build without an F8 press or a real game profile."""
from argparse import ArgumentParser
from fractions import Fraction
import hashlib
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from capture_slice import extract
import private_run
from smoke import encode


def run(app, root, script, end="normal"):
    tasks = [op.replace(",", " ") if op.startswith("burst ") else op for op in encode(script)]
    if end != "normal":
        tasks.append(end)
    (root / "qa.txt").write_text("\n".join(tasks) + "\n", encoding="ascii")
    try:
        private_run.run([str(app), "-r", "1280x720", "-mvol", "0", "-svol", "0"], root, 100)
        lines = (root / "qa.log").read_text(encoding="utf8").splitlines()
        assert lines[-1] == "done" if end == "normal" else f" {end} " in lines[-1]
    except Exception:
        print((root / "qa.log").read_text(encoding="utf8", errors="replace")[-1100:])
        raise


def captures(root):
    return sorted(p.parent for p in (root / "Captures").glob("*/complete.txt"))


def check_trophy(app, root):
    # Drive the first track from spawn with only A (97), D (100), and coasting
    # (0). Commands are key/duration pairs, grouped into 10 ms input updates.
    ride = ("c burst=10,97,1940,0,1560,100,30,0,13400,97,2030,0,9630,"
            "97,1590,0,6230,97,1600,0,6200 record=1 goals=1 triangles=15 ")
    run(app, root, ride + "r zero= captures=1 h goal_ms=42837 1 replay=1 end goals=1 triangles=15")
    first, = captures(root)
    original = (first / "samples.csv").read_bytes()
    assert len(original.splitlines()) == 44202
    # Closing without running exit callbacks must retain the winning route.
    run(app, root, ride, "interrupt")
    run(app, root, "h captures=2 goal_ms=42837 1 replay=1 end goals=1 triangles=15")
    restored, = [p for p in captures(root) if p != first]
    recovered = (restored / "samples.csv").read_bytes()
    assert original.startswith(recovered) and len(recovered.splitlines()) > 42839
    assert (first / "samples.csv").read_bytes() == original


def check(app, assets):
    with TemporaryDirectory(prefix="ride-record-") as tmp:
        root = Path(tmp)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", root / "DejaVuSans-Bold.ttf")
        check_trophy(app, root)
        (root / "Captures").rename(root / "trophies")
        run(app, root, "t 3 enter coast=3200 space spool=1 save_error=0 r zero= captures=1 "
                       "coast=2200 space spool=1 hold=98 release=98 review=1 captures=2 "
                       "hold=97 release=97 space t 1 enter captures=3 zero= "
                       "coast=2100 space h panel=4 captures=4 1 replay=1 end left enter "
                       "practice=1 unranked=1 hold=97 release=97 r practice=1 captures=5 "
                       "esc replay=1 esc panel=4 esc panel=0")
        runs = captures(root)
        assert len(runs) == 5
        for p in runs:
            meta = json.loads((p / "track.json").read_text(encoding="utf8"))
            assert meta["automatic"] and meta["samples"] > 100
            extract(p, 0, None, Fraction(60), root / ("verified-" + p.name))
        assert "practice_from_ms" in meta
        cutoff = meta["practice_from_ms"]
        assert cutoff > 0
        original = (runs[3] / "samples.csv").read_bytes().splitlines()[:cutoff+1]
        assert (runs[4] / "samples.csv").read_bytes().splitlines()[:cutoff+1] == original
        hashes = {p:hashlib.sha256(p.read_bytes()).hexdigest() for r in runs for p in r.iterdir()}
        run(app, root, "h 1 replay=1 end esc panel=4 esc c panel=0 coast=2600 space spool=1", "close")
        assert len(captures(root)) == 6
        run(app, root, "h 1 replay=1 end advanced=2500 esc esc c panel=0 coast=2200 space spool=1", "interrupt")
        assert len(captures(root)) == 6
        run(app, root, "h panel=4 captures=7 1 replay=1 end advanced=2000")
        run(app, root, "h panel=4 captures=7")
        assert all(hashlib.sha256(p.read_bytes()).hexdigest() == h for p,h in hashes.items())
        (root / "Captures").rename(root / "good")
        (root / "Captures").write_text("blocked for test only")
        run(app, root, "enter coast=1500 space save_error=1 checkpoint= r same= save_error=1")
        print("Passed: winning replay, restart, rewind, track, library, practice prefix, close, crash, "
              "recovery, existing archives and write failure.")


if __name__ == "__main__":
    ap = ArgumentParser()
    ap.add_argument("app", type=Path)
    ap.add_argument("--assets", type=Path)
    args = ap.parse_args()
    check(args.app.resolve(), args.assets or args.app.resolve().parent)
