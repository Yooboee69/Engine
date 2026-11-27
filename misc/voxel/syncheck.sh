#!/bin/bash
# Syntax-checks one engine/module source file against the engine's real headers, without SCons.
# usage (from the engine root):  misc/voxel/syncheck.sh modules/asset_bridge/editor/import_hub_window.cpp [-Imodules/asset_bridge] [-UTOOLS_ENABLED]
# First generate the *.gen.h headers once:  python3 misc/voxel/gen_check_headers.py . /tmp/voxel_gen
# Override the generated-header folder with VOXEL_GEN=/some/dir. Needs g++ only (no link, nothing is run).
GEN=${VOXEL_GEN:-/tmp/voxel_gen}
exec g++ -std=gnu++17 -fsyntax-only -w -DTOOLS_ENABLED -DDEBUG_ENABLED -DUNIX_ENABLED -DLINUXBSD_ENABLED -DPTRCALL_ENABLED -DTHREADS_ENABLED \
  -I. -I"$GEN" -Iplatform/linuxbsd -Ithirdparty -Ithirdparty/zlib -Ithirdparty/misc -Ithirdparty/libpng -Ithirdparty/zstd "$@"
