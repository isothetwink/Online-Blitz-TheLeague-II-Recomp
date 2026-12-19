BLITZ: THE LEAGUE II - ONLINE EDITION 1.3.0 (WINDOWS x64)
========================================================
https://github.com/isothetwink/Online-Blitz-TheLeague-II-Recomp

First run
  Extract the entire ZIP to a writable directory. Launch blitz2.exe and choose
  your own USA/Europe Xbox 360 disc image or an extracted folder containing
  default.xex. Allow 7 GB for extraction. Game data is not included. Select
  START GAME. The first shader compilation can take a minute.

Controls
  Press F1 or hold Start. Navigate with arrows or D-pad. Select with Enter or A.
  Go back with Esc or B. F3 toggles the FPS counter.

LAN and virtual LAN
  Both players should run 1.3.0 on the same network or virtual LAN. Open
  F1 > LAN records for display names and host bonus modes. Use the Xbox LIVE
  menus to host and search for the same match type. No Microsoft service is
  involved. If broadcasts are blocked, add the other PC's VPN address to
  lan_peers in the [blitz] section of blitz2.toml. Discovery uses UDP 14340.

  Ping in the upper right measures the round trip to the other player's
  discovery listener. Two dashes mean there is no recent reply.

  Rematch: within three minutes of session end, choose F1 > LAN records >
  Rematch. The opponent accepts in the same menu. When both see Ready, the
  previous host starts the same match type, then the guest searches. The
  search targets the previous host directly. Select again to cancel.

  Match history: use Left/Right to browse the last 100 completed ranked games
  recorded by this build. Your score is first. Provisional stats are discarded
  if the session ends without a confirmed finish. Old totals are retained.

Campaign
  Save your progress first. Open F1 > Cheats > Save editing in the clubhouse,
  verify the slot, select changes and confirm Apply and reload twice. Unsaved
  progress is lost. Match juice effects are separate from the weekly offer.

Settings
  Saved to blitz2.toml next to the program. Render resolution, anti-aliasing
  and the audio buffer apply at startup; changing them in the launcher
  relaunches once.
  Recommended: 2x render resolution, FXAA (extreme), 16x texture filtering.
  Keep VSync ON: the game runs at 60 fps and its speed follows the frame rate,
  so anything below 60 is slow motion (and with VSync off it doesn't advance
  at all). The menu goes up to 2x (60 fps on an RTX 4070 SUPER); 3x (about
  40 fps there) and 4x still work from the command line
  (--gpu.resolution_scale_x=3 --gpu.resolution_scale_y=3) for much faster
  GPUs.
  "Intro video: Skip" skips the opening logo video at startup.
  "Unlock all extras: On" shows every bonus mode, touchdown code, concept art
  piece and movie as unlocked. Your save keeps only what you really earned,
  so switching it Off puts everything back. Trophies, accolades and campaign
  challenges are not touched.
  "CPU waits: Smart" (the default) lets the game's idle threads sleep instead
  of spinning a whole CPU core each, as they did on the Xbox: about half the
  CPU use, which helps laptops and handhelds keep their speed. "Console"
  brings the old behaviour back.
  "Make a bug report" (launcher and in-game menu, F1) packs the newest logs and
  your settings into one file in logs\bug_reports, with your Windows user name
  hidden. Attach it to a GitHub issue.
  F12 saves a screenshot to screenshots\ as a PNG: the game's own picture at
  its render resolution, without the menus, the FPS counter or upscaling.
  To free F12: --blitz.screenshot_key=false, or RecompLauncher's row.

Save backups
  Each start copies your saves (user\) to save_backups\saves_<date>_<time>,
  unless they haven't changed since the last copy; the newest 10 are kept
  (--blitz.save_backups=N, 0 turns it off). To go back to one: close the game,
  then replace the contents of user\ with the backup folder's contents.
  Inside RecompLauncher the launcher keeps its own save backups instead.

Updates
  The launcher checks this fork's GitHub releases when it opens. When there is
  one, a popup offers UPDATE NOW or LATER: Update now downloads it, checks it
  against the checksum GitHub lists, puts the new files in place and
  restarts. Your settings, saves (user\) and game files (game\) stay. The
  Updates row shows the status; Left/Right turns the check off.

Command-line options (every setting in blitz2.toml works as --section.name=value)
  --blitz.game=PATH           your disc image or extracted folder; starts the
                              game directly (what RecompLauncher passes)
  --blitz.iso=PATH            set up from this disc image without the menu
  --title.game_root=PATH      play from this extracted game folder
  --blitz.launcher=false      skip the launcher and start the game directly
  --blitz.check_updates=false no update check this time
  --blitz.skip_intro=true     skip the opening logo video
  --blitz.unlock_all=true     show every extra as unlocked (save unchanged)
  --ui.fullscreen=true|false  fullscreen or windowed
  --gpu.driver=d3d12          use Direct3D 12 instead of Vulkan (Windows only;
                              much slower in this game)
  --gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2   render resolution
  --gpu.xenos.present_effect=fsr|cas|bilinear   scaling to your screen: AMD FSR 1
                              upscaling, AMD CAS sharpening, or plain (default)
  --blitz.aspect_ratio=21:9|32:9|16:9   ultrawide: widens the 3D view (the HUD
                              keeps its layout and is stretched to fit)
  --blitz.smart_wait=false    the Xbox's busy waits (more CPU; for testing)
  --blitz.wait_spin_us=100 --blitz.wait_sleep_us=100   smart wait timing
  --blitz.save_backups=10     save backups kept (0: off)
  --blitz.bug_report          write a bug report to logs\bug_reports and quit
  --blitz.screenshot_key=false  F12 takes no screenshots
  Note: options given on the command line are saved to blitz2.toml if you
  change a setting in the menu during that run.

Everything stays in this folder
  game\       the unpacked game files (from your disc)
  user\       profiles, campaign saves, achievements
  blitz2.toml settings
  cache\      compiled shaders (safe to delete; rebuilt on first use)
  logs\       a log of each run (bug reports in logs\bug_reports)
  save_backups\ copies of user\ from the last starts
  screenshots\  pictures taken with F12
  crashes\    crash dumps, if it ever crashes
  Delete the folder and it's all gone. The launcher updates in place; to
  update by hand, copy the new blitz2.exe
  and DLLs over the old ones; keep game\, user\, save_backups\ and blitz2.toml.

Known issues
  - The first time a new effect appears there can be a short stutter while its
    shader compiles (cached afterwards).
  - This multiplayer build requires 64-bit Windows.

Credits and licenses
  Multiplayer fork by isothetwink. Original port by nacholuver1 with Claude Code.
  ReXGlue SDK (https://github.com/rexglue/rexglue-sdk), based on Xenia
  (https://xenia.jp). Options menu design adapted from darkuni's MIT-licensed
  recomp menus (https://github.com/darkuni/outrun-arcade-recomp). See the
  licenses folder. Blitz: The League II is a trademark of its owners; this
  project is not affiliated with or endorsed by them.
