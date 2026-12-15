<div align="center">

# Catherine: Full Body - PC Port (iGPU Compatibility Fork)

### Native PS4-to-PC port for Windows and experimental Linux/Steam Deck, with up to 240 FPS, Brazilian Portuguese translation, online multiplayer, up to 4K, the TRG Launcher, and an experimental Intel integrated graphics compatibility initiative.

[![Upstream release](https://img.shields.io/github/v/release/saulob/catherine-full-body-pc?style=for-the-badge&label=upstream%20release&color=d12a78&labelColor=2b1020&include_prereleases&cacheSeconds=300)](https://github.com/saulob/catherine-full-body-pc/releases/latest)
[![Upstream downloads](https://img.shields.io/github/downloads/saulob/catherine-full-body-pc/total?style=for-the-badge&color=d12a78&labelColor=2b1020&cacheSeconds=300)](https://github.com/saulob/catherine-full-body-pc/releases)
![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20experimental%20%7C%20Steam%20Deck%20experimental-9c2461?style=for-the-badge&labelColor=2b1020)

<sub>The game's original PS4 x86-64 code runs directly on the PC, with replacement PS4 system libraries and a Vulkan renderer derived from <a href="https://github.com/shadps4-emu/shadPS4">shadPS4</a>. It is not the Switch version and not an emulator. <b>The game itself is not included</b>: bring your own legally obtained, decrypted Catherine: Full Body PS4 package of a supported build.</sub>

</div>

<img width="1370" height="768" alt="2026-12-08_21-13" src="https://github.com/user-attachments/assets/3b5e3568-3d7d-4384-ac40-e046b15dd1b0" />

## About this fork

This is an independent compatibility-focused fork of [saulob/catherine-full-body-pc](https://github.com/saulob/catherine-full-body-pc), maintained at [sicknessTaco/catherine-full-body-pc-igpu](https://github.com/sicknessTaco/catherine-full-body-pc-igpu). Its goal is to improve the original port on low-end PCs and Intel integrated graphics, while preserving the original game behavior and upstream features.

The Intel graphics work is **experimental and in development**. The upstream project currently requires Vulkan 1.3; this fork does not yet establish a lower minimum Vulkan version or guarantee compatibility with legacy Intel GPUs. Local fixes, performance and gameplay results must be verified before being described as released features.

## Intel iGPU compatibility

| Target test system | CPU | Graphics | Compatibility status |
| --- | --- | --- | --- |
| FrankenLenovo (Lenovo IdeaPad Slim 3i 15IAN8) | Intel Processor N100 | Intel UHD Graphics | Experimental target; runtime and gameplay validation pending |
| HDSPi7-4770 | Intel Core i7-4770 | Intel HD Graphics 4600 | Legacy graphics target; compatible renderer/driver path not yet verified |

### Development priorities

- Investigate and resolve graphics initialization and runtime failures on Intel integrated graphics.
- Improve stability on low-end hardware and systems using shared graphics memory.
- Investigate compatibility paths for legacy Intel GPUs that cannot satisfy the upstream Vulkan 1.3 requirement.
- Validate rendering at lower internal resolutions, starting at 480p and 30 FPS, before increasing visual quality or frame rate.
- Preserve the original port's gameplay timing, save integrity, launcher functionality and multiplayer behavior when applying compatibility changes.

These are development objectives, not a verified list of completed patches. No FPS benchmark or successful playthrough on either target system is claimed here.

## Features

The following features are inherited from the upstream project; their availability on the experimental Intel graphics paths has not yet been fully validated.

- **Native high refresh rates up to 240 FPS, without frame interpolation**: the game renders new frames at its original
  speed (USA 1.00). See [Native High Refresh Rate](#native-high-refresh-rate)
- **Exclusive Brazilian Portuguese translation**, made for this PC port. See
  [Brazilian Portuguese Translation](#brazilian-portuguese-translation)
- **Online cooperative and competitive multiplayer**: Ranked, Casual and Friend Match, friends, invitations and
  leaderboards, at 30 FPS. See [Online Multiplayer](#online-multiplayer)
- **Local multiplayer** with a second controller
- **Up to 4K internal render resolution**: 480p, 720p, Native (1080p), 1440p, 1800p or 4K, rendered by the game itself,
  not scaled from the window
- **Graphics**: SMAA anti-aliasing, AMD FSR 1 upscaling, RCAS sharpening, anisotropic filtering and VSync
- **Controllers**: Xbox, DualShock 4, DualSense and other SDL gamepads, with **Xbox or PlayStation button prompts** in the
  game's own menus
- **Skip Intro**, **Exit Game** and the additional content already inside the game files (**Enable DLC Content**)
- **Local PS4 trophies** with in-game notifications
- **Save recovery**: an interrupted save is completed or discarded, so you keep a whole save
- **Launcher with installer**: installs your own `.pkg` after checking that it is a supported build
- **Self-updater**, with **recovery of an interrupted update**; the game, saves, settings and logs are kept
- **Bug Report** in the launcher, with **My reports** and developer replies
- **Native builds**: Windows x64, and an experimental native Linux x86-64 AppImage that needs no Proton or Wine
- **Experimental Steam Deck support**

## What you need

- Windows 10 (1903 or newer) or Windows 11, 64-bit
- **Or, experimental:** Linux x86-64 with glibc 2.31 or newer, including the Steam Deck (see
  [Linux and Steam Deck](#linux-and-steam-deck))
- A graphics card and driver with **Vulkan 1.3** for the current upstream renderer. Intel iGPU and legacy graphics compatibility are experimental targets of this fork; a reduced graphics API requirement is not yet confirmed.
- A processor with AVX and LZCNT (Intel Haswell, AMD FX or newer)
- About 13 GB of free space for the installed game
- **Your own legally obtained, decrypted Catherine: Full Body PS4 package** of one of these builds:

| Region | Title ID | Game version | `eboot.bin` SHA-256 | High FPS |
| --- | --- | --- | --- | --- |
| USA | `CUSA14836` | 1.00 | `715325ea0a2adec640fa65bab0138de01a11b5bb85d552aba0f3d722eeacf96d` | Yes |
| Europe | `CUSA15036` | 1.00 | `c60bf0f29d5000f385c4cc53c43173c1d80d496e1794bd6b7e2b3f668a328942` | No, 30 FPS |
| Europe | `CUSA15036` | 1.01 (SDK 5.05 backport) | `77082df94e4ee69650a7d456c41fb26307f1d76927698158c8e8bc01de99bef0` | No, 30 FPS |
| USA | `CUSA13836` | Digital 1.00 | `715325ea0a2adec640fa65bab0138de01a11b5bb85d552aba0f3d722eeacf96d` | Unverified |
USA 1.00 is the build that has been played. The European builds are supported by their shared code and automated checks,
and have not been play-tested for this release.

The `CUSA13836` digital entry is a candidate supplied for this fork. Its listed executable hash matches the USA `CUSA14836` 1.00 hash, but its Title ID, installation acceptance and high-FPS behavior have not been independently verified. It should not be considered an officially supported build until those checks pass.

## Installing

The instructions below refer to the **upstream release**. An upstream download does not include unpublished changes from this iGPU fork. Check the [fork's releases](https://github.com/sicknessTaco/catherine-full-body-pc-igpu/releases) for fork-specific packages, or build the fork from source when appropriate.

1. Download **CatherineFullBodyPC-v&lt;version&gt;-windows-x64.zip** from the
   [latest release](https://github.com/saulob/catherine-full-body-pc/releases/latest).
2. Extract it into a folder you can write to (not Program Files).
3. Run **catherine_full_body.exe**. The launcher opens.
4. On the **Play** page click **Install game...**
5. Select your own `.pkg` of a supported build. It is only read; the game is unpacked into the `game` folder next to the
   program.
6. Press **PLAY**.

**The game itself is not included**: the release contains no game package, game files or `eboot.bin`, and the port does
not download the game.

To bring the launcher back after turning **Show this launcher** off, hold **Shift** while starting, or start with
`--launcher`.

Any other version or region is refused before anything is unpacked or changed, and the launcher writes a diagnosis to the
log; send that log with [Bug Report](#bug-report).

## Native High Refresh Rate

Choose **30 (Original, default), 60, 90, 120, 144, 165 or 240 FPS** on the launcher's **Gameplay** page.

- **The game renders new frames**, with the whole engine running at the chosen rate. It does not repeat the previous
  frame to reach the number, and there is **no frame interpolation or frame generation**
- Timing corrections keep the original speed of gameplay, block movement and falls, puzzle input, timers and scripts
- **CUSA14836 USA 1.00 only.** The European builds run at 30 FPS
- **60 FPS has been played through.** 90 to 240 FPS are verified by automated emulation tests and still need play testing
- Your PC must sustain the chosen rate, otherwise the game runs slower
- **Online play requires 30 FPS**

Technical details are in [docs/GAME_PATCHES.md](docs/GAME_PATCHES.md).

## Brazilian Portuguese Translation

Exclusive to this PC port. Choose **Gameplay > Text Language > Português (Brasil)**. It covers:

- Story dialogue and event scenes
- Movie subtitles, and English text drawn into the picture of several movies
- Menus, system messages, tutorials and puzzle messages
- The Stray Sheep, the confessional, the cellphone and the Rapunzel arcade game, with accented letters
- Textures with text baked into them, rebuilt from your own game files
- Trophies, the launcher and the online screens

Voices are unchanged, and some text can still appear in English. The translation is most complete on **USA 1.00**; on the
European builds, movie subtitles, part of the system text, the title menu descriptions and the Rapunzel accents are not
applied.

## Online Multiplayer

The game's own online menus work through the port's own service, with **no PlayStation Network account**. It does not
connect to PlayStation Network or to console players.

- **Cooperative and competitive** play for two players: **Ranked Match**, **Casual Match** and **Friend Match**
- **Friends** by friend code on the launcher's **Online** page, and an optional **Lobby** (**Show me in Lobby**)
- **Invitations inside the game**: Y (Triangle) opens the friend picker; your friend gets an Accept or Decline prompt
- **Ranked Match leaderboards**: global, friends and your own position
- **Direct peer-to-peer** traffic between the two PCs, with a relay when they cannot reach each other

To play, open the launcher's **Online** page, turn **Online play** on (it is off by default), choose an **Online name**,
run the **Connection test** and press **PLAY**.

Two players meet only with the same game build, **30 FPS (Original)** and the same **Enable DLC Content** setting. On the
European builds the invite shortcut appears once Ranked or Casual matchmaking has started.

**What has been tested:** the service and the game's online entry points by automated tests, and manual play between two
instances on one PC. **No match between two PCs over the Internet has been played yet.** Windows and Linux are designed
to play together, which has not been tested either. More detail is in [docs/ONLINE.md](docs/ONLINE.md).

## Graphics and display

| Option | Values |
| --- | --- |
| Render resolution | 480p, 720p, Native (1080p), 1440p, 1800p, 4K |
| Frame rate | 30 (Original, default), 60, 90, 120, 144, 165, 240 (above 30 on USA 1.00 only) |
| Anti-aliasing | SMAA |
| Upscaling and sharpening | AMD FSR 1, RCAS sharpening |
| Texture filtering | Anisotropic, up to 16x |
| Window mode | Windowed, Borderless Fullscreen (**F11**) |
| Also | VSync, window size, monitor and graphics card selection, Letterbox or Stretch, frame counter |

**Render resolution** is the size the game itself renders at. Menus, text, logos and movies keep their 1920x1080 layout.
Above Native the game needs more graphics memory (up to 950 MiB more at 4K), and sizes other than Native are
experimental. The enhancements are off by default, and changes apply at the next game start.

On the **Gameplay** page:

- **Skip Intro** skips the ATLUS and CRI logos and the opening movie
- **Exit Game** is an entry of the main menu, below Config
- **Enable DLC Content** (off by default) unlocks on this PC the six content sets already inside the supported game
  files: Playable Character Set, Catherine Ideal Voice (Pretty, Lovely and Sexy Sets), Persona 5: Joker and Phantom
  Thieves Commentary, and Horn-Rimmed Glasses. Nothing is downloaded and saves are not changed by it
- **Allow overlay programs** lets recording, chat and performance overlays attach to the game
- On Intel processors, a correction stops a block pulled over an edge from leaving Vincent falling instead of hanging

## Controllers

- **Xbox**, **DualShock 4**, **DualSense** and other SDL gamepads, plus keyboard
- **Rebinding** for controller and keyboard on the launcher's **Controls** page
- **Controller prompts**: **Automatic**, **Xbox** or **PlayStation**, in the game's own menus and prompts
- A second controller signs in a second player for local multiplayer

If a controller does nothing, the log names it under `joystick without a gamepad mapping`. Add a
[SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) line for its GUID, ending in `platform:Windows,`
(`platform:Linux,` on Linux), to `user\gamecontrollerdb.txt` and restart.

## Saves and trophies

Everything is kept next to the program, so copying the whole folder to another PC takes your data with it:

| Path | Contents |
| --- | --- |
| `user\cfb.ini` | Launcher and game settings |
| `user\savedata\` | Your saves, per Title ID |
| `user\trophies\` | Trophy progress |
| `user\bug_reports.json` | The Bug Reports you sent, with their private receipts |
| `logs\` | One log per run (and crash dumps) |
| `game\` | The installed game, unpacked from your own package |

Reinstalling the same game build or updating the port keeps your data, and the `user` folder is the same on Windows and
Linux.

**Save recovery:** a save is written to a working copy and swapped in whole. After an interruption it is completed or
discarded, and the previous save stays. No separate backup copies are kept.

**Trophies** are local, shown on the launcher's **Trophies** page, with a short notice in game that **Trophy
notifications** turns off. Their names and icons are encrypted in your game files: enter your own Trophy Key on that page,
or import it from a shadPS4 `keys.json` or `config.toml`. No key is included, generated or sent, and unlocks are recorded
even without one.

**Updates:** the launcher checks GitHub for a newer release and installs it only when you choose **UPDATE NOW** and
**RESTART TO UPDATE**. A failed update is undone from a backup, and an interrupted one is undone at the next start of the
launcher.

## Screenshots

<img width="1368" height="770" alt="2026-12-08_21-15_1" src="https://github.com/user-attachments/assets/6182b9a7-7a75-4778-855f-2c24d843d6c9" />

<img width="1370" height="765" alt="2026-12-08_21-15" src="https://github.com/user-attachments/assets/b30506e5-3ced-48d6-b4e5-11e9a9b6e291" />

## Bug Report

The launcher's **Bug Report** page sends a report without an account:

1. Describe the problem.
2. Choose the log of that session.
3. Check the preview. The log passes a privacy filter before the preview is built.
4. Press **Send report**. Nothing is sent before that.

**My reports** lists the reports sent from this PC with their status and the developer's replies. A crash dump of that
session goes along unless you clear its box; it contains part of the game's memory and is not filtered.

## Linux and Steam Deck

**Experimental.** This is a native Linux x86-64 build, not Proton or Wine, with the same launcher, intended game features
and supported builds as Windows. The AppImage is built on Ubuntu 20.04, so it runs on glibc 2.31 or newer (Ubuntu 20.04,
SteamOS 3 and later distributions), and needs a Vulkan 1.3 driver, X11 or Wayland, and `curl` for updates and Bug Report.
It passes focused automated Linux tests and packaging checks, but **has not yet been played on a Linux desktop** and
**has not been tested on a Steam Deck**.

1. Download **CatherineFullBodyPC-v&lt;version&gt;-x86_64.AppImage** from the
   [latest release](https://github.com/saulob/catherine-full-body-pc/releases/latest) into a folder of its own.
2. Make it executable (`chmod +x`, or the file manager's **Properties**).
3. Run it. FUSE is not required: without it the AppImage extracts itself and runs from there for that run.
4. Install your own game package from the **Play** page, then press **PLAY**.

On a Steam Deck, do this in Desktop Mode, then add the AppImage to Steam with **Add a Non-Steam Game**. Do not force
Proton. Put `--launcher` in its Launch Options to open the launcher in Game Mode.

`game/`, `user/` and `logs/` are created beside the AppImage, or in `~/.local/share/CatherineFullBodyPC` when that folder
is read-only. More detail is in [docs/LINUX.md](docs/LINUX.md).

## Windows SmartScreen

Windows may warn the first time you run the program, because the release is not digitally signed. If you downloaded it
from this repository's releases page, choose **More info**, then **Run anyway**. The SHA-256 of every release file is in
its [release notes](https://github.com/saulob/catherine-full-body-pc/releases/latest).

## Reporting problems

The easiest way is the launcher's [Bug Report](#bug-report) page. You can also open an
[issue](https://github.com/saulob/catherine-full-body-pc/issues) and attach the newest log from the `logs` folder.

- **The launcher window does not open**: start it once with
  `catherine_full_body.exe --launcher --launcher-renderer software`
- **Windows no longer starts the program after an update**: unzip the release into a new folder and move `user\`, `game\`
  and `logs\` into it

## Known limitations

- **Intel iGPU compatibility is a work in progress.** Gameplay, stability and performance on the Intel N100 and HD Graphics 4600 have not been verified for this fork.
- **Legacy Intel HD Graphics 4600:** the upstream Vulkan 1.3 requirement remains a compatibility blocker unless a suitable alternative renderer or driver path is implemented and validated.
- The `CUSA13836` digital candidate is not confirmed as an accepted build.

- **Linux and Steam Deck** are experimental and not yet tested in gameplay
- **European builds** run at 30 FPS, have a less complete translation and have not been play-tested
- **Above 60 FPS** more play testing is needed
- **Online play** is 30 FPS only, between the same game build; no match between two PCs over the Internet has been played
- Only Ranked Match leaderboards are online; other score rankings and ranking replays are not kept online, and there is no
  voice chat
- **Vulkan 1.3 is required.** Render resolutions other than Native are experimental
- Self-updating from a published release has not been confirmed in real use yet
- On Linux a stack overflow ends the program without a crash report

## Building it yourself

Players do not need this: download the release instead.

### Windows (MSYS2 CLANG64)

Install [MSYS2](https://www.msys2.org); the scripts install the missing packages and fetch the pinned dependencies.

```powershell
.\tools\setup.ps1             # reports what is missing
.\tools\build.ps1             # incremental build into build\cmake\clang64\bin
.\tools\test.ps1              # headless tests
.\tools\package-release.ps1   # the Windows ZIP and the Linux AppImage, with their checks
```

### Linux (Ubuntu 20.04, x86-64)

```sh
tools/build.sh                # build/cmake/linux/bin/catherine_full_body
tools/build.sh --test         # headless suites
tools/package-linux.sh        # dist/CatherineFullBodyPC-v<version>-x86_64.AppImage
```

See [docs/LINUX.md](docs/LINUX.md) for the build environment.

## Repository layout

| Path | Purpose |
| --- | --- |
| `src/` | Native loader, PS4 system-library runtime, online play, game patches |
| `gpu/` | shadPS4-derived Vulkan video core |
| `launcher/` | Launcher pages, PKG installer, translation, trophies, Bug Report and updater |
| `localization/` | Brazilian Portuguese text and artwork recipes |
| `server/online/` | The Cloudflare Worker for online play and Bug Report |
| `tests/` | Headless test suites |
| `tools/`, `scripts/` | Build, test, packaging and developer scripts |
| `packaging/`, `patches/` | Icons, packaged READMEs, licenses and the AppImage inputs |
| `docs/` | Online play, Linux, game patches, runtime, references and release documentation |

## Supporting the upstream project

The original Catherine: Full Body PC port is maintained by [saulob](https://github.com/saulob). If you enjoy the project, consider supporting the original developer. The sponsor link below belongs to the upstream maintainer, not this fork.

<p align="center">
<a href="https://github.com/sponsors/saulob" target="_blank"><img src="https://img.shields.io/badge/GitHub%20Sponsors-Sponsor-EA4AAA?style=for-the-badge&logo=githubsponsors&logoColor=white" alt="GitHub Sponsors"></a>
</p>

## Credits

- [saulob](https://github.com/saulob/catherine-full-body-pc) and upstream contributors for the original native PC port, its runtime, renderer integration, localization and project infrastructure.
- [sicknessTaco](https://github.com/sicknessTaco/catherine-full-body-pc-igpu) for maintaining this experimental Intel iGPU compatibility fork.

- Catherine: Full Body belongs to ATLUS / SEGA. This is an unofficial fan-made PC port. It is not affiliated with or
  endorsed by ATLUS, SEGA or Sony Interactive Entertainment, and it contains no game files
- [shadPS4](https://github.com/shadps4-emu/shadPS4) for the Vulkan renderer and shader recompiler the video core is built
  on (see `gpu/VENDOR.txt`)
- The shared PS4 port infrastructure of the [Odin Sphere Leifthrasir](https://github.com/saulob/odin-sphere-leifthrasir-pc),
  [Dragon's Crown Pro](https://github.com/saulob/dragons-crown-pro-pc),
  [13 Sentinels: Aegis Rim](https://github.com/saulob/13-sentinels-aegis-rim-pc),
  [Alienation](https://github.com/saulob/alienation-pc),
  [God of War: Sons of Sparta](https://github.com/saulob/god-of-war-sons-of-sparta-pc) and
  [Shadow of the Beast](https://github.com/saulob/shadow-of-the-beast-pc) PC ports
- [TRG Launcher](https://github.com/TekRantGaming/trg-launcher) by TekRantGaming, the launcher interface (MIT)
- [SMAA](https://github.com/iryoku/smaa) by Jorge Jimenez et al., and AMD FidelityFX Super Resolution 1
- [FFmpeg](https://ffmpeg.org) (LGPL-2.1-or-later build) for the game's movies, SDL3, Dear ImGui and the Noto fonts
- Xbox controller illustration from the [Gamepad Asset Pack](https://github.com/AL2009man/Gamepad-Asset-Pack) by Al. Lopez
  (MIT)
- Every component, icon and artwork with its license: [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) and
  [packaging/licenses/THIRD-PARTY-LICENSES.txt](packaging/licenses/THIRD-PARTY-LICENSES.txt)

## AI disclosure

AI tools were used in the upstream project to assist with code analysis, development, debugging and documentation. OpenAI Codex is also being used to assist with this fork’s Intel iGPU compatibility work, code analysis and debugging. Fork-specific changes and hardware results require maintainer review and validation before being represented as tested or released.

## License

Original code in this project is licensed under the GNU General Public License v2.0 or later (GPL-2.0-or-later). See [LICENSE](LICENSE). The online service in `server/online` is GPL-2.0-only, as declared by the service it comes from, and is not part of the Windows or Linux package.

Third-party components retain their respective licenses and notices. See [packaging/licenses/THIRD-PARTY-LICENSES.txt](packaging/licenses/THIRD-PARTY-LICENSES.txt).

The game package and executable are not included. Catherine: Full Body and its assets are not covered by this project's license.
