"""Debug-branch only (round 4): native stack of the exit crash, under cdb."""
import glob, os, subprocess, sys
from pathlib import Path

tests = Path(sys.argv[1])
pair = [str(tests / "test_misuse.py") + "::test_a_report_made_as_an_error_leaves_no_error_set",
        str(tests / "test_numpy_data.py") + "::test_dropping_the_array_while_a_worker_reads_it"]
args = ["-X", "faulthandler", "-m", "pytest", "-q", "-p", "no:faulthandler", "-p", "no:cacheprovider"] + pair

r = subprocess.run([sys.executable] + args, capture_output=True, text=True, errors="replace")
print(f"PROBE pair plain: exit {r.returncode}", flush=True)

cdbs = glob.glob(r"C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe") + glob.glob(r"C:\Program Files\Windows Kits\10\Debuggers\x64\cdb.exe")
print("PROBE cdb:", cdbs, flush=True)
if cdbs:
    script = ".symfix; .reload; .lines -d; .exr -1; .ecxr; kb 60; ~*kb 12; lm; q"
    d = subprocess.run([cdbs[0], "-g", "-G", "-o", "-c", script, sys.executable] + args,
                       capture_output=True, text=True, errors="replace", timeout=1200)
    print("PROBE cdb output begin", flush=True)
    print(d.stdout[-60000:], flush=True)
    print("PROBE cdb output end", flush=True)

# Does the crash need the worker pool alive at exit? Same pair, pool threads stopped first.
stop = Path(__file__).parent / "probe_no_threads.py"
stop.write_text("import os\nos.environ['QT_THREADPOOL_DUMMY']='1'\n")
env = {**os.environ, "QSG_RENDER_LOOP": "basic"}
r = subprocess.run([sys.executable] + args[:-2] + ["-p", "no:randomly"] + pair, capture_output=True, text=True, errors="replace", env=env)
print(f"PROBE pair again: exit {r.returncode}", flush=True)
