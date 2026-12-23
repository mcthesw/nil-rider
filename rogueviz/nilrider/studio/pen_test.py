"""Exercise the planning pen through the private SDL queue of a --qa build."""
import argparse
import csv
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from capture_slice import hash_bytes, open_capture
from smoke import check


UNDO = "mods=ctrl z mods=none"
REDO = "mods=ctrl+shift z mods=none"
REDO_Y = "mods=ctrl y mods=none"
DELETE = "key=127"


def pen_test(app, assets):
    # check() fixes the viewport at 1280x720. The horizontal segment between
    # the first two clicks has its midpoint at (340, 380) on the long track.
    with TemporaryDirectory(prefix="nil-pen-") as temporary:
        cwd = Path(temporary)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", cwd / "DejaVuSans-Bold.ttf")

        check(app, cwd, f"""
            t 2 m planning=1 tool=b points=1
            pos=240=380 click=1 points=2 anchor=1 incoming=1 outgoing=1
            pos=440=380 click=1 points=3 anchor=2
            pos=340=380 click=1 points=4 anchor=2
            {DELETE} points=3 {UNDO} points=4 anchor=2 {REDO} points=3
            pos=540=350 press=1 pos=555=335 pos=580=320 lift=1 points=4 outgoing=3
            pos=500=380 incoming=3 {UNDO} points=3 {REDO_Y} points=4 incoming=3
            pos=580=320 mods=alt press=1 mods=none pos=565=305 lift=1 outgoing=3
            pos=500=380 incoming=3 {UNDO} pos=580=320 outgoing=3
            {REDO} pos=565=305 outgoing=3 pos=500=380 incoming=3
            pos=540=350 press=1 pos=550=365 pos=555=375 lift=1 anchor=3
            pos=580=330 outgoing=3 pos=515=405 incoming=3
            pos=555=375 press=1 pos=600=345 esc lift=1 panel=0 points=4
            pos=555=375 anchor=3 {UNDO} pos=540=350 anchor=3
            a pos=240=380 click=1 points=5 anchor=4 {REDO_Y} points=5
            d pos=440=380 click=1 points=4 {UNDO} points=5
            m pos=440=380 press=1 pos=460=360 lift=1 anchor=2
            {UNDO} pos=440=380 anchor=2 b tool=b
            pos=840=350 mods=shift click=1 mods=none pos=840=380 anchor=5
            up pos=840=379 anchor=5 mods=shift left mods=none pos=830=379 anchor=5
            {UNDO} pos=840=379 anchor=5 {UNDO} pos=840=380 anchor=5
            """)

        # Right-click targets the pointer, not the selection. A visible
        # handle six pixels away is still inside the anchor's hit radius.
        check(app, cwd, f"""
            t 2 m pos=32=389 anchor=0 click=3 points=1 panel=0
            pos=240=380 press=1 pos=246=380 lift=1 outgoing=1
            a pos=440=380 click=1 points=3 anchor=2
            pos=246=380 outgoing=1 click=3 points=3 tool=a
            pos=240=380 click=3 points=2 tool=a pos=440=380 anchor=1
            {UNDO} points=3 pos=240=380 anchor=1 pos=246=380 outgoing=1
            {REDO_Y} points=2 {UNDO} points=3
            pos=32=389 click=3 points=3 tool=a pos=640=285 click=3 tool=b
            pos=440=380 press=1 pos=240=380 click=3 lift=1 panel=0 points=3
            pos=440=380 anchor=2 {REDO} points=2 anchor=1
            click=3 points=1 {UNDO} points=2 anchor=1
            pos=480=380 press=2 pos=520=395 lift=2
            pos=480=395 anchor=1 click=3 points=1 {UNDO} points=2 anchor=1
            p tool=p pos=480=705 click=3 tool=p pos=640=285 click=3 tool=b points=2
            """)

        # Keep one edit across a menu, playback and non-editing navigation.
        # Re-entering the same track or starting a different track starts fresh.
        check(app, cwd, f"""
            t 2 m planning=1 points=1 pos=35=405 click=1 points=2
            esc panel=1 esc panel=0 tab replay=1 {UNDO} points=2 esc replay=0
            {UNDO} points=1 {REDO} points=2
            p pos=500=350 press=1 pos=540=365 lift=1 click=4 click=5
            {UNDO} points=1 {REDO_Y} points=2
            t 2 m points=1 {UNDO} points=1 {REDO} points=1
            pos=240=380 click=1 points=2 {UNDO} points=1
            t 1 m track=1 points=1 {REDO_Y} points=1 {UNDO} points=1
            """)


def test_speed_path(app, assets):
    # On Heisenberg Zero, moving down on opposite sides of the central
    # road gives opposite accelerations. A straight crossing stays level.
    with TemporaryDirectory(prefix="nil-pen-speed-") as temporary:
        cwd = Path(temporary)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", cwd / "DejaVuSans-Bold.ttf")
        check(app, cwd, """
            t 5 m a pos=850=300 click=1 pos=849=150 click=1 pos=430=150 click=1
            pos=430=575 click=1 pos=548=360 click=1 pos=740=360 click=1 pos=740=515 click=1
            pos=1099=380 tab esc wait=5 shot=plan
            pos=740=515 press=1 pos=880=500 wait=2 shot=editing esc lift=1 shot=cancelled
            """)

        def visible(frame, x, y, colour):
            image = (cwd / (frame + ".ppm")).read_bytes().split(b"\n", 3)[3]
            for row in range(y - 4, y + 5):
                for col in range(x - 4, x + 5):
                    i = (row * 1280 + col) * 3
                    if all(abs(a - b) < 5 for a, b in zip(image[i:i+3], bytes.fromhex(colour))):
                        return True
            return False

        for frame in ("plan", "cancelled"):
            assert visible(frame, 430, 270, "70F4DC")
            assert visible(frame, 630, 150, "F0F2FF")
            assert visible(frame, 740, 430, "FF8094")
        assert not visible("editing", 740, 430, "FF8094")


def test_long_track(app, assets):
    # A repeated anchor, then an intentionally off-axis Shift click. Preview
    # immediately, before the frame-budgeted simulation could reach the end.
    with TemporaryDirectory(prefix="nil-pen-route-") as temporary:
        cwd = Path(temporary)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", cwd / "DejaVuSans-Bold.ttf")
        check(app, cwd, f"""
            t 2 m a pos=26=407 click=1 pos=91=407 click=1 pos=63=293 click=1
            pos=26=293 click=1 pos=26=407 click=1 pos=1227=420 mods=shift click=1
            mods=none points=7 {UNDO} points=6 {REDO} points=7 tab replay=1
            end triangles=1 esc replay=0 points=7 captures=1
            """)
        run, = (cwd / "Captures").glob("*/complete.txt")
        meta, expected = open_capture(run.parent)
        samples = run.parent / "samples.csv"
        assert meta["mode"] == "planning" and hash_bytes(samples.read_bytes()) == expected
        with samples.open(encoding="ascii") as f:
            rows = csv.DictReader(f)
            for row in rows:
                assert float(row["y"]) >= 0
                if int(row["new_triangles"]):
                    assert 75000 < int(row["time_ms"]) < 120000
                    break
            else:
                raise AssertionError("The saved preview did not reach the triangle")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qa_exe", type=Path)
    parser.add_argument("--assets", type=Path)
    args = parser.parse_args()
    pen_test(args.qa_exe.resolve(), args.assets or args.qa_exe.parent)
    test_speed_path(args.qa_exe.resolve(), args.assets or args.qa_exe.parent)
    test_long_track(args.qa_exe.resolve(), args.assets or args.qa_exe.parent)
    print("Passed pen edits, speed colours, right-click deletion, handle splitting, undo/redo, cancellation and track isolation.")
