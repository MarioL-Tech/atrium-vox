"""Compile the selected management code against inert doubles. No SDK or key."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "firmware/esp32c3/main"
app = (src / "onboard.cpp").read_text()
ota = (src / "ota.hpp").read_text()
update = (src / "update.hpp").read_text()


def section(text, start, end):
    # Fail on ambiguous anchors instead of silently testing a different branch.
    if text.count(start) != 1 or text.count(end) != 1 or text.index(start) >= text.index(end):
        raise ValueError(f"Review fixture boundary: {start}")
    return text[text.index(start):text.index(end)]


# Use real code, not a second firmware path or test-mode defines in the app.
# Extract the synchronous handlers and station loop, not USB or radio.
boot = app[app.index('extern "C" void app_main() {'):]
pieces = {
    "shared.inc": (
        section(update, "namespace vox::update {", "inline bool verify(") +
        section(update, "inline bool compatible(", "enum class Result") +
        update[update.index("struct Health {"):] +
        section(ota, "#ifdef VOX_RECOVERY_REVIEW\n#if !VOX_LAN", '#include "esp_ota_ops.h"') +
        section(ota, "#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE", "    bool write(") +
        "};\n" + section(ota, "inline std::atomic<bool> trial", "inline Result upload(") + "}\n"),
    "get.inc": section(app, "esp_err_t reply(", "esp_err_t receive("),
    "post.inc": section(app, "esp_err_t receive(", "bool portal(Pairing& pairing)"),
    "start.inc": section(boot, "#ifdef VOX_OTA\n    vox::update::boot();", "    esp_log_level_set(") +
                 section(boot, "#ifdef VOX_DISPLAY_FIRST", "    events=xEventGroupCreate();"),
    "station.inc": section(boot, "#ifdef VOX_LAN\n        const bool connected=", "        char c=0;"),
}
with tempfile.TemporaryDirectory() as work:
    for name, body in pieces.items():
        (Path(work) / name).write_text(body)
    exe = Path(work) / "management"
    args = [os.environ.get("CXX", "c++"), "-std=c++17", "-Os", "-Wall", "-Wextra", "-Werror",
            "-DVOX_RECOVERY_REVIEW=1", "-DVOX_LAN=1", "-DVOX_OTA=1",
            "-DCONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1", "-I", work,
            str(root / "tests/recovery.cpp"), "-o", str(exe)]
    if os.environ.get("SANITIZE") == "1":
        args += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
    subprocess.run(args, check=True)
    # Each settings comparison starts from a fresh process, never a retry.
    for state in ("pending", "unreadable", "valid"):
        for mode in ("baseline", "candidate"):
            subprocess.run([exe, state, mode], cwd=work, check=True)
    # Prefixes only, never applications. Deliberately swap the filenames.
    for project, renamed in [(b"vox_ota", "vox_recovery_review"), (b"vox_recovery_review", "vox_ota")]:
        prefix = bytearray(112)
        prefix[0], prefix[12], prefix[23] = 0xe9, 5, 1
        prefix[32:36] = bytes.fromhex("3254cdab")
        prefix[48] = ord("1")
        prefix[80:112] = project.ljust(32, b"\0")
        source = Path(work) / (project.decode() + ".prefix")
        source.write_bytes(prefix)
        source.rename(Path(work) / (renamed + ".bin"))
    subprocess.run([exe], cwd=work, check=True)
