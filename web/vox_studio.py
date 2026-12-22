#!/usr/bin/env python3
"""Linux desktop launcher. Trust only the leaf verified over physical USB."""
import argparse
import fcntl
import hashlib
import ipaddress
import os
from pathlib import Path
import re
import secrets
import select
import shutil
import socket
import ssl
import subprocess
import tempfile
import termios
import time
import tty

ROOT = Path(__file__).resolve().parents[1]
STATE = ROOT / "private" / "studio"
DB = "sql:" + str(Path.home() / ".pki/nssdb")
HOST = "vox.local"


def check(ok, message):
    if not ok:
        raise SystemExit(message)


def usb():
    ports = []
    for port in Path("/sys/class/tty").glob("ttyACM*"):
        device = (port / "device").resolve().parent
        if all((device / key).exists() and (device / key).read_text().strip() == val
               for key, val in [("idVendor", "303a"), ("idProduct", "1001")]):
            ports.append(port.name)
    check(len(ports) == 1, "Connect exactly one Vox board via USB.")
    with open("/dev/" + ports[0], "r+b", buffering=0) as port:
        fcntl.flock(port, fcntl.LOCK_EX | fcntl.LOCK_NB)
        old = termios.tcgetattr(port)
        try:
            tty.setraw(port)
            nonce = secrets.token_hex(16).encode()
            port.write(b"VOXP:" + nonce + b"\n")
            deadline = time.monotonic() + 6
            buf = b""
            while select.select([port], [], [], max(0, deadline - time.monotonic()))[0]:
                data = port.read(256)
                if not data:
                    break
                buf = (buf + data)[-512:]
                match = re.search(rb"VOX:PAIR:" + nonce[10:] +
                                  rb":([A-F0-9]{64})(?::([0-9.]{7,15}))?\r?\n", buf)
                if match:
                    return bytes.fromhex(match[1].decode()), match[2] and match[2].decode()
        finally:
            termios.tcsetattr(port, termios.TCSANOW, old)
    raise SystemExit("No USB confirmation. Check Wi-Fi, LAN enrollment and serial access.")


def address(value):
    ip = ipaddress.IPv4Address(value)
    check(any(ip in ipaddress.ip_network(net) for net in
              ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")), "Expected private IPv4.")
    return str(ip)


def tls(ip, pin):
    # First handshake only retrieves the public leaf. No application data.
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    with socket.create_connection((ip, 443), 6) as raw:
        with ctx.wrap_socket(raw, server_hostname=HOST) as sock:
            cert = sock.getpeercert(binary_form=True)
    check(hashlib.sha256(cert).digest() == pin, "USB certificate mismatch. Stopping.")
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.load_verify_locations(cadata=cert)
    with socket.create_connection((ip, 443), 6) as raw:
        with ctx.wrap_socket(raw, server_hostname=HOST) as sock:
            check(sock.getpeercert(binary_form=True) == cert, "Certificate changed.")
            names = sock.getpeercert()["subjectAltName"]
            check(("DNS", HOST) in names, "Missing Studio hostname.")
            return cert, ("IP Address", ip) in names


def trust(cert, pin):
    check(shutil.which("certutil"), "Install NSS certutil for enrollment.")
    check((Path(DB[4:]) / "cert9.db").is_file(), "No existing Chromium NSS database.")
    name = "Vox Studio USB " + pin.hex()[:16]
    cmd = ["certutil", "-d", DB]
    def read():
        return subprocess.run(cmd + ["-L", "-n", name, "-r"], capture_output=True).stdout
    current = read()
    if not current:
        with tempfile.NamedTemporaryFile(dir=STATE) as leaf:
            leaf.write(cert)
            leaf.flush()
            subprocess.run(cmd + ["-A", "-n", name, "-t", "P,,", "-i", leaf.name],
                           check=True, capture_output=True)
    check(read() == cert, "Could not verify the NSS peer entry.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--enroll", action="store_true", help="verify USB and add NSS peer trust")
    parser.add_argument("--check", action="store_true", help="do not launch a browser")
    args = parser.parse_args()
    os.umask(0o077)
    config = STATE / "device"
    if args.enroll:
        pin, ip = usb()
        ip = address(ip or socket.gethostbyname(HOST))
    else:
        check(config.exists(), "Use --enroll with USB first.")
        saved, value = config.read_text().split()
        pin, ip = bytes.fromhex(saved), address(value)
    cert, direct = tls(ip, pin)
    if args.enroll:
        STATE.mkdir(mode=0o700, parents=True, exist_ok=True)
        trust(cert, pin)
        config.write_text(pin.hex() + " " + ip + "\n")
    print("Studio certificate verified.", "Direct IP available." if direct else "Using mapped hostname.")
    if not args.check:
        browser = os.environ.get("VOX_BROWSER") or shutil.which("helium") or shutil.which("chromium")
        check(browser, "Helium or Chromium required.")
        subprocess.run([browser, "--user-data-dir=" + str(STATE / "browser"),
                        "--disable-background-networking",
                        "--no-first-run", "--no-default-browser-check",
                        "--host-resolver-rules=MAP vox.local " + ip,
                        "--app=https://vox.local/"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit("Studio unavailable (" + type(error).__name__ +
                         "). Check the board and retry --enroll via USB.") from None
