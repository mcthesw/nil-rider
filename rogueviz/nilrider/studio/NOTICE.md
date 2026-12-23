# Nil Rider Studio source notice

[Nil Rider](https://zenorogue.itch.io/nil-rider) and [HyperRogue](https://github.com/zenorogue/hyperrogue) are the work of Zeno Rogue and contributors. This is an unofficial fork of the [Nil Rider 1.0 source](https://github.com/zenorogue/hyperrogue/tree/d55a2022c0d5f7a3f8c13875d5e478601a214a1c/rogueviz/nilrider).

The changes dated 2026-12-19 add Windows build tools, Chinese and English controls, automatic ride capture, replay, practice, a route pen with undo and redo, and frame export. Modified engine files identify these changes in their headers. The fork also checks goals independently and retains the last sample of a planned ride. The standalone Studio build measures deadlines in ticks and uses the advertised 105 seconds for the stop on A Long Track. The 2026-12-24 changes add automatic and fixed-pitch cameras alongside the original slope-following view.

The original game page lists GPL version 3 for Nil Rider. Nil Rider Studio is distributed under the [GNU General Public License, version 3](COPYING), without warranty. The upstream [engine notice](https://github.com/zenorogue/hyperrogue/blob/d55a2022c0d5f7a3f8c13875d5e478601a214a1c/hyper.cpp) allows version 2 or later. The original [root license](https://github.com/zenorogue/hyperrogue/blob/d55a2022c0d5f7a3f8c13875d5e478601a214a1c/COPYING) and notices for other components remain in place.

## Windows x64 distribution

The [Studio release](https://github.com/mcthesw/nil-rider/releases/tag/studio-2026.12.24) provides the corresponding game source and the unmodified SDL 1.2.15 source archive in the Source ZIP. The Windows ZIP includes `COPYING` and the individual notices in `licenses`. Third-party components retain their respective licenses.

- The [original Windows game](https://zenorogue.itch.io/nil-rider) supplies GLEW 2.2.0, SDL_gfx, SDL_ttf 2.0.11, Ogg, Vorbis, DejaVu Sans Bold 2.34 and the unmodified audio. Chinese text uses locally installed fonts.
- Music by Twenty-Seven (CC BY-SA 3.0) is credited in `hyperrogue-music.txt`. See `sounds/credits.txt` for sounds by Brett Cornwall (CC BY-SA 4.0) and JavierZumer (CC BY 3.0).
- [SDL 1.2.15](https://www.libsdl.org/release/SDL-1.2.15-win32-x64.zip) (LGPL 2.1) and [SDL_mixer 1.2.12](https://www.libsdl.org/projects/SDL_mixer/release/SDL_mixer-1.2.12-win32-x64.zip) (zlib) come from the official Windows x64 packages. The DLLs can be replaced independently.
- [FreeType 2.12.0](https://github.com/freetype/freetype/tree/VER-2-12-0), [libpng 1.6.39](https://github.com/pnggroup/libpng/tree/v1.6.39) and [zlib 1.2.13](https://zlib.net/fossils/zlib-1.2.13.tar.gz) are built from source with LLVM-MinGW 20250319. Portions of this software are copyright © 2022 The FreeType Project (www.freetype.org). All rights reserved.
