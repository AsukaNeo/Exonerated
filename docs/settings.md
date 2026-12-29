# Settings and controls

## The title card

The game always starts on a title card: Play, Update (only when a newer
version is out), Settings, More Ports (opens the AsukaNeo page in your
browser) and Exit to Windows. Anything you change under Settings applies
right away, renderer and widescreen included, since the game hasn't started yet. It's saved to
`exonerated.ini` when you back out. Arrow keys or d-pad plus Enter or A work,
and so does the mouse.

## The in-game settings menu

Press F10, or Back+Start on the pad, while you play. The settings sit under
five tabs across the top, Display, Graphics, Controls, System and About;
switch with Q and E, Tab, Page Up/Down or the pad's bumpers (LB goes left along the tabs, RB right), or
click a tab. The text on the right
explains the setting you're on, and the footer shows the keys or the pad's
buttons, whichever you used last.

Most things change on the spot: vsync, scaling and filtering, render
resolution, the image options (anisotropic filtering, sharpening, FXAA, frame
generation), the FPS counter, rumble, the stick dead zone, PlayStation pads,
the master volume and pausing in the background. Closing the menu
saves it all to `exonerated.ini`, and Restore this tab's defaults puts the tab you're
on back to how the download ships.

Display mode, Monitor and Resolution wait for "Apply display changes", which
shows up once you've changed one; closing the menu drops them. Fullscreen
switches the monitor to the resolution you chose, and the menu then asks
whether to keep it: Enter or A keeps it, and anything else, or 15 seconds
passing, goes back.

The renderer and widescreen can't change mid-game. Pick a new value and a
"Restart now to apply" option shows up; it saves and restarts on the title
card.

Move with the d-pad, left stick or arrow keys, change values with left and
right, confirm with A or Enter, and close with B, Start or Esc. With the mouse,
click a row to change it and right-click to go the other way. The game keeps
running behind the menu but ignores your input while it's open.

With "Pause in background" on (it's off by default), the game and its sound stop
while its window is in the background or minimised, and carry on when you come
back. Movies are the exception: they keep playing, silently.

## Keys on the window

| Key | What it does |
|---|---|
| F10, or Back+Start on the pad | Settings menu |
| Alt+Enter or F11 | Windowed, or back to the last full-screen mode |
| F12 | Screenshot, saved in `screenshots/` |

## exonerated.ini

A downloaded build reads it from next to the exe, and writes it there with the
defaults below on its first start (the download doesn't include one, so an
update never overwrites yours). A dev build reads it from the folder you start
it in, or from next to the exe.
Every setting also has an environment variable that wins over the file, which
is handy for quick tests. The `[FBWIN] settings` line near the top of a log
shows what was actually used.

```ini
[display]
renderer=vulkan    ; vulkan (the default), gpu (Direct3D 11) or software
vsync=1            ; 0 turns vsync off
filter=sharp       ; sharp, bilinear, nearest or fsr (AMD FSR 1), for scaling
                   ; up to the window
scale=fit          ; fit (4:3 with bars), integer or stretch
mode=windowed      ; windowed, borderless or fullscreen (older ini files'
                   ; fullscreen=1 means borderless)
monitor=           ; \\.\DISPLAY2 and so on; empty is the primary monitor
resolution=desktop ; WxH for fullscreen, e.g. 1920x1080, or desktop
refresh=auto       ; for fullscreen: auto, max, or a rate your monitor offers
pause_on_focus_loss=0 ; 1 stops the game and its sound in the background
window_scale=2     ; starting window size, as a multiple of 640x480
present=d3d11      ; gdi is a plain fallback if Direct3D gives you trouble
fps_counter=0      ; 1 shows an FPS counter
render_scale=1     ; 1 to 8: draw at that many times the Xbox's resolution
                   ; (GPU renderer only; the download starts at 2)
widescreen=0       ; 1 uses the game's own 16:9 mode (the download starts at 1)
anisotropy=0       ; 2, 4, 8 or 16 keeps the floor and walls sharp at an angle
ui_scale=0         ; 2 or 4 redraws the HUD, menu art and fonts that much larger
                   ; with Super-xBR, so they stay sharp at a high render_scale
sharpen=0          ; 1 to 100, AMD FidelityFX CAS sharpening; 0 is off
brightness=100     ; 50 to 150 (percent): darker or brighter midtones
aa=off             ; fxaa or smaa smooths jagged edges (SMAA keeps them sharper;
                   ; older ini files' fxaa=1 still means FXAA)
fsr_sharpness=80   ; 0 to 100: how much FSR 1 sharpens (filter=fsr only)
shader=off         ; off, or a preset from the shaders folder, e.g. crt-lottes,
                   ; crt-hyllian-3d, scanlines, adaptive-sharpen or nvidia-nis
frame_gen=off      ; blend or motion: fills a high refresh rate display with
                   ; in-between frames (see below)

[input]
rumble=1           ; 0 turns rumble off
deadzone=0         ; extra stick dead zone, 0 to 32000
square_stick=0     ; 1 stretches the stick's diagonals to the corners
playstation=auto   ; auto, on or off: DualShock 4 and DualSense pads (see below)

[audio]
volume=100         ; master volume, 0 (muted) to 100

[game]
skip_intros=0      ; 1 starts at the title screen, without the intro movies
fps60=0            ; 1 runs matches at 60 frames a second instead of 30, at the
                   ; same game speed, from the next match on

[gameplay]
conquest_team=0    ; who plays your Conquest matches: 0 your team, 1 Angels,
                   ; 2 Slashers, 3 Titans, 4 Droids, 5 First Blitzers
bonus_prizes=1     ; what Conquest's sponsors, shutouts and challenge matches
                   ; pay: 0 half, 1 normal, 2 double, 3 triple, 4 five times
shutout_pay=0      ; 1 pays the shutout bonus, which the game announces but
                   ; never adds to your money
enhancement_prices=2   ; 0 free, 1 half, 2 normal, 3 double
enhancement_offers=0   ; 1: enhancement offers start over once you've had all five
team_tactics=0     ; 1: your team changes tactics by itself, as computer teams do
```

The environment variable for each one is its name in capitals with `RECOMP_`
in front, for example `RECOMP_RENDER_SCALE=2`. A few have their own names: the
renderer is `RECOMP_PB_BACKEND=d3d11`, `vulkan` or `cpu`, `fps60` is `RECOMP_60FPS`, `mode` is `RECOMP_DISPLAY_MODE`,
`pause_on_focus_loss` is `RECOMP_FOCUS_PAUSE`, `deadzone` is
`RECOMP_PAD_DEADZONE`, `square_stick` is `RECOMP_PAD_SQUARE` and
`playstation` is `RECOMP_PAD_PLAYSTATION`.

A few notes:

- Render scale, anisotropy, sharpening, anti-aliasing, the FSR filter, shaders
  and frame generation only apply to the GPU renderer.
- FSR 1 upscales the picture when the window is bigger than the render
  resolution (render scale 1 or 2 on a large screen); otherwise it scales like
  sharp. A RetroArch shader, when one is on, does the scaling instead.
- The GPU renderer keeps its compiled shaders in a `shadercache` folder next
  to the exe, so effects don't stutter the first time they appear after the
  first session. Deleting the folder is safe; it fills again as you play.
  `RECOMP_SHADER_CACHE=0` turns it off.
- In widescreen the HUD uses the game's own 16:9 layout. The movies were made
  for 4:3, so they stretch, just like on a widescreen TV.
- Frame generation doesn't speed the game up. It adds frames in between the
  game's own (30 a second in matches, 60 in menus), either by crossfading
  (blend) or by following the motion on screen (motion). The picture ends up
  about one game frame (33 ms) behind, and vsync stays on while it's in use.

## Controller

Any XInput controller works (Xbox 360, One or Series), and so do the
DualShock 4 and DualSense, by USB or Bluetooth. Other pads work through Steam
Input or DS4Windows. The first pad plays as player 1, and you can plug it in
or swap it while the game is running. The keyboard works at the same time.

| PC pad | Xbox | Keyboard |
|---|---|---|
| A B X Y | A B X Y | Z X C V |
| LB / RB | White / Black | Q / E |
| LT / RT | Left / right trigger | 1 / 3 |
| Left stick | Left stick | W A S D |
| Right stick | Right stick | I J K L |
| D-pad | D-pad | Arrow keys |
| Start / Back | Start / Back | Enter / Backspace |
| LS / RS click | Left / right thumb | Shift / Ctrl |

On a PlayStation pad, Cross Circle Square Triangle are A B X Y, L1 / R1 are
White / Black, L2 / R2 the triggers, Share (Create) is Back and Options is
Start. The PS button is Back+Start, so it opens the settings menu.

- The right stick strafes. LT works as a modifier with the face buttons (LT+B
  is a slide tackle, LT+A a dive), and RT swings the camera to the objective.
- On the Xbox, A B X Y, Black and White are pressure sensitive. A PC pad just
  sends them fully pressed.
- The game has its own stick dead zone. If your stick still drifts, raise
  `deadzone`.
- You'll feel rumble on hits and tackles.
- **PlayStation pads** (Controls tab) is Auto by default: a DualShock 4 or
  DualSense is read only while no Xbox-style pad is connected. Steam Input and
  DS4Windows show a PlayStation pad as an Xbox one, so this keeps one pad from
  counting as two players. Set it to On to play an Xbox pad and a PlayStation
  pad together, or Off to leave PlayStation pads to Steam or DS4Windows.

How the controller is wired up underneath is in
[developers.md](developers.md#the-controller-under-the-hood).
