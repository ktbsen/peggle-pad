# peggle-pad

Play **Peggle Deluxe** and **Peggle Nights** from Steam with a controller, the way they played on the Xbox 360.
Made for the couch: Steam Deck, a Steam Machine, a SteamOS or Bazzite box under the TV, Linux in Big Picture,
or Windows. No mouse needed.

peggle-pad is one small file (`wsock32.dll`) that goes in the game folder. The game's own files are not changed.
Remove the file and the game is exactly as before.

| Aiming with the stick (Steam box on a TV) | The pause menu on the controller |
|---|---|
| ![Peggle Deluxe level, aimed with the left stick](docs/steamos-aim.png) | ![Peggle Deluxe pause menu](docs/steamos-pause-menu.png) |

**You need:**

- Peggle Deluxe and/or Peggle Nights **bought on Steam** (app 3480 and 3540). Only the Steam versions are supported.
  No game files are included here.
- An Xbox controller, or any controller through Steam Input (PlayStation, Switch Pro, Steam Deck's own controls).

## What you get

- **The whole game on the controller.** Aim with the stick, fine-tune with the triggers, shoot with A, hold X to
  speed things up. Every menu works with the D-pad: Adventure, Quick Play, Duel, Challenge, Options, help pages,
  name entry, level select.
- **Safe defaults for kids.** Every screen starts on the button that moves on (Play Now!, Continue, Next Level),
  never on Quit, Delete or Main Menu. "Are you sure?" questions start on No or Cancel.
- **Fast loading:** the loading screen takes about one second instead of 12.
- **The mouse pointer hides** while you use the controller, and comes back when you touch the mouse.

On **Windows** you also get:

- **Sharp full screen at your screen's resolution.** The picture is scaled up cleanly. The sides are filled with a
  blurred, darkened copy of the picture instead of black bars.
- **Smooth frame rate** at your screen's refresh rate, for example 140 frames/s on a 144 Hz screen. The game still
  runs at the right speed.
- **Optional on-screen help** (`Overlay=1`, off by default): a soft glowing frame around the selected button and
  button hints with Xbox symbols, in English or Norwegian. Most players don't need it: the controls feel natural.

On **Linux / Steam Deck / SteamOS** the game shows its own picture and gamescope scales it to the screen.
Controls, safe defaults and fast loading work the same as on Windows. Read [Known limits](#known-limits) to see why.

## Install

Download the latest release from the [Releases page](../../releases) and unpack it. Close the game first.

### Windows

Double-click **`install.cmd`**.

It finds your Steam libraries and puts `wsock32.dll` next to `Peggle.exe` and `PeggleNights.exe`, in the games you
have. If there is already another `wsock32.dll` there (another mod), it asks first and keeps the old one as
`wsock32.dll.peggle-pad-backup`.

From a command line: `powershell -ExecutionPolicy Bypass -File install.ps1 [-Uninstall] [-Force] [-NoPause]`.

### Steam Deck, Steam Machine, SteamOS, Bazzite and other Linux

First, in Steam, **start each game once** and quit it. That creates the game's Proton folder. Then install in one
of three ways.

#### Option A: in Desktop Mode

1. On a Steam Deck or a SteamOS/Bazzite box, switch to **Desktop Mode** (Steam menu → Power → Switch to Desktop).
2. Download and unpack the release, open a terminal (Konsole) in that folder and run:

   ```
   ./install.sh
   ```

3. Switch back to Game Mode and start the game from Steam.

#### Option B: over SSH from another computer

Handy for a box under the TV, or a Steam Deck you don't want to take out of Game Mode. The Deck or box can stay
in Game Mode the whole time. Only the game itself must be closed.

1. **Turn on SSH once** on the Deck or box. On a Steam Deck this needs Desktop Mode one time. Open Konsole, set a
   password and start the SSH server:

   ```
   passwd
   sudo systemctl enable --now sshd
   ```

   On Bazzite you can also run `ujust ssh enable`.
2. On your own computer, unpack the release and copy the folder over. Use `deck@steamdeck.local` for a Steam Deck,
   otherwise your user name and the box's host name or IP address:

   ```
   scp -r peggle-pad-1.1.0 deck@steamdeck.local:
   ```

3. Log in and run the installer:

   ```
   ssh deck@steamdeck.local
   cd peggle-pad-1.1.0
   ./install.sh
   ```

4. Start the game from Steam.

To remove, run `./install.sh --uninstall` the same way.

#### Option C: paste one line into Steam's launch options

No Desktop Mode, no terminal, no other computer. Works in Game Mode on a Steam Deck, Steam Machine or
SteamOS/Bazzite box. In Steam, open the game's **Properties → General → Launch options** and paste:

```
curl -fsL -o wsock32.tmp https://github.com/ktbsen/peggle-pad/releases/latest/download/wsock32.dll && mv wsock32.tmp wsock32.dll; WINEDLLOVERRIDES="wsock32=n,b" %command%
```

Do it for each game, then press Play. Tip for the Steam Deck: send the line to yourself in a Steam chat and copy it
from there, instead of typing it on the on-screen keyboard.

What it does: each time the game starts, it downloads the latest `wsock32.dll` from this project's GitHub releases
into the game folder, then starts the game with Proton told to use it. So:

- It needs internet when the game starts. Without it the game still starts, with the copy it got last time.
- It always gets the newest release, so updates come by themselves.
- The download is public. No GitHub account or login is needed.
- To remove: clear the launch options. The file stays in the game folder but is no longer used.

If the controller moves a mouse pointer instead of playing, pick the **Gamepad** template in the game's controller
settings in Steam.

The script puts `wsock32.dll` in the game folder and tells Proton to use it. It does that by adding
`"wsock32"="native,builtin"` to the game's own Wine prefix (`steamapps/compatdata/<app id>/pfx/user.reg`). This
only affects that one game. Without it, Proton uses its built-in `wsock32` and ignores the file.

Works with native Steam and the Flatpak version, and with games in any Steam library folder (SD card included).

**Instead of the script,** you can copy `wsock32.dll` into the game folder yourself. Then set the game's launch
options in Steam (Properties → General → Launch options) to:

```
WINEDLLOVERRIDES="wsock32=n,b" %command%
```

### Check that it works

Start the game with the controller connected. A `peggle-pad.log` appears in the game folder, and it says
`pad: controller connected`. The loading screen should be done in about a second.

### Remove

- Windows: `install.cmd -Uninstall`
- Linux: `./install.sh --uninstall`

This removes `wsock32.dll`, `peggle-pad.ini` and `peggle-pad.log`, puts back a `wsock32.dll` that was moved aside,
and undoes the Proton override (Linux). On Windows it also sets the game's `ScreenMode` and `WaitForVSync` registry
values back to what they were before peggle-pad.

## Controls

### In menus

| Button | Does |
|---|---|
| D-pad or left stick | Move to the next button. On a slider, left/right changes the value. In a list, up/down moves the selection. |
| A | Select |
| B (or View/Back) | Back: presses the screen's Back/Cancel/No/Done/OK, Main Menu, or the round button in the corner |
| LB / RB | Page: the arrows in level select, Previous/Next in the help pages |
| Start | In a dialog over a level (character select and so on): opens the level's menu. Otherwise like B. |
| Right stick | Free pointer, for anything that isn't a button |

**Names** (new player, names in Duel): up/down changes the letter, right adds a letter, left deletes, A is done,
B cancels.

### In a level

| Button | Does |
|---|---|
| Left stick | Aim (turn the cannon) |
| LT or RT (hold) | Fine aim: slow, precise turning |
| LB / RB, D-pad left/right | Tiny steps (hold to glide slowly) |
| A | Shoot |
| X (hold) | Speed up time |
| Start (or View/Back) | Pause (the game's menu). B goes back to the game. |
| Right stick | Free pointer |

## Settings

`peggle-pad.ini` in the game folder is written the first time the game starts, with a comment for each setting.
Change a value and restart the game. Delete the file to get the defaults back.

| Setting | Default | What |
|---|---|---|
| `Presenter` | 1 | Own picture: sharp full screen, blurred sides, smooth frames. 0 = the game's own small window. Windows only. |
| `Borderless` | 1 | Borderless full screen. 0 = normal window, size from `WindowWidth`/`WindowHeight`. |
| `VSync` | 1 | Frames follow the screen's refresh |
| `Overlay` | 0 | 1 = glowing frame and button hints (needs `Presenter=1`) |
| `Language` | auto | Language of the button hints: `auto` (from Windows), `en` or `no` |
| `HideCursor` | 1 | Hide the pointer while the controller is in use |
| `LoadSpeed` | 20 | How much faster the loading screen runs. 1 = as the original. |
| `SteamOverlay` | 0 | 1 = let Steam's overlay draw in the game (see Troubleshooting) |
| `AimDegPerSec`, `SlowFactor`, `StepDeg`, `Deadzone`, `MenuCursorSpeed` | | Aim speed, fine aim, steps, dead zone, pointer speed |

## Known limits

- **Linux / Steam Deck: no upscaled picture, blurred sides or on-screen help.** Under Proton, peggle-pad turns
  `Presenter` and `Overlay` off by itself, whatever the ini says (the log says `running under Wine/Proton`). In
  testing, our own Direct3D 11 picture on the game's window made gamescope crash on an AMD GPU, and gamescope shows
  the hint window as an opaque window over the game. Gamescope scales the game's own picture, so it still fills the
  screen in 4:3.
- **Frame rate on Linux** is the game's own. The TV's refresh rate is the limit in any case (60 Hz on most TVs).
- **Only the Steam versions** of Peggle Deluxe (1.01) and Peggle Nights. Other versions (PopCap's own store, Origin,
  the EA app) start fine but parts may be skipped, with a line in the log.
- **Antivirus.** peggle-pad loads itself into the game the way many mods do: it stands in for a Windows DLL
  (`wsock32.dll`) and starts a thread in the game process. Some antivirus programs dislike that pattern. The full
  source is here, and you can build it yourself.

## Troubleshooting

Look in `peggle-pad.log` in the game folder first. It is written again on every start.

- **No log file appears (Linux).** Proton isn't using our file. Run `./install.sh` again with the game closed, or
  set the launch option above.
- **The game doesn't start at all.** Start it from Steam, not by double-clicking the exe. If that doesn't help,
  uninstall and see if the original starts.
- **The controller moves the mouse instead (Steam Deck, Steam Input).** Steam may use a mouse-and-keyboard layout for
  these old games. In the game's controller settings in Steam, pick the **Gamepad** template. peggle-pad needs to see
  a normal controller.
- **The controller does nothing.** Look for `pad: controller connected` in the log. The controller must be an
  XInput controller (Xbox, or one that acts like one). With a PlayStation controller: turn on Steam Input for the game.
- **Small window instead of full screen (Windows).** Look for `present:` in the log.
  - Without Direct3D 11 (`d3d11.dll` or `d3dcompiler_47.dll` missing), peggle-pad turns its picture off and lets the
    game show itself. The controls still work.
  - The game's own full screen can be turned on in the game's Options.
- **Steam's overlay (Shift+Tab, notifications, FPS counter) doesn't show (Windows).** That's on purpose. Steam's
  overlay draws into the game's small 800x600 picture, not into the sharp full screen. It got blurry, could cover
  buttons and would be mirrored out into the blurred sides. `SteamOverlay=1` turns it back on.
- **Something else looks wrong.** Set `Presenter=0` in the ini. You get the game's own window, with the controls
  as before.

## How it works

`Peggle.exe` and `PeggleNights.exe` are only a copy-protection shell from PopCap.

1. The shell unpacks the real game to `C:\ProgramData\PopCap Games\...\popcapgame1.exe` and starts it from there.
2. The shell loads `wsock32.dll` from the game folder. That's our file: it forwards every network call to Windows.
3. Our file loads itself into the game process (`CreateRemoteThread` + `LoadLibrary`).

Inside the game it does this:

- **Reads the controller** with XInput.
- **Reads the game's own list of buttons** from memory (the SexyApp engine's widget tree, with class names from RTTI)
  and moves the pointer there. In a level it works out a point on a circle around the cannon, and the game aims at
  the pointer.
- **Takes over the game's last "show the picture" call** (DirectDraw Blt), copies the finished 800x600 picture and
  draws it itself with Direct3D 11: upscaled, with blurred sides, and optionally with the frame and hints. When the
  game stands still (the pause menu draws only two pictures a second), a separate thread shows the last picture
  again so the frame and hints keep moving smoothly. (Windows only.)
- **Runs the game clock 20 times faster** while the loading screen is up. Loading waits for the clock, not for work.

No files on disk are changed. In memory it changes:

- a few of the game's own values: the clock speed during loading, where the picture sits in the window, and the
  game's two frame-wait flags
- 24 bytes of the game's code (26 in Nights), so the "is the pointer in the window?" check covers the whole window

Everything is checked before it is written. Anything that doesn't match is skipped, with a line in the log. The DLL
recognizes each game by the exe's PE header. In an unknown version it searches for the code by a byte pattern,
or leaves it alone.

Developer notes, addresses and test results (in Norwegian) are in `CLAUDE.md`.

## Building

- **Windows:** `.\build.ps1`. It uses zig as the C compiler from a local `.venv`. The result is `build\wsock32.dll`.
  `.\build.ps1 -Install` copies it to the game folder (the game must be closed).
- **Mac/Linux:** `make` (needs `mingw-w64`).

The DLL must be 32-bit. The version number is in `src/version.h` and shows in the file's properties and at the top
of the log. `tools/gen_def.py` writes `src/wsock32.def`, so names and ordinals match Windows' own `wsock32.dll`.

## License

MIT, see [LICENSE](LICENSE). peggle-pad is a fan project. It is not affiliated with or endorsed by PopCap Games,
Electronic Arts or Valve. Peggle is a trademark of Electronic Arts.
