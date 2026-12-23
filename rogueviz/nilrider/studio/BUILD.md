# Build Nil Rider Studio for Windows

Use a 64-bit Windows machine with OpenGL. Work in a fresh directory and keep the original game and any existing saves separate.

1. Unpack the Windows x64 ZIP from the [matching Studio release](https://github.com/mcthesw/nil-rider/releases/tag/studio-2026.12.24). The build uses its DLLs and `DejaVuSans-Bold.ttf`. The [original Nil Rider 1.0 for Windows](https://zenorogue.itch.io/nil-rider) also works with its own full set of DLLs. The [upstream commit](https://github.com/zenorogue/hyperrogue/tree/d55a2022c0d5f7a3f8c13875d5e478601a214a1c/rogueviz/nilrider) is already part of this fork.
2. Install Python 3.10 or newer and unpack [LLVM-MinGW 20250319](https://github.com/mstorsjo/llvm-mingw/releases/tag/20250319) for UCRT x86_64. Use the Windows package containing `bin/g++.exe`, `gendef.exe` and `llvm-dlltool.exe`.
3. For Chinese text install Microsoft YaHei, SimHei or Noto Sans SC. For video export place FFmpeg with libx264 and FFprobe on `PATH`. In-game playback and CSV extraction work without FFmpeg.

## Compile

Run PowerShell from the root of the matching source archive. Replace the first two paths with the folders on your machine.

```powershell
$assets = (Resolve-Path '..\Nil Rider Studio').Path
$toolchain = (Resolve-Path '..\llvm-mingw-20250319-ucrt-x86_64').Path
$src = 'rogueviz/nilrider/studio'
$deps = '.local/win64'
$bin = "$deps/game"
python -B "$src/prepare.py" --assets $assets --toolchain $toolchain --deps $deps
python -B "$src/build.py" --toolchain $toolchain --deps $deps --release --out "$bin/nilrider.exe"
```

`prepare.py` fetches seven pinned archives, verifies their SHA-256 hashes and copies only the required headers. It creates import libraries from the DLLs in your game folder. Once the archives are cached in `$deps/cache`, add `--offline` to reuse them. The game builds with `NIL_STUDIO` enabled. Release builds omit PE timestamps. Compare the new executable with the one in the matching Windows ZIP using `Get-FileHash`. The helper that generates engine declarations runs locally.

## Run

Copy the runtime files once into the new build directory. To include the original music and sounds, keep the Ogg files together with `hyperrogue-music.txt` and `sounds/credits.txt`. Keep the license files with any redistributed copy.

```powershell
Get-ChildItem -LiteralPath $assets -Filter '*.dll' -File | Copy-Item -Destination $bin
Copy-Item -LiteralPath "$assets/DejaVuSans-Bold.ttf" -Destination $bin
foreach ($file in 'Slice.cmd','capture_slice.py','render_views.py','private_run.py') {
    Copy-Item -LiteralPath "$src/$file" -Destination $bin
}
Push-Location $bin
.\nilrider.exe
Pop-Location
```

The working directory owns the saves and `Captures`. Keep that directory writable. To import a Studio replay, copy its complete folder into `Captures` under a unique name. Preserve `complete.txt`, `track.json` and `samples.csv` together. A score alone cannot reconstruct an earlier ride.

## Check the build

Run from the repository root after copying the runtime files. The interactive tests need a Chinese font. The test executable runs on a private Windows desktop using temporary profiles and synthetic input. Use the regular executable to play.

```powershell
python -B "$src/capture_test.py"
python -B "$src/build.py" --toolchain $toolchain --deps $deps --release --qa --out "$bin/check.exe"
python -B "$src/smoke.py" "$bin/check.exe" --assets $assets
python -B "$src/pen_test.py" "$bin/check.exe" --assets $assets
python -B "$src/autosave_test.py" "$bin/check.exe" --assets $assets
python -B "$src/replay_test.py" "$bin/check.exe" --assets $assets
```

The checks cover the ten tracks, switching language while paused, replay seeking, practice branches, failed saves and recovering a winning route after interruption. The replay check compares the uncompressed scene across languages at the same seven timestamps in all three views. See [the source notice](NOTICE.md) for attribution and license information.
