#!/usr/bin/env python3
"""Mutation check: apply one deliberate bug at a time to a COPY of a module, rebuild its standalone test,
and report whether the test notices (KILLED) or not (SURVIVED).

usage: mutate.py <module_dir> <header_rel> <test_rel> <mutations.json> [extra g++ args...]
mutations.json: [{"name": "...", "old": "exact text (must occur)", "new": "replacement", "nth": 1}, ...]
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile

module, header, test, muts_path = sys.argv[1:5]
extra = sys.argv[5:]
muts = json.load(open(muts_path))
module = os.path.abspath(module)
results = []
for m in muts:
    tmp = tempfile.mkdtemp(prefix="mut_")
    try:
        dst = os.path.join(tmp, "m")
        shutil.copytree(module, dst)
        hp = os.path.join(dst, m.get("file", header))
        src = open(hp).read()
        nth = m.get("nth", 1)
        idx = -1
        for _ in range(nth):
            idx = src.find(m["old"], idx + 1)
            if idx < 0:
                break
        if idx < 0:
            results.append((m["name"], "BAD-MUTATION (old text not found)"))
            continue
        src = src[:idx] + m["new"] + src[idx + len(m["old"]) :]
        open(hp, "w").write(src)
        exe = os.path.join(tmp, "t")
        cc = subprocess.run(
            ["g++", "-std=c++17", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-I" + dst, "-I" + os.path.dirname(os.path.join(dst, test)), os.path.join(dst, test), "-o", exe] + extra,
            capture_output=True,
            text=True,
        )
        if cc.returncode != 0:
            results.append((m["name"], "BAD-MUTATION (does not compile): " + cc.stderr.strip().splitlines()[0][:100]))
            continue
        try:
            run = subprocess.run([exe], capture_output=True, text=True, timeout=120)
            killed = run.returncode != 0
            tail = (run.stdout.strip().splitlines() or [""])[-1]
        except subprocess.TimeoutExpired:
            killed, tail = True, "timeout (hang counts as caught)"
        results.append((m["name"], ("KILLED   " if killed else "SURVIVED ") + tail[:90]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

width = max(len(n) for n, _ in results)
survived = 0
for n, r in results:
    print(f"{n:<{width}}  {r}")
    if r.startswith("SURVIVED") or r.startswith("BAD"):
        survived += 1
print(f"\n{len(results) - survived}/{len(results)} mutations caught")
sys.exit(1 if survived else 0)
