"""Linux-only L1 supervisor. Never use a host runtime or audio device."""
import os
from pathlib import Path
import select
import shutil
import subprocess as sp
import sys

if not __debug__ or not sys.flags.isolated or not os.geteuid():
    sys.exit("Run unprivileged with python3 -IB tests/voice_claim.py")
if len(sys.argv) == 1:
    # Private PID view for /proc/self/fd. isolate() below separately
    # verifies private mount propagation, tmpfs, network and capability drop.
    sys.exit(sp.run([shutil.which("unshare"), "--user", "--map-current-user", "--pid", "--fork",
                     "--mount-proc", "--kill-child", "--", sys.executable, "-IB",
                     __file__, str(os.stat("/proc/self/ns/pid").st_ino)],
                    env={}, stdin=sp.DEVNULL, timeout=30).returncode)
assert os.getpid() == 1 and os.stat("/proc/self/ns/pid").st_ino != int(sys.argv[1])
sys.path.insert(0, str(Path("tests").resolve()))
from private_x import isolate

isolate()
root = Path("/tmp/atrium-runtime")
lock = root / "atrium-voice.lock"
root.mkdir(0o700)
lock.touch(0o600)
# Keep both originals pinned even when testing replacement. Never pass an
# open lock description to contenders: each must acquire its own.
directory = os.open(root, os.O_DIRECTORY | os.O_PATH)
entry = os.open(lock, os.O_PATH)
pins = ":".join(f"{s.st_dev}:{s.st_ino}" for s in map(os.fstat, (directory, entry)))
env = dict(XDG_RUNTIME_DIR=str(root), ATRIUM_TEST_PINS=pins)
exe = "build/voice-claim"


def check(expected=b"denied", config=env, *args):
    result = sp.run([exe, *args], env=config, stdin=sp.DEVNULL, capture_output=True, timeout=3)
    assert result.returncode == 0 and result.stdout == expected + b"\n" and not result.stderr


def owner(*cmd):
    child = sp.Popen(cmd or [exe], env=env, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
    assert select.select([child.stdout], [], [], 3)[0] and child.stdout.readline() == b"held\n"
    return child


check(config={})
for bad in ("", "1:2:3", pins + ":0", "0:0:0:0"):
    check(config=dict(env, ATRIUM_TEST_PINS=bad))
check(config=dict(env, XDG_RUNTIME_DIR=str(root) + "/."))
lock.chmod(0o640)
check()
lock.chmod(0o600)
root.chmod(0o750)
check()
root.chmod(0o700)
lock.write_bytes(b"x")
check()
assert lock.read_bytes() == b"x"
lock.write_bytes(b"")
alias = root / "alias"
os.link(lock, alias)
check()
alias.unlink()
lock.rename(alias)
check()
assert not lock.exists()
lock.symlink_to(alias)
check()
lock.unlink()
os.mkfifo(lock, 0o600)
check()
lock.unlink()
alias.rename(lock)
print("PASS: missing, malformed, unsafe, nonempty, linked and FIFO inputs denied")

check(b"selection", env, "selection")
print("PASS: duplicate outputs, failed cycle, no auto-restore and fresh public speech approval")
check(b"timing", env, "timing")
print("PASS: timely and 7 s submissions, decode tie, delayed pickup, Stop and earlier bounds")
check(b"withheld", env, "withheld")
print("PASS: local DE/EN misses retain prior text without sending, distinct from Relay ignore")
check(b"delivery", env, "delivery")
print("PASS: DE/EN Stop before submit and while waiting, channel loss and unconfirmed write")
print("PASS: DE/EN safety closures distinguish no write, unread and consumed replies without polling")

with owner() as child:
    check()
    assert child.communicate(timeout=3) == (b"", b"") and child.returncode == 0
check(b"held")
for job in ("decode", "synthesis"):
    check(b"closed", env, job)
    check(b"held")
print("PASS: contention, fresh Begin, delayed worker cleanup on Stop and teardown")

# The desktop, not its launcher, reaches the capture boundary. Inherit
# only supervisor pipes; the desktop itself opens the claim after exec.
with owner(sys.executable, "-IB", "-c",
           "import subprocess as s,sys; sys.exit(s.call([sys.argv[1]]))", exe) as launcher:
    launcher.kill()
    launcher.wait(timeout=2)
    check()  # the surviving desktop still excludes a new listener
    launcher.stdin.close()
    assert select.select([launcher.stdout], [], [], 3)[0] and not launcher.stdout.read(1)
    assert os.waitpid(-1, 0)[1] == 0  # disposable PID 1 reaps the orphan
check(b"held")
print("PASS: launcher loss does not release the surviving effect owner")

for path in (lock, root):
    with owner() as child:
        original = path.with_name("original")
        path.rename(original)
        if path == lock:
            lock.touch(0o600)
        else:
            root.mkdir(0o700)
            original_lock = original / lock.name
            original_lock.rename(lock)  # same file, different parent
        # The owner must close by itself, without EOF from the supervisor.
        assert child.wait(timeout=3) == 0 and not child.stdout.read() and not child.stderr.read()
        check()
        if path == lock:
            lock.unlink()
        else:
            lock.rename(original_lock)
            root.rmdir()
        original.rename(path)
    check(b"held")
print("PASS: active file or directory replacement stops capture; split identities refused")
