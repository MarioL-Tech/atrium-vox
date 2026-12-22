"""One generated turn on a private display. Only run via relay-trial.sh."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import secrets
import select
import socket
import subprocess as sp
import sys
import tempfile
import time

if (not __debug__ or not sys.flags.isolated or os.geteuid() == 0 or
        socket.if_nameindex() != [(1, "lo")] or os.environ.get("ATRIUM_DEMO_WORKER") != "fake" or
        {"DISPLAY", "WAYLAND_DISPLAY", "ATRIUM_DEMO_DB", "ATRIUM_DEMO_TOKEN"} & os.environ.keys()):
    sys.exit("Use the isolated trial runner.")

relay = Path(sys.argv[1]).resolve()
os.environ["CARGO_TARGET_DIR"] = str(relay / "target")
sys.path[:0] = [str(relay), str(relay / "tests")]
from tests.speech import SRC, TEXT, Grant, VoiceTurn, SIZE
from tests.protocol import disconnect, snapshot
from smoke import serve, request
from chat import MAIN


@contextmanager
def process(args, **kw):
    with sp.Popen(args, stderr=sp.DEVNULL, **kw) as proc:
        try:
            yield proc
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(2)
                except sp.TimeoutExpired:
                    proc.kill()


@contextmanager
def display(root):
    env = dict(os.environ, XAUTHORITY=str(root / "isolated"), SDL_VIDEODRIVER="x11",
               SDL_AUDIODRIVER="dummy")
    r, w = os.pipe()
    with os.fdopen(r, "rb") as number, process(
            ["Xvfb", "-screen", "0", "960x620x24", "-nolisten", "tcp", "-displayfd", str(w)],
            env=env, pass_fds=(w,)):
        os.close(w)
        assert select.select([number], [], [], 5)[0]
        env["DISPLAY"] = ":" + str(int(number.readline(16)))
        yield env


class Window:
    def __init__(self, app, env):
        self.app, self.env = app, env
        self.window = None
        self.expect("Ready | Offline")

    def cmd(self, *args):
        return sp.check_output(args, timeout=3, env=self.env, stderr=sp.DEVNULL)

    def expect(self, state, timeout=5):
        deadline = time.monotonic() + timeout
        title = b""
        while time.monotonic() < deadline:
            assert self.app.poll() is None
            if not self.window:
                try:
                    self.window, = self.cmd("xdotool", "search", "--onlyvisible", "--pid",
                                            str(self.app.pid)).decode().split()
                except sp.CalledProcessError:
                    time.sleep(.025)
                    continue
            title = self.cmd("xdotool", "getwindowname", self.window)
            if title.startswith(("Virtual Vox | " + state).encode()):
                time.sleep(.045)
                return
            time.sleep(.025)
        known = ("Listening", "Processing", "Stopped", "Unavailable", "Pending", "Draft",
                 "Complete", "Offline", "Final", "DISPLAY STALLED", "FOCUS LOST", "WINDOW CHANGED")
        observed = [label for label in known if label.encode() in title.strip().split(b" | ")]
        print("Expected", state, "last observed:", *observed)
        raise RuntimeError("missing trial state")

    def key(self, *keys):
        self.cmd("xdotool", "key", *keys)

    def click(self, x, y):
        self.cmd("xdotool", "mousemove", "--window", self.window, str(x), str(y), "click", "1")

    def image(self, fmt):
        return self.cmd("magick", "import", "-window", self.window, "-depth", "8", fmt + ":-")

    def verify(self, text, hint=None):
        # Independent 880x560 X11 pixel oracle, no title or controller echo.
        rgb = self.image("rgb")
        assert len(rgb) == 880*560*3
        font = Path("firmware/display/primitives.hpp").read_text()
        letters = font.split("letters[][5] = {")[1].split("};")[0]
        glyphs = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ", [
            list(map(int, re.findall(r"\d+", group))) for group in re.findall(r"\{(.*?)\}", letters)]))
        glyphs.update({" ": [], "?": [2, 1, 81, 9, 6], "J": [32, 64, 64, 63, 0],
                       "Q": [62, 65, 81, 33, 94], ":": [0, 0, 20, 0, 0], ".": [64]})
        glyphs["·"] = [0, 0, 8]
        expected = set()
        for row in range(6):
            n = 31
            if len(text) > n and text[n] != " ":
                n = text.rfind(" ", 0, n)
                assert n > 0
            for i, c in enumerate(text[:n].upper()):
                x, y = 454+i*12, 254+row*22
                if c in "ÄÖÜ":
                    expected.update([(x+2, y-4), (x+6, y-4)])
                    c = {"Ä": "A", "Ö": "O", "Ü": "U"}[c]
                for col, bits in enumerate(glyphs[c]):
                    for bit in range(7):
                        if bits & 1 << bit:
                            expected.add((x+col*2, y+bit*2))
            text = text[n:].lstrip(" ")
        assert not text and expected
        actual = {(x, y) for y in range(250, 382) for x in range(454, 826)
                  if rgb[(y*880+x)*3:(y*880+x)*3+3] == bytes.fromhex("e6edf9")}
        assert actual == {(x+a, y+b) for x, y in expected for a in range(2) for b in range(2)}
        if hint:
            points = {(454+i*12+col*2, 396+bit*2) for i, c in enumerate(hint)
                      for col, bits in enumerate(glyphs[c]) for bit in range(7) if bits & 1 << bit}
            actual = {(x, y) for y in range(396, 410) for x in range(454, 826)
                      if rgb[(y*880+x)*3:(y*880+x)*3+3] == bytes.fromhex("9cadc6")}
            assert actual == {(x+a, y+b) for x, y in points for a in range(2) for b in range(2)}
        return rgb

    def preview(self, frames):
        # Compose only this launch's verified synthetic frames. No root
        # capture, filesystem intermediates, profiles or window metadata.
        assert len(frames) == 3 and all(len(f) == 880*560*3 for f in frames)
        png = sp.check_output(["magick", "-size", "880x560", "-depth", "8",
                               "rgb:-", "-append", "-strip", "png:-"],
                              input=b"".join(frames), env=self.env, stderr=sp.DEVNULL, timeout=5)
        assert png[:8] == b"\x89PNG\r\n\x1a\n" and int.from_bytes(png[20:24], "big") == 1680
        with tempfile.NamedTemporaryFile(dir="build", prefix="trial-", suffix=".png",
                                         delete=False) as out:
            out.write(png)
            print("Synthetic preview: build/" + Path(out.name).name)

    def capture(self):
        raw = bytearray()
        deadline = time.monotonic() + 7
        while True:
            assert select.select([self.app.stdout], [], [], max(0, deadline-time.monotonic()))[0]
            block = os.read(self.app.stdout.fileno(), 8192)
            if not block:
                return bytes(raw).splitlines()
            raw.extend(block)
            assert len(raw) <= 256*1024

    def send(self, event):
        data = json.dumps(event).encode() + b"\n"
        assert len(data) <= 2049
        assert os.write(self.app.stdin.fileno(), data) == len(data)


def submit(lines, token):
    voice = VoiceTurn(Grant(SRC, "capture", 30000, lambda: True), "de", lambda: 0)
    assert [i for i, line in enumerate(lines) if voice.capture(SRC, line)] == [len(lines)-1]
    assert not voice.capture(SRC, lines[-1])

    def recognize(lang, pcm):
        assert lang == "de" and any(pcm) and len(pcm) == SIZE["capture"]*(len(lines)-2)
        return TEXT[lang]

    def send(room, key, text):
        assert MAIN == f"conversations/{room}/turns" and key == "example-01" and text == TEXT["de"]
        return disconnect(token, dict(request_id=key, message=text), lambda _: None)

    result = voice.submit(recognize, send)
    voice.disconnect()
    assert not voice.audio and voice.submit(recognize, send) is None
    return result


def refusals(env):
    # No Relay submission in these windows. Only the successful path below
    # is allowed to deliver a generated capture to the disposable server.
    for case in ("mismatch", "eof", "late"):
        print("Checking", case, flush=True)
        with process(["build/virtual-trial"], stdin=sp.PIPE, stdout=sp.PIPE, env=env) as app:
            ui = Window(app, env)
            ui.key("Return")
            ui.expect("Listening")
            assert ui.capture()
            delta = dict(v="atrium.draft1", type="turn.delta", sequence=1,
                         request_id="example-01", text="Test")
            if case == "late":
                # The normal fixture would already have settled after 1.4s.
                time.sleep(2)
                ui.expect("Processing | Pending")
                ui.expect("Unavailable | Offline", timeout=8)
                try:
                    ui.send(delta)
                except BrokenPipeError:
                    pass
                else:
                    raise AssertionError
            else:
                ui.send(delta)
                ui.expect("Processing | Draft")
                if case == "mismatch":
                    ui.send(dict(v="atrium.draft1", type="turn.snapshot", request_id="example-02",
                                 state="succeeded", reply="Test"))
                app.stdin.close()
            ui.expect("Unavailable | Offline")
            ui.key("Return", "r", "Return")
            ui.expect("Unavailable | Offline")
            ui.verify("NO VERIFIED REPLY. NO RETRY.")
            ui.key("Escape")
            assert app.wait(3) == 0


def run(root):
    token = secrets.token_hex(32)
    history = lambda: request(token, "GET", MAIN)
    with display(root) as env:
        refusals(env)
    with serve(root / "trial.sqlite", token), display(root) as env:
        for case in ("stop", "success"):
            print("Checking", case, flush=True)
            with process(["build/virtual-trial"], stdin=sp.PIPE, stdout=sp.PIPE, env=env) as app:
                ui = Window(app, env)
                assert history() == [] and not select.select([app.stdout], [], [], .1)[0]
                if case == "stop":
                    ui.key("Return")
                else:
                    ui.click(420, 515)
                    ui.expect("Muted | Offline")
                    ui.click(130, 515)
                    ui.key("Return")
                    ui.expect("Muted | Offline")
                    ui.verify("MUTED. UNMUTE THEN START.")
                    ui.click(420, 515)
                    ui.expect("Ready | Offline")
                    assert not history() and not select.select([app.stdout], [], [], .1)[0]
                    ui.click(130, 515)
                ui.expect("Listening")
                if case == "stop":
                    ui.key("x")
                    ui.expect("Stopped | Offline")
                    ui.verify("STOPPED BEFORE SUBMISSION.", "TEXT ONLY   NO REPLAY")
                    assert not ui.capture() and not history()
                    ui.key("Return", "r", "Return")
                    ui.expect("Stopped | Offline")
                    assert not history()
                else:
                    frames = [ui.verify("PREPARING SAMPLE.")]
                    lines = ui.capture()
                    delta, saved = submit(lines, token)
                    row, = history()
                    assert snapshot(row) == saved and row["message"] == TEXT["de"]
                    assert TEXT["de"] in saved["reply"]
                    ui.send(delta)
                    ui.expect("Processing | Draft")
                    stopped = sys.argv[2:] == ["--stop-draft"]
                    if stopped:
                        ui.key("x")
                        ui.expect("Stopped | Draft")
                        ui.key("Return", "r", "Return")
                        ui.expect("Stopped | Draft")
                        assert history() == [row]
                    frames.append(ui.verify(delta["text"], "STOPPED   TEXT STILL PENDING" if stopped
                                            else "STOP DOES NOT CANCEL CHAT"))
                    if sys.argv[2:] == ["--lose-final"]:
                        # The saved projection exists but never reaches the window.
                        app.stdin.close()
                        final = "Unavailable | Offline"
                        ui.expect(final)
                        frames.append(ui.verify("NO VERIFIED REPLY. NO RETRY.", "CHAT MAY HAVE SAVED THE TURN"))
                    else:
                        ui.send(saved)
                        app.stdin.close()
                        final = ("Stopped" if stopped else "Complete") + " | Final | NO AUDIO"
                        ui.expect(final)
                        frames.append(ui.verify(saved["reply"], "STOP KEPT THE TEXT REPLY" if stopped
                                                else "TEXT ONLY   NO REPLAY"))
                    ui.key("Return", "r", "1", "Return")
                    ui.expect(final)
                    assert history() == [row]
                    ui.preview(frames)
                ui.key("Escape")
                assert app.wait(3) == 0
    outcome = "lost final cleared draft" if sys.argv[2:] == ["--lose-final"] else "exact draft and saved pixels"
    print("PASS: early Stop zero rows, one German turn,", outcome + ", no replay")


if __name__ == "__main__":
    try:
        with tempfile.TemporaryDirectory() as directory:
            run(Path(directory))
    except Exception as error:
        print("Trial failed:", type(error).__name__)
        import traceback
        print("Trial lines:", [f.lineno for f in traceback.extract_tb(error.__traceback__) if f.filename == __file__])
        sys.exit(1)
