<p align="center">
  <img src="assets/exonerated-banner.png" alt="Exonerated" width="720">
</p>

<p align="center">
  <b><i>Deathrow</i> for the original Xbox, recompiled to run natively on Windows.</b><br>
  You bring your own copy of the game.
</p>

<p align="center">
  <a href="https://github.com/AsukaNeo/Exonerated/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/AsukaNeo/Exonerated?label=download&color=c8102e"></a>
  <img alt="Platform: Windows" src="https://img.shields.io/badge/platform-Windows-blue">
  <img alt="Original: Xbox" src="https://img.shields.io/badge/original-Xbox-107C10">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-lightgrey"></a>
</p>

<p align="center">
  <a href="https://decompbuddy.com/games/deathrow-exonerated-xbox"><img alt="Listed on Decomp Buddy" src="https://decompbuddy.com/badge.svg"></a>
  <a href="https://decompbuddy.com/games/deathrow-exonerated-xbox?install"><img alt="Install With Decomp Buddy" src="https://decompbuddy.com/install-button.svg"></a>
</p>

<p align="center">
  <a href="https://github.com/AsukaNeo/Exonerated/releases/latest"><b>Download</b></a>
  &nbsp;·&nbsp; <a href="#getting-started">Getting started</a>
  &nbsp;·&nbsp; <a href="#controls-and-settings">Settings</a>
  &nbsp;·&nbsp; <a href="#if-something-goes-wrong">Troubleshooting</a>
  &nbsp;·&nbsp; <a href="CHANGELOG.md">Changelog</a>
  &nbsp;·&nbsp; <a href="https://github.com/AsukaNeo/Exonerated/issues/new/choose">Report a bug</a>
  &nbsp;·&nbsp; <a href="#more-ports">More ports</a>
  &nbsp;·&nbsp; <a href="https://ko-fi.com/asukaneo">Support on Ko-fi</a>
</p>

> [!NOTE]
> Version 1.2. Full matches play from start to finish and Conquest works. A few
> small graphics glitches remain. If you hit something, please
> [open an issue](https://github.com/AsukaNeo/Exonerated/issues/new/choose).

## About

*Deathrow* came out in 2002, only ever on the original Xbox, and the studio
behind it is long gone. Exonerated takes the game's own code, turns it into C
and builds it for a modern PC. No emulator involved, and you get a few modern
comforts on top.

You need your own copy of the game. All of its art, sound, levels and movies
come from your copy, and none of them are included here.

Preview - [YouTube Gameplay Video](https://www.youtube.com/watch?v=RiJnfr17ujQ)

## What you get

| | Xbox | Exonerated |
|---|---|---|
| Resolution | 640x480 | Up to 2560x1920, changed while you play |
| Picture | 4:3 | The game's own 16:9 mode, or 4:3 |
| Frame rate | 30 in matches, 60 in menus | The same game speed, plus optional frame generation for high refresh rate monitors |
| Image options | None | Anisotropic filtering, sharpening, SMAA or FXAA, AMD FSR 1 upscaling and RetroArch shaders (CRT looks) |
| Display | Your TV | Windowed, Borderless or Fullscreen, on any monitor |
| Controls | Xbox pad | Xbox-style controllers, DualShock 4 and DualSense with rumble, or the keyboard |
| Saves | The console's hard drive | A `saves` folder next to the exe, so the whole thing is portable |

## Status

Working well:

- Full matches, Conquest, menus and all the movies
- Sound, controllers with rumble, and the keyboard
- Game speed that matches the Xbox
- A title card, and a settings menu laid out like a PC game's own
- The glow under the disc carrier and the lights by the goals

### Known issues

- A few textures glitch here and there, such as stripes on the backdrop of the
  loading screen before a match.
- It has only been tested on an NVIDIA GeForce RTX 5080. Reports from other
  graphics cards are very welcome.
- The exe isn't code signed, so Windows may warn about it (see
  [If something goes wrong](#if-something-goes-wrong)).
- Linux and Steam Deck through Proton or Wine are untested.
- Online play and System Link aren't possible.

Things I'd like to get to: the last graphics glitches, testing on more graphics
cards, button remapping, custom soundtracks and a Linux / Steam Deck build. Help
with any of them is welcome.

## Getting started

**What you need:**

- *Deathrow* for the original Xbox, the **North American release (version 3)**,
  either as a disc image (`.iso`) or as its files (`default.xbe` and the
  `data` folder)
- 64-bit Windows 10 or 11 and a graphics card that does Direct3D 11 (roughly
  anything from 2012 on)
- About 2 GB of free disk space: the download is about 16 MB, the copy of your
  game about 1.1 GB, and the game's own cache up to about 500 MB

Only this release works, because Exonerated is built from its exact program.
You can check your copy before downloading:

| | |
|---|---|
| Region | North America |
| Version | 3 |
| Title ID | 55530004 |
| `default.xbe` SHA-1 | `34ef43c83ffa6860019edc4fc183241107a11ed2` |

**Then:**

1. Grab the latest `Exonerated-…-windows-x64.zip` from
   [Releases](https://github.com/AsukaNeo/Exonerated/releases/latest) and unzip
   it wherever you like.
2. Run `Exonerated.exe` and point it at your disc image or `default.xbe`. It
   checks that it's the right release, then copies the game into a `game`
   folder next to the exe. That only happens the first time.
3. You'll land on the title card: Play, Settings or Exit.

<p align="center">
  <img src="docs/images/title-card.png" alt="The title card: Play, Settings, Exit to Windows" width="520">
</p>

Everything stays in the folder you unzipped. To update, unzip the new version
over the old one: your game, saves and settings stay put.

## Controls and settings

Any Xbox-style controller works, and so do the DualShock 4 and DualSense, with rumble. The keyboard works too.

Press **F10** (or **Back+Start** on a pad) at any time for the settings menu. Everything is there, including the controls for your pad or keyboard, and it's saved in `exonerated.ini` next to the game. **F11** switches between windowed and fullscreen, and **F12** takes a screenshot.

## If something goes wrong

**Windows or my antivirus warns about the exe.** The exe isn't code signed, so
SmartScreen may say it's from an unknown publisher (More info → Run anyway), and
a few antivirus tools don't like unsigned programs. Windows 11's Smart App
Control is stricter: it blocks unsigned programs outright and offers no way to
run them, so you'd have to turn it off. The checksum of each download is on its
release page, and you can always [build it yourself](#building-it-yourself).

**"Not the supported version".** Only the North American disc (version 3) works,
because Exonerated is built from that exact program.

**The picture looks wrong.** Try Renderer: Software on the Graphics tab. It's
slower and stuck at the Xbox's resolution, but it draws as the console did. Then
please tell me about your graphics card in an issue.

**It won't start, or it crashes.** Open an
[issue](https://github.com/AsukaNeo/Exonerated/issues/new/choose) and attach
`xbox_kernel.log`, which sits next to `Exonerated.exe`. Each start replaces it,
so grab it before you run the game again. Please don't attach game files.

**I want to go back to the default settings.** Use Restore defaults in the menu,
or delete `exonerated.ini`.

**Where are my saves?** In the `saves` folder next to the exe. Copy the whole
folder to another PC or drive and everything comes along.

## Building it yourself

First install these once:
[Build Tools for Visual Studio 2022](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022)
(pick "Desktop development with C++"),
[Python 3.8 or newer](https://www.python.org/downloads/) (tick "Add python.exe
to PATH") and [Git for Windows](https://git-scm.com/download/win).

1. Download this repo (Code → Download ZIP) and unzip it.
2. Make a `game` folder inside it and put your game there.
3. Run `build.bat`. It fetches the toolkit, checks your copy of the game and
   compiles everything. The first build takes a while.
4. Run `Play Exonerated.bat`.

If `build.bat` stops, it tells you what's missing. Install that and run it
again. Everything it printed is in `build.log`.

If you want to poke at the code, start with
[docs/developers.md](docs/developers.md).

## More ports

The other Xbox games I've recompiled to run natively on Windows. Each one
needs your own copy of the game.

| Port | Plays |
|---|---|
| [Aggro Royale](https://github.com/AsukaNeo/aggro-royale) | *Aggressive Inline* |
| [Famous Biker 2](https://github.com/AsukaNeo/famous-biker-2) | *Dave Mirra Freestyle BMX 2* |
| [BMX After Dark](https://github.com/AsukaNeo/bmx-after-dark) | *BMX XXX* |
| [AgesGT Offline](https://github.com/AsukaNeo/agesgt-offline) | *Sega GT Online* |
| [Titanium Legion](https://github.com/AsukaNeo/titanium-legion) | *Steel Battalion* (alpha in progress: the first mission plays) |
| [IronWing](https://github.com/AsukaNeo/ironwing) | *GunValkyrie* (beta) |
| [Swords to a Gunfight 2](https://github.com/AsukaNeo/swordstoagunfight2) | *Unreal Championship 2* (beta) |

All of them, new ones included, are listed at
[github.com/AsukaNeo](https://github.com/AsukaNeo). In the game,
**Settings > About** has the same links.

## Credits

- [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) by sp00nz and
  contributors, which this whole project is built on
- [xemu](https://github.com/xemu-project/xemu), our reference for how the Xbox
  hardware behaves
- [librashader](https://github.com/SnowflakePowered/librashader) and the
  [libretro shaders](https://github.com/libretro/slang-shaders), for the Shader
  setting
- apexJCL's [xboxrecomp fork](https://github.com/apexJCL/xboxrecomp), for showing
  how to run those on Direct3D 11
- AMD's FidelityFX CAS and FSR
- A professional coder's input throughout

Licences and details for all of these are in [NOTICE](NOTICE).

## Support

If you'd like to support this and the other ports, you can buy me a coffee on
[Ko-fi](https://ko-fi.com/asukaneo).

## AI assistance

AI (**Claude Opus 5.5**) was used as a development assistant for the intensely time-consuming recompilation work, to make this project a reality sooner. Human-made decompilation projects are the gold standard. View the use of AI in this project in whatever way feels most appropriate to you.

## Legal

Exonerated is an unofficial, free fan project. It isn't affiliated with, endorsed
by or sponsored by Ubisoft, Southend Interactive or Microsoft. *Deathrow* and Xbox
belong to their owners and are named only to say what this works with. No logo,
box art or other artwork from the game is used; the Exonerated logo was made for
this project.

**This repo** holds no game code, data or assets: only original source, scripts
and a patch against xboxrecomp.

**The download** holds the program, which contains code translated from the
game's executable, and no textures, models, sound, music, movies, levels or disc
files. It does nothing without your own copy of the game, which it checks at
every start. Please don't ask for game files or disc images, and don't share them.

The MIT licence ([LICENSE](LICENSE), [NOTICE](NOTICE)) covers this project's own
code. The software comes as is, without warranty of any kind.

<p align="center">
  <img src="assets/asukaneo-mark.png" alt="AsukaNeo" width="96">
</p>
