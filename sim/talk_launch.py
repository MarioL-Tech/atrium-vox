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


def boot_ns():
    try:
        value = time.clock_gettime_ns(time.CLOCK_BOOTTIME)
    except (AttributeError, OSError, ValueError, OverflowError):
        raise LaunchError("Suspend-aware clock unavailable. Session refused.") from None
    if value <= 0:
        raise LaunchError("Suspend-aware clock unavailable. Session refused.")
    return value


def wait_ready(stream, mode, launch=None):
    boot_start, awake_start = launch or (boot_ns(), time.monotonic_ns())
    deadline = boot_start + 90_000_000_000
    ready = None
    last = boot_start
    for byte in ("READY " + mode[2:] + "\n").encode():
        before = boot_ns()
        if before < last:
            raise LaunchError("Startup clock unavailable. Session refused.")
        left = (deadline - before) / 1_000_000_000
        if ready is not None:
            left = min(left, (ready + 30_000_000_000 - before) / 1_000_000_000)
        if left <= 0 or not select.select([stream], [], [], left)[0]:
            raise LaunchError("Relay timed out before startup (90 s). Check the scoped runner.")
        if ready is None:
            # Charge suspend hidden inside launch/select even when READY
            # was already buffered. Compare elapsed durations, never epochs.
            # Awake review before the first byte is not session time.
            awake = time.monotonic_ns() - awake_start
            before_first = boot_ns()
            if awake < 0 or before_first < before or awake > before_first - boot_start:
                raise LaunchError("Startup clock unavailable. Session refused.")
            ready = boot_start + awake
            before = before_first
        actual = stream.read(1)
        now = boot_ns()
        if now < before:
            raise LaunchError("Startup clock unavailable. Session refused.")
        last = now
        if now >= deadline:
            raise LaunchError("Relay timed out before startup (90 s). Check the scoped runner.")
        if now - ready >= 30_000_000_000:
            raise LaunchError(explain(14))
        if actual != bytes([byte]):
            if not actual and mode.endswith("chatgpt"):
                raise LaunchError("Live session not authorized or Relay unavailable. "
                                  "Check the private terminal and matching Relay build.")
            if mode.startswith("--conversation-"):
                raise LaunchError("Relay did not confirm the requested conversation mode. "
                                  "Check VOX_RELAY_ROOT, update speech/session.sh and rebuild "
                                  "the matching Relay with cargo build --locked. No fallback.")
            raise LaunchError("Relay did not confirm the requested mode. Check the matching Relay build.")
    return ready


def explain(status):
    return {
        2: "Vox rejected this launch. Rebuild the desktop with bash build.sh talk.",
        10: "No video display. Start Vox from your graphical session.",
        11: "No usable font. Check SDL2_ttf and the system sans font.",
        12: "Window unavailable. Check the desktop and SDL software renderer.",
        13: "Speech startup failed. Check VOX_WHISPER_MODEL (multilingual, not .en), "
            "the whisper.cpp CPU backend and eSpeak DE/EN data in the talk shell.",
        14: "Relay expired while loading. Check model load time and launch again.",
        127: "Vox runtime missing. Build and launch in the same development shell.",
    }.get(status, "Vox stopped unexpectedly. Check the desktop and local speech dependencies.")


def environment(names):
    return {k: os.environ[k] for k in names.split() if k in os.environ}


def desktop_check(program, base, *args):
    try:
        result = sp.run([program, *args], env=base, stdin=sp.DEVNULL,
                        stdout=sp.PIPE, stderr=sp.DEVNULL, timeout=30)
    except sp.TimeoutExpired:
        hint = ("Check model load time and available memory." if args[0] == "--check-conversation"
                else "Check the Vox build in the talk shell.")
        raise LaunchError(f"Vox check timed out (30 s). {hint}") from None
    except OSError:
        raise LaunchError("Cannot check Vox. Rebuild with bash build.sh talk in the same shell.") from None
    if result.returncode:
        raise LaunchError(explain(result.returncode))
    if args[0] == "--supports-conversation":
        expected = program.name.encode() + b" conversation 2 boot1\n"
        if result.stdout != expected:
            raise LaunchError("Vox clock support missing. Rebuild the matching desktop and launcher.")


def retire(child):
    """Escalate only after the caller has allowed any graceful exit."""
    if child.poll() is None:
        child.terminate()
        try:
            child.wait(timeout=2)
        except sp.TimeoutExpired:
            child.kill()
            child.wait()


def finish_relay(peer):
    # The window owns the data pipes after launch. Also close our copies on
    # readiness failure, preflight or UI exec failure. No speech data is read.
    peer.stdin.close()
    peer.stdout.close()
    try:
        # Relay has its own two-second cleanup budget *after* observing EOF.
        return peer.wait(timeout=4)
    except sp.TimeoutExpired:
        retire(peer)
        return None


@contextmanager
def pair(mode, *, check=False, progress=None):
    preflight = mode == "--check-conversation"
    if preflight:
        mode = "--conversation-offline"
    if mode not in ("--offline", "--chatgpt", "--conversation-offline", "--conversation-chatgpt"):
        raise ValueError
    if check and mode != "--offline":
        raise ValueError
    if preflight and progress:
        progress("local assets", "1/2 Checking Vox, font and local speech assets. No audio.")
    model = Path(os.environ["VOX_WHISPER_MODEL"]).resolve(strict=True)
    program = Path(__file__).resolve().parents[1] / "build" / ("vox-talk-check" if check else "vox-talk")
    if not program.is_file() or not model.is_file():
        raise ValueError
    base = environment("HOME PATH LANG LC_ALL TMPDIR XDG_RUNTIME_DIR XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME")
    scope = base.copy()
    if mode.endswith("chatgpt"):
        scope.update(environment("ATRIUM_PI_ROOT ATRIUM_BWRAP"))
    desktop = dict(base, **environment("DISPLAY XAUTHORITY WAYLAND_DISPLAY XDG_SESSION_TYPE "
                                      "FONTCONFIG_FILE FONTCONFIG_PATH"))
    if check:
        desktop.update(SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11")
    boot_ns()
    desktop_check(program, base, "--supports-conversation")
    try:
        font = sp.check_output(["fc-match", "-f", "%{file}", "sans"], env=desktop,
                               timeout=5, stderr=sp.DEVNULL).decode()
        if not Path(font).is_file():
            raise ValueError
    except sp.TimeoutExpired:
        raise LaunchError("Font lookup timed out (5 s). Check fontconfig in the talk shell.") from None
    except (OSError, ValueError, sp.SubprocessError):
        raise LaunchError("Font unavailable. Install fontconfig and a sans font before starting Vox.") from None
    if preflight:
        desktop_check(program, base, "--check-conversation", model, font)
        if progress:
            progress("offline Relay", "2/2 Local checks passed. Waiting for offline Relay (up to 90 s).")
    relay = Path(os.environ["VOX_RELAY_ROOT"]).resolve(strict=True) / "speech/session.sh"
    if not relay.is_file():
        raise LaunchError("Check VOX_RELAY_ROOT and speech/session.sh.")
    # Foreground process group is preserved for Relay's owner-only /dev/tty.
    # No account commands or provider credentials are passed to the window.
    launch = boot_ns(), time.monotonic_ns()
    with sp.Popen(["bash", relay, mode], env=scope, stdin=sp.PIPE, stdout=sp.PIPE,
                  stderr=sp.PIPE, bufsize=0) as peer:
        try:
            ready = wait_ready(peer.stderr, mode, launch)
            if preflight:
                # READY followed by immediate exit or unsolicited output
                # is not a usable session. Do not consume any child text.
                if select.select([peer.stdout], [], [], .1)[0] or peer.poll() is not None:
                    raise LaunchError("Relay stopped or sent unexpected data during the offline check.")
                # Close this disposable offline scope without sending
                # even a synthetic turn. Never carry it over to a launch.
                yield None
                return
            if not check:
                print("Relay ready. Loading local speech; microphone off.", flush=True)
            if not 0 <= boot_ns() - ready < 30_000_000_000:
                raise LaunchError(explain(14))
            with sp.Popen([program, mode, model, font, f"boot1:{ready}"], env=desktop,
                          stdin=peer.stdout, stdout=peer.stdin, stderr=sp.DEVNULL) as ui:
                peer.stdout.close()
                peer.stdin.close()
                try:
                    yield ui
                finally:
                    retire(ui)
        finally:
            status = finish_relay(peer)
            if sys.exc_info()[0] is None:
                if status is None:
                    raise LaunchError("Relay cleanup timed out. Session closed without retry.")
                # The scoped Rust reader treats intentional pipe EOF as
                # withdrawal (io::Error, exit 1), not a successful turn.
                if preflight and status not in (0, 1):
                    raise LaunchError("Relay did not close the offline check cleanly. Check the matching build.")


def main():
    phase = None

    def progress(name, message):
        nonlocal phase
        phase = name
        print(message, flush=True)

    try:
        if len(sys.argv) != 2:
            sys.exit("Use bash talk.sh with exactly one mode.")
        with pair(sys.argv[1], progress=progress) as app:
            if app is not None:
                status = app.wait()
                if status:
                    sys.exit(explain(status))
        if app is None:
            print("Offline preflight passed: Vox, font, local speech assets and Relay handshake.\n"
                  "No window or message. Microphone, speakers and live access were not tested.\n"
                  "Next, choose one in a private graphical terminal:\n"
                  "  bash talk.sh --conversation-offline   Test replies only\n"
                  "  bash talk.sh --conversation-chatgpt   Live OpenAI replies, separate authorization\n"
                  "Real microphone after N (consent) and Enter (Begin). X stops.")
    except (LaunchError, OSError, KeyError, ValueError, sp.SubprocessError) as error:
        # Only LaunchError contains owner-safe text. OS errors may quote paths.
        if phase:
            hint = ("Check VOX_RELAY_ROOT and the matching Relay build." if phase == "offline Relay"
                    else "Check the Vox build, VOX_WHISPER_MODEL and font in the talk shell.")
            detail = str(error) if isinstance(error, LaunchError) else hint
            sys.exit(f"Offline preflight failed ({phase}). {detail}\n"
                     "After fixing setup, rerun bash talk.sh --check-conversation")
        if isinstance(error, LaunchError):
            sys.exit(str(error))
        sys.exit("No session opened. Check the local model, Relay build and font. "
                 "Run bash talk.sh --check-conversation in the talk shell.")
    except KeyboardInterrupt:
        sys.exit(130)


if __name__ == "__main__":
    main()
