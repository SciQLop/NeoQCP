"""Debug-branch only: find which test file leaves Windows crashing at interpreter exit."""
import subprocess, sys
from pathlib import Path

tests = Path(sys.argv[1])
base = [sys.executable, "-X", "faulthandler", "-m", "pytest", "-q", "-p", "no:faulthandler", "-p", "no:cacheprovider"]
crashed = []
for f in sorted(tests.glob("test_*.py")):
    r = subprocess.run(base + [str(f)], capture_output=True, text=True, errors="replace")
    tail = r.stdout.strip().splitlines()[-1:] if r.stdout.strip() else []
    print(f"PROBE {f.name}: exit {r.returncode} {tail}", flush=True)
    if r.returncode not in (0, 5, 1):
        crashed.append(f.name)
        print(r.stderr[-6000:], flush=True)
print("PROBE full suite:", flush=True)
r = subprocess.run(base + [str(tests)], capture_output=True, text=True, errors="replace")
print(f"PROBE full: exit {r.returncode}", r.stdout.strip().splitlines()[-1:], flush=True)
print(r.stderr[-8000:], flush=True)
print("PROBE crashed files:", crashed, flush=True)
