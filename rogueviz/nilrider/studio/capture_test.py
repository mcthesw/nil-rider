"""Run with python -B capture_test.py. Uses synthetic data, never a live recording."""
import csv
import json
from fractions import Fraction
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from capture_slice import extract, hash_bytes, milliseconds


class CaptureCuts(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory(prefix="nil-rider-cuts-")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.clock = self.root / "samples.csv"
        self.length = 2001
        header = "time_ms,timer_s,x,y,z,heading_rad,slope_rad,velocity,energy,circpos_rad,plan_t,"
        header += "triangles,goals,failed,map_x,map_y,heading_units,new_triangles,new_goals,new_failed\n"
        rows = [header]
        for k in range(self.length):
            triangles = 3 if k >= 73 else 0
            goals = 1 if k >= 74 else 0
            rows.append(f"{k},{k/1000},0,0,0,0,0,0,0,0,0,{triangles},{goals},0,0,0,0,"
                        f"{3 if k == 73 else 0},{1 if k == 74 else 0},0\n")
        self.raw = "".join(rows).encode("ascii")
        self.clock.write_bytes(self.raw)
        metadata = json.dumps(dict(version=1, mode="manual", track="Test", ticks_per_second=1000,
                                   samples=self.length, reversals=2)).encode("ascii")
        (self.root / "track.json").write_bytes(metadata)
        marker = (f"Nil Rider capture 1\nTest\n0 2 {self.length} {len(self.raw)} {len(metadata)} "
                  f"{hash_bytes(self.raw)} {hash_bytes(metadata)}\n")
        (self.root / "complete.txt").write_bytes(marker.encode("ascii"))

    def read(self, path):
        with path.open(newline="", encoding="utf-8") as f:
            return list(csv.DictReader(f))

    def cut(self, start=0, end=None, fps="60"):
        return extract(self.root, start, end, Fraction(fps), None)

    def test_marker_text(self):
        self.assertEqual(hash_bytes(b"hello"), 0x4F9F2CAB)
        self.assertEqual(milliseconds("1:00:01.095"), 3601095)
        self.assertEqual(milliseconds("1:05.2"), 65200)
        for bad in ("1:60", "0:60:00", "-1", "0.0001"):
            with self.assertRaises(ValueError):
                milliseconds(bad)

    def test_complete_copy_and_cut_boundary(self):
        full = self.cut()
        self.assertEqual((full / "samples.csv").read_bytes(), self.raw)
        self.assertNotEqual(self.cut(), full)
        cut = self.cut(73, 74)
        rows = self.read(cut / "samples.csv")
        self.assertEqual([r["time_ms"] for r in rows], ["73"])
        self.assertEqual(len(self.read(cut / "events.csv")), 2)
        self.assertEqual(self.clock.read_bytes(), self.raw)

    def test_fractional_fps_and_events_between_video_frames(self):
        clip = self.cut(70, 1070, "60000/1001")
        rows = self.read(clip / "frames.csv")
        self.assertEqual(len(rows), 60)
        for i, row in enumerate(rows):
            self.assertLessEqual(abs(int(row["clip_ms"]) - i*1001/60), .5)
            self.assertEqual(int(row["time_ms"]), 70+int(row["clip_ms"]))
        events = self.read(clip / "events.csv")
        self.assertEqual([(e["clip_ms"], e["type"], e["bit"]) for e in events],
                         [("3", "triangle", "0"), ("3", "triangle", "1"), ("4", "goal", "0")])
        self.assertEqual(self.read(self.cut(0, 17) / "frames.csv")[-1]["time_ms"], "16")

    def test_reject_empty_overwrite_and_corruption(self):
        with self.assertRaises(ValueError):
            self.cut(50, 50)
        with self.assertRaises(FileExistsError):
            extract(self.root, 0, None, Fraction(60), self.root)
        self.clock.write_bytes(self.raw.replace(b"73,0.073,", b"73,0.173,", 1))
        with self.assertRaises(ValueError):
            self.cut(75, 90)
        self.assertFalse(list(self.root.glob("slices/*/*.csv")))
        self.assertFalse(list(self.root.glob("slices/*/slice.json")))


if __name__ == "__main__":
    unittest.main()
