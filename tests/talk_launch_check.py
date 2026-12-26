"""Headless synthetic pair() lifecycle. No display, speech or provider."""
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
import time
from unittest.mock import patch

if not __debug__ or not sys.flags.isolated:
    sys.exit("Use python3 -IB tests/talk_launch_check.py")
sys.path.insert(0, str(Path("tests").resolve()))
from private_x import isolate

isolate()
sys.path.insert(0, str(Path("sim").resolve()))
import talk_launch as launch


def startup(first, awake, tail, expected):
    # Independent fake epochs. Simulate an already buffered banner, or
    # delay just its final LF. No real wait or clock adjustment.
    ns = 1_000_000_000
    boot, mono = 800 * ns, 100 * ns
    line = b"READY offline\n"
    r, w = os.pipe()
    with os.fdopen(w, "wb") as writer:
        writer.write(line)
    remaining = len(line)

    def readable(readers, *args):
        nonlocal boot, mono, remaining
        if remaining == len(line):
            boot += first * ns
            mono += awake * ns
        elif remaining == 1:
            boot += tail * ns
        remaining -= 1
        return readers, [], []

    with os.fdopen(r, "rb", buffering=0) as reader, \
            patch.object(launch.select, "select", readable), \
            patch.object(launch.time, "monotonic_ns", lambda: mono), \
            patch.object(launch, "boot_ns", lambda: boot):
        try:
            stamp = launch.wait_ready(reader, "--offline")
        except launch.LaunchError:
            assert expected is None
        else:
            assert expected is not None and stamp == (800 + expected) * ns


startup(75, 75, 0, 75)     # ordinary awake review
startup(75, 70, 2, 70)     # 5 s hidden suspend + 2 s delayed LF count
startup(31, 0, 0, None)    # buffered before resume
startup(1, 1, 31, None)    # delayed LF
startup(31, 1, 0, None)    # exact idle boundary
startup(90, 90, 0, None)   # launch cap
startup(2, -1, 0, None)
startup(1, 2, 0, None)
startup(-1, 1, 0, None)
with patch.object(launch.time, "clock_gettime_ns", side_effect=OSError):
    try:
        launch.boot_ns()
    except launch.LaunchError:
        pass
    else:
        raise AssertionError("clock failure accepted")
print("PASS: awake review, buffered READY, delayed LF, suspend, bad clocks and launch cap")
env = dict(PATH=os.environ["PATH"], LANG="C.UTF-8", HOME="/tmp/home",
           TMPDIR="/tmp/scratch", XDG_RUNTIME_DIR="/tmp/runtime")
assert not Path("build").is_symlink()
with tempfile.TemporaryDirectory(dir="build") as directory:
    root = Path(directory).resolve()
    for name in ("sim", "build", "speech", "target/debug"):
        (root / name).mkdir(parents=True)
    for name in ("talk.sh", "sim/talk_launch.py"):
        shutil.copyfile(name, root / name)
    bash = shutil.which("bash")
    assert bash

    def blocked(args, config, *required):
        result = sp.run([bash, str(root / "talk.sh"), *args], cwd=root.parent,
                        env=config, stdin=sp.DEVNULL, capture_output=True, timeout=3)
        out = result.stdout + result.stderr
        assert result.returncode == 2 and all(label in out for label in required)
        assert b"--check-conversation" in out and b"preflight passed" not in out
        assert b"fixture-detail" not in out and str(root).encode() not in out
        assert not (root / "invoked").exists()
        return out

    # No dependencies on PATH, no settings, no display. One pass, no
    # discovery. Neither a missing mode nor extra arguments launch anything.
    tools = root / "tools"
    tools.mkdir()
    empty = dict(env, PATH=str(tools))
    blocked([], empty, b"--conversation-offline", b"--conversation-chatgpt", b"narrow")
    blocked(["--check-conversation", "fixture-detail"], empty, b"choose one mode")
    check = ["--check-conversation"]
    missing = blocked(check, empty, b"Setup incomplete", b"bash build.sh talk",
                      b"export VOX_WHISPER_MODEL=", b"export VOX_RELAY_ROOT=", b"python3", b"fc-match")
    assert b"No video display" not in missing

    # Available tools must not execute while any static prerequisite is
    # missing. Use only inert stand-ins, including for the terminal check.
    for name in ("python3", "fc-match"):
        tool = tools / name
        tool.write_text(f"#!{bash}\n: > invoked\nexit 2\n")
        tool.chmod(0o700)
    private = root / "fixture-detail path"
    private.mkdir()
    bad = dict(empty, VOX_WHISPER_MODEL=str(private), VOX_RELAY_ROOT=str(private))
    blocked(check, bad, b"VOX_WHISPER_MODEL", b"speech/session.sh", b"cargo build --locked")
    blocked(["--conversation-offline"], bad, b"No video display")
    blocked(["--conversation-chatgpt"], bad, b"private foreground terminal")

    (root / "model").touch()
    (root / "target/debug/atrium-relay").touch(mode=0o700)
    env.update(VOX_RELAY_ROOT=str(root), VOX_WHISPER_MODEL=str(root / "model"))
    ui = root / "build/vox-talk"
    ui.write_text("""#!/usr/bin/env bash
set -eu
case "$1" in
    --supports-conversation)
        if [[ $(<case) == check ]]; then
            [[ $(<progress) == '1/2 Checking Vox'* && $(<progress) != *'2/2'* ]]
            sleep 0.1
        fi
        echo 'vox-talk conversation 2 boot1' ;;
    --check-conversation)
        touch checked
        if [[ $(<case) == check ]]; then [[ $(<progress) != *'2/2'* ]]; fi
        if [[ $(<case) == speech ]]; then echo fixture-detail >&2; exit 13; fi ;;
    --conversation-offline) [[ $4 =~ ^boot1:[1-9][0-9]*$ ]]; touch window ;;
    *) exit 2 ;;
esac
""")
    ui.chmod(0o700)
    # A previous desktop response is insufficient even for narrow modes.
    with patch.dict(os.environ, env), patch.object(launch, "__file__", str(root / "sim/talk_launch.py")), \
            patch.object(launch.sp, "run", return_value=sp.CompletedProcess([], 0, b"vox-talk conversation 1\n")), \
            patch.object(launch.sp, "Popen", side_effect=AssertionError("unexpected child")):
        for mode in ("--offline", "--chatgpt", "--conversation-offline", "--conversation-chatgpt",
                     "--check-conversation"):
            try:
                with launch.pair(mode):
                    raise AssertionError("old desktop accepted")
            except launch.LaunchError as error:
                assert "clock support" in str(error)
    (root / "speech/session.sh").write_text(r"""set -eu
[[ $# == 1 && $1 == --conversation-offline ]]
exec python3 -IB peer.py
""")
    (root / "peer.py").write_text(r"""import os, signal, sys, time
from pathlib import Path
case = Path("case").read_text()
Path("child").write_text(str(os.getpid()))
def term(*args):
    Path("term").touch()
    if case != "stuck":
        sys.exit(5)
signal.signal(signal.SIGTERM, term)
if case == "check":
    lines = Path("progress").read_text().splitlines()
    assert len(lines) == 2 and "Waiting for offline Relay" in lines[1]
    time.sleep(0.1)
if case == "old":
    sys.exit(1)
if case == "early":
    print("READY conversation-offline", file=sys.stderr, flush=True)
    sys.exit(1)
if case in ("mismatch", "crossed"):
    print("READY offline\nfixture-detail", file=sys.stderr, flush=True)
else:
    print("READY conversation-offline", file=sys.stderr, flush=True)
assert not sys.stdin.buffer.read(1)
Path("eof").touch()
if case == "stuck":
    time.sleep(20)
if case == "slow":
    time.sleep(2.2)
if case == "cleanup":
    sys.exit(5)
Path("clean").touch()
if case == "check":
    sys.exit(1)  # intentional EOF in Relay's scoped Rust reader
""")

    complete = dict(env, PATH=str(tools))
    blocked(check, dict(complete, VOX_WHISPER_MODEL=str(private)), b"VOX_WHISPER_MODEL")
    blocked(["--conversation-chatgpt"], dict(complete, DISPLAY="synthetic-invalid"),
            b"private foreground terminal")
    assert not any((root / name).exists() for name in ("child", "checked", "window"))

    for case in ("old", "mismatch", "slow", "stuck", "check", "early", "speech", "crossed", "cleanup", "stale"):
        for name in ("window", "checked", "child", "term", "eof", "clean"):
            (root / name).unlink(missing_ok=True)
        (root / "case").write_text(case)
        if case == "stale":
            ui.write_text("#!/usr/bin/env bash\nexit 2\n")
        checking = case in ("check", "early", "speech", "crossed", "cleanup")
        mode = "--check-conversation" if checking else "--conversation-offline"
        # This is an inert shell stub, never an SDL executable or X client.
        config = env if checking else dict(env, DISPLAY="synthetic-invalid")
        start = time.monotonic()
        # A file, not a terminal: delayed children can verify that the
        # owner saw each flushed line before that child started work.
        with (root / "progress").open("wb") as out:
            result = sp.run(["bash", "talk.sh", mode], cwd=root, env=config, stdin=sp.DEVNULL,
                            stdout=out, stderr=sp.PIPE, timeout=12)
        elapsed = time.monotonic() - start
        stdout = (root / "progress").read_bytes()
        for secret in (b"fixture-detail", str(root).encode(), b"READY "):
            assert secret not in result.stderr + stdout
        assert stdout.count(b"1/2 Checking Vox") == int(checking)
        assert stdout.count(b"Waiting for offline Relay") == int(checking and case != "speech")
        assert (root / "window").exists() == (case in ("slow", "stuck"))
        assert (root / "checked").exists() == checking
        assert (result.returncode == 0) == (case in ("slow", "check"))
        assert (b"Offline preflight passed" in stdout) == (case == "check")
        if case == "check":
            assert b"not tested" in stdout and b"bash talk.sh --conversation-offline" in stdout
            assert b"--conversation-chatgpt" in stdout and b"separate authorization" in stdout
            assert b"Real microphone after N" in stdout and b"Relay ready." not in stdout
        elif checking:
            phase = b"local assets" if case == "speech" else b"offline Relay"
            assert b"preflight failed (" + phase + b")" in result.stderr
            assert b"--check-conversation" in result.stderr
        if case == "speech":
            assert not (root / "child").exists() and b"VOX_WHISPER_MODEL" in result.stderr
            continue
        if case == "stale":
            assert not (root / "child").exists() and b"bash build.sh talk" in result.stderr
            continue
        pid = int((root / "child").read_text())
        assert not Path(f"/proc/{pid}").exists()
        if case == "early":
            assert b"unexpected data" in result.stderr
            continue
        if case in ("old", "mismatch", "crossed"):
            assert b"cargo build --locked" in result.stderr and b"No fallback" in result.stderr
        if case != "old":
            assert (root / "eof").exists()
        if case == "cleanup":
            assert b"did not close" in result.stderr
        elif case == "stuck":
            assert (root / "term").exists() and not (root / "clean").exists()
            assert 5.9 <= elapsed < 10 and b"cleanup timed out" in result.stderr
        elif case != "old":
            assert (root / "clean").exists() and not (root / "term").exists()
    print("PASS: private setup checklist, no eager launch, stale builds, wrong scope, flushed preflight phases, "
          "EOF cleanup beyond 2s, stuck peer reaped")
