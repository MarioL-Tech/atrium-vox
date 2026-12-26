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


def stage_name(title, language):
    current = title.removeprefix("Virtual Vox | ")
    # Setup can be in either language while Tab is being tested.
    if language and current == "Mikrofon aus":
        return "Setup"
    if language == "de" and current != "Setup":
        return {"Vox hört zu": "Listening", "Lokale Erkennung": "Decoding",
                "Warte auf Relay": "Waiting", "Antwort wird vertont": "Synthesis",
                "Vox spricht": "Speaking", "Pause · Mikrofon aus": "Quiet",
                "Sitzung beendet": "Closed"}.get(current)
    return current


def run(mode="--owner"):
    verify(connected=True)
    if mode == "--conversation-idle":
        trial("idle")
    elif mode == "--conversation-scroll":
        for language in ("de", "en"):
            trial(language, scroll=True)
    elif mode == "--conversation":
        # A narrow runner may never be mistaken for an open conversation,
        # nor vice versa. No actual provider process for these byte checks.
        for expected, received in (("conversation-offline","offline"), ("offline","conversation-offline"),
                                   ("conversation-offline","conversation-chatgpt")):
            r,w=os.pipe()
            with os.fdopen(w,"wb") as writer:
                writer.write(("READY "+received+"\n").encode())
            with os.fdopen(r,"rb",buffering=0) as reader:
                try:
                    wait_ready(reader,"--"+expected)
                except LaunchError:
                    continue
                raise RuntimeError("crossed readiness")
        for language in ("de", "en"):
            trial(language)
    else:
        trial(None)


def trial(language, *, scroll=False):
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
                os.fdopen(os.memfd_create("follow"), "wb") as second, \
                os.fdopen(os.memfd_create("pause"), "wb") as pause:
            inputs = [("question", "--feed", first), ("next", "--follow", second)]
            if scroll:
                # The disk input opens afresh on each turn. Repeat the same
                # clip so a text comparison cannot substitute for a reset.
                inputs = [("question", "--long-"+language, first)]
            elif language == "idle":
                inputs = [("question", "--ack-en", first)]
                second.truncate(35*44100*2)  # sparse generated silence
                (root / "silence").symlink_to(f"/proc/{os.getpid()}/fd/{second.fileno()}")
            elif language:
                inputs = [("question", "--ack-"+language, pause), ("next", "--topic-"+language, first),
                          ("follow", "--more-"+language, second)]
            for dest, flag, source in inputs:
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
                    cases = ("scroll",) if scroll else ("conversation",)
                    for case in (cases if language else ("unavailable", "output", "conversation")):
                        launch(root, heard, case, language)
                finally:
                    done.set()
                    thread.join(2)


def cards(window, tool):
    # Both viewports and their position markers, not the changing clock or face.
    pixels = tool("magick", "import", "-window", window, "-crop", "529x307+398+131",
                  "-depth", "8", "gray:-")
    require(len(pixels) == 529*307)
    return pixels[:529*58], pixels[-529*183:]


def check_scroll(window, tool, preview, language):
    def key(name):
        tool("xdotool", "key", name)
        time.sleep(.08)
        return cards(window, tool)

    def wheel(y, button):
        tool("xdotool", "mousemove", "--window", window, "500", str(y), "click", str(button))
        return cards(window, tool)

    first, answer = cards(window, tool)
    require(first[525] > 150 and answer[525] > 150)
    preview("scroll-"+language+"-first")
    same, moved = key("Down")
    require(same == first and moved != answer)
    next_page, same = key("shift+Down")
    require(next_page != first and same == moved)
    require(wheel(150, 4) == (first, moved))
    require(wheel(150, 5) == (next_page, moved))
    require(wheel(300, 4) == (next_page, answer))
    require(wheel(300, 5) == (next_page, moved))

    # Every step overlaps the previous view. Ignore the moving thumb.
    def rows(page):
        return [page[i:i+520] for i in range(0, len(page), 529)]

    previous, current = first, next_page
    for _ in range(32):
        require(any(rows(previous)[step:] == rows(current)[:-step] for step in range(1, 30)))
        if current[-4] > 150:
            break
        previous = current
        current, same = key("shift+Down")
        require(same == moved and current != previous)
    require(current[-4] > 150 and key("shift+Down") == (current, moved))
    preview("scroll-"+language+"-last")
    require(key("shift+Up")[0] != current)
    require(key("shift+Down") == (current, moved))
    return first, answer


def launch(root, heard, case, language):
    verify(connected=True)
    exe = root / "build/vox-talk"
    exe.write_text("""#!/usr/bin/env bash
set -eu
if [[ $1 == --supports-conversation ]]; then exec ./app "$@"; fi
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
    if case == "scroll":
        # Real offline Relay deliberately returns short excerpts. Use a
        # disposable text-only peer with a fixed tall answer for this check.
        (root / "speech").mkdir()
        (root / "speech/session.sh").write_text("""set -eu
[[ $1 == --conversation-offline ]] || exit 1
exec target/debug/atrium-relay
""")
        (root / "target/debug").mkdir(parents=True)
        peer = root / "target/debug/atrium-relay"
        peer.write_text("""#!/usr/bin/env -S python3 -IB
import json, sys
print("READY conversation-offline", file=sys.stderr, flush=True)
for i, line in enumerate(sys.stdin):
    q = json.loads(line)
    assert i < 2 and q["type"] == "turn.submit"
    print(json.dumps(dict(v="atrium.draft1", type="turn.snapshot", request_id=q["request_id"],
                          state="succeeded", reply="\\n".join(f"Line {j}" for j in range(20)))), flush=True)
""")
        peer.chmod(0o700)
        env["VOX_RELAY_ROOT"] = str(root)
    cmd = ["bash", "talk.sh", "--conversation-offline" if language else "--offline"]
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

        def expect(state, seconds=14):
            nonlocal window
            until = time.monotonic() + seconds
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
                current = stage_name(title, language)
                if current in ("Setup", "Listening", "Decoding", "Waiting", "Synthesis", "Speaking", "Quiet", "Closed"):
                    if not seen or seen[-1] != current:
                        seen.append(current)
                    if current == state:
                        time.sleep(.06)
                        return
                    if current == "Closed" or (state == "Speaking" and current == "Quiet"):
                        break
                time.sleep(.25 if seconds>14 else .035)
            raise RuntimeError("owner state")

        def preview(label):
            png = tool("magick", "import", "-window", window, "-strip", "png:-")
            with tempfile.NamedTemporaryFile(dir="build", prefix="owner-"+label+"-", suffix=".png",
                                             delete=False) as out:
                out.write(png)
                print("Synthetic owner preview: build/" + Path(out.name).name)

        def guidance():
            # Below the single-line ignore status, above the output label.
            pixels = tool("magick", "import", "-window", window, "-crop", "520x145+398+293",
                          "-depth", "8", "gray:-")
            require(len(pixels) == 520*145)
            return pixels

        try:
            expect("Setup")
            if case == "scroll":
                if language == "en":
                    tool("xdotool", "key", "Tab")
                    time.sleep(.12)
                tool("xdotool", "key", "n")
                time.sleep(.12)
                tool("xdotool", "key", "Return")
                expect("Listening")
                expect("Decoding", 23)
                expect("Quiet")
                expect("Listening")
                initial_cards = check_scroll(window, tool, preview, language)
                expect("Decoding", 23)
                expect("Quiet")
                expect("Listening")
                require(cards(window, tool) == initial_cards)
                tool("xdotool", "key", "x")
                expect("Closed")
                require(not heard.is_set() and not {"Synthesis", "Speaking"} & set(seen))
                tool("xdotool", "key", "Escape")
                require(app.wait(5)==0)
                print("PASS:", language, "independent transcript and reply, new turn reset, text only, Stop")
                return
            if language=="idle":
                start=time.monotonic()
                for key in ("Tab", "n", "Return"):
                    tool("xdotool", "key", key)
                    time.sleep(.12)
                expect("Listening")
                expect("Decoding")
                (root / "silence").replace(root / "question")
                expect("Quiet")
                expect("Listening")
                require(max(guidance()) > 180)
                tool("xdotool", "key", "shift+Down", "Down")
                expect("Closed", 32)
                require(max(guidance()) < 80)
                elapsed=time.monotonic()-start
                require(25 <= elapsed <= 31 and not heard.is_set() and "Speaking" not in seen)
                preview("conversation-idle")
                tool("xdotool", "key", "n", "Return")
                expect("Closed")
                tool("xdotool", "key", "Escape")
                require(app.wait(5)==0)
                print("PASS: ignored speech and silence, no playback, expired after %.1f s from setup" % elapsed)
                return
            if language:
                if language=="en":
                    tool("xdotool", "key", "Tab")
                    time.sleep(.15)
                preview("conversation-"+language+"-setup")
                for key in ("c", "Return", "n", "Tab", "Return", "Tab"):
                    tool("xdotool", "key", key)
                    time.sleep(.12)
                    expect("Setup")
                keys=("o", "p", "n", "Return")
            else:
                keys=("Tab", "o", "p", "c", "Return")
            for key in keys:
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
            if language:
                (root / "next").replace(root / "question")
                expect("Quiet")
                hint = guidance()
                require(max(hint) > 180)
                expect("Listening")
                tool("xdotool", "key", "Down")
                require(guidance() == hint)
                transcript, _ = cards(window, tool)
                require(max(transcript[525::529]) < 80)  # short acknowledgement, no thumb
                preview("conversation-"+language+"-ignored")
                expect("Decoding")
                require(max(guidance()) < 80)
                require(not heard.is_set() and not {"Synthesis", "Speaking"} & set(seen))
                (root / "follow").replace(root / "question")
            else:
                (root / "next").replace(root / "question")
            expect("Speaking")
            require(heard.wait(3))
            if language:
                short = cards(window, tool)
                require(all(max(card[525::529]) < 80 for card in short))
                tool("xdotool", "key", "shift+Down", "Down")
                time.sleep(.08)
                require(cards(window, tool) == short)
                preview("conversation-"+language+"-first")
            expect("Listening")
            heard.clear()
            expect("Decoding")
            expect("Speaking")
            require(heard.wait(3))
            preview("conversation-"+language+"-follow" if language else "follow")
            tool("xdotool", "key", "x")
            expect("Closed")
            tool("xdotool", "key", "Escape")
            require(app.wait(5) == 0)
            print("PASS:", language or "narrow", "owner launcher and binary, CPU STT, offline Relay, two silent FIFO replies, Stop")
        except Exception:
            print("Owner stages:", seen)
            if app.poll() is not None:
                print("Exit:", app.returncode)
                diagnostic = app.stderr.read()
                for category in ("model", "font", "runtime", "display", "Relay", "debug binary", "unexpectedly",
                                 "Window unavailable", "No video display", "No session opened"):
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
