"""Debug-branch only (round 3): smallest set of tests from test_misuse + test_numpy_data that crashes at exit."""
import os, subprocess, sys
from pathlib import Path

tests = Path(sys.argv[1])
files = [str(tests / "test_misuse.py"), str(tests / "test_numpy_data.py")]
base = [sys.executable, "-X", "faulthandler", "-m", "pytest", "-q", "-p", "no:faulthandler", "-p", "no:cacheprovider"]

def collect():
    r = subprocess.run(base + ["--collect-only", "-q"] + files, capture_output=True, text=True, errors="replace")
    ids = [l.strip() for l in r.stdout.splitlines() if "::" in l]
    if not ids:
        print("PROBE collect exit", r.returncode, "stdout:", r.stdout[-3000:], "stderr:", r.stderr[-3000:], flush=True)
        return []
    first = ids[0].split("::")[0]
    if Path(first).is_absolute():
        return ids
    # Ids are relative to pytest's rootdir: resolve against whichever base makes the file exist.
    for root in (Path.cwd(), tests.parent.parent, tests.parent, tests):
        if (root / first).exists():
            return [str(root / i) for i in ids]
    print("PROBE cannot resolve ids like", ids[0], flush=True)
    return []

runs = 0
def crashes(ids):
    global runs
    runs += 1
    r = subprocess.run(base + ids, capture_output=True, text=True, errors="replace")
    c = r.returncode not in (0, 1, 5)
    print(f"PROBE run {runs}: {len(ids)} tests exit {r.returncode} crash={c}", flush=True)
    return c

def ddmin(ids):
    n = 2
    while len(ids) >= 2:
        chunk = max(1, len(ids) // n)
        parts = [ids[i:i + chunk] for i in range(0, len(ids), chunk)]
        for i, part in enumerate(parts):
            if crashes(part):
                ids, n = part, 2
                break
            rest = [x for j, p in enumerate(parts) if j != i for x in p]
            if n > 2 and crashes(rest):
                ids, n = rest, max(n - 1, 2)
                break
        else:
            if n >= len(ids):
                break
            n = min(len(ids), n * 2)
    return ids

ids = collect()
print(f"PROBE collected {len(ids)}", ids[:2], flush=True)
if not ids:
    sys.exit(0)
if not crashes(ids):
    print("PROBE the two files do not crash together this time", flush=True)
    sys.exit(0)
minimal = ddmin(ids)
print("PROBE minimal crashing set:", flush=True)
for t in minimal:
    print(f"PROBE   {t}", flush=True)
print("PROBE each alone:", [crashes([t]) for t in minimal], flush=True)
