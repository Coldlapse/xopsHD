# xops : Remastered

**English** · [한국어](README.ko.md) · [日本語](README.ja.md) · Website: <https://xops.coldlapse.dev>

A remaster of the classic freeware FPS **X operations**, for modern PCs. It runs at your monitor's native resolution, in 16:9, with no frame cap, and it can use HD textures.

> **This project is a fork of [OpenXOPS](https://openxops.net/) 1.080.**
> OpenXOPS is an open-source re-implementation of X operations by the OpenXOPS Project / [-_-;](mikan), released under the BSD 3-Clause License.
> xops : Remastered is not affiliated with or endorsed by the OpenXOPS Project or team MITEI, the authors of X operations.

## What changed

| | X operations / OpenXOPS | xops : Remastered |
|---|---|---|
| Resolution | 640×480 | Native desktop resolution, or presets from 640×480 to 3840×2160 (4:3, 16:9, 16:10, 21:9) and custom |
| Aspect ratio | 4:3 | Wide FOV for 16:9 and wider; HUD and menus scale with the original layout |
| Frame rate | ~33 fps | Unlimited or capped. Game logic still ticks at the original 33.3 Hz and rendering is interpolated, so gameplay speed is unchanged |
| Textures | Original | Optional waifu2x-upscaled textures (`hdtex/`), anisotropic filtering |
| Mouse | Cursor position | Raw Input. This removes view jitter at high frame rates |
| Camera | Static | Walking head bob. The held weapon can be shown in first person (toggle with HOME) |
| In-game menu | ESC quits the mission | ESC pauses and opens options: volume, language, sensitivity, brightness, FPS cap and toggles |
| Death | Short freeze before "mission failure" | Failure shows as soon as HP reaches 0, and the camera falls with the body |
| Language | Japanese | Japanese / Korean font character set, switchable in game |
| Setup | `config.dat` needed from the config tool | `config.dat` and `config-openxops.ini` are created automatically |
| Multiplayer | None | Team deathmatch on a free community server, 6 vs 6 with bots and auto team balance |

## Install

**We only distribute the executable.** You need the original X operations game data, and you must get it yourself from its official source.

1. **Get X operations 0.96.** It is free.
   - Official site: <https://rucsgames.net/se/xops/>
   - Vector mirror: <https://www.vector.co.jp/soft/win95/game/se284467.html>
2. **Extract it** into a writable folder, for example `C:\Games\xops\`. Avoid `Program Files`.
   After extracting, the folder must contain the `data\` folder.
3. **Download `xopsHD.exe`** from [Releases](../../releases/latest).
   Put it in the same folder, next to `data\`.
4. **Run `xopsHD.exe`.**
   - Settings files are created on first launch.
   - If Windows SmartScreen appears, click *More info*, then *Run anyway*.
   - If you get an error about `d3dx9_43.dll`, install the [DirectX End-User Runtime](https://www.microsoft.com/en-us/download/details.aspx?id=35).

```
C:\Games\xops\
├─ data\              ← from X operations 0.96
├─ xopsHD.exe         ← from this project
├─ config.dat             (auto-created)
└─ config-openxops.ini    (auto-created)
```

### Optional: HD textures

The upscaled textures are derived from the game data, so they are **not** distributed. You can generate them yourself in a few minutes on a GPU:

1. Install [Python 3](https://www.python.org/downloads/).
2. Install [FFmpeg](https://ffmpeg.org/download.html) and put it on PATH.
3. Download [waifu2x-ncnn-vulkan](https://github.com/nihui/waifu2x-ncnn-vulkan/releases).
4. Download [`tools/upscale_textures.py`](tools/upscale_textures.py) and run:

   ```
   python tools/upscale_textures.py C:\Games\xops C:\path\to\waifu2x-ncnn-vulkan.exe
   ```

The script writes upscaled copies to `C:\Games\xops\hdtex\` and does not touch the originals. Delete that folder to go back to the original textures.

### Korean text

The **Language** option only switches the font character set (Japanese ↔ Korean). Mission and briefing text comes from the game data. To read it in Korean you need a Korean-translated data set, which this project does not provide. With the original Japanese data, keep Language set to Japanese.

## Multiplayer

Click **< MULTIPLAYER (COLDLAPSE SERVER) >** in the main menu, read the notice, then click **CONNECT**.

> **The Coldlapse server is free and run in good faith. It may shut down at any time, without notice.**

- Team deathmatch on **DUEL**, BLUE vs GREEN, always 6 vs 6. Empty slots are bots, and a joining player takes a bot's place.
- Teams are balanced automatically. Player counts never differ by more than one, so the bots don't all end up on one side. A player who has to move switches at their next death, or after 10 seconds.
- First team to 50 kills wins, or the team ahead after 10 minutes. Respawn after 3 seconds, with 2 seconds of spawn protection (firing ends it).
- TAB shows the scoreboard. ESC opens the options and the **DISCONNECT** button; the game does not pause.
- Only the official `xopsHD.exe` from [Releases](../../releases/latest) can join. The server checks the SHA-256 hash of the exe and of the map file. Keep the game up to date.
- Your name is the player name in `config.dat`. The server address is `Server` under `[Multiplayer]` in `config-openxops.ini`.
- There is no client-side prediction yet, so your own movement lags by your ping plus about 60 ms.

### Hosting a server

Run the **official release** `xopsHD.exe` with `-server`. It opens a window that shows the match (LEFT/RIGHT switches the soldier you watch). Close the window to stop the server.

```
xopsHD.exe -server
```

Add `-console` to run without the game window. A console window shows the log and a status line every minute, and takes commands: `status`, `players`, `kick <slot>`, `restart`, `quit`. Closing the console or pressing Ctrl+C stops the server cleanly.

```
xopsHD.exe -server -console
```

- Forward **UDP 27150** on your router to the PC, and allow it in Windows Firewall.
- `xopsHD-server.ini` is created on first run: port, score limit, time limit, and the exe hash check. Clients running the same exe as the server are always allowed; `AllowedHashes` adds more.
- `xopsHD-server.log` records joins, leaves, rejects, kills and match results.
- To point clients at your server, set `Server = your.host:27150` under `[Multiplayer]` in their `config-openxops.ini`.
- The hash check stops modified or outdated clients from joining by accident. It cannot stop a determined cheater, who can send the official hash from a modified client.

## Settings

Most settings are in the main menu under **OPTIONS → EXTRA OPTIONS**, or in the pause menu (ESC) during a mission. You can also edit `config-openxops.ini` directly; every key is documented inside the file.

| Key | Meaning |
|---|---|
| `Language` | `0` = Japanese, `1` = Korean |
| `WindowSize` | `99` = native, `10`–`14` = 16:9 presets, `-1` = `CustomWidth` / `CustomHeight` |
| `MaxFPS` | `-1` = original 33 fps, `0` = unlimited, otherwise the cap |
| `VSync`, `HDTexture`, `Anisotropy`, `UIScale` | Graphics |
| `ShowArm`, `HeadBob`, `HeadBobScale` | First-person view |
| `RawMouse` | `1` = Raw Input (default), `0` = cursor position |
| `MasterVolume` | `0.0` – `1.0` |

You need to restart the game after changing the resolution.

## Building from source

The build uses [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) and targets i686. Run it from Git Bash:

```
TC=/path/to/llvm-mingw/bin ./build.sh
```

The output is `xopsHD.exe`.

The repository history starts from the unmodified OpenXOPS 1.080 source, converted from Shift-JIS to UTF-8. Run `git diff` against the first commit to see every change.

## License

- The source code is under the **BSD 3-Clause License**; see [LICENSE](LICENSE).
- Original code: Copyright (c) 2014-2023, OpenXOPS Project / [-_-;](mikan).
- Modifications: Copyright (c) 2026, xops : Remastered contributors, under the same license.
- X operations game data (models, textures, sounds and maps) is Copyright (c) 2003-2011 team MITEI. All rights reserved. It is not included and is not covered by this license.
