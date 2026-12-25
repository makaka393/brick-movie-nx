<div align="center">

<img src="port/tools/switch/icon/legomovie_icon_1024.png" alt="" width="140">

# LEGO Movie NX

Unofficial patches that run your own copy of The LEGO® Movie Videogame (Xbox 360) natively on a Nintendo Switch.

[**Discord: help, bug reports, news**](https://discord.gg/7JYQ2s9dK3) · [По-русски](README.ru.md) · [Building it](#building-it) · [Reporting a bug](#reporting-a-bug)

</div>

> [!IMPORTANT]
> This repository holds the port's own code and patches to open source code. It has no game files, no code or shaders from
> the game, no keys, and nothing that decrypts anything. Please do not ask for a ready-made NRO: it would contain the
> game's own code.

## How well it runs

Early days: the port has been played on one console, a Switch OLED in handheld mode.

| | |
|---|---|
| Works | Menus, saves, movies, cutscenes, the first level |
| Frame rate | Capped at 30. Without an overclock, menus and cutscenes stay close to 30 and the first level is mostly below it |
| What helps | A higher CPU clock. An earlier build without the cap made 37-40 fps in the first level at CPU 1683, GPU 921 and memory 2066 MHz, and 27 in its slowest 10 seconds |
| Picture | The 3D image moves between 540 and 720 lines to keep the frame rate up. Menus and text stay at 720 |
| Not tested | The later levels, docked mode, co-op, other Switch models |

If you get further than the first level, tell us [on Discord](https://discord.gg/7JYQ2s9dK3) how it went.

## What you need

- A Switch that runs Atmosphère, and about 6 GB on the SD card. Homebrew can get a console banned from Nintendo's online
  services. That risk is yours.
- Your own copy of the game for the Xbox 360 (title ID `57520841`), as a folder with `GAME.DAT`, `GAME.HDR`, `GAME0.*`,
  `GAME1.*` and `default.xex`. The last one has to be decrypted, with title update 2 applied (SHA-1
  `48e2b985a00dcf8ea24c6d7aa66ddc8e1266bf89`). There are no tools for that here.
- A PC with Windows 10 or 11, or with Linux, and about 15 GB of free space.

## Building it

It takes about an hour and a half on a fast PC. You can stop it and start it again: it goes on from there. Nothing of your game
leaves the PC.

**Windows.** The build runs in WSL, the Linux that comes with Windows. Turn it on once, in PowerShell as administrator, and
restart the PC:

```powershell
wsl --install --no-distribution
```

Then [download this repository](https://github.com/makaka393/lego-movie-nx/archive/refs/heads/main.zip), unpack it, and drop your
game folder on `build.cmd`. The first time it makes a Linux of its own for the build and installs the compilers there; your
Windows and any other Linux stay as they are. `wsl --unregister lego-movie-nx` removes it again.

**Linux.** On Arch Linux the first command installs what is missing, with devkitPro's repositories:

```bash
sudo bash setup-arch.sh
```

```bash
bash build.sh ~/my-game-folder
```

On another distribution install these first: clang, CMake, Ninja, git, Python 3.14 or newer with NumPy, xxHash, glslang, the DirectX Shader
Compiler with its library, pkgconf, the headers of libX11 and Wayland, and devkitPro's `switch-dev`, `switch-libopus` and
`switch-zlib`.

Both download [watchdogs-nx](https://github.com/BanhMi93P/watchdogs-nx) v1.0.1, the open source tree this port is based on, add
`port/` and `patches/` to it, and build the result from your game.

**The SD card.** Copy the folder `sdcard/switch` to the card, and your game folder to `/switch/legomovie-renut/game`:

```text
/switch/legomovie-renut/
  legomovie-renut.nro
  deko3d_shaders.bin
  deko3d_shaders.bin.idx
  game/                     default.xex, GAME.DAT, GAME.HDR, GAME0.*, GAME1.*
```

**Starting it.** Album mode has too little memory: hold R while you start any installed game, then pick the port in the
homebrew menu.

## Playing

- **PLUS + MINUS** opens the settings. The frame rate cap is there too: raise it if your overclock has room.
- A new place can stutter the first time you see it, while the console finishes its shaders. They are kept on the card.
  To have the PC build them all instead, copy `/switch/legomovie-renut/pipeline_list.bin` from the card into your game
  folder after an evening of play and build again with the steps `shaders package`: `build.cmd <folder> shaders package`, or
  `bash build.sh <folder> shaders package`.
- The options are in `legomovie_nx.toml` next to the NRO. `startup_card = false` turns the picture at the start off.

## Reporting a bug

Post it [on Discord](https://discord.gg/7JYQ2s9dK3) or open an issue, with:

1. What you did, and what you saw. A photo or a video helps.
2. The newest `/switch/legomovie-renut/logs/renut_NNN.log`, and `logs/rex/rex_crash.log` if there is one.
3. Your console, docked or handheld, and the clocks if you overclock.

The logs hold settings, file names of the game and timings. They hold no account data.

## How it works

On your PC, the Xbox 360 program is translated to C++ ahead of time ([ReXGlue](https://github.com/rexglue/rexglue-sdk)) and
compiled for the Switch. Direct3D calls go to a native renderer on deko3d (reNut) instead of an emulated GPU. No emulator
runs on the console.

| | |
|---|---|
| `port/` | The files of this port, laid over the base: hooks, a movie decoder, settings, build scripts, the start-up card |
| `patches/` | Changes to the base's own files |
| `build.sh` | Puts the two and the base together, and builds |
| `build.cmd`, `windows/` | The same on Windows, inside WSL |

## Who made it

Port by [makaka393](https://github.com/makaka393), who also makes PROJECT Marea, an always-on display for Windows. Marea is a
separate program that has nothing to do with this game or its owners.

It stands on other people's work, which the build downloads from its authors: [watchdogs-nx](https://github.com/BanhMi93P/watchdogs-nx) by
BanhMi93P, [renut-nx](https://github.com/ChanseyIsTheBest/renut-nx) by ChanseyIsTheBest, reNut by masterspike52, the ReXGlue
SDK by Tom Clay and contributors, [Xenia](https://xenia.jp), XenosRecomp by hedge-dev, and devkitPro's toolchain, libnx and
deko3d.

## Licence

GPL-3.0 ([LICENSE](LICENSE)). The patches to the SDK are BSD-3-Clause and those to XenosRecomp MIT, like the files they
change. What comes from where is in [NOTICE.md](NOTICE.md).

## Legal

LEGO® is a trademark of the LEGO Group of companies which does not sponsor, authorize or endorse this project.

This is a free fan project. It is not affiliated with or endorsed by the LEGO Group, Warner Bros., TT Games, Microsoft or
Nintendo. The game and all trademarks belong to their owners, and are named here only to say what the patches are for. You
need your own legally obtained copy.

If you hold rights in the game and something here concerns you, open an issue and it will be dealt with right away.
