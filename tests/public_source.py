"""Read only reviewed public text. No raw matches or filenames in diagnostics."""
from collections import Counter
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile

RULES = {
    "local-path": rb"(?i)/(?:home|Users|root|run/user|nix/store)/[^\s/]|[a-z]:\\Users\\",
    "device-id": rb"(?i)\b(?:[a-f0-9]{2}:){5}[a-f0-9]{2}\b",
    "private-key": rb"-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----",
    "session": rb"(?i)__Host-vox=[0-9a-f]{32}\b|VOX:PAIR:[0-9a-f]{22}:",
    "coordination": rb"\bw[0-9]+:p[0-9a-zA-Z]+\b",
    "binary": rb"\x00",
}


def findings(data):
    return {key for key, pattern in RULES.items() if re.search(pattern, data)}


def read(path):
    if path.is_absolute() or ".." in path.parts or any(p.is_symlink() for p in (path, *path.parents)):
        raise ValueError
    info = path.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_size > 1024 * 1024:
        raise ValueError
    data = path.read_bytes()
    data.decode("utf-8")
    return data


def git(*args, data=b""):
    return subprocess.run(["git", *args], input=data, capture_output=True, check=True).stdout


def regression():
    probes = [b"/" + b"home/" + b"example/file", b":".join([b"00"] * 6),
              b"-----BEGIN " + b"PRIVATE KEY-----", b"__Host-vox=" + b"0"*32,
              b"w0:" + b"p0", bytes(1)]
    if set().union(*(findings(sample) for sample in probes)) != set(RULES):
        raise ValueError
    if findings(b"Use a fictional profile and a reserved example."):
        raise ValueError
    if Path("build").is_symlink():
        raise ValueError
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as directory:
        root = Path(directory)
        (root / "nix").mkdir()
        (root / "tests").mkdir()
        for name in ("tests/public.sources", "flake.nix", "flake.lock", "build.sh"):
            (root / name).write_bytes(read(Path(name)))
        (root / "tests/unlisted.cpp").write_text("synthetic")
        (root / "tests/check.cpp").symlink_to("unlisted.cpp")
        os.link(root / "tests/unlisted.cpp", root / "tests/hf1.cpp")
        script = Path("nix/export.sh")
        (root / script).write_bytes(read(script))
        for name, ok in [("tests/unlisted.cpp", False), ("tests/check.cpp", False),
                         ("tests/hf1.cpp", False), ("tests/profile.json", False), ("build.sh", True)]:
            (root / "nix/sources").write_text(name + "\n")
            result = subprocess.run(["bash", script], cwd=root, capture_output=True)
            if (result.returncode == 0) != ok:
                raise ValueError
        # A failing external tool may echo its input path. Never invoke
        # a real signer, OS credential manager or browser for this check.
        stub = root / "openssl"
        stub.write_text('#!/bin/sh\necho "$@" >&2\nexit 1\n')
        stub.chmod(0o700)
        marker = "synthetic-path-marker"
        tool = Path("firmware/esp32c3/release.py")
        (root / tool.name).write_bytes(read(tool))
        result = subprocess.run([sys.executable, "-B", tool.name, "configure", marker, "1", "."],
                                env={"PATH": str(root.absolute())}, cwd=root, capture_output=True)
        if not result.returncode or marker.encode() in result.stderr + result.stdout:
            raise ValueError


def main():
    allowed = set(read(Path("tests/public.sources")).splitlines())
    problems = Counter()
    # Inventory metadata only. Never open extra tracked entries or walk the checkout.
    inventory = git("ls-files", "-z")
    attrs = git("check-attr", "-z", "--stdin", "export-ignore", data=inventory).split(b"\0")
    excluded = 0
    for name, flag in zip(attrs[::3], attrs[2::3]):
        if flag == b"set":
            excluded += 1
            if name in allowed:
                problems["unexpected-exclusion"] += 1
        elif name not in allowed:
            problems["unreviewed"] += 1
    for name in allowed:
        problems.update(findings(read(Path(os.fsdecode(name)))))
    host = set(read(Path("nix/sources")).splitlines())
    if not host <= allowed:
        problems["host-input"] += 1
    print("Reviewed text:", len(allowed), "archive exclusions:", excluded, "host inputs:", len(host))
    if problems:
        print("Review required:", dict(problems))
        return 1
    regression()
    print("PASS: text indicators, export refusal and recovery; history and artifacts not checked")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError):
        sys.exit("Public source check failed: inventory, file type, encoding or regression")
