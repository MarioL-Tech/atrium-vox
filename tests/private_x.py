"""Linux-only test boundary. No X server until both socket spaces are private."""
import ctypes
import fcntl
import os
from pathlib import Path
import select
import socket
import struct
import subprocess as sp
import sys


def require(ok):
    if not ok:
        raise RuntimeError("private display unavailable")


def namespaces():
    return tuple(os.stat("/proc/self/ns/" + kind).st_ino for kind in ("user", "mnt", "net"))


def mount_state():
    found = False
    for line in Path("/proc/self/mountinfo").read_text().splitlines():
        left, right = line.split(" - ", 1)
        fields = left.split()
        require(not any(s.startswith(("shared:", "master:", "propagate_from:")) for s in fields[6:]))
        if fields[4] == "/tmp":
            found = right.startswith("tmpfs vox-private ") and fields[3] == "/"
    require(found)


def isolate():
    require(sys.flags.isolated and os.geteuid() != 0 and os.getuid() == os.geteuid())
    before = namespaces()
    uid, gid = os.getuid(), os.getgid()
    os.unshare(os.CLONE_NEWUSER)
    Path("/proc/self/setgroups").write_text("deny")
    Path("/proc/self/uid_map").write_text(f"{uid} {uid} 1\n")
    Path("/proc/self/gid_map").write_text(f"{gid} {gid} 1\n")
    os.unshare(os.CLONE_NEWNS | os.CLONE_NEWNET)
    require(all(a != b for a, b in zip(before, namespaces())))
    # No mount helper, shared propagation, bind to an existing X directory
    # or inherited lock files. Isolate the whole /tmp before creating paths.
    libc = ctypes.CDLL(None)
    require(libc.mount(None, b"/", None, (1 << 14) | (1 << 18), None) == 0)  # REC | PRIVATE
    require(libc.mount(b"vox-private", b"/tmp", b"tmpfs", 2 | 4 | 8,
                       b"mode=1777,size=128m") == 0)  # NOSUID | NODEV | NOEXEC
    mount_state()
    require(not os.listdir("/tmp"))
    require(socket.if_nameindex() == [(1, "lo")])
    # Raise only this new namespace's loopback before dropping capabilities.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        fcntl.ioctl(sock, 0x8914, struct.pack("16sH22x", b"lo", 1))  # SIOCSIFFLAGS, IFF_UP
    require(libc.prctl(38, 1, 0, 0, 0) == 0)  # PR_SET_NO_NEW_PRIVS
    require(libc.capset(struct.pack("II", 0x20080522, 0), bytes(24)) == 0)
    for line in Path("/proc/self/status").read_text().splitlines():
        if line.startswith(("CapEff:", "CapPrm:", "CapInh:", "CapAmb:")):
            require(int(line.split()[1], 16) == 0)
    for name in ("home", "runtime", "scratch"):
        os.mkdir("/tmp/" + name, 0o700)
    os.mkdir("/tmp/.X11-unix", 0o700)
    return before


def verify(*, connected=False):
    """Direct client invocation, inherited displays and incomplete setup fail closed."""
    require(sys.flags.isolated and os.geteuid() != 0)
    require(not {"WAYLAND_DISPLAY", "WAYLAND_SOCKET"} & os.environ.keys())
    if not connected:
        require(not {"DISPLAY", "XAUTHORITY"} & os.environ.keys())
    mount_state()
    require(socket.if_nameindex() == [(1, "lo")])
    proof = Path("/tmp/runtime/vox-display").read_text().split()
    require(len(proof) == 7 and proof[:3] == list(map(str, namespaces())))
    require(all(a != b for a, b in zip(proof[:3], proof[3:6])))
    number = proof[6]
    require(number.isdecimal() and Path("/tmp/.X11-unix/X" + number).is_socket())
    if connected:
        require(os.environ.get("DISPLAY") == ":" + number and Path.home() == Path("/tmp/home") and
                os.environ.get("XAUTHORITY") == str(Path.home() / "isolated"))
    return ":" + number


def launch(name, screen, args):
    commands = {"talk": ["python3", "-IB", "tests/talk.py"],
                "handoff": ["python3", "-IB", "tests/handoff_display.py"],
                "trial": ["python3", "-IB", "tests/relay-trial.py"],
                "virtual": ["bash", "tests/virtual-ui.sh", "--private-client"]}
    require(name in commands and screen in {"1100x760", "960x620", "800x480", "560x364",
                                           "550x350", "549x350", "550x349"})
    env = dict(PATH=os.environ["PATH"], LANG="C.UTF-8", HOME="/tmp/home",
               TMPDIR="/tmp/scratch", XDG_RUNTIME_DIR="/tmp/runtime")
    if name == "talk":
        for key in ("VOX_RELAY_ROOT", "VOX_WHISPER_MODEL"):
            env[key] = os.environ[key]
    if name == "trial":
        env["ATRIUM_DEMO_WORKER"] = "fake"
    before = isolate()
    r, w = os.pipe()
    with os.fdopen(r, "rb") as reader, sp.Popen(
            ["Xvfb", "-screen", "0", screen + "x24", "-noreset", "-nolisten", "tcp",
             "-displayfd", str(w)], env=env, pass_fds=(w,), stdin=sp.DEVNULL,
            stdout=sp.DEVNULL, stderr=sp.DEVNULL) as server:
        os.close(w)
        try:
            require(select.select([reader], [], [], 5)[0])
            number = int(reader.readline(16))
            require(server.poll() is None and number >= 0)
            Path("/tmp/runtime/vox-display").write_text(" ".join(map(str, (*namespaces(), *before, number))))
            return sp.run(commands[name] + args, env=env, stdin=sp.DEVNULL).returncode
        finally:
            server.terminate()
            try:
                server.wait(3)
            except sp.TimeoutExpired:
                server.kill()


if __name__ == "__main__":
    try:
        if sys.argv[1:] == ["verify"]:
            print(verify())
        else:
            sys.exit(launch(sys.argv[1], sys.argv[2], sys.argv[3:]))
    except (AttributeError, IndexError, KeyError, OSError, RuntimeError, ValueError):
        sys.exit("Private X test refused: need Python 3.12+, private user/mount/network namespaces and tmpfs.")
