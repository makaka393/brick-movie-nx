#!/usr/bin/env python3
"""Every call of a hooked guest function must go through sub_X (the hook), never straight to __imp__sub_X (the original).

tools/direct_calls.py turns calls of unhooked functions into direct ones; it learns the hooks from the sources' text, so
a hook macro it does not know, or a hook added after the last post_codegen run, leaves callers that skip the hook.
Hooks are taken from the objects (strong sub_X symbols outside the generated code), so every macro counts.

Usage: tools/check_hook_calls.py [--build app/out/switch] [--fix]
--fix sends the calls found through the hook in the generated sources (build again after it).
"""
import argparse
import collections
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument('--build', default=os.path.join(ROOT, 'app/out/switch'))
ap.add_argument('--nm', default='/opt/devkitpro/devkitA64/bin/aarch64-none-elf-nm')
ap.add_argument('--fix', action='store_true')
a = ap.parse_args()
objs = [p for p in glob.glob(os.path.join(a.build, 'CMakeFiles/**/*.obj'), recursive=True) if 'renut_recomp' not in p]
hooks = {}
for p in objs:
    out = subprocess.run([a.nm, '--defined-only', p], capture_output=True, text=True).stdout
    for m in re.finditer(r'^[0-9a-f]+ T (sub_[0-9A-F]{8})$', out, re.M):
        hooks[m.group(1)] = os.path.basename(p)
init = open(os.path.join(ROOT, 'app/generated/renut_init.cpp'), errors='replace').read()
have = set(re.findall(r'(sub_[0-9A-F]{8}) \}', init))
live = {h: f for h, f in hooks.items() if h in have}
skip = collections.Counter()
where = {}
for p in glob.glob(os.path.join(ROOT, 'app/generated/*_recomp.*.cpp')):
    s = open(p, errors='replace').read()
    for m in re.finditer(r'__imp__(sub_[0-9A-F]{8})\(ctx, base\)', s):
        if m.group(1) in live:
            skip[m.group(1)] += 1
            where.setdefault(m.group(1), os.path.basename(p))
    if a.fix and any(m.group(1) in live for m in re.finditer(r'__imp__(sub_[0-9A-F]{8})\(ctx, base\)', s)):
        s = re.sub(r'__imp__(sub_[0-9A-F]{8})(?=\(ctx, base\))', lambda m: m.group(1) if m.group(1) in live else m.group(0), s)
        with open(p, 'w', newline='') as f:
            f.write(s)
print(f'{len(hooks)} hooks in the objects, {len(live)} at LEGO functions, {len(hooks) - len(live)} at addresses LEGO '
      f'does not have; {len(skip)} hooked functions are called around their hook')
for h, n in skip.most_common():
    print(f'  {h} ({live[h]}): {n} direct calls, e.g. in {where[h]}')
dead = sorted(h for h in hooks if h not in have)
print('at no LEGO function:', ' '.join(dead))
sys.exit(1 if skip else 0)
