#!/usr/bin/env python3
"""Partial link check for the VOXEL ENGINE modules, without SCons and without building the engine.

usage: linkcheck.py <engine_root> <gen_dir> <work_dir> [module ...]
  <gen_dir>  folder produced by gen_check_headers.py
  <work_dir> scratch folder for object files (created, reused between runs)

What it does (all with plain g++ and binutils):
  1. compiles every .cpp the SCsub files put into an EDITOR build of the given modules to an object file
     (real code generation, not -fsyntax-only), in the same configuration as syncheck.sh;
  2. UNRESOLVED: lists undefined symbols that belong to a class / namespace the modules define themselves
     (declared and used but never defined = a link error in the real build). Engine, libc and libstdc++
     symbols are expected to be undefined here and are not reported;
  3. DUPLICATES: lists strong (non-inline) symbols defined in more than one object (multiple definition error);
  4. GLOBAL-NAME CLASHES: lists class/struct/enum types that a module defines OUTSIDE any namespace and that
     share a name with an engine type (two different definitions of one name in one binary = silent ODR bug);
  5. exit status 1 if anything was found.

What it does NOT do: it cannot see missing engine symbols, registration order, or anything at run time.
Run with PYTHONDONTWRITEBYTECODE=1.
"""

import collections
import glob
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

DEFAULT_MODULES = "voxel game_framework modeling cutscene sim_debug animation_studio texture_studio asset_bridge extra_formats".split()


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    root = os.path.abspath(sys.argv[1])
    gen = os.path.abspath(sys.argv[2])
    work = os.path.abspath(sys.argv[3])
    mods = sys.argv[4:] or DEFAULT_MODULES
    os.makedirs(work, exist_ok=True)

    # 1. compile
    jobs = []
    for m in mods:
        files = sorted(glob.glob(f"{root}/modules/{m}/*.cpp"))
        files += sorted(glob.glob(f"{root}/modules/{m}/editor/*.cpp"))  # editor build compiles editor/*.cpp too
        for f in files:
            jobs.append((m, f))

    def compile_one(job):
        m, f = job
        rel = os.path.relpath(f, root).replace("/", "_")
        out = os.path.join(work, rel + ".o")
        cmd = [
            "g++", "-std=gnu++17", "-c", "-w", "-O0", "-fno-exceptions",
            "-DTOOLS_ENABLED", "-DDEBUG_ENABLED", "-DUNIX_ENABLED", "-DLINUXBSD_ENABLED", "-DPTRCALL_ENABLED", "-DTHREADS_ENABLED",
            f"-I{root}", f"-I{gen}", f"-I{root}/platform/linuxbsd", f"-I{root}/thirdparty", f"-I{root}/thirdparty/zlib",
            f"-I{root}/thirdparty/misc", f"-I{root}/thirdparty/libpng", f"-I{root}/thirdparty/zstd", f"-I{root}/modules/{m}",
            f, "-o", out,
        ]
        r = subprocess.run(cmd, capture_output=True, text=True, cwd=root)
        return f, out, r.returncode, r.stderr

    failures = 0
    objs = []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        for f, out, rc, err in ex.map(compile_one, jobs):
            if rc != 0:
                failures += 1
                print("COMPILE FAIL", os.path.relpath(f, root))
                print("   " + "\n   ".join(err.splitlines()[:6]))
            else:
                objs.append(out)
    print(f"compiled {len(objs)} of {len(jobs)} source files")

    # 2./3. symbols
    defined, strong, undefined = set(), collections.defaultdict(list), set()
    for o in objs:
        for line in subprocess.run(["nm", "--no-demangle", o], capture_output=True, text=True).stdout.splitlines():
            p = line.split()
            if len(p) == 3:
                defined.add(p[2])
                if p[1] in "TDBR":
                    strong[p[2]].append(os.path.basename(o))
            elif len(p) == 2 and p[0] == "U":
                undefined.add(p[1])

    def strip(txt):
        txt = re.sub(r"/\*.*?\*/", lambda m_: re.sub(r"[^\n]", " ", m_.group(0)), txt, flags=re.S)
        txt = re.sub(r"//[^\n]*", "", txt)
        txt = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', txt)
        return re.sub(r"'(?:\\.|[^'\\\n])'", "' '", txt)

    sources = []
    for m in mods:
        for f in glob.glob(f"{root}/modules/{m}/**/*", recursive=True):
            if f.endswith((".h", ".cpp")) and "tests_standalone" not in f:
                sources.append((m, f, strip(open(f, errors="replace").read())))

    eng = set()
    for d in ["core", "scene", "servers", "editor", "drivers", "main", "platform", "modules"]:
        for f in glob.glob(f"{root}/{d}/**/*.h", recursive=True):
            if any(f.startswith(f"{root}/modules/{m}/") for m in mods):
                continue
            for mm in re.finditer(r"\b(?:class|struct|enum\s+class)\s+(?:GDCLASS\s*\()?(\w+)\b", strip(open(f, errors="replace").read())):
                eng.add(mm.group(1))

    own = {}
    for m, f, txt in sources:
        for mm in re.finditer(r"\b(?:class|struct)\s+(?:GDCLASS\s*\()?(\w+)\b[^;{(]*\{", txt):
            own.setdefault(mm.group(1), m)
        for mm in re.finditer(r"\bnamespace\s+(\w+)\s*\{", txt):
            own.setdefault(mm.group(1), m)
    ours_only = {n: m for n, m in own.items() if n not in eng}

    unres = sorted(n for n in undefined if n not in defined)
    dem = subprocess.run(["c++filt"], input="\n".join(unres), capture_output=True, text=True).stdout.splitlines()
    unresolved = []
    for d in dem:
        d0 = re.sub(r"^(vtable for |typeinfo for |typeinfo name for |guard variable for |VTT for )", "", d)
        comps = re.findall(r"[A-Za-z_]\w*", d0.split("(")[0])
        if comps and comps[0] in ours_only:
            unresolved.append((ours_only[comps[0]], d))

    dups = {k: v for k, v in strong.items() if len(v) > 1}

    # 4. global-scope types
    clashes = []
    pat = re.compile(r"\b(namespace\s*\w*\s*\{|(?:class|struct|union|enum\s+class|enum)\s+(?:GDCLASS\s*\()?(\w+)[^;{}()]*\{|\{|\})")
    for m, f, txt in sources:
        stack = []
        for mm in pat.finditer(txt):
            tok = mm.group(1)
            if tok.startswith("namespace"):
                stack.append("ns")
            elif tok == "{":
                stack.append("blk")
            elif tok == "}":
                if stack:
                    stack.pop()
            else:
                if not stack and mm.group(2) in eng:
                    clashes.append((os.path.relpath(f, root), mm.group(2)))
                stack.append("blk")

    print(f"UNRESOLVED module symbols: {len(unresolved)}")
    for m, d in unresolved[:60]:
        print(f"  [{m}] {d[:200]}")
    print(f"DUPLICATE strong symbols: {len(dups)}")
    for k, v in list(dups.items())[:30]:
        print("  ", k[:150], v)
    print(f"GLOBAL-NAME clashes with engine types: {len(clashes)}")
    for f, n in clashes:
        print(f"  {n} in {f}")
    bad = failures + len(unresolved) + len(dups) + len(clashes)
    print("RESULT:", "problems found" if bad else "no problems found by this check")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
