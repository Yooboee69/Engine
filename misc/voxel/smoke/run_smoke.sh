#!/bin/bash
# Headless smoke test of a built VOXEL ENGINE editor.
# usage (from the engine root):  misc/voxel/smoke/run_smoke.sh <path to voxel editor binary> [work_dir]
# Needs the editor binary, python3 and g++. No display is needed (the editor runs with --headless).
#
# 1. generates tiny STL / PLY / VOX files and the values the engine-free pipeline expects from them;
# 2. imports them with the real editor (--import);
# 3. runs smoke_test.gd: classes registered, imported scenes match the expectation;
# 4. starts the editor itself, presses the Animation / Textures / Import Assets buttons, checks the windows open
#    and reopen (addons/voxel_smoke/plugin.gd).
# Logs are left in <work_dir>/logs. Exit status 1 if any part failed. "PASS" here means exactly the checks above.
BIN=$(realpath "$1")
WORK=$(realpath -m "${2:-/tmp/voxel_smoke}")
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
rm -rf "$WORK"; mkdir -p "$WORK/logs"
cp -r "$HERE/project" "$WORK/project"
fail=0

python3 "$HERE/make_test_assets.py" "$WORK/project" || exit 1
g++ -std=c++17 -I"$ROOT/modules/extra_formats" "$HERE/expected_gen.cpp" -o "$WORK/expected_gen" || exit 1
"$WORK/expected_gen" "$WORK/project" > "$WORK/project/expected.json" || { echo "expected_gen failed"; exit 1; }

echo "== version"
timeout 60 "$BIN" --headless --version 2>&1 | tee "$WORK/logs/version.log"

echo "== import"
timeout 600 "$BIN" --headless --path "$WORK/project" --import > "$WORK/logs/import.log" 2>&1
echo "exit code $?"; tail -n 30 "$WORK/logs/import.log"

echo "== script checks"
timeout 300 "$BIN" --headless --path "$WORK/project" --script res://smoke_test.gd > "$WORK/logs/script.log" 2>&1
rc=$?; grep "SMOKE:" "$WORK/logs/script.log"; echo "exit code $rc"
[ $rc = 0 ] || fail=1
grep -q "SMOKE: RESULT PASS" "$WORK/logs/script.log" || fail=1

echo "== editor UI"
timeout 300 "$BIN" --headless --editor --path "$WORK/project" > "$WORK/logs/editor.log" 2>&1
rc=$?; grep "SMOKE-UI:" "$WORK/logs/editor.log"; echo "exit code $rc"
[ $rc = 0 ] || fail=1
grep -q "SMOKE-UI: RESULT PASS" "$WORK/logs/editor.log" || fail=1

echo "== error lines printed by the engine (information, not a verdict)"
grep -h -E "^(ERROR|SCRIPT ERROR|WARNING):" "$WORK"/logs/*.log | sort | uniq -c | sort -rn | head -40
# A signal that cannot be connected means a class is missing from ClassDB: that is a bug in our code, not noise.
if grep -h "Attempt to connect nonexistent signal" "$WORK"/logs/*.log | grep -q .; then
  echo "FAIL: 'Attempt to connect nonexistent signal' found in the logs:"; grep -h "Attempt to connect nonexistent signal" "$WORK"/logs/*.log | sort -u | head -10
  fail=1
fi

[ $fail = 0 ] && echo "SMOKE TEST PASSED" || echo "SMOKE TEST FAILED (see $WORK/logs)"
exit $fail
