#!/usr/bin/env bash
# The whole build on a Linux PC: from your own copy of the game to the files for the SD card.
#
#   bash tools/build_linux.sh <game folder>          every step; a step that is done already is left out
#   bash tools/build_linux.sh <game folder> nro ...  only the steps named (made again): tools code shaders nro package
#   bash tools/build_linux.sh nogame tools           what needs no game: does this PC have everything?
#
# <game folder> is the extracted game: default.xex with title update 2 applied, GAME*.DAT and GAME*.HDR. A pipeline_list.bin
# there (or PIPELINES=<file>), written by the port on your console while you play, has the shaders built just as the game
# uses them; without it the console finishes that work the first time it draws them. The result is
# out/sdcard/switch/legomovie-renut. Logs: out/build/<step>.log. JOBS sets how many compilers run at
# once (as many as there are processors, at most one for every 2 GB of memory).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME="${1:?the extracted game folder}"; shift
STEPS=" ${*:-} "
[ "$GAME" != nogame ] && GAME="$(realpath "$GAME")"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
PY="$ROOT/tools/pyshim/python3"
MEM=$(($(sed -nE 's/^MemTotal: +([0-9]+) kB/\1/p' /proc/meminfo) / 2097152))
JOBS="${JOBS:-$(($(nproc) < MEM ? $(nproc) : (MEM > 0 ? MEM : 1)))}"
LOGS="$ROOT/out/build"
mkdir -p "$LOGS"
cd "$ROOT"
chmod +x "$PY"  # the repository keeps no executable bits

say() { printf '%s  %s\n' "$(date +%T)" "$*"; }
die() { say "$*"; exit 1; }
# run <log> <command...>: quiet, the end of the log when it fails
run() { local log="$LOGS/$1.log"; shift; "$@" >> "$log" 2>&1 || { tail -25 "$log"; die "failed: $1 (see $log)"; }; }
# todo <step> <file made by it>
todo() { if [ "$STEPS" != "  " ]; then [[ "$STEPS" == *" $1 "* ]]; else [ ! -e "$2" ]; fi; }

# What must be there first.
if [ "$GAME" = nogame ]; then
  [ "$STEPS" = " tools " ] || die "only the step 'tools' works without the game"
else
  [ -f "$GAME/default.xex" ] || die "no default.xex in $GAME"
  for a in GAME GAME0 GAME1; do [ -f "$GAME/$a.DAT" ] && [ -f "$GAME/$a.HDR" ] || die "no $a.DAT / $a.HDR in $GAME"; done
  SUM=$(sha1sum "$GAME/default.xex" | cut -c1-40)
  [ "$SUM" = 48e2b985a00dcf8ea24c6d7aa66ddc8e1266bf89 ] ||
    die "default.xex is not the one this port is made for (Title ID 57520841 with title update 2 applied, decrypted): $SUM"
fi
for t in clang clang++ cmake ninja git python3 dxc glslangValidator; do command -v $t > /dev/null || die "not installed: $t"; done
python3 -c 'from compression import zstd' 2> /dev/null || die "Python 3.14 or newer is needed (compression.zstd)"
python3 -c 'import numpy' 2> /dev/null || die "not installed: Python's numpy (without it the shader tools leave a step out)"
python3 -c 'import sys; sys.path.insert(0, "tools/pyshim"); import xxhash' 2> /dev/null || die "not installed: libxxhash"
DXC_LIB="$(ldconfig -p 2> /dev/null | sed -nE 's/.*libdxcompiler\.so .*=> (.*)/\1/p' | head -1)"
[ -n "$DXC_LIB" ] || die "not installed: libdxcompiler.so (DirectX Shader Compiler)"
[ -x "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++" ] || die "no devkitA64 in $DEVKITPRO"
[ -f "$DEVKITPRO/portlibs/switch/lib/libopus.a" ] && [ -f "$DEVKITPRO/portlibs/switch/lib/libz.a" ] ||
  die "not installed: devkitPro's switch-libopus and switch-zlib"
if [ "$GAME" != nogame ]; then
  [ ! -L app/assets ] || [ "$(realpath -m app/assets)" = "$GAME" ] || rm app/assets  # the game has moved
  [ -e app/assets ] || ln -s "$GAME" app/assets
fi

REXGLUE="$ROOT/sdk/out/linux-amd64/Release/rexglue"
XENOS="$ROOT/out/xenos_recomp/XenosRecomp/XenosRecomp"
T="$ROOT/out/deko3d_tools"

if todo tools "$LOGS/tools.done"; then
  : > "$LOGS/tools.log"
  say "tools: the code generator"
  (cd sdk && run tools cmake --preset linux-amd64)
  run tools ninja -C sdk/out/build/linux-amd64 -f build-Release.ninja -j "$JOBS" rexglue
  say "tools: the shader translators"
  D=app/thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin/lib/x64
  mkdir -p $D && ln -sf "$DXC_LIB" $D/libdxcompiler.so
  run tools cmake -S app/thirdparty/reblue-XenosRecomp -B out/xenos_recomp -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DXENOS_RECOMP_RENUT=ON -DXENOS_RECOMP_DXIL=OFF
  run tools ninja -C out/xenos_recomp -j "$JOBS" XenosRecomp
  [ -d "$T/SPIRV-Cross" ] ||
    run tools git clone -q --depth 1 https://github.com/KhronosGroup/SPIRV-Cross.git "$T/SPIRV-Cross"
  run tools cmake -S "$T/SPIRV-Cross" -B "$T/spirv-cross-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSPIRV_CROSS_ENABLE_TESTS=OFF -DSPIRV_CROSS_SHARED=OFF -DSPIRV_CROSS_ENABLE_C_API=OFF
  run tools ninja -C "$T/spirv-cross-build" -j "$JOBS" spirv-cross
  run tools cmake -S app/thirdparty/uam -B "$T/uam-build" -G Ninja -DCMAKE_BUILD_TYPE=Release
  run tools ninja -C "$T/uam-build" -j "$JOBS" uam_tool
  # The Python tools call them by their Windows names.
  ln -sf spirv-cross "$T/spirv-cross-build/spirv-cross.exe"
  ln -sf uam "$T/uam-build/uam.exe"
  mkdir -p out/glslang/StandAlone && ln -sf "$(command -v glslangValidator)" out/glslang/StandAlone/glslangValidator.exe
  touch "$LOGS/tools.done"
fi

if todo code "$LOGS/code.done"; then
  : > "$LOGS/code.log"
  say "code: PowerPC to C++"
  (cd app && REXGLUE_DUMP_IMAGE=../out/renut_image.bin run code "$REXGLUE" --no-vfs_index codegen --ignore-stamp renut_manifest.toml)
  say "code: the optimising passes (about half an hour)"
  run code "$PY" tools/post_codegen.py
  run code "$PY" tools/check_hook_calls.py --fix
  touch "$LOGS/code.done"
fi

if todo shaders "$LOGS/shaders.done"; then
  : > "$LOGS/shaders.log"
  say "shaders: taking them out of the game"
  run shaders "$PY" tools/renut_shader_dump.py --image out/renut_image.bin --out out/renut_shader_dump
  run shaders "$PY" tools/legomovie_shader_files.py --game "$GAME" --out out/renut_shader_dump --jobs "$JOBS"
  say "shaders: translating $(find out/renut_shader_dump -type f | wc -l) (about ten minutes)"
  run shaders bash tools/switch_shaders.sh
  say "shaders: compiling them for the console"
  PIPELINES="${PIPELINES:-$GAME/pipeline_list.bin}"
  # --low-copies, --code-copy: also as dynamic resolution draws them.
  LIST=()
  [ ! -f "$PIPELINES" ] || LIST=(--list "$PIPELINES" --low-copies --code-copy 4:6)
  run shaders "$PY" tools/deko3d_variant_cache.py "${LIST[@]}" --generic --shipped-only \
    --glsl out/deko3d_shaders/glsl_opt --out out/deko3d_shaders.bin --jobs "$JOBS"
  run shaders "$PY" tools/make_dksh_idx.py out/deko3d_shaders.bin
  touch "$LOGS/shaders.done"
fi

if todo nro app/out/switch/renut.nro; then
  : > "$LOGS/nro.log"
  say "nro: configuring"
  run nro cmake -S app -B app/out/switch -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/tools/switch/cmake/switch-devkitA64.cmake" -DREXSDK_DIR="$ROOT/sdk" \
    -DPYTHON_EXECUTABLE="$PY" -DPython3_EXECUTABLE="$PY" \
    -DBANJO_DEKO3D_SPIRV_CROSS="$T/spirv-cross-build/spirv-cross" -DBANJO_DEKO3D_UAM="$T/uam-build/uam"
  say "nro: compiling with $JOBS jobs"
  run nro cmake --build app/out/switch -j "$JOBS"
fi

if [ "$STEPS" = "  " ] || [[ "$STEPS" == *" package "* ]]; then
  OUT=out/sdcard/switch/legomovie-renut
  mkdir -p $OUT
  cp app/out/switch/renut.nro $OUT/legomovie-renut.nro
  cp out/deko3d_shaders.bin out/deko3d_shaders.bin.idx $OUT/
  say "done: copy the folder switch in sdcard to the SD card, and the game folder to /switch/legomovie-renut/game"
fi
