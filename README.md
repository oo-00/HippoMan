<p align="center">
  <img src="packaging/hippoman.png" width="96" alt="Hippo Man icon">
</p>

<h1 align="center">Hippo Man</h1>

<p align="center">
  <b>The NES Mega Man games 1–6, rebuilt as native C.</b><br>
  Not an emulator: the original 6502 game code, translated to C one routine at a time.<br>
  Bring your own ROMs. Play on Windows, Linux, or in your browser.
</p>

<p align="center">
  <a href="../../releases/latest"><b>⬇ Download</b></a> ·
  <a href="https://oo-00.github.io/HippoMan/"><b>▶ Play in your browser</b></a> ·
  <a href="#building-from-source">Build from source</a>
</p>

![Mega Man 1 to 6 running in Hippo Man](docs/screenshots/collage.png)

## What is this?

Hippo Man plays the six NES Mega Man games from their own logic, lifted out of
the cartridges and rewritten in portable C. It isn't an emulator: no CPU is
being simulated. Each game's engine has been translated routine by routine and
checked frame by frame against the real game.

Because it's real code instead of an emulated cartridge, it can do things the
NES couldn't:

- **No sprite flicker.** Every sprite is drawn, every frame, in all six games.
  Flip back to authentic flicker any time with `F`.
- **Widescreen.** A 16:9 view, 400 pixels wide, in all six games: the stage
  carries on past the NES's edges, and enemies waiting just off the old
  screen show as faint ghosts. **WIDE - WIDE SPAWN** goes further and lets
  them come alive at the wider edges. Set it in **MAIN SETTINGS → SCREEN**.
- **The Mega Game.** All your loaded games on one stage select: beat a game's
  Robot Masters to open its Wily castle, which opens the next game's.
  Progress for every game is saved together.
- **Boss Gauntlet.** Every boss from every game you loaded, back to back, with
  all weapons and one life.
- **The Hippo.** Mega Man II's hero is played by a hippo (on by default,
  `H` toggles it).

<p align="center">
  <img src="docs/screenshots/widescreen-mm3.png" width="98%" alt="Needle Man's stage in widescreen, a ghost enemy waiting at the right">
</p>
<p align="center">
  <img src="docs/screenshots/select.png" width="49%" alt="Game select">
  <img src="docs/screenshots/mega-game-select.png" width="49%" alt="The Mega Game's stage select">
</p>
<p align="center">
  <img src="docs/screenshots/mm2-heatman.png" width="49%" alt="Heat Man's stage, with the hippo">
  <img src="docs/screenshots/gauntlet-mm2-airman.png" width="49%" alt="Boss Gauntlet: Air Man">
</p>

## You need your own ROMs

**No game data is included**, not in this repository and not in any download.
Hippo Man reads the graphics, levels, music and everything else from your own
ROM files when it runs.

It works with the **USA (NTSC) releases** of *Mega Man*, *Mega Man 2*, … *Mega
Man 6* in `.nes` format. Any one game is enough to start, and each extra one
adds its game.

Files are recognised by what's in them, so their names don't matter, and
neither does the exact copy. Hippo Man looks for each game's data anywhere in
the file, so dumps with a different or junk header, a trainer, an overdump,
reordered banks or no header at all load as the original. A copy that differs
a little (another revision or re-release) loads as a **close match** and may
show the odd difference; the LOAD ROMS screen says which you have. A copy
with too little of the game in it (a heavy hack, or another region's
release) is turned down with how much of it was found.

## Playing

### Windows
1. Download `HippoMan-windows-x64.zip` from [Releases](../../releases/latest) and unzip it.
2. Run `HippoMan.exe`. (Windows may warn that it's from an unknown publisher:
   click *More info → Run anyway*.)
3. Drag your `.nes` files, or a folder of them, onto the window.

### Linux
1. Download `HippoMan-x86_64.AppImage` from [Releases](../../releases/latest).
2. Make it executable and run it:
   ```bash
   chmod +x HippoMan-x86_64.AppImage && ./HippoMan-x86_64.AppImage
   ```
3. Drag your `.nes` files onto the window, or use **LOAD ROMS → BROWSE**.

### In your browser
Open the [web version](https://oo-00.github.io/HippoMan/), choose or drop your ROM
files, and press **Play**. Your ROMs stay on your computer: they're kept in
your browser's storage for next time and never uploaded anywhere.

### Loading ROMs
On first start the game opens on **LOAD ROMS**. You can:
- drag and drop ROM files (or a whole folder) onto the window at any time,
- use **BROWSE FOR ROM FILES** or **SCAN A FOLDER FOR ROMS**,
- or pass them on the command line: `hippoman mm2.nes mm3.nes …`

ROM locations are remembered, so next time it goes straight to the game select.

### Controls

| Keyboard | Action | | Keyboard | Action |
|---|---|---|---|---|
| Arrow keys | Move | | `Enter` | Start |
| `X` | Jump (A) | | `Right Shift` | Select |
| `Z` | Fire (B) | | `A` | Turbo fire |
| `F1` / `Esc` | Settings menu | | `H` | Hippo on/off |
| `F` | Sprite flicker on/off | | `M`, `-`, `=` | Mute, volume |

Game controllers work out of the box. Everything can be rebound in the
settings menu (`F1`).

The window opens at the biggest whole-number scale that fits your screen
(up to 4×) and can be resized. **MAIN SETTINGS → WINDOW SIZE** sets it from 1×
(256×224) to 8×, and **FULLSCREEN** fills the screen. **SCREEN** picks the
NES's own 4:3 picture (**STANDARD**), the 16:9 view with enemies spawning as
on the NES (**WIDE**), or the 16:9 view with enemies spawning at its wider
edges (**WIDE - WIDE SPAWN**).

Settings are stored in `%APPDATA%\mm2port\` on Windows and
`~/.config/mm2port/` on Linux.

## Status

This is an early release: expect bugs. All six games are playable, but some
rooms, bosses or effects may still be off. If something
looks or plays differently from the original, please
[open an issue](../../issues) and include the game, the stage, and what
happened (a screenshot helps a lot).

## Building from source

You need a C compiler, `make`, and the SDL2 development package.

**Linux**
```bash
# Debian / Ubuntu / Mint      (Fedora: gcc make SDL2-devel   Arch: base-devel sdl2)
sudo apt install build-essential libsdl2-dev
make -j8
./build/hippoman
```

**macOS**
```bash
brew install sdl2
make -j8
./build/hippoman
```
(macOS builds aren't tested yet; reports welcome.)

**Windows** (in an [MSYS2](https://www.msys2.org/) UCRT64 shell)
```bash
pacman -S make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2
make -j8
./build/hippoman.exe
```

**Browser (WebAssembly)**: install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html), then:
```bash
source ~/emsdk/emsdk_env.sh
make wasm
make serve        # http://localhost:8000
```

**Packages**: `make windows` (cross-compiles a Windows zip from Linux) and
`make appimage` are what the release workflow in
[`.github/workflows/release.yml`](.github/workflows/release.yml) runs; see the
comments in the [`Makefile`](Makefile).

## Legal

Hippo Man is a fan project. It is not affiliated with, endorsed or sponsored
by Capcom. *Mega Man* and all related names, characters, graphics, music and
game data are the property of Capcom. This repository holds only original
code and art and contains none of that data; you need your own legally
obtained ROM files to play. Screenshots show the games as rendered from the
author's own ROMs.

The port's own code and art are released under the [MIT License](LICENSE).
