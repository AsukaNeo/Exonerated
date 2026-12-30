# Changelog

What changed in each download. The [Releases](https://github.com/AsukaNeo/Exonerated/releases)
page has the zips.

## 1.4.0 (2026-12-30)

- **New title card.** The menu is a list on a slanted panel with the logo on
  the right: Play, Update (when there is one), Settings, More Ports and Exit to
  Windows. More Ports opens the page with every other port in your browser.
- **Settings tabs run across the top**, so LB and RB move left and right along
  them. The text fits itself to the window, and the settings are regrouped:
  everything about smoothness together, and detail apart from picture.
- **Play Conquest as the Angels, Slashers, Titans, Droids or First Blitzers**
  (Settings > Gameplay > Play as). Your own team keeps its players and place.
- **Teammates can change tactics by themselves**, as computer teams do, with Team
  tactics on Automatic.
- **Conquest options**, on the same new Gameplay tab: bigger or smaller bonus prizes,
  cheaper or free performance enhancements, enhancement offers that keep
  coming, and shutout bonuses that are really paid (the game announces them but
  never adds the money). All of them start on the game's own values.
- Changes made in game are saved when you close the menu.
- **Fixed a rare freeze** where the picture stopped for good after the PC had been
  too busy for a couple of seconds. The game now carries on.
- The About tab shows Project page and Report a bug again; the list of ports
  had pushed them off the end.
- Keys pressed quickly in the menus are no longer lost.
- **The title card always shows.** An Enter or A still held from starting the
  game no longer presses Play before you've seen it.
- **F10 and Back+Start open the settings from the title card** too, not only in
  play.
- **Starts on a clean Windows.** The Microsoft runtime files the game needs are
  now in the zip.
- Fixed a rare black screen or freeze at start-up, and sound that could clip
  when many voices played at once.
- Can be set up and updated by RecompLauncher. Started from there, the game
  leaves updates to it.
- On Intel graphics, a workaround for small light squares flickering on some
  surfaces. Not tested on an Intel card yet.
- Fixed two comparisons in the game's translated code that always went one way.
- **A damaged disc image is refused** during setup, instead of installing a game
  with files missing.
- **Linux (test).** A native Linux download with the Vulkan renderer. No
  RetroArch shaders or built-in updates there yet.

## 1.3.0 (2026-12-28)

- **60 fps matches.** Settings > Display > 60 fps matches runs matches at a
  true 60 frames a second instead of the console's 30, at the same game speed.
  These are frames the game draws itself, not generated ones. Off by default;
  takes effect at the next match.
- **Fewer uneven frames** when sounds stop.
- Several smaller kernel fixes from upstream toolkit work.
- Building it yourself over an older copy: run `build.bat relift` once.

## 1.2.1 (2026-12-25)

- **Update button.** The title card shows when a newer release is out and can
  download and install it for you, keeping your settings. Settings > System >
  Updates: Notify (the default), Auto or Off. This version is the last one you
  need to fetch by hand.
- **Sharper HUD and menus** when the HUD upscaling setting is on: it now
  covers the HUD, menu and font textures in play, not only some of them.
- **Fewer hitches on Vulkan.** New effects are prepared on other CPU cores,
  and the ones you've met are remembered on your PC and prepared at the next
  start.
- **Sound filters follow the game.** The game's own low-pass and equalizer
  settings are applied.
- **Fixed a possible sound freeze** when a sound stopped at just the wrong
  moment, and made 3D sound take less CPU time.
- **Steadier long sessions.** The game's memory could run out of bookkeeping
  after tens of thousands of small allocations.
- **Logs for bug reports survive a restart.** Each start moves the previous
  `xbox_kernel.log` into `logs`, keeping the last 20.
- **The screen stays awake while you play**, even with only a gamepad in use.
- Several smaller kernel and audio fixes from upstream toolkit work.

## 1.2.0 (2026-12-13)

- **New menus.** The title screen is a row of buttons under the logo, and
  the settings are a sidebar of categories (Display, Graphics, Controls,
  System, About) with a description of the selected setting beside it.
  Switches and sliders show their state at a glance, and the button
  prompts follow what you're holding: Xbox, PlayStation or the keyboard.
  All of AsukaNeo's ports now share this layout. The About tab links the
  other ports and the Ko-fi page.
- **Render scale up to 8x** the Xbox resolution, the most the GPU allows.
- **Sharper HUD and menus at high resolutions.** Settings > Graphics >
  HUD and menu upscaling redraws the game's 2D art 2x or 4x larger with
  Super-xBR (from AntBox), so text and icons no longer look soft at a high
  render resolution. It's done in the background, so nothing stutters.
- **Brightness setting** on the Graphics tab, 50% to 150%.
- **Seven more shader presets:** crt-hyllian-3d, crt-nobody,
  crt-beans-fast, crt-newpixie-mini, scanlines, adaptive-sharpen and NVIDIA
  NIS. All are permissively licensed.
- **Renderer fixes for the other ports:** alpha-tested cut-outs (fences,
  foliage) keep their shape in the distance, and bloom passes read a
  properly averaged image at high render resolutions. Exonerated has
  little of either, so its picture is unchanged.
- **Hitch log:** a frame that stays on screen far longer than usual now gets
  its own `[HITCH]` line in the log, with the time, to help match a report
  to what was seen.
- **Vulkan is the new default renderer.** It needs a little less of the
  CPU and GPU than Direct3D 11, which helps on lower-spec PCs, and it's the
  way towards Linux. Direct3D 11 is still under Settings > Graphics >
  Renderer (`renderer=gpu` in the ini), and the game falls back to it if
  Vulkan won't start. An ini that already says `renderer=gpu` keeps
  Direct3D 11. `build.bat` downloads what it needs, so the Vulkan SDK isn't
  required.
- **SMAA and FSR 1.** Anti-aliasing (Settings > Graphics) now offers SMAA
  beside FXAA: it smooths jagged edges while keeping them sharper. The
  window filter adds FSR 1, AMD's upscaler, which keeps edges clean when the
  window is bigger than the render resolution.
- **Fewer first-time stutters.** Compiled shaders are kept in a
  `shadercache` folder next to the game, so an effect no longer hitches the
  first time it appears in later sessions (Vulkan keeps its pipelines there
  too).
- **Smoother frame generation.** Motion frame generation picks the motion
  for each pixel among its neighbours and searches at quarter-pixel
  steps, so edges stay sharper and the HUD stays still.
- **Toolkit v0.19.0.** The game's code is lifted again with xboxrecomp
  v0.19.0. Among the changes: a quad drawn at the far plane no longer
  streaks, colours are blended with perspective across a triangle, and
  depth offsets the game asks for are applied.
- **Four fixes to how the game's code is translated**, from apexJCL's
  xboxrecomp fork (MIT): `xchg` with memory is atomic, so two threads can't
  both take the same lock; a branch after two paths join tests the right
  value; a shift by zero leaves the flags alone; and an instruction that
  changes memory reads it once.
- **A rare sound freeze guarded against.** When the game's sound driver
  drops voices out of the sound chip's lists, they're put back (upstream
  xboxrecomp PR #402); another recompiled game froze after minutes of play
  without it. 16-bit surfaces are also cleared to the right colour (PR #410).

## 1.1.0 (2026-12-02)

PlayStation controllers, a master volume, and a newer toolkit.

- **PlayStation controllers.** A DualShock 4 or DualSense now works on its
  own, by USB or Bluetooth, with rumble. No Steam Input or DS4Windows
  needed. The PS button opens the settings menu, and the menu shows Cross and
  Circle while you use one. "PlayStation pads" on the Controls tab is Auto by
  default: it ignores them while an Xbox pad is connected, so a pad that Steam
  Input or DS4Windows already shows as an Xbox one doesn't count twice.
- **Master volume** on the System tab.
- **Laptops with two graphics chips** now run it on the fast one (NVIDIA or
  AMD) instead of the built-in one.
- **Toolkit moved to xboxrecomp v0.18.0**, with its fixes to how the game's
  code is translated: CPU flags kept across calls, narrow constants read at
  their real width, overflow and parity flags, the frame pointer across calls,
  byte multiplies and divides that wrote the wrong registers, and conditional
  jumps after an inline table that the translation used to drop.
- **Game files read on any drive.** Reads the game asks to make unbuffered
  failed on drives with 4096-byte sectors; they now go through Windows' cache.
- **Skip intro movies** on the System tab: straight to the title screen,
  without the logos and the intro. Off by default.
- **Square stick** on the Controls tab: a modern pad's diagonals reach the
  corners, the way the original Xbox pad's did. Off by default.
- **Building from source works on a fresh copy again.** `build.bat` now writes
  the file the disassembler needs and uses the toolkit's runtime header, and it
  says so if the toolkit folder left by an older build is the wrong version.

## 1.0.0 (2026-11-05)

The first full release.

- **The floor glows no longer blink.** The glow under whoever carries the disc,
  and the lights by the goals, used to flicker and break into stripes as the
  camera moved. They were losing a depth test against the floor they're drawn
  on; now they hold steady.
- **Updating keeps your settings.** The download no longer includes
  `exonerated.ini`; the first start writes one, so unzipping a new version
  over the old one leaves your settings alone.
- **Controls could stop working for a whole session** if the game was slow to
  start. The USB code gave up waiting after about 6 seconds, leaving no pad or
  keyboard until you restarted. Now it waits as long as it takes.
- **Pause in background is now off by default**, and you can also set it on the
  title card's System tab. An `exonerated.ini` you've already saved keeps its value.

## 0.9.7-beta (2026-11-03)

RetroArch shaders, for a CRT look or sharper upscaling.

- **Shader setting** on the Graphics tab: pick a preset to draw over the finished
  picture. `crt-lottes`, `crt-lottes-fast` and `crt-hyllian` give a CRT look, and
  `fsr` is AMD FSR 1. It's off by default and changes while you play.

## 0.9.6-beta (2026-11-02)

Smoother frame pacing and a fully portable install.

- **Smoother frame pacing:** the game's clock follows your monitor instead of
  drifting against it, and frames reach the screen at more even intervals.
- **Fully portable:** saves are in `saves` and the Xbox's caches are in `data`,
  all inside the download's folder.
- **Refresh rate** setting for Fullscreen.
- **Pause in background:** the game and its sound stop while the window is in the
  background. On by default.
- **Restore defaults** on each tab of the settings menu.
- **Keep or revert:** after a Fullscreen resolution change the game asks whether
  to keep it, and goes back by itself after 15 seconds.

## 0.9.5-beta (2026-10-29)

The settings menu is now laid out like a PC game's own.

- **Tabs:** Display, Graphics, Controls and System.
- **Display mode** (Windowed, Borderless or Fullscreen), **Monitor** and
  **Resolution**, which wait for "Apply display changes".
- A one-line description for each setting, prompts for whichever of keyboard or
  pad you used last, and text that scales with the window.
- A red and black theme, a proper icon and version details in the exe's Properties.
- The window is DPI aware, so Windows no longer blurs it on scaled displays.

## 0.9.2-beta (2026-10-27)

Conquest works.

- **Conquest:** its menus used to do nothing, because the code behind them was
  reached only through tables of function pointers and never got translated. It
  does now, and the team-bio screens no longer flicker.
- **Saves live beside the exe** in a `saves` folder.
- **Toolkit moved to xboxrecomp v0.16.0:** less buzz on looping sounds, 3D
  positioning for the game's 3D sounds, and file and timing fixes.
- When the GPU skips a frame, the window repeats the last frame instead of
  flashing an older one. Closing the window exits cleanly.

## 0.9.1-beta (2026-10-20)

First truly public release. Provide your own game files and go!

- Full matches on a Direct3D 11 renderer, at up to 4x the Xbox's resolution, in the
  game's own 16:9 mode
- Game speed that matches the Xbox, with optional frame generation
- Anisotropic filtering, sharpening and FXAA
- A title card, an F10 settings menu, a controller with rumble and the keyboard
- First-run import from your disc image, which checks it's the supported release
