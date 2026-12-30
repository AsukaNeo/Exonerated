EXONERATED {version} for Linux
A recompilation of Deathrow for the original Xbox, running natively on Linux.
https://github.com/AsukaNeo/Exonerated

This is the first Linux version. It has been tested on Ubuntu 24.04 with a
software Vulkan driver, not yet on a real graphics card. Please tell us how it
runs at https://github.com/AsukaNeo/Exonerated/issues: your distribution, your
graphics card, and what happened. Attach xbox_kernel.log, never game files.

WHAT YOU NEED
  - Your own copy of Deathrow for the original Xbox, North American release
    (version 3): its disc image (.iso), or its files (default.xbe and the
    data folder). Nothing from the game is included in this download.
  - A 64-bit PC with a Vulkan graphics driver, and Ubuntu 22.04, Debian 12,
    Fedora 36 or newer (glibc 2.35). Only Ubuntu 24.04 has been tried so far.

FIRST START
  1. Unpack this folder anywhere you like:
       tar xzf Exonerated-{version}-linux-x64.tar.gz
  2. Run "Exonerated" in it, from your file manager or a terminal:
       ./Exonerated
     If your file manager doesn't start programs, use the terminal.
  3. Choose your Deathrow disc image (.iso), or the default.xbe from its files.
     Exonerated checks that it is the supported release, then copies the game
     into a "game" folder here, movies and all. This happens only once
     (about 1.1 GB).
     You can also name it: ./Exonerated /path/to/deathrow.iso
  4. The title card opens: choose Play. Use the arrow keys or d-pad and
     Enter or A, or the mouse.
  To play from Steam, add Exonerated there as a non-Steam game.

SETTINGS
  Settings on the title card, or F10 (Back+Start on the pad) while you play.
  Switch tabs with Q/E, Tab or the bumpers. The text on the right explains
  each setting. The Shader setting and the built-in updater are only in the
  Windows version for now.

CONTROLS
  Any Xbox-style controller works as player 1. Keyboard: Enter = Start,
  Z X C V = A B X Y, WASD to move, arrow keys for the d-pad.
  F10 (or Back+Start on the pad): settings, with the way out of the game
  Alt+Enter or F11: windowed / full screen          F12: screenshot

IF SOMETHING GOES WRONG
  - Nothing opens: start it from a terminal, which shows the reason.
    "GLIBC_2.35 not found" means the system is too old.
  - No picture: check that Vulkan works (vulkaninfo, from your
    distribution's vulkan-tools).
  - "not the supported version": only the North American disc (version 3)
    works, because Exonerated is built from that exact program.
  - Saves, settings (exonerated.ini), logs and screenshots are kept in this
    folder, so you can copy the whole folder to another PC. If the folder
    can't be written, they go in ~/.local/share/exonerated instead. The
    "data" and "shadercache" folders are safe to delete.
  - For a new version, copy its files over the ones in this folder: your game,
    settings and saves stay.
  - For a bug report, attach xbox_kernel.log from this folder. Older ones are
    in "logs".

LEGAL
  Exonerated is MIT-licensed open source (see the licenses folder). It is an
  unofficial, free fan project, not affiliated with, endorsed by or sponsored
  by Ubisoft, Southend Interactive or Microsoft. The program contains code
  translated from the game's executable, and no textures, models, sound, music,
  movies, levels or disc files. It runs only on your own copy of the game.
  Parts of the xboxrecomp toolkit compiled into it are LGPL-2.1 (from xemu);
  their source is available at https://github.com/sp00nznet/xboxrecomp and
  this project's patch at https://github.com/AsukaNeo/Exonerated.
  SDL2, zlib, glslang and the DejaVu fonts are built in; their licences are in
  the licenses folder.
