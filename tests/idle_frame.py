"""Reconstruct the static eyes candidate's logical raster from its fake bus."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
SIDE = 240
FRAME = "60bc2b5406b1ee2e9fef0ac49ad14269115564246a7625b0025874d4585c12c9"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def capture():
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work) / "eyes"
        args = [os.environ.get("CXX", "c++"), "-std=c++17", "-Os", "-Wall", "-Wextra",
                "-Werror", "-fno-exceptions", "-fno-rtti", "-pthread"]
        if os.environ.get("SANITIZE") == "1":
            args += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                     "-fno-omit-frame-pointer"]
        subprocess.run(args + ["tests/eyes_review.cpp", "firmware/esp32c3/main/eyes_owner.cpp",
                               "-o", exe], cwd=ROOT, check=True)
        stream = subprocess.check_output([exe, "--idle-stream"], cwd=work, text=True)
    return [bytes.fromhex(line) for line in stream.splitlines()]


def decode(commands):
    require(len(commands) == 141 and commands[0] == b"\xef", "reference startup")
    require(commands[18:20] == [b"\x36\x48", b"\x3a\x05"], "address mode or pixel format")
    require(commands[47:49] == [b"\x11", b"\x29"] and
            commands[-2:] == [b"\x28", b"\x10"], "display command order")
    require(sha256(b"".join(commands[:49])).hexdigest() ==
            "65037b90dee2acd4eb2cea20dadd727c7de8af4e3a1e7f048861fe873dec58ef",
            "initialization bytes")

    # Inclusive DCS ranges. Check the sequence AND use the actual addresses,
    # not command position, to place high-byte-first pixels in logical RAM.
    pixels = [None] * (SIDE * SIDE)
    for i in range(30):
        col, row, data = commands[49+3*i:52+3*i]
        require(len(col) == len(row) == 5, "address length")
        xcmd, left, right = struct.unpack(">BHH", col)
        ycmd, top, bottom = struct.unpack(">BHH", row)
        require((xcmd, left, right) == (0x2a, 0, SIDE-1), "column window")
        require((ycmd, top, bottom) == (0x2b, 8*i, 8*i+7), "row window or order")
        width = right-left+1
        require(len(data) == 1+2*width*(bottom-top+1) and data[0] == 0x2c, "pixel payload")
        for n, (color,) in enumerate(struct.iter_unpack(">H", data[1:])):
            y, x = divmod(n, width)
            at = (top+y)*SIDE + left+x
            require(pixels[at] is None, "overlap")
            pixels[at] = color
    require(None not in pixels, "incomplete frame")
    return pixels


def check(pixels):
    def points(color):
        return {(i % SIDE, i // SIDE) for i, value in enumerate(pixels) if value == color}

    # Solid open silhouettes, centered and symmetric. No renderer or font calls.
    eyes = points(0x275c)
    require(len(eyes) == 3658, "turquoise area")
    for center in (81, 159):
        half = {(x, y) for x, y in eyes if (x < 120) == (center < 120)}
        for y in range(77, 144):
            xs = sorted(x for x, row in half if row == y)
            require(xs and xs[0]+xs[-1] == 2*center and xs == list(range(xs[0], xs[-1]+1)),
                    "eye center or gap")
        require(len(half) == 1829 and (center-17, 110) in half, "open eye")

    # Check that the thin rim separates the center from the outside.
    rim = points(0x138e)
    require(len(rim) == 1480 and {(120, 2), (120, 238), (2, 120), (238, 120)} <= rim, "rim")
    pending = [(120, 120)]
    inside = set(pending)
    while pending:
        x, y = pending.pop()
        require(0 < x < SIDE-1 and 0 < y < SIDE-1, "open ring")
        for p in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
            if p not in rim and p not in inside:
                inside.add(p)
                pending.append(p)

    # Read the four glyphs top down, including each 2x2 cell and the gaps.
    idle = (".###. ###.. #.... #####",
            "..#.. #..#. #.... #....",
            "..#.. #...# #.... #....",
            "..#.. #...# #.... ####.",
            "..#.. #...# #.... #....",
            "..#.. #..#. #.... #....",
            ".###. ###.. ##### #####")
    label = points(0x963f)
    require(label == {(97+2*x+dx, 189+2*y+dy) for y, row in enumerate(idle)
                      for x, cell in enumerate(row) if cell == "#" for dy in (0, 1) for dx in (0, 1)},
            "upright IDLE")
    require((eyes | label) <= inside, "ring must enclose the eyes and label")
    require(sha256(struct.pack(">57600H", *pixels)).hexdigest() == FRAME, "full RGB565 raster")


def png(pixels):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data))

    rows = bytearray()
    for i, color in enumerate(pixels):
        if i % SIDE == 0:
            rows.append(0)  # PNG filter: none
        rows.extend(((color >> 11)*255//31, ((color >> 5) & 63)*255//63, (color & 31)*255//31))
    header = struct.pack(">IIBBBBB", SIDE, SIDE, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--png", type=Path, help="new local PNG outside the source tree")
    args = parser.parse_args()
    pixels = decode(capture())
    check(pixels)
    print("PASS: 30 ordered windows, 57600 RGB565 pixels; two open turquoise eyes, ring and upright IDLE")
    print("Logical addresses only, not a panel observation. SHA-256:", FRAME)
    if args.png:
        require(ROOT not in args.png.resolve().parents, "keep the reference outside the source tree")
        with os.fdopen(os.open(args.png, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "wb") as out:
            out.write(png(pixels))
