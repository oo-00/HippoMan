HIPPO MAN
=========

A native port of the NES Mega Man games (1 to 6).  It contains no game data:
you play it with your own ROM files.

1. Start the game (HippoMan.exe on Windows, the .AppImage on Linux).
2. It opens on LOAD ROMS.  Drag your .nes files (or a folder of them) onto the
   window, or use BROWSE FOR ROM FILES / SCAN A FOLDER FOR ROMS.
3. Pick a game and play.  Your ROMs are remembered for next time.

Supported: the USA (NTSC) releases of Mega Man 1-6.  Files are recognised by
their contents, so the file names don't matter.  Any one game is enough.
The game's data is looked for anywhere in the file, so most copies work
(another header, a trainer, an overdump, reordered banks); one that differs a
little loads as a "close match" and may show the odd difference.

Controls (keyboard, all rebindable in the settings menu):
  Arrows        move              Enter        start
  X             jump (A)          Right Shift  select
  Z             fire (B)          A            turbo fire
  F1 or Esc     settings menu     H            hippo on/off
  F             sprite flicker    M  - =       mute, volume
Game controllers work too.

Window too big or too small?  Settings menu (F1) -> MAIN SETTINGS ->
WINDOW SIZE (1x to 8x) or FULLSCREEN.  The window can also be resized.

Widescreen: MAIN SETTINGS -> SCREEN.  WIDE shows a 16:9 view (enemies
spawn as on the NES; the ones about to appear show as ghosts); WIDE - WIDE
SPAWN also lets enemies come alive at the wider edges.

Settings and remembered ROM locations live in
  Windows: %APPDATA%\mm2port\        Linux: ~/.config/mm2port/

Hippo Man is a fan project, not affiliated with or endorsed by Capcom.
Mega Man is a trademark of Capcom.
