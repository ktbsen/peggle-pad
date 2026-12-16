# peggle-pad

Play **Peggle Deluxe** and **Peggle Nights** from Steam (and the free **Peggle World of Warcraft Edition**) with a controller, the way they played on the Xbox 360.
Made for the couch: Steam Deck, a Steam Machine, a SteamOS or Bazzite box under the TV, Linux in Big Picture,
or Windows. No mouse needed.

I made this so we could play it on the TV like we did in the 360 days.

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

peggle-pad is one file: **`wsock32.dll`**. Download it from the [Releases page](../../releases). Installing it
means putting that file in the game's folder. Close the game first.

The release also has small install scripts that do the same steps for you. You don't need them. They are
described below, so you know what they do before you run them.

### Windows

1. In Steam, right-click the game → **Manage → Browse local files**. A folder with `Peggle.exe` (or
   `PeggleNights.exe`) opens.
2. Copy `wsock32.dll` into that folder.
3. Connect your controller and start the game from Steam.

Do the same for the other game if you have both. That's all.

If there is already a `wsock32.dll` in the folder, another mod uses the same trick. Rename the old file
(for example to `wsock32.dll.old`) before you copy ours in.

**Or use the script:** double-click `install.cmd` (it starts `install.ps1`). In plain words, it:

1. reads where Steam keeps your games (from Steam's own settings),
2. copies `wsock32.dll` next to `Peggle.exe` and `PeggleNights.exe`, in the games you have,
3. asks before it touches another mod's `wsock32.dll`, and renames that one to `wsock32.dll.peggle-pad-backup`,
4. writes down the game's own screen settings (`ScreenMode`, `WaitForVSync`) under
   `HKEY_CURRENT_USER\Software\peggle-pad`, so uninstalling can put them back.

That's all. It doesn't download anything.

### Steam Deck, Steam Machine, SteamOS, Bazzite and other Linux

Here two things are needed: the file in the game folder, and a note to Proton to use it. Without the note,
Proton uses its own built-in `wsock32` and ignores the file. Pick one of these three ways.

#### 1. One line in Steam (easiest: no Desktop Mode, no terminal)

In Steam, open the game's **Properties → General → Launch options** and paste:

```
curl -fsL -o wsock32.tmp https://github.com/ktbsen/peggle-pad/releases/latest/download/wsock32.dll && mv wsock32.tmp wsock32.dll; WINEDLLOVERRIDES="wsock32=n,b" %command%
```

Do it for each game, connect your controller and press Play. Works in Game Mode. Tip for the Steam Deck: send the line to yourself in a
Steam chat and copy it from there.

What the line does: each time the game starts, it downloads the latest `wsock32.dll` from this project's GitHub
releases into the game folder (`curl ... && mv ...`), then starts the game with the note to Proton
(`WINEDLLOVERRIDES=...`). So:

- It needs internet when the game starts. Without it, the game still starts with the copy from last time.
- Updates come by themselves.
- The download is public. No GitHub account or login is needed.

#### 2. By hand

1. On a Steam Deck or SteamOS/Bazzite box, switch to **Desktop Mode** (Steam menu → Power → Switch to Desktop).
2. In Steam, right-click the game → **Manage → Browse local files**, and copy `wsock32.dll` into that folder.
3. In the game's **Properties → General → Launch options**, write:

   ```
   WINEDLLOVERRIDES="wsock32=n,b" %command%
   ```

4. Switch back to Game Mode, connect your controller and start the game.

#### 3. With the script (in Desktop Mode, or over SSH)

`install.sh` does way 2 for both games at once. Instead of the launch option, it writes the same note into the
game's own Proton settings (`steamapps/compatdata/<app id>/pfx/user.reg`, the line `"wsock32"="native,builtin"`),
and keeps a copy of that file first. That way the launch options stay empty. Start each game once before you run
it, so its Proton settings exist.

In Desktop Mode: unpack the release, open Konsole in that folder and run `./install.sh`.

Over SSH from another computer. Handy for a box under the TV: it can stay in Game Mode the whole time.

1. **Turn on SSH once.** On a Steam Deck that needs Desktop Mode one time: open Konsole and run `passwd` (choose
   a password), then `sudo systemctl enable --now sshd`. On Bazzite: `ujust ssh enable`.
2. On your own computer, unpack the release and copy the folder over. Use `deck@steamdeck.local` for a Steam
   Deck, otherwise your user name and the box's host name or IP address:

   ```
   scp -r peggle-pad-1.2.0 deck@steamdeck.local:
   ssh deck@steamdeck.local
   cd peggle-pad-1.2.0
   ./install.sh
   ```

Works with native Steam and the Flatpak version, and with games in any Steam library folder (SD card included).

If the controller moves a mouse pointer instead of playing, pick the **Gamepad** template in the game's controller
settings in Steam.

### Peggle World of Warcraft Edition

peggle-pad also works in **Peggle World of Warcraft Edition**, PopCap's free download from 2009. It is not on
Steam, and it comes as a `PeggleWoWSetup.exe` installer.

1. Get the game files out of the installer. On Windows, run it. On Linux you can skip the installer: it is a
   program with a cabinet archive (`MSCF`) at the end. Cut it out and unpack it, for example
   `tail -c +393225 PeggleWoWSetup.exe > wow.cab && bsdtar -xf wow.cab`. The game is in
   `files/Peggle World of Warcraft Edition`. Copy that folder somewhere without spaces in the path,
   for example `~/Games/PeggleWoW`.
2. Put `wsock32.dll` next to `PeggleWoW.exe`.
3. In Steam: **Add a Non-Steam Game** → `PeggleWoW.exe`. In its properties, set **Compatibility** to a Proton
   version and set the launch options to `WINEDLLOVERRIDES="wsock32=n,b" %command%`.

This game has no DRM shell: `PeggleWoW.exe` is the game itself, and it loads peggle-pad directly. The install
scripts don't know about it, so do these steps by hand.

### Check that it works

Start the game with the controller connected. A `peggle-pad.log` appears in the game folder, and it says
`pad: controller connected`. The loading screen should be done in about a second.

### Remove

- **By hand:** delete `wsock32.dll` from the game folder (and `peggle-pad.ini` and `peggle-pad.log` if you like).
  On Linux, also clear the launch options.
- **With the scripts:** `install.cmd -Uninstall` on Windows, `./install.sh --uninstall` on Linux. They also put
  back a `wsock32.dll` that was renamed, and take the note to Proton out again.

On Windows, peggle-pad sets the game to windowed mode, because it draws the full screen itself. After removing it,
turn **Fullscreen** back on in the game's Options if you want it. The uninstall script does that for you.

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
- **Only the Steam versions** of Peggle Deluxe (1.01) and Peggle Nights are supported.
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

## Building

- **Windows:** `.\build.ps1`. It uses zig as the C compiler from a local `.venv`. The result is `build\wsock32.dll`.
  `.\build.ps1 -Install -GameDir '<game folder>'` also copies it there (the game must be closed).
- **Mac/Linux:** `make` (needs `mingw-w64`).

The DLL must be 32-bit. The version number is in `src/version.h` and shows in the file's properties and at the top
of the log. `tools/gen_def.py` writes `src/wsock32.def`, so names and ordinals match Windows' own `wsock32.dll`.

## License

MIT, see [LICENSE](LICENSE). peggle-pad is a fan project. It is not affiliated with or endorsed by PopCap Games,
Electronic Arts or Valve. Peggle is a trademark of Electronic Arts.
