"""Extract lossless cuts and frame cues from Nil Rider captures, using just Python 3.10+."""
from __future__ import annotations

import argparse
import csv
import json
from fractions import Fraction
from pathlib import Path


def milliseconds(value: str) -> int:
    """Accept seconds, MM:SS.sss or HH:MM:SS.sss on the simulation clock."""
    parts = value.split(":")
    if not 1 <= len(parts) <= 3 or not all(p.isdecimal() for p in parts[:-1]):
        raise ValueError(f"时间格式不正确，试试 01:23.450。输入为 {value}")
    try:
        seconds = Fraction(parts[-1])
    except (ValueError, ZeroDivisionError):
        raise ValueError(f"无法解析秒数 {value}") from None
    if seconds < 0 or (len(parts) > 1 and seconds >= 60):
        raise ValueError(f"秒数超出范围 {value}")
    for unit, part in enumerate(reversed(parts[:-1]), 1):
        if unit == 1 and len(parts) == 3 and int(part) >= 60:
            raise ValueError(f"分钟超出范围 {value}")
        seconds += int(part) * 60**unit
    if (seconds * 1000).denominator != 1:
        raise ValueError("时间请精确到毫秒")
    return int(seconds * 1000)


def hash_bytes(data: bytes, initial: int = 2166136261) -> int:
    for byte in data:
        initial = ((initial ^ byte) * 16777619) & 0xFFFFFFFF
    return initial


def open_capture(folder: Path) -> tuple[dict, int]:
    incomplete = ValueError("数据包不完整或文件已被修改，请从游戏重新导出")
    marker = folder / "complete.txt"
    if not marker.is_file() or marker.stat().st_size > 512:
        raise incomplete
    lines = marker.read_text(encoding="utf-8").splitlines()
    if len(lines) != 3 or lines[0] != "Nil Rider capture 1":
        raise incomplete
    plan, rev, count, samples_len, meta_len, expected, meta_hash = map(int, lines[2].split())
    if not (2 <= count <= 3600001 and 0 < meta_len <= 131072 and 0 < samples_len <= 2**31):
        raise incomplete
    if ((folder / "track.json").stat().st_size != meta_len or
            (folder / "samples.csv").stat().st_size != samples_len):
        raise incomplete
    raw = (folder / "track.json").read_bytes()
    if hash_bytes(raw) != meta_hash:
        raise incomplete
    track = json.loads(raw)
    if (track.get("version") != 1 or track.get("ticks_per_second") != 1000 or
            track.get("track") != lines[1] or track.get("samples") != count or
            track.get("reversals") != rev or track.get("mode") != ("planning" if plan else "manual")):
        raise incomplete
    return track, expected


def latest_run() -> Path:
    root = Path("Captures")
    if not root.is_dir():
        root = Path(__file__).resolve().parent / "Captures"
    candidates = sorted(root.glob("*/complete.txt"))
    if not candidates:
        raise ValueError("没找到已保存的轨迹。先骑一局再重开或正常退出，或指定单局文件夹")
    return candidates[-1].parent


def new_folder(folder: Path, start: int, end: int, fps: Fraction) -> Path:
    stem = f"{start:08d}-{end:08d}_{str(fps).replace('/', '-')}"
    for i in range(1000):
        dest = folder / "slices" / (stem if not i else f"{stem}_{i:03d}")
        try:
            dest.mkdir(parents=True)
            return dest
        except FileExistsError:
            continue
    raise ValueError("同名切片过多，请指定新的输出目录")


def extract(folder: Path, start: int, end: int | None, fps: Fraction, output: Path | None) -> Path:
    track, expected = open_capture(folder)
    count = track["samples"]
    if end is None:
        end = count
    if not 0 <= start < end <= count:
        raise ValueError(f"截取范围超出这一局。有效时间为 0 至 {count / 1000:.3f} 秒，结束时间不含在内")
    if not 1 <= fps <= 1000:
        raise ValueError("帧率必须在 1 至 1000 之间")

    if output is not None:
        output.mkdir(parents=True)
    else:
        output = new_folder(folder, start, end, fps)

    # Round once from the exact frame index, never add a rounded frame duration.
    def at_frame(i: int) -> int:
        t = i * 1000 * fps.denominator
        if t >= (end-start)*fps.numerator:
            return end
        return min(end-1, start + (t + fps.numerator // 2) // fps.numerator)

    frame, events = 0, 0
    with (
        (folder / "samples.csv").open("rb") as raw,
        (output / "samples.tmp").open("xb") as ticks,
        (output / "frames.tmp").open("xb") as frames,
        (output / "events.tmp").open("x", encoding="utf-8", newline="") as event_file,
    ):
        header = raw.readline(768)
        event_keys = b"new_triangles,new_goals,new_failed"
        if not header.startswith(b"time_ms,") or not header.endswith(event_keys + b"\n"):
            raise ValueError("不支持的采样表格式")
        ticks.write(header)
        frames.write(b"frame,clip_ms," + header)
        markers = csv.writer(event_file)
        markers.writerow(("time_ms", "clip_ms", "frame", "type", "bit"))
        actual = hash_bytes(header)
        for tick in range(count):
            row = raw.readline(768)
            if not row.endswith(b"\n") or not row.startswith(f"{tick},".encode("ascii")):
                raise ValueError(f"轨迹在 {tick} 毫秒处中断")
            actual = hash_bytes(row, actual)
            if not start <= tick < end:
                continue
            ticks.write(row)
            while tick == at_frame(frame):
                frames.write(f"{frame},{tick-start},".encode("ascii") + row)
                frame += 1
            flags = row.rsplit(b",", 3)[1:]
            for label, value in zip(("triangle", "goal", "failure"), flags):
                mask = int(value)
                if not 0 <= mask < 2**64:
                    raise ValueError("事件位图损坏")
                for bit in range(mask.bit_length()):
                    if mask & (1 << bit):
                        # The containing video frame, even if this tick falls
                        # between sampled frames or is the last tick of a cut.
                        index = (tick-start) * fps.numerator // (1000 * fps.denominator)
                        markers.writerow((tick, tick-start, index, label, bit))
                        events += 1
        if raw.read(1) or actual != expected:
            raise ValueError("轨迹与原始数据不符，请重新导出。此次输出不能使用")

    track["source_samples"] = count
    track["samples"] = end-start
    track["slice"] = {
        "start_ms": start, "end_exclusive_ms": end, "fps": str(fps), "frames": frame,
        "events": events, "time_ms": "source simulation, pauses and rewinds excluded",
        "clip_ms": "actual sample relative to cut, nearest millisecond",
        "frame": "zero based, exact presentation time = frame / fps",
        "markers": "first sample carrying each game state flag; bit indexes start at zero",
    }
    # Only a validated slice receives a manifest. It never appears as a playable run.
    tmp = output / "slice.tmp"
    tmp.write_text(json.dumps(track, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for name in ("samples", "frames", "events"):
        (output / f"{name}.tmp").rename(output / f"{name}.csv")
    tmp.rename(output / "slice.json")
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description="按局内时间截取轨迹和剪辑帧，省略参数时处理最新的完整一局。")
    parser.add_argument("folder", nargs="?", type=Path, help="Captures 下的单局文件夹")
    parser.add_argument("--start", default="0", help="起点，如 00:03.250")
    parser.add_argument("--end", help="终点，不含该时刻，默认保留末帧")
    parser.add_argument("--fps", default="60", help="如 60、30、60000/1001")
    parser.add_argument("--output", type=Path, help="新的输出目录，默认放在该局的 slices 下")
    parser.add_argument("--views", action="store_true", help="另存测地线、恒向光线和俯视轨迹三段无声视频")
    parser.add_argument("--language", choices=("zh", "en", "both"),
                        help="导出中文、英文或双语的无声回放。默认测地线，配合 --views 导出三视角")
    parser.add_argument("--size", default="1920x1080", help="回放画面大小，默认 1920x1080")
    args = parser.parse_args()
    try:
        folder = args.folder or latest_run()
        start = milliseconds(args.start)
        end = milliseconds(args.end) if args.end is not None else None
        print("读取", folder)
        cut = extract(folder, start, end, Fraction(args.fps), args.output)
        print("切片已保存到", cut, flush=True)
        if args.views or args.language:
            from render_views import render
            render(folder, cut, args.size, language=args.language, all_views=args.views)
            print("视频已逐一核对尺寸和帧数")
    except FileExistsError:
        parser.error("输出目录已存在，请选择新的目录")
    except (OSError, ValueError, ZeroDivisionError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
