"""Check source partitions and, when available, IDF output files. No device I/O."""
import csv
import hashlib
import json
from pathlib import Path
import struct
import sys

root = Path(__file__).resolve().parent
flash = 4 * 1024 * 1024
slots = {}
end = 0x9000
with (root / "partitions.csv").open() as source:
    for row in csv.reader(line for line in source if not line.startswith("#")):
        name, kind, subtype, offset, length = map(str.strip, row)
        start, size = int(offset, 0), int(length, 0)
        if start < end or start % 4096 or size <= 0 or size % 4096 or start + size > flash:
            sys.exit(f"Invalid partition: {name}")
        end = start + size
        if kind == "app" and start % 65536:
            sys.exit(f"Misaligned app: {name}")
        slots[name] = (kind, subtype, start, size)

if (slots.get("nvs") != ("data", "nvs", 0x9000, 0x4000)
        or slots.get("otadata") != ("data", "ota", 0xd000, 0x2000)
        or slots.get("ota_0") != ("app", "ota_0", 0x10000, 0x1f0000)
        or slots.get("ota_1") != ("app", "ota_1", 0x200000, 0x1f0000)):
    sys.exit("Unexpected A/B layout")
print(f"Partition plan: two {slots['ota_0'][3]} byte slots, {flash-end} bytes at end")

if len(sys.argv) > 1:
    out = Path(sys.argv[1])
    mode = sys.argv[2] if len(sys.argv)>2 else "build"
    recovery = mode == "recovery-review"
    app = {"setup": "vox_setup.bin", "lan": "vox_lan.bin", "ota": "vox_ota.bin",
           "recovery-review": "vox_recovery_review.bin", "build": "vox_probe.bin"}[mode]
    expected = {
        "0x0": "bootloader/bootloader.bin",
        "0x8000": "partition_table/partition-table.bin",
        "0xd000": "ota_data_initial.bin",
        "0x10000": app,
    }
    manifest = json.loads((out / "flasher_args.json").read_text())
    if manifest["flash_files"] != expected or manifest["extra_esptool_args"]["chip"] != "esp32c3":
        sys.exit("Unexpected target or image offsets")
    if (out / "ota_data_initial.bin").stat().st_size != slots["otadata"][3]:
        sys.exit("OTA metadata size mismatch")
    table = (out / "partition_table/partition-table.bin").read_bytes()
    for i, (name, (_, _, start, size)) in enumerate(slots.items()):
        magic, kind, sub, address, length, label = struct.unpack_from("<HBBII16s", table, 32*i)
        if (magic, label.rstrip(b"\0").decode(), address, length) != (0x50AA, name, start, size):
            sys.exit(f"Generated table mismatch: {name}")
        if name.startswith("ota_") and (kind, sub) != (0, 0x10 + int(name[-1])):
            sys.exit("Invalid OTA slot type")
    for path, limit in [("bootloader/bootloader.bin", 0x8000), (app, slots["ota_0"][3])]:
        image = (out / path).read_bytes()
        if len(image)<24 or image[0]!=0xe9 or int.from_bytes(image[12:14], "little")!=5 or len(image)>limit:
            sys.exit(f"Not a fitting ESP32-C3 image: {path}")
        if image[23]!=1 or hashlib.sha256(image[:-32]).digest()!=image[-32:]:
            sys.exit(f"Missing or incorrect image digest: {path}")
        if path == app and mode in ("ota", "recovery-review"):
            import os
            import shlex
            if "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y" not in (out/"sdkconfig").read_text().splitlines():
                sys.exit("Missing rollback configuration")
            if recovery or "VOX_DISPLAY_FIRST" in os.environ:
                variant = os.environ["VOX_DISPLAY_FIRST"]
                review = os.environ.get("VOX_EYES_REVIEW", "0")
                commands = json.loads((out/"compile_commands.json").read_text())
                apps = [shlex.split(c["command"]) for c in commands
                        if Path(c["file"]).name == "onboard.cpp"]
                if (review not in ("0", "1") or variant not in ("0", "1") or len(apps) != 1 or
                        os.environ.get("VOX_RECOVERY_REVIEW", "0") != str(int(recovery)) or
                        [a for a in apps[0] if a.startswith("-DVOX_RECOVERY_REVIEW")] !=
                        (["-DVOX_RECOVERY_REVIEW=1"] if recovery else []) or
                        (review == "1" and (variant != "0" or out.name != "esp32c3-eyes-review")) or
                        [a for a in apps[0] if a.startswith("-DVOX_EYES_REVIEW")] !=
                        (["-DVOX_EYES_REVIEW=1"] if review == "1" else []) or
                        not {"-DVOX_OTA=1", "-DVOX_LAN=1"}.issubset(apps[0]) or
                        [a for a in apps[0] if a.startswith("-DVOX_DISPLAY_FIRST")] !=
                        (["-DVOX_DISPLAY_FIRST=1"] if variant == "1" else [])):
                    sys.exit("Wrong OTA display configuration")
            if recovery:
                if (out.name != "esp32c3-recovery-review" or
                        (out/"display.variant").read_text() != "recovery-review\n" or
                        variant != "0" or review != "0" or os.environ["VOX_RELEASE"] != "1" or
                        any(Path(c["file"]).name == "eyes_owner.cpp" for c in commands) or
                        (out/"release_key.hpp").exists() or
                        image[32:36] != bytes.fromhex("3254cdab") or
                        image[48:80] != b"1".ljust(32, b"\0") or
                        image[80:112] != b"vox_recovery_review".ljust(32, b"\0")):
                    sys.exit("Unexpected recovery review build")
            else:
                from release import manifest as ota_manifest, public_key
                signed = ota_manifest(image, public_key(os.environ["VOX_PUBLIC_KEY"]))
                if int.from_bytes(signed[12:16], "little") != int(os.environ["VOX_RELEASE"]):
                    sys.exit("Unexpected release number")
        if path == app and mode != "build":
            if recovery:
                from recovery_assets import verify
                verify(root / "main", out, image)
            for asset in (("setup.html",) if recovery else ("setup.html", "studio.html", "studio.js")):
                content = (root / "main" / asset).read_bytes()
                if not content or content + b"\0" not in image:
                    sys.exit(f"Missing or stale embedded asset: {asset}")
        print(f"{path}: {len(image)} bytes; {limit-len(image)} bytes remaining")
