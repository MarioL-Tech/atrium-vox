"""Opt-in Linux signer using user-scoped systemd credentials. Never prints private keys."""
import argparse
import os
from pathlib import Path
import resource
import subprocess
import tempfile

import release

root = Path(__file__).resolve().parents[2]
private = root / "private"
store = private / "ota"
backup = private / "recovery"
public = store / "verify.pem"
primary = store / "signer.cred"
copy = backup / "signer.cred"
creds = ["systemd-creds", "--user", "--no-ask-password", "--name=atrium-vox-ota"]


def directory(path, create=False):
    if create:
        path.mkdir(mode=0o700, exist_ok=True)
    if (path.is_symlink() or not path.is_dir() or path.stat().st_uid != os.getuid()
            or path.stat().st_mode & 0o077):
        raise SystemExit("Require owner-only, non-symlink private directories")


def pipe(source, destination):
    # Only the encrypted credential, public key or signature returns to Python.
    with subprocess.Popen(source, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as p:
        result = subprocess.run(destination, stdin=p.stdout, stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL, check=True)
        if p.wait() or not result.stdout:
            raise SystemExit("Credential operation failed")
        return result.stdout


def decrypt(path):
    if (path.is_symlink() or not path.is_file() or path.stat().st_uid != os.getuid()
            or path.stat().st_mode & 0o077):
        raise SystemExit("Unsafe or missing credential file")
    return [*creds, "decrypt", path, "-"]


def write_once(path, data):
    with path.open("xb") as out:
        out.write(data)
        out.flush()
        os.fsync(out.fileno())


def initialize():
    if any(p.exists() or p.is_symlink() for p in (primary, copy, public)):
        raise SystemExit("Signer already exists; refusing to replace it")
    sealed = pipe(["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256"],
                  [*creds, "encrypt", "-", "-"])
    write_once(primary, sealed)
    write_once(copy, sealed)
    write_once(public, pipe(decrypt(primary), ["openssl", "pkey", "-pubout"]))


def check():
    if public.is_symlink():
        raise SystemExit("Unexpected public key symlink")
    key = release.public_key(public)
    present = [path for path in (primary, copy) if path.exists() or path.is_symlink()]
    if not present:
        raise SystemExit("Neither credential exists; refusing automatic key rotation")
    for path in present:
        if pipe(decrypt(path), ["openssl", "pkey", "-pubout", "-outform", "DER"]) != key:
            raise SystemExit("Signer mismatch")
    if len(present) == 1:
        missing = primary if present[0] == copy else copy
        write_once(missing, present[0].read_bytes())
        print("Restored missing encrypted copy from verified credential.")
    return key


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("init")
    sub.add_parser("check")
    sub.add_parser("sign").add_argument("version", type=release.release_number)
    args = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    os.umask(0o077)
    for path in (private, store, backup):
        directory(path, args.action == "init")
    if args.action == "init":
        initialize()
    key = check()
    if args.action != "sign":
        print("Primary and recovery credentials match the public key.")
        return
    folder = root / "build" / f"esp32c3-ota-{args.version}"
    image = (folder / "vox_ota.bin").read_bytes()
    signed = release.manifest(image, key)
    if int.from_bytes(signed[12:16], "little") != args.version:
        raise SystemExit("Build directory and release disagree")
    # Reserve the release number before signing. Never reuse it for different bytes.
    record = store / f"release-{args.version}.manifest"
    if not record.exists():
        write_once(record, signed)
    if record.read_bytes() != signed:
        raise SystemExit("Version already reserved for another image")
    output = folder / f"release-{args.version}.vox"
    if output.exists():
        raise SystemExit("Package already exists")
    with tempfile.TemporaryDirectory(dir=store) as tmp:
        message = Path(tmp) / "manifest"
        message.write_bytes(signed)
        signature = pipe(decrypt(primary), ["openssl", "dgst", "-sha256", "-sign", "/dev/stdin", message])
    release.package(public, output, image, signed, signature)
    print("Signed and verified:", output.relative_to(root))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit("Local signing operation failed (" + type(error).__name__ +
                         "). Check permissions, inputs and required tools.") from None
