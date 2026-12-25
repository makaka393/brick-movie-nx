#!/usr/bin/env bash
# legomovie-renut: tools/switch_shaders.ps1 on a Linux host. Translates out/renut_shader_dump with Renut's XenosRecomp
# (out/xenos_recomp, built standalone with XENOS_RECOMP_RENUT=ON against the system's libdxcompiler), makes the deko3d
# GLSL package (app/out/renut_switch) and the Switch shader cache from the host translation (out/pc/renut_gpu).
#   bash tools/switch_shaders.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PY="$ROOT/tools/pyshim/python3"
EXE="$ROOT/out/xenos_recomp/XenosRecomp/XenosRecomp"
COMMON="$ROOT/app/thirdparty/reblue-XenosRecomp/XenosRecomp/shader_common.h"
DUMP="$ROOT/out/renut_shader_dump"
WORK="$ROOT/out/deko3d_shaders"
PC="$ROOT/out/pc"
EARLY="$WORK/early_alpha_hlsl"
SPIRV="$WORK/spirv"
rm -rf "$EARLY" "$SPIRV"; mkdir -p "$EARLY" "$SPIRV" "$PC/renut_gpu"
cd "$ROOT"
BANJO_HLSL_DUMP_ONLY=1 "$EXE" "$DUMP" "$WORK/early_alpha_pass1.cpp" "$COMMON" "$EARLY"
"$PY" tools/renut_early_alpha.py "$EARLY"
"$PY" tools/pgr3_no_fallthrough.py "$EARLY" --hash-file tools/pgr3_no_fallthrough_hashes.txt
# One translation gives both the deko3d SPIR-V and the host cache (shader_cache.cpp) the Switch cache is cut from.
BANJO_HLSL_OVERRIDE="$EARLY" BANJO_DEKO3D_SPIRV_DIR="$SPIRV" "$EXE" "$DUMP" "$PC/renut_gpu/shader_cache.cpp" "$COMMON"
"$PY" tools/deko3d_shaders.py --spirv "$SPIRV" --out "$WORK" --no-uam  # tools/deko3d_variant_cache.py compiles them all
"$PY" tools/deko3d_glsl_opt.py --in "$WORK/glsl" --out "$WORK/glsl_opt"
"$PY" tools/deko3d_shader_package.py --glsl "$WORK/glsl_opt" --out app/out/renut_switch
"$PY" tools/renut_switch_shader_cache.py --pc "$PC" --no-spirv
ls -la app/out/renut_switch
