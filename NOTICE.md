# What comes from where

## This repository

- `port/`, `build.sh`, the pages and `patches/app.patch`: copyright (c) 2026 makaka393, GPL-3.0 (`LICENSE`), except as below.
- `patches/` changes files of **watchdogs-nx v1.0.1** (commit `f7cb94aeb66fee324e510a4930a56164d589608f`) by BanhMi93P. The
  changes were made by makaka393 between 22 and 25 December 2026. The base itself is not in this repository; `build.sh`
  downloads it from its author.

| File | Changes | Licence |
|---|---|---|
| `patches/app.patch` | `app/` and `tools/` of watchdogs-nx: the renderer's and the game's hooks, the build | GPL-3.0 |
| `patches/sdk.patch` | `sdk/`, the ReXGlue SDK by Tom Clay with portions from Xenia, and its Switch layer | BSD-3-Clause (`licenses/ReXGlue-BSD-3-Clause.txt`) |
| `patches/xenosrecomp.patch` | XenosRecomp by hedge-dev and contributors | MIT (`licenses/XenosRecomp-MIT.txt`) |

- In `patches/sdk.patch`, the change to `guest_memory_switch.cpp` comes from
  [pes13-nx](https://github.com/Erikssen04/pes13-nx) by Erikssen04 (f44d36ae) and is under GPL-3.0, as that project.
- `port/sdk/thirdparty/FFmpeg/`: three small headers that choose FFmpeg's ready-made configuration for the platform
  (LGPL-2.1 or later, as FFmpeg).
- Made from the base's own files (GPL-3.0): `port/app/config/`, `port/app/renut_config.toml`, `port/app/renut_manifest.toml`, the
  lists in `port/app/src/cpu/hot/`, `port/app/src/watchdogs_embedded_assets.*` and `port/tools/switch_shaders.sh`.
- `port/app/config/`, `port/app/overrides.toml`, `port/app/renut_*.toml` and `title_addresses.h` list addresses in the game's
  program. They hold none of its code.

## Pictures

The start-up card (`port/app/splash/`) and the icon are original. The wallpapers on the card are drawn by code, the widgets and
the logo are PROJECT Marea's, and the text is set in Roboto Flex and Inter (SIL Open Font License 1.1; the font files are not
here). The name, logo and pictures of PROJECT Marea belong to makaka393. You may pass them on unchanged with this port.

## What the build downloads

watchdogs-nx brings its own list of everything it is made of: `work/THIRD_PARTY_NOTICES.md` after the first build. The build
also fetches [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) (Apache-2.0).
