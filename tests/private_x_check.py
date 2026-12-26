"""Verify the display boundary inside a disposable outer sandbox only."""
import os
from pathlib import Path
import select
import socket
import subprocess as sp
import sys
from unittest.mock import patch

if not sys.flags.isolated or not __debug__:
    sys.exit("Use python3 -IB tests/private_x_check.py")
sys.path.insert(0, str(Path("tests").resolve()))
import private_x as px


def denied(command, env):
    result = sp.run(command, env=env, stdin=sp.DEVNULL, capture_output=True, timeout=5)
    assert result.returncode and not any(marker in result.stderr for marker in
                                        (b"TypeError", b"ImportError", b"ModuleNotFoundError", b"SyntaxError"))


def faults():
    # Run each failure injection in a subprocess so that even a successful
    # user namespace transition cannot change the outer test's identity.
    for fault in ("unshare", "mount", "net", "propagation", "tmpfs"):
        result = sp.run([sys.executable, "-IB", __file__, "fault", fault], timeout=5)
        assert not result.returncode
    print("PASS: missing namespaces, propagation or tmpfs refused before X", flush=True)


def fault_check(fault):
    unshare = os.unshare

    def incomplete(flags):
        if fault == "unshare":
            raise PermissionError
        if fault == "mount":
            flags &= ~os.CLONE_NEWNS
        if fault == "net":
            flags &= ~os.CLONE_NEWNET
        unshare(flags)

    with patch("os.unshare", incomplete), patch("subprocess.Popen") as start, \
            patch("ctypes.CDLL") as libc:
        libc.return_value.mount.side_effect = [0, -1] if fault == "tmpfs" else [-1]
        try:
            px.launch("virtual", "960x620", [])
        except (RuntimeError, PermissionError):
            assert not start.called
            assert libc.return_value.mount.call_count == {"tmpfs": 2, "propagation": 1}.get(fault, 0)
            return
    raise AssertionError("fault admitted")


def outer():
    handoff = sys.argv[1:2] == ["--handoff"]
    if handoff:
        assert len(sys.argv) == 3 and os.getpid() == 1
        assert os.stat("/proc/self/ns/pid").st_ino != int(sys.argv[2])
    before = px.namespaces()
    px.isolate()
    # Independently check the outer boundary before any sentinel path.
    assert all(a != b for a, b in zip(before, px.namespaces()))
    assert sp.check_output(["findmnt", "-n", "-o", "SOURCE,FSTYPE,PROPAGATION", "-T", "/tmp"],
                           text=True).split() == ["vox-private", "tmpfs", "private"]
    assert set(os.listdir("/tmp")) == {"runtime", "home", "scratch", ".X11-unix"}
    env = {"PATH": os.environ["PATH"]} if handoff else {
        k: os.environ[k] for k in ("PATH", "VOX_RELAY_ROOT", "VOX_WHISPER_MODEL")}
    env.update(HOME="/tmp/home", XDG_RUNTIME_DIR="/tmp/runtime", TMPDIR="/tmp/scratch",
               LANG="C.UTF-8", ATRIUM_DEMO_WORKER="fake")
    with socket.socket(socket.AF_UNIX) as fs, socket.socket(socket.AF_UNIX) as abstract:
        path = Path("/tmp/.X11-unix/X0")
        fs.bind(str(path))
        abstract.bind("\0" + str(path))
        for listener in (fs, abstract):
            listener.listen()
        lock = Path("/tmp/.X0-lock")
        lock.write_bytes(b"sentinel")
        original = (path.stat().st_ino, lock.stat().st_ino)

        def intact():
            assert original == (path.stat().st_ino, lock.stat().st_ino)
            assert lock.read_bytes() == b"sentinel"
            assert not select.select([fs, abstract], [], [], 0)[0]

        faults()
        if handoff:
            env.update(DISPLAY=":0", XAUTHORITY="/tmp/nonexistent", WAYLAND_DISPLAY="sentinel")
            denied(["bash", "tests/handoff-ui.sh"], env)
            denied(["python3", "-IB", "tests/handoff_display.py"], env)
            intact()
            for screen in ("960x620", "800x480"):
                result = sp.run(["python3", "-IB", "tests/private_x.py", "handoff", screen],
                                env=env, stdin=sp.DEVNULL, timeout=60)
                intact()
                assert result.returncode == 0
                print("PASS:", screen, "outer sockets and lock unchanged, no connections", flush=True)
            return
        denied(["bash", "tests/virtual-ui.sh", "--private-client", "tiny"], env)
        denied(["python3", "-IB", "tests/talk.py", "de"], env)
        denied(["python3", "-IB", "tests/relay-trial.py", env["VOX_RELAY_ROOT"]], env)
        denied(["python3", "-IB", "tests/private_x.py", "verify"], env)
        denied(["python3", "-IB", "-c",
                "import sys;sys.path[:0]=['tests','sim'];import talk_owner;talk_owner.run()"],
               dict(env, DISPLAY=":0", XAUTHORITY=str(Path(env["HOME"]) / "isolated")))
        intact()
        print("PASS: direct clients refused; disposable outer sentinels intact", flush=True)
        if sys.argv[1:] == ["--denials"]:
            return
        assert not sys.argv[1:]
        env.update(DISPLAY=":0", XAUTHORITY="/tmp/nonexistent", WAYLAND_DISPLAY="sentinel")
        for command in (["bash", "tests/virtual-ui.sh", "tiny"],
                        ["bash", "tests/relay-trial.sh", env["VOX_RELAY_ROOT"]],
                        ["bash", "tests/talk.sh", "mute"]):
            result = sp.run(command, env=env, stdin=sp.DEVNULL, timeout=90)
            intact()
            assert result.returncode == 0
            print("PASS:", command[1], "outer sockets and lock unchanged, no connections", flush=True)


if sys.argv[1:2] == ["fault"]:
    fault_check(sys.argv[2])
else:
    outer()
