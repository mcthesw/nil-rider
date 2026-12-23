"""Build the Windows-only local Nil Rider studio executable from the 1.0 sources."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2]
PREFIX = "classes locations colors hyperpoint geometry goldberg init floorshapes cell multi shmup pattern2 mapeditor graph textures hprint language util complex multigame arbitrile rulegen".split()


def run(cmd, **kwargs):
    subprocess.run([str(i) for i in cmd], check=True, cwd=PROJECT, **kwargs)


def glyphs(obj):
    # The 1.0 GL renderer has a fixed atlas. Include only the glyphs we ship.
    chars = set("°éá²½Θδπϕᵈ∞⌫")
    for p in [*HERE.glob('*.cpp'), *HERE.glob('*.h'), HERE.parent/'nilrider.cpp']:
        chars.update(c for c in p.read_text(encoding='utf-8') if ord(c)>127)
    if len(chars)>1140:
        raise ValueError('Check CJK atlas coverage and maximum baked font size')
    data = ','.join(json.dumps(c,ensure_ascii=False) for c in sorted(chars))
    (obj/'studio_glyphs.h').write_text(
        '#pragma once\n#define NUMEXTRA %d\ninline const char* natchars[NUMEXTRA]={%s};\n'
        % (len(chars),data), encoding='utf-8')


def build(toolchain, deps, output, optimized, qa, syntax):
    obj = deps / 'build'
    obj.mkdir(exist_ok=True)
    glyphs(obj)
    cc = toolchain / 'bin' / 'g++.exe'
    os.environ['PATH'] = str(cc.parent) + os.pathsep + os.environ['PATH']
    flags = [cc, '-std=c++17', '-Wno-everything', '-ferror-limit=14', '-static']
    makeh = obj / 'makeh.exe'
    if not makeh.exists() or makeh.stat().st_mtime < (PROJECT/'makeh.cpp').stat().st_mtime:
        run([*flags, 'makeh.cpp', '-o', makeh])
    with (obj/'autohdr.h').open('wb') as f:
        run([makeh, *(name+'.cpp' for name in PREFIX), *sorted(p.name for p in PROJECT.glob('*.cpp'))], stdout=f)
    flags += ['-D_A_VOLID=8', '-DWINDOWS', '-DNILRIDER=1', '-DNIL_STUDIO=1',
              '-I'+str(obj), '-I'+str(PROJECT), '-I'+str(deps/'include'), '-I'+str(deps/'include'/'SDL')]
    if optimized and not syntax:
        flags.append('-Wl,--no-insert-timestamp')
    if qa:
        flags += ['-DNIL_STUDIO_CHECKS=1']
    if syntax:
        run([*flags, '-fsyntax-only', 'rogueviz/nilrider/nilrider.cpp'])
        return
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    run([*flags, '-O2' if optimized else '-O0', '-g0', '-fno-strict-aliasing', '-mwindows',
         'rogueviz/nilrider/nilrider.cpp', 'savepng.cpp', *sorted((deps/'lib').glob('import-*.a')),
         '-lopengl32', '-lglu32', '-lgdi32', '-lshell32', '-o', output])
    print(output, flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument('--toolchain', required=True, type=Path)
    ap.add_argument('--deps', required=True, type=Path)
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--release', action='store_true')
    ap.add_argument('--qa', action='store_true')
    ap.add_argument('--syntax', action='store_true')
    args = ap.parse_args()
    try:
        build(args.toolchain.resolve(), args.deps.resolve(), args.out, args.release, args.qa, args.syntax)
    except subprocess.CalledProcessError as e:
        sys.exit(e.returncode)
