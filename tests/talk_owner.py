"""Imported only inside the private display and network test wrapper."""
import os
from pathlib import Path
import select
import shutil
import signal
import subprocess as sp
import tempfile
import threading
import time
from unittest.mock import patch

from talk_launch import LaunchError, wait_ready
from private_x import verify


def require(condition):
    if not condition:
        raise RuntimeError("owner launch check")


def run():
    verify(connected=True)
    # Private /tmp is intentionally noexec. Keep the executable shim in
    # a fresh private directory beside the already built test binaries.
    with tempfile.TemporaryDirectory(dir=Path("build").resolve()) as d:
        root = Path(d)
        (root / "sim").mkdir()
        (root / "build").mkdir()
        for path in ("talk.sh", "sim/talk_launch.py"):
            shutil.copyfile(path, root / path)
        with os.fdopen(os.open(os.devnull, os.O_RDONLY), "rb") as stream:
            with patch("talk_launch.select.select", return_value=([], [], [])):
                try:
                    wait_ready(stream, "--offline")
                except LaunchError as e:
                    require("timed out" in str(e))
                else:
                    raise RuntimeError("readiness timeout")
        # Never pass a real desktop, microphone or speaker. This one shim
        # only selects SDL backends, then execs the unmodified owner binary.
        (root / "app").symlink_to(Path("build/vox-talk").resolve(strict=True))
        with os.fdopen(os.memfd_create("generated"), "wb") as first, \
                os.fdopen(os.memfd_create("follow"), "wb") as second:
            for dest, flag, source in [("question", "--feed", first), ("next", "--follow", second)]:
                audio = sp.check_output(["build/local-voice", flag], timeout=8, stderr=sp.DEVNULL)
                require(len(audio) > 44100)
                source.write(audio)
                source.flush()
                (root / dest).symlink_to(f"/proc/{os.getpid()}/fd/{source.fileno()}")
            # Output goes down a pipe to a level check. Never a recording.
            os.mkfifo(root / "sink")
            with os.fdopen(os.open(root / "sink", os.O_RDWR | os.O_NONBLOCK), "rb", buffering=0) as sink:
                heard, done = threading.Event(), threading.Event()

                def drain():
                    while not done.is_set():
                        if select.select([sink], [], [], .1)[0] and any(sink.read(8192)):
                            heard.set()

                thread = threading.Thread(target=drain)
                thread.start()
                try:
                    for case in ("unavailable", "output", "conversation"):
                        launch(root, heard, case)
                finally:
                    done.set()
                    thread.join(2)


def launch(root, heard, case):
    verify(connected=True)
    exe = root / "build/vox-talk"
    exe.write_text("""#!/usr/bin/env bash
set -eu
echo "$$" > child
ulimit -f 0
export SDL_VIDEODRIVER=x11 SDL_AUDIO_DRIVER=disk SDL_AUDIODRIVER=disk
export SDL_DISKAUDIOFILEIN="$PWD/question" SDL_AUDIO_DISK_INPUT_FILE="$PWD/question"
export SDL_DISKAUDIOFILE="$PWD/sink" SDL_AUDIO_DISK_OUTPUT_FILE="$PWD/sink"
if [[ -f unavailable ]]; then
    export SDL_AUDIO_DRIVER=vox-unavailable SDL_AUDIODRIVER=vox-unavailable
elif [[ -f output ]]; then
    export SDL_DISKAUDIOFILE="$PWD/missing/output" SDL_AUDIO_DISK_OUTPUT_FILE="$PWD/missing/output"
fi
exec ./app "$@"
""")
    exe.chmod(0o700)
    env = dict(os.environ)
    env["VOX_RELAY_ROOT"] = str(Path(env["VOX_RELAY_ROOT"]).resolve())
    env["VOX_WHISPER_MODEL"] = str(Path(env["VOX_WHISPER_MODEL"]).resolve())
    cmd = ["bash", "talk.sh", "--offline"]
    if case == "unavailable":
        def refusal(changes, expected):
            denied = sp.run(cmd, cwd=root, env=dict(env, **changes), capture_output=True, timeout=10)
            require(denied.returncode and expected in denied.stderr and b"fixture-detail" not in denied.stderr)
        refusal({"DISPLAY": ""}, b"No video display")
        refusal({"VOX_WHISPER_MODEL": str(root / "fixture-detail")}, b"VOX_WHISPER_MODEL")
        (root / "fixture-detail").write_bytes(b"fixture-detail")
        refusal({"VOX_WHISPER_MODEL": str(root / "fixture-detail")}, b"Speech startup failed")
        print("PASS: missing display, missing model and invalid local model diagnostics")
    (root / case).touch()
    with sp.Popen(cmd, cwd=root, env=env, stdout=sp.PIPE, stderr=sp.PIPE, start_new_session=True) as app:
        window = None
        seen = []

        def tool(*args):
            return sp.check_output(args, timeout=3, stderr=sp.DEVNULL)

        def expect(state):
            nonlocal window
            until = time.monotonic() + 14
            while time.monotonic() < until:
                require(app.poll() is None)
                if not window:
                    try:
                        pid = int((root / "child").read_text())
                        window, = tool("xdotool", "search", "--onlyvisible", "--pid", str(pid)).decode().split()
                    except (FileNotFoundError, sp.CalledProcessError):
                        time.sleep(.05)
                        continue
                    require(os.getpgid(pid) == app.pid and
                            Path(f"/proc/{pid}/exe").samefile("build/vox-talk"))
                title = tool("xdotool", "getwindowname", window).decode().strip()
                current = title.removeprefix("Virtual Vox | ")
                if current in ("Setup", "Listening", "Decoding", "Waiting", "Synthesis", "Speaking", "Quiet", "Closed"):
                    if not seen or seen[-1] != current:
                        seen.append(current)
                    if current == state:
                        time.sleep(.06)
                        return
                    if current == "Closed":
                        break
                time.sleep(.035)
            raise RuntimeError("owner state")

        def preview(label):
            png = tool("magick", "import", "-window", window, "-strip", "png:-")
            with tempfile.NamedTemporaryFile(dir="build", prefix="owner-"+label+"-", suffix=".png",
                                             delete=False) as out:
                out.write(png)
                print("Synthetic owner preview: build/" + Path(out.name).name)

        try:
            expect("Setup")
            for key in ("Tab", "o", "p", "c", "Return"):
                tool("xdotool", "key", key)
                time.sleep(.09)
                if key=="o" and case=="unavailable":
                    preview("no-output")
            if case!="conversation":
                expect("Closed")
                preview(case)
                require(not heard.is_set())
                tool("xdotool", "key", "Escape")
                require(app.wait(5)==0)
                print("PASS: closed on", case)
                return
            expect("Listening")
            expect("Decoding")
            (root / "next").replace(root / "question")
            expect("Speaking")
            require(heard.wait(3))
            expect("Listening")
            heard.clear()
            expect("Decoding")
            expect("Speaking")
            require(heard.wait(3))
            preview("follow")
            tool("xdotool", "key", "x")
            expect("Closed")
            tool("xdotool", "key", "Escape")
            require(app.wait(5) == 0)
            print("PASS: owner launcher and binary, two SDL captures, CPU STT, offline Relay, nonzero silent output")
        except Exception:
            print("Owner stages:", seen)
            if app.poll() is not None:
                print("Exit:", app.returncode)
                diagnostic = app.stderr.read()
                for category in ("model", "font", "runtime", "display", "Relay", "debug binary", "unexpectedly"):
                    if category.encode() in diagnostic:
                        print("Startup category:", category)
            else:
                import traceback
                import sys
                print("Trial lines:", [frame.lineno for frame in traceback.extract_tb(sys.exc_info()[2])
                                       if frame.filename == __file__])
            if window and app.poll() is None:
                preview("failure")
            raise
        finally:
            (root / case).unlink()
            if app.poll() is None:
                os.killpg(app.pid, signal.SIGKILL)
