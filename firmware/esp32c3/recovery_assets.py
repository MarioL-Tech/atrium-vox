"""Static Studio pair for the isolated recovery review only."""
from hashlib import sha256
from pathlib import Path
import sys

# Updating either input requires a new review. Never silently embed local edits.
REVIEWED = "a67a98f5b11f7655a58af4239c4b65175187c717579aed26b1c5e1b11c93fb1c"
HEADER = "vox_recovery_assets.hpp"


def pair(template, script):
    digest = sha256(b"vox-recovery-studio-v1\0")
    for data in (template, script):
        digest.update(len(data).to_bytes(8, "big"))
        digest.update(data)
    return digest.hexdigest()


def assets(src):
    src = src / "recovery_studio"
    template = (src / "studio.html").read_bytes()
    script = (src / "studio.js").read_bytes()
    name = pair(template, script)
    if name != REVIEWED:
        raise ValueError("Recovery Studio inputs differ from the reviewed pair")
    path = f"/studio-{name}.js".encode("ascii")
    marker = b'<script src="/studio.js"></script>'
    if template.count(marker) != 1 or template.count(b"/studio.js") != 1:
        raise ValueError("Expected one Studio script reference")
    return path, template.replace(b"/studio.js", path), script


def header(path, shell, script):
    # No runtime assembly, source-encoding conversion or C++ raw-string delimiters.
    def literal(data):
        return b"\n".join(b'"' + b"".join(b"\\x%02x" % c for c in data[i:i+32]) + b'"'
                          for i in range(0, len(data), 32))

    return (b'#pragma once\n#define VOX_STUDIO_SCRIPT_PATH "' + path +
            b'"\nnamespace vox::setup {\ninline constexpr char studio[] =\n' +
            literal(shell) + b';\ninline constexpr char script[] =\n' + literal(script) + b';\n}\n')


def generate(src, out):
    expected = header(*assets(src))
    target = out / HEADER
    if not target.exists():
        with target.open("xb") as file:
            file.write(expected)
    elif target.read_bytes() != expected:
        raise ValueError("Stale recovery Studio header; use a fresh review directory")


def verify(src, out, image):
    expected = assets(src)
    if (out / HEADER).read_bytes() != header(*expected):
        raise ValueError("Wrong generated recovery Studio header")
    if any(item + b"\0" not in image for item in expected) or b"/studio.js" in image:
        raise ValueError("Missing or stale recovery Studio assets")


if __name__ == "__main__":
    generate(Path(__file__).resolve().parent / "main", Path(sys.argv[1]))
