"""Disposable host keys and synthetic ESP image; never reads a device."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

tool = "firmware/esp32c3/release.py"
with tempfile.TemporaryDirectory(dir="build") as directory:
    root = Path(directory)
    for name in ("test","other"):
        subprocess.run(["openssl","genpkey","-algorithm","EC","-pkeyopt","ec_paramgen_curve:P-256",
                        "-out",root/name],check=True)
        for fmt in ("PEM","DER"):
            subprocess.run(["openssl","pkey","-in",root/name,"-pubout","-outform",fmt,
                            "-out",root/(name+"."+fmt)],check=True)
    public = root/"test.PEM"
    subprocess.run([sys.executable,tool,"configure",public,"2",root],check=True)
    assert "releaseNumber=2;" in (root/"release_key.hpp").read_text()
    image = bytearray(8192)
    image[0],image[12],image[23]=0xe9,5,1
    image[32:36]=bytes.fromhex("3254cdab")
    image[48]=ord("2")
    image[80:87]=b"vox_ota"
    image[512:603]=(root/"test.DER").read_bytes()
    image.extend(hashlib.sha256(image).digest())
    binary=root/"test.bin"
    binary.write_bytes(image)
    package=root/"test.vox"
    def sign(name):
        return subprocess.run([sys.executable,tool,"sign",public,root/name,binary,package],
                              stderr=subprocess.PIPE)
    assert sign("other").returncode and not package.exists()
    sign("test").check_returncode()
    subprocess.run([sys.argv[1],package,root/"test.DER",root/"other.DER"],check=True)
    package.unlink()
    image[-1]^=1
    binary.write_bytes(image)
    assert sign("test").returncode and not package.exists()
