"""Check bilingual replay before video compression on a private Windows desktop."""
import argparse
from hashlib import sha256
import msvcrt
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

import private_run
from render_views import variants
from smoke import check

WIDTH, HEIGHT = 640, 360
TIMES = (0, 20, 199, 201, 700, 1667, 2000)
FRAME_BYTES = 3 * WIDTH * HEIGHT


def fingerprint(folder):
    return {p.name: sha256(p.read_bytes()).digest() for p in folder.iterdir() if p.is_file()}


def render_raw(app, cwd, ride, view, language):
    # The renderer normally feeds the encoder's input pipe. Read the same
    # bottom-up RGB bytes here so H.264 decisions cannot hide a difference.
    raw = cwd / "video.raw"
    with raw.open("wb") as output:
        handle = msvcrt.get_osfhandle(output.fileno())
        start = f"{ride}\n{view} {WIDTH} {HEIGHT} {handle} {language}\n"
        (cwd / "frames.job").write_bytes((start + "".join(f"{t}\n" for t in TIMES)).encode())
        private_run.run([str(app), "-r", f"{WIDTH}x{HEIGHT}", "-mvol", "0", "-svol", "0",
                         "-studio-frames"], cwd, 90, pipe=handle)
    data = raw.read_bytes()
    assert len(data) == len(TIMES) * FRAME_BYTES
    return [data[i:i + FRAME_BYTES] for i in range(0, len(data), FRAME_BYTES)]


def main(app, assets):
    assert [v[2] for v in variants(None, True)] == ["geo", "constant", "map"]
    assert [v[2] for v in variants("both", False)] == ["geo-zh", "geo-en"]
    assert [v[2] for v in variants("both", True)] == [
        "geo-zh", "geo-en", "constant-zh", "constant-en", "map-zh", "map-en"]
    with TemporaryDirectory(prefix="nr-lang-") as temporary:
        cwd = Path(temporary)
        shutil.copyfile(assets / "DejaVuSans-Bold.ttf", cwd / "DejaVuSans-Bold.ttf")
        check(app, cwd, "t 3 enter coast=2200 space r zero= captures=1")
        ride, = (cwd / "Captures").iterdir()
        original = fingerprint(ride)
        (cwd / "qa.txt").unlink()
        for view in ("geo", "constant", "map"):
            zh, en = [render_raw(app, cwd, ride, view, language) for language in ("zh", "en")]
            boundary = 3 * WIDTH * (HEIGHT // 10)
            for t, a, b in zip(TIMES, zh, en):
                assert a[boundary:] == b[boundary:], (view, t, "different scene")
                assert a[:boundary] != b[:boundary], (view, t, "missing translation")
            assert zh[0] != zh[-1], (view, "frozen")
        assert list((cwd / "Captures").iterdir()) == [ride]
        assert original == fingerprint(ride)
    print("Passed: same ride, localized labels, matching scenes and unchanged capture.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("app", type=Path, help="Executable built with --qa")
    parser.add_argument("--assets", required=True, type=Path)
    args = parser.parse_args()
    main(args.app.resolve(), args.assets.resolve())
