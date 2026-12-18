"""Replay a single frame list with the original renderer, in one or both languages."""
import csv
import json
from fractions import Fraction
import msvcrt
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

import private_run


def variants(language: str | None, all_views: bool):
    if language not in (None, "zh", "en", "both"):
        raise ValueError("Choose zh, en or both.")
    languages = ("zh", "en") if language == "both" else (language,)
    for view in (("geo", "constant", "map") if all_views else ("geo",)):
        for lang in languages:
            yield view, lang, f"{view}-{lang}" if lang else view


def render(folder: Path, cut: Path, size: str, *, language: str | None = None,
           all_views: bool = True) -> None:
    app = Path(__file__).resolve().with_name("nilrider.exe")
    if not app.is_file() or not all(shutil.which(k) for k in ("ffmpeg", "ffprobe")):
        raise ValueError("多视角需要同目录的 nilrider.exe 和 PATH 中的 ffmpeg、ffprobe")
    w, h = map(int, size.split("x"))
    if not (640 <= w <= 8192 and 360 <= h <= 8192) or w % 2 or h % 2:
        raise ValueError("宽高请用偶数，如 1920x1080")
    meta = json.loads((cut / "slice.json").read_text(encoding="utf-8"))["slice"]
    n = meta["frames"]
    with TemporaryDirectory(prefix="nr-") as local:
        stage = Path(local)
        shutil.copyfile(app.with_name("DejaVuSans-Bold.ttf"), stage / "DejaVuSans-Bold.ttf")
        # Avoid duplicating time rounding in a second implementation.
        with (cut / "frames.csv").open(encoding="ascii", newline="") as f, \
             (stage / "times").open("w", encoding="ascii", newline="\n") as times:
            i = -1
            for i, row in enumerate(csv.DictReader(f)):
                if int(row["frame"]) != i:
                    raise ValueError("帧号不连续")
                times.write(f"{int(row['time_ms'])}\n")
        if i + 1 != n:
            raise ValueError("帧表长度与切片不符")
        for view, lang, stem in variants(language, all_views):
            print(stem, flush=True)
            pending = cut / f"{stem}.tmp.mp4"
            target = cut / f"{stem}.mp4"
            if target.exists() or pending.exists():
                raise FileExistsError(target)
            encoder = [
                "ffmpeg", "-nostdin", "-n", "-v", "error", "-f", "rawvideo",
                "-pixel_format", "rgb24", "-video_size", size, "-framerate", meta["fps"],
                "-i", "pipe:0", "-vf", "vflip", "-an", "-c:v", "libx264", "-threads", "6",
                "-preset", "veryfast", "-crf", "16", "-pix_fmt", "yuv420p",
                "-movflags", "+faststart", str(pending)]
            try:
                with subprocess.Popen(encoder, stdin=subprocess.PIPE, creationflags=subprocess.CREATE_NO_WINDOW) as ff:
                    handle = msvcrt.get_osfhandle(ff.stdin.fileno())
                    with (stage / "frames.job").open("wb") as out, (stage / "times").open("rb") as times:
                        suffix = f" {lang}" if lang else ""
                        out.write(f"{folder.resolve()}\n{view} {w} {h} {handle}{suffix}\n".encode("utf-8"))
                        shutil.copyfileobj(times, out)
                    private_run.run([str(app), "-r", size, "-mvol", "0", "-svol", "0", "-studio-frames"],
                                    stage, 90 + n * 2, pipe=handle)
                if ff.returncode:
                    raise ValueError("ffmpeg 编码失败")
                result = subprocess.check_output([
                    "ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0",
                    "-show_entries", "stream=nb_read_frames,width,height,avg_frame_rate", "-of", "json", str(pending)],
                    creationflags=subprocess.CREATE_NO_WINDOW)
                stream = json.loads(result)["streams"][0]
                if ((stream["width"], stream["height"], int(stream["nb_read_frames"])) != (w, h, n)
                        or Fraction(stream["avg_frame_rate"]) != Fraction(meta["fps"])):
                    raise ValueError("视频尺寸、帧率或帧数与切片不符")
                pending.rename(target)
            except subprocess.CalledProcessError as exc:
                why = {30: "任务参数", 31: "原始数据", 32: "时间表", 33: "视频管道",
                       34: "游戏分辨率", 35: "编码器连接", 36: "系统中文字体"}
                raise ValueError(f"{stem} 导出失败，请检查{why.get(exc.returncode, '游戏和编码器')} "
                                 f"({exc.returncode})。数据保留在 {cut}") from exc
            except subprocess.TimeoutExpired as exc:
                raise ValueError(f"{stem} 导出超时。数据保留在 {cut}") from exc
