"""Private X client for the standalone Hx1 status walkthrough."""
import os
from pathlib import Path
import subprocess as sp
import sys
import time

if not __debug__ or not sys.flags.isolated or sys.argv[1:]:
    sys.exit("Use bash tests/handoff-ui.sh --check")
sys.path.insert(0, str(Path("tests").resolve()))
from private_x import verify

os.environ.update(DISPLAY=verify(), XAUTHORITY=str(Path.home() / "isolated"),
                  SDL_VIDEODRIVER="x11", SDL_AUDIODRIVER="dummy")


def run(*args):
    return sp.check_output(args, timeout=3, stderr=sp.DEVNULL)


def walk(stop_at=None):
    verify(connected=True)
    font = run("fc-match", "-f", "%{file}", "DejaVu Sans").decode()
    app = sp.Popen(["build/virtual-handoff", "--owner-preview", font], stdin=sp.DEVNULL)
    try:
        until = time.monotonic() + 4
        while True:
            assert app.poll() is None and time.monotonic() < until
            try:
                window, = run("xdotool", "search", "--onlyvisible", "--pid", str(app.pid)).decode().split()
                break
            except sp.CalledProcessError:
                time.sleep(.03)
        width, height = map(int, run("xdotool", "getdisplaygeometry").split())
        scale = 1 if width >= 960 and height >= 576 else 5/6
        stride = round(960*scale)*3

        def key(name):
            run("xdotool", "key", name)

        def click(x, y):
            run("xdotool", "mousemove", "--window", window, str(round(x*scale)),
                str(round(y*scale)), "click", "1")

        def view(accent):
            time.sleep(.10)
            assert app.poll() is None
            frame = run("magick", "import", "-window", window, "-depth", "8", "rgb:-")
            assert len(frame) == stride * round(576*scale)

            def crop(x, y, w, h):
                start, stop = round(x*scale)*3, round((x+w)*scale)*3
                return b"".join(frame[i*stride+start:i*stride+stop]
                                for i in range(round(y*scale), round((y+h)*scale)))

            assert bytes.fromhex(accent) in crop(440, 94, 120, 4)
            # Verify actual rendered labels, not just the page variable or title.
            regions = [crop(400, 165, 500, 50), crop(400, 229, 500, 36), crop(400, 275, 500, 32),
                       crop(414, 387, 470, 38), crop(50, 360, 284, 34), crop(50, 405, 284, 34)]
            for region in regions:
                assert sum(byte > 145 for byte in region) > 200
            return regions

        ok, wait, stop = "5de4d1", "ffc97a", "ff90a7"
        cards = [[], []]
        for i, accent in enumerate([ok, ok, wait, ok, wait, ok, wait, wait, wait]):
            if i:
                if i % 2:
                    key("Return")
                else:
                    click(200, 520)
            cards[0].append(view(accent))
            key("Tab")
            cards[1].append(view(accent))
            assert cards[0][-1] != cards[1][-1]
            click(850, 48)
            if i == stop_at:
                break
        for rows in cards:
            assert all(row[4:] == rows[0][4:] for row in rows)
            assert rows[0][0] != rows[1][0] and rows[1][3] == rows[2][3]
            if stop_at is None:
                assert rows[0][0] == rows[5][0] != rows[3][0]
                assert rows[2][0] == rows[6][0] and rows[3][3] != rows[4][3]
                assert rows[7][0] == rows[8][0] and rows[7][1] != rows[8][1]
                assert len({row[0] for row in rows}) == 6
        if stop_at is None:
            key("Return")
            assert view(wait) == cards[0][-1]  # late confirmation, never resume
            click(600, 520)
        else:
            key("x")
        closed = view(stop)
        assert closed[4:] == cards[0][0][4:]
        key("Right")
        click(200, 520)
        assert view(stop) == closed
        key("Tab")
        assert view(stop)[4:] == cards[1][0][4:]
        key("Escape")
        assert app.wait(3) == 0
    finally:
        if app.poll() is None:
            app.kill()
            app.wait()


walk()
walk(2)  # Vox retired, awaiting Node
walk(4)  # Vox ready, not yet taken
print("PASS: Hx1 DE/EN visible status, separate off/text badges, late confirmation and Stop")
