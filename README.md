# 🏈 Blitz: The League II — LAN multiplayer & campaign tools

**[Download v1.3.0 for Windows x64 (18.8 MiB)](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp/releases/download/v1.3.0/Online-Blitz-TheLeague-II-1.3.0-win64.zip)** · [Release notes](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp/releases/tag/v1.3.0) · [SHA-256 checksum](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp/releases/download/v1.3.0/Online-Blitz-TheLeague-II-1.3.0-win64.zip.sha256)

Play head-to-head on two PCs over LAN or VPN through the game's **Xbox LIVE** menus. Choose from six bonus modes, track your record against friends, or open **F1** to edit your campaign.

This is [isothetwink's fork](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp) of [nacholuver1's native PC port](https://github.com/nacholuver1/Blitz-TheLeague-II-Recomp). It uses [ReXGlue](https://github.com/rexglue/rexglue-sdk) to recompile the Xbox 360 game for PC. **You need your own copy of Blitz: The League II.** This repository includes no game data or generated game code.

[Getting started](#getting-started) · [LAN and VPN play](#lan-and-vpn-play) · [F1 menu](#f1-menu) · [Campaign editor](#campaign-editor) · [Build from source](#building-from-source)

## What's new in 1.3.0

- **Opening kickoff** — Fixed a timing bug that could trigger “Game session is no longer available” just before kickoff.
- **Live ping** — Check the top-right corner during a session for the round-trip time to your opponent.
- **Rematches and history** — Open [F1 → LAN records](#ping-rematches-and-match-history) to invite your last opponent back or review up to 100 ranked results.
- **Ranked records** — A disconnect before the game confirms a result no longer adds a win or loss to your standings.

## Getting started

Both players should install **1.3.0** on **64-bit Windows 10 or 11**. Each player needs their own USA/Europe Xbox 360 disc dump and about 7 GB of free space for the extracted game files. Vulkan is the recommended graphics backend.

1. [Download the Windows ZIP](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp/releases/download/v1.3.0/Online-Blitz-TheLeague-II-1.3.0-win64.zip) and extract it to a folder you can write to. GitHub's **Code → Download ZIP** contains the source files.
2. Run `blitz2.exe`. Choose **Use my disc image (.iso)** to extract your dump, or **Use an extracted game folder** and select the folder containing `default.xex`.
3. Choose **START GAME**. The first launch may show a black screen while shaders compile.
4. Press **F1** or **hold Start** on your controller to open the in-game menu.

### Upgrading an existing installation

1. Close Blitz and back up your `user` folder.
2. Extract the Windows ZIP. Open the folder inside it and copy its contents into the folder containing your existing `blitz2.exe`.
3. Replace the old program files. Keep your game files, `user`, `save_backups` and `blitz2.toml`.
4. Launch `blitz2.exe` and check that both players are on the same version.

> [!IMPORTANT]
> Install 1.3.0 manually if you're coming from 1.2.10. Its updater checks the original port. Starting with 1.3.0, the built-in launcher checks [this fork's releases](https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp/releases). You can turn **Updates** back on after upgrading. RecompLauncher manages its own updates.

## LAN and VPN play

Both PCs run the game locally. The Xbox LIVE menus connect to other copies of this fork on your network without using Microsoft's matchmaking service.

1. Connect both PCs to the same LAN or the same virtual LAN, such as Radmin VPN or ZeroTier. Use the same build on both PCs.
2. Open **F1 → LAN records**. Set **Your name** or leave it blank to use your profile name.
3. **Host** — Pick **Host bonus mode** before creating the match. Leave it **Off** for a normal game. Return to the game's **Xbox LIVE** menu and host a session.
4. **Guest** — Open **Xbox LIVE**, search for the same match type, and join the host. The host's bonus mode applies to both players.

The six host options are **Prison Ball**, **Butterfingaz**, **Make It Take It**, **Lucky 7's**, **Pain**, and **Bone Crushers**.

After a ranked match, open **F1 → LAN records** to see your overall record and leaderboard rank. Use Left/Right on **Opponent** to browse head-to-head results, points scored and allowed, and the last match date. Records are stored in `user/lan-records.txt`. You can also view rankings under **Xbox LIVE → Leaderboards**.

### Ping, rematches and match history

- **Ping** appears in the top right during a session. It measures the round trip to the other player's discovery listener once per second. Two dashes mean no recent reply. Both players need the new build.
- **Rematch** is available under **F1 → LAN records** for three minutes after a session ends. One player selects **Invite** and the other selects **Accept**. Once both see **Ready**, the previous host starts the same match type first. The guest searches for that type and contacts the previous host directly. Press Enter again to cancel. The game still opens a new session.
- **Match history** shows up to 100 recent ranked results on this PC. Select it and use Left/Right to see the date, opponent, score and bonus mode. Your score comes first. Earlier builds only kept totals, so older games won't appear here. A completed game may be missing if its final stats are incomplete or inconsistent.
- **Disconnect protection** holds provisional stats in memory until the game signals a finish and reports a result. Unfinished matches leave the saved standings alone. Existing records stay as they were.

### If the host doesn't appear

Discovery uses UDP port `14340` by default. Check that both PCs use the same discovery port. If the network blocks broadcasts or the game picks the wrong adapter, close the game and edit the existing `[blitz]` section of `blitz2.toml` on each PC.

For example, on a PC with VPN address `10.0.0.10` playing against `10.0.0.11`, use these values.

```toml
[blitz]
lan_play = true
lan_address = "10.0.0.10"
lan_peers = "10.0.0.11"
lan_discovery_port = 14340
```

Replace the examples with your own LAN or VPN addresses. Swap the two addresses on the other PC. Separate multiple peers with commas. Leave `lan_address` empty for automatic selection. Restart both games and search again.

### Reporting a disconnect

Rematches have had limited testing across different networks. If a session drops, note the exact error, when it happened, whether you hosted or joined, and whether you used LAN or VPN. For a kickoff disconnect, mention whether it happened at the opening kickoff or after a score.

Use **F1 → Make a bug report** to save diagnostics in `logs/bug_reports`. Review the files and redact IP addresses, player names and other private details before sharing them with your report.

## F1 menu

Use the D-pad or arrow keys to move, Left/Right to change a value, **A / Enter** to select, and **B / Esc** to go back. The mouse works too. Labels and values fit separate columns, and descriptions wrap above the controls.

| Menu | What you can do |
| --- | --- |
| **Cheats → Save editing** | Choose a campaign slot and edit the saved team, players, sponsors, and season stats. |
| **Cheats → Match juice effects** | Toggle any combination of 16 effects for your campaign team without buying juice in the clubhouse. This is separate from the weekly offer. |
| **Cheats → Unlimited Clash meter / Unlimited Unleashed** | Choose the team for each meter independently. |
| **Cheats → Home score / Away score** | During play, adjust either score by one with Left/Right or add seven with Enter. |
| **Cheats → End match** | Move the clock to 0:01 in the fourth quarter and finish after the play. |
| **LAN records** | Set your display name and host bonus mode, invite an opponent to a rematch, and browse rankings, opponents and match history. |

## Campaign editor

> [!WARNING]
> **Apply and reload discards unsaved play.** Save first and keep a separate copy of your `user` folder before editing. The standalone build also keeps up to ten startup backups by default in `save_backups` when saves change.

1. Load your campaign and return to the clubhouse.
2. Open **F1 → Cheats → Save editing**. Check the **Campaign** slot number and team name before changing anything.
3. Choose your edits. Leave options on **Keep** to preserve existing values.
4. Select **Apply and reload**, then select it again to confirm. The game tries to reload the active campaign directly from the clubhouse.

| Option | Effect |
| --- | --- |
| **Max Franchise ratings** / **Max roster ratings** | Set all nine ratings to 100 for Franchise alone or for the entire roster. |
| **Max money** / **Reputation** | Set the balance to $16,777,215 or choose a reputation level. |
| **Fill sponsor slots** / **Max sponsor rewards** | Unlock all 25 gear items. Max rewards also equips the top item in each category. |
| **Juice of the Week** | Choose which of ten juices the clubhouse offers this week. |
| **Grace stamina (+10%)** | Pin the team stamina perk to this campaign. It takes effect at match setup. **Keep (pinned)** means the pin is already saved. |
| **Team pro** / **Team con** | Change your team's positive and negative traits independently. |
| **Franchise stats** | Edit season totals. Press Enter to cycle the step through 1, 10, 100, and 1,000, then use Left/Right to adjust. Return to Save editing to apply. |

## Performance

Keep VSync on. If your PC can't hold 60 fps, lower **Render resolution** or select **30** under **Frame rate** to keep the game running at normal speed. **F3** toggles the FPS counter. **Intro video → Skip** skips the opening logo video.

## Building from source

Requirements (Windows x64):

- Visual Studio 2022 Build Tools (C++ workload, Windows SDK 10.0.26100)
- LLVM / Clang ≥ 20 (built with Clang 23) at `C:\Program Files\LLVM`
- Vulkan SDK (built with 1.4.363) at `C:\VulkanSDK\1.4.363.0`
- CMake ≥ 3.25 and Ninja (both come with the Build Tools)
- Python 3 (only for the helper scripts in `tools/`)
- Your own dump of the game

Different install paths: set `BLITZ_VCVARS` (path to `vcvars64.bat`), `LLVM_DIR` and
`VULKAN_SDK` before running the scripts.

```bat
git clone --recursive https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp.git
cd Online-Blitz-TheLeague-II-Recomp

rem 1. ReXGlue SDK v0.11.0 (submodule) + this project's patches, then build and install it
git -C deps/rexglue-sdk apply ../../patches/rexglue-dcbz-128.patch ../../patches/rexglue-audio-diag.patch ../../patches/rexglue-vsync-relaxed.patch ../../patches/rexglue-ffx-present.patch ../../patches/rexglue-vsync-guest-pacing.patch ../../patches/rexglue-first-press-user0.patch ../../patches/rexglue-audio-starve-snapshot.patch ../../patches/rexglue-gpu-pacing.patch ../../patches/rexglue-no-watermark.patch ../../patches/rexglue-frame-capture.patch
tools\build_sdk.bat

rem 2. Put your extracted disc in game\ (must contain default.xex), e.g.
python tools\extract_xiso.py "path\to\your.iso" game

rem 3. Build. The first build runs `rexglue codegen` (reads game\default.xex, writes the
rem    recompiled C++ to blitz\generated\), reconfigures, then compiles.
tools\build_blitz.bat release

rem 4. Player zip (blitz2.exe + DLLs + README + licenses, no game data) in dist\
powershell -ExecutionPolicy Bypass -File tools\make_release.ps1 -Version 1.3.0
```

`tools\build_blitz.bat package` builds Release and copies the program files into a local
`BlitzPC\` play folder without touching its saves or settings.

### Linux support

The upstream project supports Linux. This fork currently compiles [Windows-specific LAN code](blitz/src/blitz_lan.cpp) directly into the game. The included Linux scripts predate that change. For Linux builds of the original port, follow the [upstream instructions](https://github.com/nacholuver1/Blitz-TheLeague-II-Recomp#building-from-source).

### Game version

The setup screen only accepts the exact `default.xex` this project was made against (title
`4D5707E8`, SHA-256 in [blitz/src/blitz_setup.cpp](blitz/src/blitz_setup.cpp)). Another
release of the game needs its own addresses in the manifest and hooks, and a new hash.

## Source guide

| Area | Files |
| --- | --- |
| LAN discovery, sessions, and rankings | [LAN play](blitz/src/blitz_lan.cpp) · [Records](blitz/src/blitz_lan_records.cpp) |
| Campaign editing and reloading | [Save editor](blitz/src/blitz_campaign.h) · [Reload logic](blitz/src/blitz_resume.cpp) |
| Match effects and gameplay | [Juice effects](blitz/src/blitz_juice.h) · [Game hooks](blitz/src/blitz_hooks.cpp) |
| Launcher and F1 overlay | [Menu](blitz/src/blitz_menu.cpp) · [Settings](blitz/src/blitz_settings.h) · [Appearance](blitz/src/blitz_look.cpp) |
| Recompilation and runtime | [Manifest](blitz/blitz2_manifest.toml) · [Startup](blitz/src/main.cpp) · [SDK patches](patches/) · [Build tools](tools/) |

## Credits

- Multiplayer and campaign fork by [isothetwink](https://github.com/isothetwink).
- Original port written with [Claude Code](https://claude.com/claude-code) (Anthropic); project direction
  and play-testing by nacholuver1.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) by Tom Clay, built on [Xenia](https://xenia.jp).
- Menu layout adapted from [darkuni's outrun-arcade-recomp](https://github.com/darkuni/outrun-arcade-recomp) (MIT).
- Xenia testers' compatibility reports for this game pointed at the Direct3D 12 slowdown and
  the importance of VSync.
- Play-testing on handhelds by [audiowylde2345](https://github.com/audiowylde2345) (ROG Ally X)
  and [marsjoint](https://github.com/marsjoint) (Steam Deck): their FPS reports, logs and the
  Xenia VSync tip led to the 30 fps mode, and they tested it on real hardware
  ([issue #1](https://github.com/nacholuver1/Blitz-TheLeague-II-Recomp/issues/1)).
- See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal

This project's own code is MIT licensed ([LICENSE](LICENSE)). Blitz: The League II and its
code, assets and trademarks belong to their owners; this project is not affiliated with or
endorsed by them. The repository contains none of the game's files; the release `blitz2.exe`
contains code recompiled from the game's executable and loads all game data (models,
textures, audio, video) from your own disc. Use it only with a copy of the game you own.
