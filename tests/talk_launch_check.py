"""Headless synthetic pair() lifecycle. No display, speech or provider."""
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
import time

if not __debug__ or not sys.flags.isolated:
    sys.exit("Use python3 -IB tests/talk_launch_check.py")
sys.path.insert(0, str(Path("tests").resolve()))
from private_x import isolate

isolate()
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
    --supports-conversation) echo 'vox-talk conversation 1' ;;
    --check-conversation)
        touch checked
        if [[ $(<case) == speech ]]; then echo fixture-detail >&2; exit 13; fi ;;
    --conversation-offline) touch window ;;
    *) exit 2 ;;
esac
""")
    ui.chmod(0o700)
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
if case == "old":
    sys.exit(1)
if case == "early":
    print("READY conversation-offline", file=sys.stderr, flush=True)
    sys.exit(1)
if case == "mismatch":
    print("READY offline\nfixture-detail", file=sys.stderr, flush=True)
else:
    print("READY conversation-offline", file=sys.stderr, flush=True)
assert not sys.stdin.buffer.read(1)
Path("eof").touch()
if case == "stuck":
    time.sleep(20)
if case == "slow":
    time.sleep(2.2)
Path("clean").touch()
if case == "check":
    sys.exit(1)  # intentional EOF in Relay's scoped Rust reader
""")

    complete = dict(env, PATH=str(tools))
    blocked(check, dict(complete, VOX_WHISPER_MODEL=str(private)), b"VOX_WHISPER_MODEL")
    blocked(["--conversation-chatgpt"], dict(complete, DISPLAY="synthetic-invalid"),
            b"private foreground terminal")
    assert not any((root / name).exists() for name in ("child", "checked", "window"))

    for case in ("old", "mismatch", "slow", "stuck", "check", "early", "speech", "stale"):
        for name in ("window", "checked", "child", "term", "eof", "clean"):
            (root / name).unlink(missing_ok=True)
        (root / "case").write_text(case)
        if case == "stale":
            ui.write_text("#!/usr/bin/env bash\nexit 2\n")
        checking = case in ("check", "early", "speech")
        mode = "--check-conversation" if checking else "--conversation-offline"
        # This is an inert shell stub, never an SDL executable or X client.
        config = env if checking else dict(env, DISPLAY="synthetic-invalid")
        start = time.monotonic()
        result = sp.run(["bash", "talk.sh", mode], cwd=root, env=config, stdin=sp.DEVNULL,
                        capture_output=True, timeout=12)
        elapsed = time.monotonic() - start
        assert b"fixture-detail" not in result.stderr + result.stdout
        assert (root / "window").exists() == (case in ("slow", "stuck"))
        assert (root / "checked").exists() == checking
        assert (result.returncode == 0) == (case in ("slow", "check"))
        assert (b"Offline preflight passed" in result.stdout) == (case == "check")
        if case == "check":
            assert b"not tested" in result.stdout and b"bash talk.sh --conversation-offline" in result.stdout
            assert b"--conversation-chatgpt" in result.stdout and b"separate authorization" in result.stdout
            assert b"Real microphone after N" in result.stdout and b"Relay ready." not in result.stdout
        if case in ("early", "speech"):
            assert b"preflight failed" in result.stderr and b"--check-conversation" in result.stderr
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
        if case in ("old", "mismatch"):
            assert b"cargo build --locked" in result.stderr and b"No fallback" in result.stderr
        if case != "old":
            assert (root / "eof").exists()
        if case == "stuck":
            assert (root / "term").exists() and not (root / "clean").exists()
            assert 5.9 <= elapsed < 10 and b"cleanup timed out" in result.stderr
        elif case != "old":
            assert (root / "clean").exists() and not (root / "term").exists()
    print("PASS: private setup checklist, no eager launch, stale builds, wrong scope, preflight, "
          "EOF cleanup beyond 2s, stuck peer reaped")
