"""Prepare header files and import libraries locally for the 64-bit Windows build."""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import subprocess
import tarfile
from tempfile import TemporaryDirectory
from urllib.error import URLError
from urllib.request import urlopen
import zipfile

PACKAGES = {
    "SDL": ("https://www.libsdl.org/release/SDL-1.2.15.tar.gz",
            "d6d316a793e5e348155f0dd93b979798933fb98aa1edebcc108829d6474aad00"),
    "ttf": ("https://www.libsdl.org/projects/SDL_ttf/release/SDL_ttf-2.0.11.tar.gz",
            "724cd895ecf4da319a3ef164892b72078bd92632a5d812111261cde248ebcdb7"),
    "mixer": ("https://www.libsdl.org/projects/SDL_mixer/release/SDL_mixer-1.2.12.tar.gz",
              "1644308279a975799049e4826af2cfc787cad2abb11aa14562e402521f86992a"),
    "gfx": ("https://www.ferzkopp.net/Software/SDL_gfx-2.0/SDL_gfx-2.0.25.tar.gz",
            "556eedc06b6cf29eb495b6d27f2dcc51bf909ad82389ba2fa7bdc4dec89059c0"),
    "glew": ("https://github.com/nigels-com/glew/releases/download/glew-2.2.0/glew-2.2.0-win32.zip",
             "ea6b14a1c6c968d0034e61ff6cb242cff2ce0ede79267a0f2b47b1b0b652c164"),
    "png": ("https://codeload.github.com/pnggroup/libpng/tar.gz/refs/tags/v1.6.39",
            "a00e9d2f2f664186e4202db9299397f851aea71b36a35e74910b8820e380d441"),
    "zlib": ("https://zlib.net/fossils/zlib-1.2.13.tar.gz",
             "b3a24de97a8fdbc835b9833169501030b8977031bcb54b3b3ac13740f846ab30"),
}
LIBRARIES = ("SDL", "SDL_mixer", "SDL_ttf", "libSDL_gfx-16", "glew32", "libpng16-16", "zlib1")
MAX_ARCHIVE = 24 * 1024 * 1024


def fetch(name, cache, offline):
    url, sha256 = PACKAGES[name]
    path = cache / (name + ".pkg")
    if not path.is_file():
        if offline:
            raise FileNotFoundError(f"Missing {path} for offline build")
        print(f"Fetching {url}", flush=True)
        for attempt in range(3):
            try:
                with urlopen(url, timeout=60) as response:
                    data = response.read(MAX_ARCHIVE + 1)
                break
            except (TimeoutError, URLError) as error:
                if attempt == 2:
                    raise SystemExit(f"Download failed for {url}: {error}. "
                                     f"Save the verified archive to {path} and retry.") from error
    else:
        if path.stat().st_size > MAX_ARCHIVE:
            raise ValueError(f"Oversized archive in {path}")
        data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha256:
        raise ValueError(f"Unexpected SHA256 for {name}. Check {url} and {path}.")
    if not path.exists():
        path.write_bytes(data)
    return path


def destination(package, path):
    # Only copy designated headers. Never unpack archive paths into the work tree.
    item = PurePosixPath(path)
    name = item.name
    if not name or "\\" in name or ":" in name:
        return
    if package == "SDL" and item.parent.name == "include" and name.endswith(".h"):
        return "SDL/" + name
    if (package, name) in (("mixer", "SDL_mixer.h"), ("ttf", "SDL_ttf.h")):
        return "SDL/" + name
    if package == "gfx" and name in ("SDL_gfxPrimitives.h", "SDL_rotozoom.h"):
        return "SDL/" + name
    if package == "png":
        if name == "pnglibconf.h.prebuilt":
            return "pnglibconf.h"
        if name in ("png.h", "pngconf.h"):
            return name
    if package == "zlib" and name in ("zlib.h", "zconf.h"):
        return name


def headers(name, archive, include):
    if name == "glew":
        with zipfile.ZipFile(archive) as z:
            for filename in ("glew.h", "wglew.h"):
                data = z.read("glew-2.2.0/include/GL/" + filename)
                (include / "GL" / filename).write_bytes(data)
        return
    with tarfile.open(archive, "r:gz") as t:
        for member in t:
            target = destination(name, member.name)
            if target and member.isfile():
                with t.extractfile(member) as f:
                    (include / target).write_bytes(f.read())


def prepare(toolchain, assets, deps, offline):
    tools = toolchain / "bin"
    for file in [tools / "gendef.exe", tools / "llvm-dlltool.exe", tools / "g++.exe",
                 *(assets / (name + ".dll") for name in LIBRARIES)]:
        if not file.is_file():
            raise FileNotFoundError(file)
    cache = deps / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    archives = {name: fetch(name, cache, offline) for name in PACKAGES}
    include, lib = deps / "include", deps / "lib"
    for folder in (include / "SDL", include / "GL", lib):
        folder.mkdir(parents=True, exist_ok=True)
    for name, archive in archives.items():
        headers(name, archive, include)
    with TemporaryDirectory(prefix="imports-", dir=deps) as scratch:
        for name in LIBRARIES:
            dll = name + ".dll"
            subprocess.run([tools / "gendef.exe", assets / dll], check=True, cwd=scratch)
            subprocess.run([tools / "llvm-dlltool.exe", "-m", "i386:x86-64", "-d", name + ".def",
                            "-D", dll, "-l", lib / f"import-{name}.a"], check=True, cwd=scratch)
    print(f"Prepared {deps}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", required=True, type=Path)
    parser.add_argument("--assets", required=True, type=Path, help="Directory with the original Nil Rider 1.0 DLLs")
    parser.add_argument("--deps", default=Path(".local/win64"), type=Path)
    parser.add_argument("--offline", action="store_true", help="Use existing checked archives only")
    args = parser.parse_args()
    prepare(args.toolchain.resolve(), args.assets.resolve(), args.deps.resolve(), args.offline)
