# Nil Rider Studio source notice

[Nil Rider](https://zenorogue.itch.io/nil-rider) and [HyperRogue](https://github.com/zenorogue/hyperrogue) are the work of Zeno Rogue and contributors. This is an unofficial fork of the [Nil Rider 1.0 source](https://github.com/zenorogue/hyperrogue/tree/d55a2022c0d5f7a3f8c13875d5e478601a214a1c/rogueviz/nilrider).

The changes dated 2026-12-19 add Windows build tools, Chinese and English controls, automatic ride capture, replay, practice, a route pen with undo and redo, and frame export. Modified engine files identify these changes in their headers. The fork also checks goals independently and retains the last sample of a planned ride. The standalone Studio build measures deadlines in ticks and uses the advertised 105 seconds for the stop on A Long Track. The 2026-12-24 changes add automatic and fixed-pitch cameras alongside the original slope-following view.

The original game page lists GPL version 3 for Nil Rider. The studio additions are available under the [GNU General Public License, version 3](COPYING), without warranty. The upstream [engine notice](../../../hyper.cpp) allows version 2 or later. The original [root license](../../../COPYING) and notices for other components remain in place.

The Windows build uses libraries, fonts and optional audio from your local copy of the game. Keep their original credits and license notices. See `hyperrogue-music.txt` for the music by Twenty-Seven and `sounds/credits.txt` for sound effects. The source changes do not include these assets.
