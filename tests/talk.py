"""Generated samples only. Run under the isolated tests/talk.sh wrapper."""
import os
from pathlib import Path
import socket
import subprocess as sp
import sys
import tempfile
import time

if (not __debug__ or not sys.flags.isolated or os.geteuid() == 0 or
        socket.if_nameindex() != [(1, "lo")] or {"DISPLAY", "WAYLAND_DISPLAY"} & os.environ.keys()):
    sys.exit("Use tests/talk.sh.")
sys.path.insert(0, str(Path("sim").resolve()))
from talk_launch import pair


def walk(language):
    with pair("--offline", check=True) as app:
        def cmd(*args):
            return sp.check_output(args, timeout=3, stderr=sp.DEVNULL)

        window = None
        seen = []

        def wait(state, seconds=15):
            nonlocal window
            until = time.monotonic() + seconds
            while time.monotonic() < until:
                assert app.poll() is None
                if window is None:
                    try:
                        window, = cmd("xdotool", "search", "--onlyvisible", "--pid", str(app.pid)).decode().split()
                    except sp.CalledProcessError:
                        time.sleep(.05)
                        continue
                title = cmd("xdotool", "getwindowname", window).decode().strip()
                current = title.split(" | ")[1] if title.startswith("Vox check | ") else ""
                if current and (not seen or seen[-1] != current):
                    seen.append(current)
                if title.startswith("Vox check | " + state):
                    time.sleep(.045)
                    return
                if current == "Closed":
                    break
                time.sleep(.05)
            raise RuntimeError("expected " + state)

        def key(name):
            cmd("xdotool", "key", name)
            time.sleep(.07)

        def preview(label):
            png = cmd("magick", "import", "-window", window, "-strip", "png:-")
            with tempfile.NamedTemporaryFile(dir="build", prefix="talk-"+label+"-", suffix=".png",
                                             delete=False) as out:
                out.write(png)
                print("Synthetic preview: build/" + Path(out.name).name, flush=True)

        try:
            wait("Setup")
            key("Return")
            wait("Setup")
            if language == "en":
                key("Tab")
            if language in ("de", "en"):
                key("o")
                key("p")
            key("c")
            wait("Setup | Consent")
            if language in ("private", "mute", "focus"):
                key("Return")
                wait("Listening")
                if language == "focus":
                    cmd("xdotool", "windowfocus", "0")
                elif language == "mute":
                    wait("Decoding")
                    key("m")
                else:
                    wait("Quiet | Consent | Ignored")
                    wait("Listening")
                    wait("Quiet | Consent | Text")
                    preview("private")
                    assert not {"Synthesis", "Speaking"} & set(seen)
                    key("x")
                wait("Closed")
                if language == "focus":
                    cmd("xdotool", "windowfocus", window)
                key("Escape")
                assert app.wait(5) == 0
                print("PASS:", language, "text-only scope, no playback, closed")
                return
            wait("Setup | Consent | Public")
            if language == "de":
                preview("setup")
            key("Return")
            wait("Listening")
            if language == "de":
                preview("listening")
            wait("Speaking")
            wait("Listening", 30)
            wait("Speaking | Consent | Public | Context")
            preview(language)
            key("x")
            wait("Closed")
            key("Return")
            wait("Closed")
            key("Escape")
            assert app.wait(5) == 0
            print("PASS:", language, "two CPU decodes and contextual Relay replies, two dummy outputs, Stop")
        except Exception:
            print("Failed stage:", language, [s for s in seen if s in
                  ("Setup", "Listening", "Decoding", "Waiting", "Synthesis", "Speaking", "Quiet", "Closed")])
            if window and app.poll() is None:
                preview("failure")
            raise


r, w = os.pipe()
os.environ["XAUTHORITY"] = str(Path.home() / "isolated")
with sp.Popen(["Xvfb", "-screen", "0", "1100x760x24", "-nolisten", "tcp", "-displayfd", str(w)],
              pass_fds=(w,), stderr=sp.DEVNULL) as display:
    try:
        os.close(w)
        with os.fdopen(r, "rb") as number:
            import select
            assert select.select([number], [], [], 5)[0]
            os.environ["DISPLAY"] = ":" + str(int(number.readline(16)))
        if sys.argv[1:] == ["--owner"]:
            sys.path.insert(0, str(Path("tests").resolve()))
            import talk_owner
            talk_owner.run()
        else:
            for language in sys.argv[1:] or ("de", "en", "private", "mute", "focus"):
                assert language in ("de", "en", "private", "mute", "focus")
                walk(language)
    except Exception as error:
        print("Offline speech test failed:", type(error).__name__)
        sys.exit(1)
    finally:
        display.terminate()
