"""Debug-branch only: find what leaves Windows crashing at interpreter exit (round 2)."""
import os, subprocess, sys
from pathlib import Path

tests = Path(sys.argv[1])
files = [str(f) for f in sorted(tests.glob("test_*.py"))]
env = {**os.environ, "PYTHONPATH": str(Path(__file__).parent) + os.pathsep + os.environ.get("PYTHONPATH", "")}
base = [sys.executable, "-X", "faulthandler", "-m", "pytest", "-q", "-p", "no:faulthandler", "-p", "no:cacheprovider"]

def run(label, args):
    r = subprocess.run(base + args, capture_output=True, text=True, errors="replace", env=env)
    crashed = r.returncode not in (0, 1, 5)
    print(f"PROBE {label}: exit {r.returncode} crash={crashed}", flush=True)
    if r.stderr.strip():
        print(r.stderr[-3000:], flush=True)
    return crashed

def name(i):
    return Path(files[i]).name

run("full + os._exit at unconfigure", ["-p", "probe_exit_now", str(tests)])
run("full + gc/deleteLater flush at unconfigure", ["-p", "probe_flush", str(tests)])

first = next((k for k in range(1, len(files) + 1) if run(f"prefix 1..{k} ({name(k-1)})", files[:k])), None)
print(f"PROBE first crashing prefix ends at: {first and name(first - 1)}", flush=True)
if first:
    end = first
    start = next((j for j in range(end - 1, -1, -1) if run(f"window {name(j)}..{name(end-1)}", files[j:end])), None)
    print(f"PROBE smallest window: {start is not None and [name(i) for i in range(start, end)]}", flush=True)
    if start is not None and end - start > 2:
        for i in range(start + 1, end - 1):
            run(f"pair {name(start)} + {name(i)} + {name(end-1)}", [files[start], files[i], files[end - 1]])
    run(f"pair {name(start)} + {name(end-1)}", [files[start], files[end - 1]])
