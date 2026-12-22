"""Offline release tools. Only the public key goes into the firmware build."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def openssl(*args, data=b""):
    return subprocess.run(["openssl", *args], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, check=True).stdout


def public_key(path):
    openssl("pkey", "-pubin", "-in", path, "-pubcheck", "-noout")
    key = openssl("pkey", "-pubin", "-in", path, "-outform", "DER")
    if len(key) != 91 or not key.startswith(bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004")):
        raise ValueError("Expected an uncompressed P-256 public key")
    return key


def release_number(value):
    if not re.fullmatch(r"[1-9][0-9]{0,8}", value):
        raise ValueError("Use a decimal release number from 1 to 999999999")
    return int(value)


def manifest(image, key):
    if not 144 <= len(image) <= 0x1f0000 or image[0] != 0xe9 or image[12:14] != b"\x05\x00":
        raise ValueError("Not a fitting ESP32-C3 application")
    if image[23] != 1 or hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("Invalid image digest")
    if image[32:36] != bytes.fromhex("3254cdab") or image[80:112] != b"vox_ota".ljust(32,b"\0"):
        raise ValueError("Expected an OTA-enabled Vox application")
    version = release_number(image[48:80].rstrip(b"\0").decode("ascii"))
    if key not in image:
        raise ValueError("Image does not contain this update public key")
    return struct.pack("<8sII32s", b"VOXOTA01", len(image), version, hashlib.sha256(image).digest())


def package(public, output, image, signed, signature):
    if output.suffix != ".vox" or output.exists():
        raise ValueError("Choose a new .vox file")
    if not 8 <= len(signature) <= 72:
        raise ValueError("Expected a P-256 signature")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        sig = Path(tmp) / "signature"
        sig.write_bytes(signature)
        openssl("dgst", "-sha256", "-verify", public, "-signature", sig, data=signed)
    with output.open("xb") as out:
        out.write((signed + bytes([len(signature)]) + signature).ljust(128,b"\0"))
        out.write(image)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    configure = sub.add_parser("configure")
    configure.add_argument("public")
    configure.add_argument("version", type=release_number)
    configure.add_argument("directory", type=Path)
    sign = sub.add_parser("sign")
    sign.add_argument("public")
    sign.add_argument("private")
    sign.add_argument("image", type=Path)
    sign.add_argument("output", type=Path)
    args = parser.parse_args()
    key = public_key(args.public)
    if args.command == "configure":
        content = ("#pragma once\ninline constexpr unsigned char releaseKey[]={" +
                   ",".join(map(str,key)) + "};\n" +
                   f"inline constexpr unsigned releaseNumber={args.version};\n")
        args.directory.mkdir(exist_ok=True, parents=True)
        header = args.directory / "release_key.hpp"
        if header.exists() and header.read_text()!=content:
            raise ValueError("Choose a fresh build directory for a different key or release")
        header.write_text(content)
        return
    image = args.image.read_bytes()
    signed = manifest(image, key)
    signature = openssl("dgst", "-sha256", "-sign", args.private, data=signed)
    package(args.public, args.output, image, signed, signature)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit("Release operation failed (" + type(error).__name__ +
                         "). Check inputs and tool availability.") from None
