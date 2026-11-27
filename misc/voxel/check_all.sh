#!/bin/bash
# One command that repeats every check that is possible without building the engine.
# usage (from the engine root):  misc/voxel/check_all.sh [work_dir]
#   work_dir defaults to /tmp/voxel_check (generated headers, object files)
# Needs g++, binutils (nm, c++filt) and python3. Runs in about 3 minutes on 2 cores. Exit status 1 if anything failed.
#
# Steps: (1) generate the *.gen.h headers, (2) syntax-check every module source in editor / template_debug /
# template_release configuration plus the generated module-registration file, (3) syntax-check the engine files the
# rebrand and Simple Mode edits touched (files whose own includes are missing on this machine are reported as SKIP,
# not FAIL), (4) partial link check (misc/voxel/linkcheck.py), (5) the standalone algorithm tests under ASan+UBSan.
# "OK" means "syntax-checks / links as far as this machine can tell". It is not a build and not a run.
export PYTHONDONTWRITEBYTECODE=1
WORK=$(realpath -m "${1:-/tmp/voxel_check}")
GEN="$WORK/gen"
export VOXEL_GEN="$GEN"
MODS="voxel game_framework modeling cutscene sim_debug animation_studio texture_studio asset_bridge extra_formats"
fail=0
mkdir -p "$WORK"

echo "== 1. generated headers"
rm -rf "$GEN"
python3 misc/voxel/gen_check_headers.py . "$GEN" >/dev/null || { echo "header generation failed"; exit 1; }

echo "== 2. module sources (syntax)"
for cfg in "editor:" "template_debug:-UTOOLS_ENABLED" "template_release:-UTOOLS_ENABLED -UDEBUG_ENABLED"; do
  name=${cfg%%:*}; flags=${cfg#*:}; ok=0; bad=0
  for m in $MODS; do
    if [ "$name" = editor ]; then files=$(find modules/$m -name '*.cpp' -not -path '*tests_standalone*')
    else
      case $m in
        voxel|game_framework|modeling|cutscene|sim_debug) files=$(ls modules/$m/*.cpp);;
        *) files=modules/$m/register_types.cpp;;
      esac
    fi
    for f in $files; do
      if misc/voxel/syncheck.sh "$f" -Imodules/$m $flags 2>"$WORK/err.txt"; then ok=$((ok+1)); else bad=$((bad+1)); fail=1; echo "FAIL [$name] $f"; grep -v '^In file\|^ *from' "$WORK/err.txt" | head -5; fi
    done
  done
  if misc/voxel/syncheck.sh "$GEN/modules/register_module_types.gen.cpp" -Imodules $flags 2>"$WORK/err.txt"; then ok=$((ok+1)); else bad=$((bad+1)); fail=1; echo "FAIL [$name] register_module_types.gen.cpp"; head -5 "$WORK/err.txt"; fi
  echo "   $name: $ok ok, $bad failed"
done

echo "== 3. engine files touched by the rebrand / Simple Mode edits (syntax, editor configuration)"
ok=0; bad=0; skip=0
for f in $(grep -rIl 'VOXEL ENGINE\|ANTISPIRAL' --include=*.cpp main editor scene core servers drivers platform/linuxbsd 2>/dev/null | sort); do
  if misc/voxel/syncheck.sh "$f" 2>"$WORK/err.txt"; then ok=$((ok+1))
  elif grep -q 'fatal error: .*No such file or directory' "$WORK/err.txt"; then skip=$((skip+1)); echo "SKIP $f ($(grep -m1 'fatal error' "$WORK/err.txt" | sed 's/.*fatal error: //'))"
  else bad=$((bad+1)); fail=1; echo "FAIL $f"; grep -v '^In file\|^ *from' "$WORK/err.txt" | head -5; fi
done
echo "   engine files: $ok ok, $skip skipped (missing platform headers here), $bad failed"

echo "== 4. partial link check"
python3 misc/voxel/linkcheck.py . "$GEN" "$WORK/obj" || fail=1

echo "== 5. standalone tests (ASan + UBSan)"
for t in modules/*/tests_standalone/test_*.cpp; do
  case "$t" in *html_export*) continue;; esac
  mod=$(dirname "$(dirname "$t")"); extra=""
  case "$t" in *unitypackage*) extra="-DHAVE_ZLIB -lz";; esac
  bin="$WORK/test_$(basename "$t" .cpp)"
  if ! g++ -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -I"$mod" -I"$(dirname "$t")" -o "$bin" "$t" $extra 2>"$WORK/err.txt"; then echo "BUILD FAIL $t"; head -5 "$WORK/err.txt"; fail=1; continue; fi
  if (cd "$mod" && timeout 300 "$bin" >"$WORK/out.txt" 2>&1); then echo "pass $t: $(tail -1 "$WORK/out.txt")"; else echo "TEST FAIL $t"; tail -5 "$WORK/out.txt"; fail=1; fi
done

[ $fail = 0 ] && echo "ALL CHECKS PASSED" || echo "SOME CHECKS FAILED"
exit $fail
