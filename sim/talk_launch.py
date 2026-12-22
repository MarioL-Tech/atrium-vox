"""Launch one isolated Actuarius session. No speech data passes through Python."""
from contextlib import contextmanager
import os
from pathlib import Path
import select
import subprocess as sp
import sys
import time


def environment(names):
    return {k: os.environ[k] for k in names.split() if k in os.environ}


@contextmanager
def pair(mode, *, check=False):
    if mode not in ("--offline", "--chatgpt") or (check and mode != "--offline"):
        raise ValueError
    model = Path(os.environ["VOX_WHISPER_MODEL"]).resolve(strict=True)
    relay = Path(os.environ["VOX_RELAY_ROOT"]).resolve(strict=True) / "speech/session.sh"
    program = Path(__file__).resolve().parents[1] / "build" / ("vox-talk-check" if check else "vox-talk")
    if not program.is_file() or not model.is_file() or not relay.is_file():
        raise ValueError
    base = environment("HOME PATH LANG LC_ALL TMPDIR XDG_RUNTIME_DIR XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME")
    scope = dict(base, **environment("ATRIUM_PI_ROOT ATRIUM_BWRAP"))
    desktop = dict(base, **environment("DISPLAY XAUTHORITY WAYLAND_DISPLAY XDG_SESSION_TYPE "
                                      "FONTCONFIG_FILE FONTCONFIG_PATH"))
    if check:
        desktop.update(SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11")
    font = sp.check_output(["fc-match", "-f", "%{file}", "sans"], env=desktop,
                           timeout=5, stderr=sp.DEVNULL).decode()
    if not Path(font).is_file():
        raise ValueError
    # Foreground process group is preserved for Relay's owner-only /dev/tty.
    # No account commands or provider credentials are passed to the window.
    with sp.Popen(["bash", relay, mode], env=scope, stdin=sp.PIPE, stdout=sp.PIPE,
                  stderr=sp.PIPE, bufsize=0) as peer:
        try:
            expected = ("READY " + mode[2:] + "\n").encode()
            deadline = time.monotonic() + 90
            for byte in expected:
                if not select.select([peer.stderr], [], [], max(0, deadline-time.monotonic()))[0]:
                    raise TimeoutError
                if peer.stderr.read(1) != bytes([byte]):
                    raise ValueError
            ready = time.monotonic_ns()
            with sp.Popen([program, mode, model, font, str(ready)], env=desktop,
                          stdin=peer.stdout, stdout=peer.stdin, stderr=sp.DEVNULL) as ui:
                peer.stdout.close()
                peer.stdin.close()
                try:
                    yield ui
                finally:
                    if ui.poll() is None:
                        ui.terminate()
                        try:
                            ui.wait(2)
                        except sp.TimeoutExpired:
                            ui.kill()
        finally:
            if peer.poll() is None:
                peer.terminate()
                try:
                    peer.wait(2)
                except sp.TimeoutExpired:
                    peer.kill()


if __name__ == "__main__":
    try:
        with pair(sys.argv[1]) as app:
            if app.wait() != 0:
                sys.exit("Vox could not start or stopped unexpectedly. Check the display and speech dependencies.")
    except (OSError, KeyError, ValueError, TimeoutError, sp.SubprocessError):
        sys.exit("No session opened. Check the local model, Relay build, font and owner confirmation.")
    except KeyboardInterrupt:
        sys.exit(130)
