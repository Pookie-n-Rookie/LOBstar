#!/usr/bin/env python3
"""Start the LOBSTAR demo with one command.

    python demo/run.py                      live engine view + results (opens the browser)
    python demo/run.py --results            results dashboard only (no engine, no bridge)
    python demo/run.py --preset permissive  a busier variant: more fills, loses money (see the results page)

What it starts, and stops again on Ctrl-C:
    engine   C++ market maker replaying a recorded day at a chosen speed (inside WSL when run from Windows)
    bridge   Node process: engine's local TCP stream -> browser WebSocket
    web      the Next.js app on http://localhost:3000

It checks that everything needed exists and says exactly what to do if not. Standard library only.
"""
import argparse
import os
import shutil
import signal
import socket
import subprocess
import sys
import time
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WEB = ROOT / "concepts" / "05-showcase" / "web"
SIGNAL = ROOT / "concepts" / "03-signal-research" / "findings" / "signal.json"

PRESETS = {
    "strict": ["--beta", "1", "--tolerance", "-10"],       # the setting chosen on the train days
    "permissive": ["--beta", "1", "--tolerance", "1"],     # join the touch unless the signal says no
    "nosignal": ["--beta", "0", "--tolerance", "1"],       # always join the touch
}


def die(msg):
    print(f"\nerror: {msg}\n", file=sys.stderr)
    sys.exit(1)


def wsl_path(p: Path) -> str:
    s = str(p.resolve()).replace("\\", "/")
    return f"/mnt/{s[0].lower()}{s[2:]}" if len(s) > 1 and s[1] == ":" else s


def port_open(port, host="127.0.0.1"):
    try:
        with socket.create_connection((host, port), timeout=0.3):
            return True
    except OSError:
        return False


def wait_port(port, seconds, what):
    end = time.time() + seconds
    while time.time() < end:
        if port_open(port):
            return
        time.sleep(0.3)
    die(f"{what} did not start listening on port {port} within {seconds:.0f} s")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--results", action="store_true", help="dashboard only")
    ap.add_argument("--preset", choices=PRESETS, default="strict")
    ap.add_argument("--day", default="2023-06-08", help="event file name without extension (in data/events)")
    ap.add_argument("--events", help="explicit path to an event file (overrides --day)")
    ap.add_argument("--start-s", type=float, default=50400, help="seconds into the day to start (default 14:00 UTC)")
    ap.add_argument("--duration-s", type=float, default=1800)
    ap.add_argument("--speed", type=float, default=20)
    ap.add_argument("--dev", action="store_true", help="run next dev instead of a production build")
    ap.add_argument("--no-browser", action="store_true")
    ap.add_argument("--distro", default="Ubuntu", help="WSL distribution (Windows only)")
    ap.add_argument("--engine-bin", default="~/lobstar-build/concepts/05-showcase/live_engine",
                    help="path to live_engine (inside WSL on Windows)")
    ap.add_argument("--port", type=int, default=3000)
    a = ap.parse_args()

    node = shutil.which("node")
    npm = shutil.which("npm.cmd") or shutil.which("npm")   # on Windows the extensionless "npm" is a shell script
    if not node or not npm:
        die("Node.js (LTS) is needed for the web app. Install it from https://nodejs.org and run this again.")
    if not (WEB / "node_modules").exists():
        print("installing web dependencies (first run only)...")
        subprocess.run([npm, "install", "--no-fund", "--no-audit"], cwd=WEB, check=True)

    procs = []
    on_windows = os.name == "nt"

    def start(cmd, **kw):
        p = subprocess.Popen(cmd, **kw)
        procs.append(p)
        return p

    def shutdown(*_):
        print("\nstopping...")
        for p in reversed(procs):
            if p.poll() is None:
                p.terminate()
        if on_windows and not a.results:
            subprocess.run(["wsl", "-d", a.distro, "-u", "root", "--", "pkill", "-x", "live_engine"], capture_output=True)
        for p in procs:
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()

    signal.signal(signal.SIGINT, lambda *_: (shutdown(), sys.exit(0)))

    try:
        serve(a, node, npm, procs, start, on_windows)
    finally:
        shutdown()


def serve(a, node, npm, procs, start, on_windows):
    if not a.results:
        events = Path(a.events) if a.events else ROOT / "data" / "events" / f"{a.day}.lobev"
        if not events.exists():
            die(f"event file not found: {events}\nMake one with scripts/convert_bookticker.py (see the README, 'Try it').")
        if not SIGNAL.exists():
            die(f"{SIGNAL} not found. Run the signal study first (see the README).")
        if on_windows:
            probe = subprocess.run(["wsl", "-d", a.distro, "-u", "root", "--", "bash", "-lc", f"test -x {a.engine_bin}"], capture_output=True)
            if probe.returncode != 0:
                die(f"live_engine not found in WSL at {a.engine_bin}.\nBuild it inside WSL: cmake -S . -B ~/lobstar-build -G Ninja && cmake --build ~/lobstar-build")
        elif not Path(a.engine_bin).expanduser().exists():
            die(f"live_engine not found at {a.engine_bin}. Build it: cmake -S . -B build -G Ninja && cmake --build build "
                "and pass --engine-bin build/concepts/05-showcase/live_engine")
        args = [str(wsl_path(SIGNAL) if on_windows else SIGNAL), str(wsl_path(events) if on_windows else events),
                "--speed", str(a.speed), "--start-s", str(a.start_s), "--duration-s", str(a.duration_s),
                "--wait-client", "--loop", *PRESETS[a.preset]]
        if on_windows:
            start(["wsl", "-d", a.distro, "-u", "root", "--", "bash", "-lc", "exec " + a.engine_bin + " " + " ".join(args)])
        else:
            start([str(Path(a.engine_bin).expanduser()), *args])
        print("starting the engine (the first start reads the day's data up to the chosen time; this can take a minute)...")
        wait_port(9300, 180, "the engine")
        print(f"engine: {a.preset} preset, {events.name}, x{a.speed}")
        start([node, str(WEB / "bridge" / "bridge.mjs")])
        wait_port(9301, 10, "the bridge")

    if a.dev:
        start([npm, "run", "dev", "--", "--port", str(a.port)], cwd=WEB)
    else:
        if not (WEB / ".next" / "BUILD_ID").exists():
            print("building the web app (first run only)...")
            subprocess.run([npm, "run", "build"], cwd=WEB, check=True)
        start([npm, "run", "start", "--", "--port", str(a.port)], cwd=WEB)
    wait_port(a.port, 60, "the web app")

    url = f"http://localhost:{a.port}/" + ("results" if a.results else "live")
    print(f"\nready: {url}\nCtrl-C stops everything.")
    if not a.no_browser:
        webbrowser.open(url)
    try:
        while all(p.poll() is None for p in procs):
            time.sleep(0.5)
        print("a process exited; stopping")
    finally:
        shutdown()


if __name__ == "__main__":
    main()
