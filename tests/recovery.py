"""Compile the selected management code against inert doubles. No SDK or key."""
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "firmware/esp32c3/main"
app = (src / "onboard.cpp").read_text()
ota = (src / "ota.hpp").read_text()
update = (src / "update.hpp").read_text()
lan = (src / "lan_server.hpp").read_text()
sys.path.insert(0, str(src.parent))
import recovery_assets as assets


def check_assets(work):
    # Only reviewed inputs; no application image. Check the same verifier
    # against a collection of NUL-terminated text strings and stale variants.
    assets.generate(src, work)
    path, shell, script = assets.assets(src)
    frozen = src / "recovery_studio"
    template = (frozen / "studio.html").read_bytes()
    assert shell.replace(path, b"/studio.js") == template
    assert sha256(shell).hexdigest() == "657a2a5c6225f4c24c06a1426ccb68329ba7fbc06ab5c9d581fcee2121a12890"
    assert path == b"/studio-" + assets.REVIEWED.encode() + b".js"
    assert script == (frozen / "studio.js").read_bytes()
    (work / "review.html").write_bytes(shell)
    inputs = work / "recovery_studio"
    inputs.mkdir()
    for name in ("studio.html", "studio.js"):
        (work / name).write_bytes((src / name).read_bytes())
        (inputs / name).write_bytes((frozen / name).read_bytes())

    def rejected(call, *args, error=ValueError):
        try:
            call(*args)
        except error:
            return
        raise AssertionError("Accepted stale Studio assets")

    strings = b"\0".join([path, shell, script, b""])
    for name, data in [("studio.html", template), ("studio.js", script)]:
        # A missing or changed frozen file must not fall back to ordinary Studio.
        source = inputs / name
        source.unlink()
        rejected(assets.assets, work, error=FileNotFoundError)
        source.write_bytes(data + b"\n")
        rejected(assets.assets, work)
        rejected(assets.generate, work, work)
        rejected(assets.verify, work, work, strings)
        source.write_bytes(data)

    assets.verify(src, work, strings)
    for stale in (strings.replace(path, b"/old.js", 1), strings.replace(shell, template),
                  strings.replace(script, script + b"\n"), strings + b"/studio.js\0", strings + template):
        rejected(assets.verify, src, work, stale)
    header = work / assets.HEADER
    good = header.read_bytes()
    assert sha256(good).hexdigest() == "18f9cc578fa63e366084ad834c0dd12c094a5ace3073efe3ed89f44bcb99e6e9"
    header.write_bytes(good + b"\n")
    rejected(assets.generate, src, work)
    rejected(assets.verify, src, work, strings)
    header.write_bytes(good)
    assets.generate(src, work)
    print("PASS: reviewed Studio pair, stale inputs, generated header and embedded strings", flush=True)
    return path.decode("ascii")


def check_routes(exe, work, path):
    # Each invocation reloads the ordinary bytes. A must still serve the
    # pinned pair compiled into the fixture, matching a fresh generation.
    subprocess.run([exe, "--assets", path], cwd=work, check=True)
    for name in ("studio.html", "studio.js"):
        ordinary = work / name
        original = ordinary.read_bytes()
        ordinary.write_bytes(original + b"\n")
        with tempfile.TemporaryDirectory(dir=work) as fresh:
            assets.generate(work, Path(fresh))
            assert (Path(fresh) / assets.HEADER).read_bytes() == (work / assets.HEADER).read_bytes()
        print(f"Changed only ordinary {name}", flush=True)
        subprocess.run([exe, "--assets", path], cwd=work, check=True)
        ordinary.write_bytes(original)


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
        # Ordinary host controls need only a fictional GET version. Never
        # include a release header or supply a verifier to either harness.
        section(ota, "#ifdef VOX_RECOVERY_REVIEW\n#if !VOX_LAN", '#include "release_key.hpp"') +
        "inline constexpr unsigned releaseNumber=1;\n#endif\n" +
        section(ota, "#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE", "    bool write(") +
        "};\n" + section(ota, "inline std::atomic<bool> trial", "inline Result upload(") + "}\n"),
    "get.inc": section(app, "esp_err_t reply(", "esp_err_t receive("),
    "portal-routes.inc": section(app, "    httpd_uri_t root{},join{},js{},settings{};",
                                  '    if (ready) {\n        status("VOX:READY'),
    "lan-routes.inc": section(lan, "        auto add=[&](const char* path,bool write)",
                               "            if (mdns_init()"),
    "post.inc": section(app, "esp_err_t receive(", "bool portal(Pairing& pairing)"),
    "start.inc": section(boot, "#ifdef VOX_OTA\n    vox::update::boot();", "    esp_log_level_set(") +
                 section(boot, "#ifdef VOX_DISPLAY_FIRST", "    events=xEventGroupCreate();"),
    "station.inc": section(boot, "#ifdef VOX_LAN\n        const bool connected=", "        char c=0;"),
}
assets_only = sys.argv[1:] == ["--assets-only"]
if sys.argv[1:] and not assets_only:
    sys.exit("Usage: recovery.py [--assets-only]")
with tempfile.TemporaryDirectory() as work:
    asset_path = check_assets(Path(work))
    for name, body in pieces.items():
        (Path(work) / name).write_text(body)
    exe = Path(work) / "management"
    args = [os.environ.get("CXX", "c++"), "-std=c++17", "-Os", "-Wall", "-Wextra", "-Werror",
            "-DVOX_LAN=1", "-DVOX_OTA=1",
            "-DCONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1", "-I", work,
            str(root / "tests/recovery.cpp"), "-o", str(exe)]
    if os.environ.get("SANITIZE") == "1":
        args += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
    # Preserve the ordinary handler as the control. Each POST is a fresh
    # process. No temporary portal is assumed during a known transition.
    for flags in ([], ["-DVOX_RECOVERY_REVIEW=1"]):
        subprocess.run(args + flags, check=True)
        check_routes(exe, Path(work), asset_path)
        if assets_only:
            continue
        for route, states in [("LAN", ("pending", "staged", "unreadable", "valid")),
                              ("Studio", ("unreadable", "valid")), ("Setup", ("unreadable",))]:
            for state in states:
                subprocess.run([exe, route, state], cwd=work, check=True)
    if assets_only:
        sys.exit(0)
    # The remaining checks are specific to the review executable.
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
