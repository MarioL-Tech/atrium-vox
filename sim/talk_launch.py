"""Launch one isolated Actuarius session. No speech data passes through Python."""
from contextlib import contextmanager
import os
from pathlib import Path
import select
import subprocess as sp
import sys
import time

class LaunchError(Exception):
    """Only fixed local guidance. Never echo a child error or argument."""


def wait_ready(stream, mode):
    deadline = time.monotonic() + 90
    for byte in ("READY " + mode[2:] + "\n").encode():
        left = deadline - time.monotonic()
        if left <= 0 or not select.select([stream], [], [], left)[0]:
            raise LaunchError("Relay timed out before startup (90 s). Check the scoped runner.")
        if stream.read(1) != bytes([byte]):
            raise LaunchError("Relay did not authorize this session. Check the build and terminal confirmation.")


def explain(status):
    return {
        2: "Use bash talk.sh --offline from the Vox checkout.",
        10: "No video display. Start Vox from your graphical session.",
        11: "No usable font. Check SDL2_ttf and the system sans font.",
        12: "Window unavailable. Check the desktop and SDL software renderer.",
        13: "Speech startup failed. Check the multilingual Whisper model and eSpeak DE/EN data.",
        14: "Relay expired while loading. Check model load time and launch again.",
        127: "Vox runtime missing. Build and launch in the same development shell.",
    }.get(status, "Vox stopped unexpectedly. Check the desktop and local speech dependencies.")


def environment(names):
    return {k: os.environ[k] for k in names.split() if k in os.environ}


@contextmanager
def pair(mode, *, check=False):
    if mode not in ("--offline", "--chatgpt", "--conversation-offline", "--conversation-chatgpt"):
        raise ValueError
    if check and mode != "--offline":
        raise ValueError
    model = Path(os.environ["VOX_WHISPER_MODEL"]).resolve(strict=True)
    relay = Path(os.environ["VOX_RELAY_ROOT"]).resolve(strict=True) / "speech/session.sh"
    program = Path(__file__).resolve().parents[1] / "build" / ("vox-talk-check" if check else "vox-talk")
    if not program.is_file() or not model.is_file() or not relay.is_file():
        raise ValueError
    base = environment("HOME PATH LANG LC_ALL TMPDIR XDG_RUNTIME_DIR XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME")
    scope = base.copy()
    if mode.endswith("chatgpt"):
        scope.update(environment("ATRIUM_PI_ROOT ATRIUM_BWRAP"))
    desktop = dict(base, **environment("DISPLAY XAUTHORITY WAYLAND_DISPLAY XDG_SESSION_TYPE "
                                      "FONTCONFIG_FILE FONTCONFIG_PATH"))
    if check:
        desktop.update(SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11")
    try:
        font = sp.check_output(["fc-match", "-f", "%{file}", "sans"], env=desktop,
                               timeout=5, stderr=sp.DEVNULL).decode()
        if not Path(font).is_file():
            raise ValueError
    except (OSError, ValueError, sp.SubprocessError):
        raise LaunchError("Font unavailable. Install fontconfig and a sans font before starting Vox.") from None
    # Foreground process group is preserved for Relay's owner-only /dev/tty.
    # No account commands or provider credentials are passed to the window.
    with sp.Popen(["bash", relay, mode], env=scope, stdin=sp.PIPE, stdout=sp.PIPE,
                  stderr=sp.PIPE, bufsize=0) as peer:
        try:
            wait_ready(peer.stderr, mode)
            ready = time.monotonic_ns()
            if not check:
                print("Relay ready. Loading local speech; microphone off.", flush=True)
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
            status = app.wait()
            if status:
                sys.exit(explain(status))
    except LaunchError as error:
        sys.exit(str(error))
    except (OSError, KeyError, ValueError, TimeoutError, sp.SubprocessError):
        sys.exit("No session opened. Check the local model, Relay build, font and owner confirmation.")
    except KeyboardInterrupt:
        sys.exit(130)
