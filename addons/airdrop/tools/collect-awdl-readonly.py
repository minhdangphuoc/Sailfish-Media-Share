#!/usr/bin/env python3
"""Collect E0 over USB SSH. Never changes the phone's radio, files or services."""
import argparse
import datetime as dt
import json
import os
from pathlib import Path
import re
import select
import shlex
import socket
import subprocess
import sys

PHONE = "192.168.2.16"
READS = [
    ("kernel", "uname -a"),
    ("interfaces", "iw dev"),
    ("association", "iw dev wlan0 link"),
    ("channels", "iw list"),
    ("regulatory", "iw reg get"),
    ("iw-version", "iw --version"),
    ("iw-help", "iw help"),
    ("addresses", "ip -o addr show"),
    ("routes", "ip route show"),
    ("dmesg", "dmesg"),
    ("journal", "journalctl -b --no-pager -n 200 -u owlyd.service -u mediashare-airdropd.service"),
    ("module-hash", "sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko"),
    # Only the existing, read-only op 3. No tool is copied/installed on the phone.
    ("status", "sh -c 'for p in /usr/bin/vq /usr/local/bin/vq /home/defaultuser/vq; do "
     "if test -x \"$p\"; then exec \"$p\" wlan0 ce7 5e 03; fi; done; "
     "command -v vq >/dev/null 2>&1 && exec vq wlan0 ce7 5e 03; exit 127'"),
]


def now():
    return dt.datetime.now(dt.timezone.utc).isoformat()


def usb_name(name):
    return re.fullmatch(r"enx[0-9a-fA-F]{12}", name) is not None


def proxy(interface, host, port):
    if not usb_name(interface) or host != PHONE or port != "22":
        raise SystemExit("Only the phone's USB SSH endpoint is allowed")
    sock = socket.socket()
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, interface.encode() + b"\0")
    sock.settimeout(6)
    sock.connect((host, int(port)))
    sock.settimeout(None)
    inputs = [sock, 0]
    while True:
        ready, _, _ = select.select(inputs, [], [])
        if sock in ready:
            data = sock.recv(65536)
            if not data:
                return
            sys.stdout.buffer.write(data)
            sys.stdout.buffer.flush()
        if 0 in ready:
            data = os.read(0, 65536)
            if data:
                sock.sendall(data)
            else:
                inputs.remove(0)
                sock.shutdown(socket.SHUT_WR)


def ssh(interface):
    transport = " ".join(shlex.quote(x) for x in
                         [sys.executable, str(Path(__file__).resolve()), "--proxy-transport", interface])
    return ["ssh", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=yes",
            "-o", "ConnectTimeout=7", "-o", "ServerAliveInterval=3",
            "-o", "ServerAliveCountMax=1", "-o", f"ProxyCommand={transport} %h %p",
            f"root@{PHONE}"]


def run(command, timeout=30):
    started = now()
    try:
        result = subprocess.run(command, capture_output=True, text=True,
                                errors="replace", timeout=timeout)
        return dict(started=started, ended=now(), returncode=result.returncode,
                    stdout=result.stdout, stderr=result.stderr)
    except subprocess.TimeoutExpired as exc:
        def text(value):
            return value.decode(errors="replace") if isinstance(value, bytes) else value or ""
        return dict(started=started, ended=now(), returncode=124,
                    stdout=text(exc.stdout), stderr=text(exc.stderr) + "\nTimed out\n")


def self_test():
    assert usb_name("enxda577c56e70d")
    for name in ["wlan0", "eth0", "enx123", "enx123456789abc;reboot", "enx" + "a" * 13]:
        assert not usb_name(name)
    assert len({name for name, _ in READS}) == len(READS)
    assert "5e 03" in dict(READS)["status"]
    for _, command in READS:
        assert not any(word in command.split() for word in
                       ["reboot", "rmmod", "insmod", "offchannel", "scan", "restart", "stop", "set"])
    assert ssh("enxda577c56e70d")[-1] == "root@192.168.2.16"
    print("read-only collector self-check passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--interface", help="USB enx... interface; auto-detected when omitted")
    parser.add_argument("--label", default="current", choices=["current", "connected", "disconnected", "wifi-off"])
    parser.add_argument("--output", type=Path, help="Host log folder")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if args.interface and not usb_name(args.interface):
        parser.error("--interface must be a USB enx... interface")
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    output = args.output or Path("scratchpad/out") / f"awdl-e0-{stamp}-{args.label}"
    output.mkdir(parents=True, exist_ok=False)
    inventory = run(["ip", "-o", "link", "show"])
    (output / "host-links.json").write_text(json.dumps(inventory, indent=2) + "\n")
    candidates = [args.interface] if args.interface else re.findall(r"\b(enx[0-9a-fA-F]{12})\b", inventory["stdout"])
    chosen = None
    probes = []
    for interface in dict.fromkeys(candidates):
        result = run(ssh(interface) + ["uname -r"], timeout=12)
        probes.append(dict(interface=interface, **result))
        if result["returncode"] == 0:
            chosen = interface
            break
    (output / "usb-probes.json").write_text(json.dumps(probes, indent=2) + "\n")
    if not chosen:
        print(f"USB SSH unavailable; evidence: {output.resolve()}", file=sys.stderr)
        return 2
    manifest = dict(started=now(), label=args.label, interface=chosen, phone=PHONE,
                    read_only=True, note="Label is supplied by operator; script does not change Wi-Fi state.", results=[])
    for name, command in READS:
        result = run(ssh(chosen) + [command])
        filename = name + ".txt"
        (output / filename).write_text(
            f"Started: {result['started']}\nCommand: {command}\n"
            f"Ended: {result['ended']}\nExit: {result['returncode']}\n\n"
            + result["stdout"] + "\n" + result["stderr"])
        manifest["results"].append(dict(name=name, command=command, file=filename,
                                         **{k: result[k] for k in ["started", "ended", "returncode"]}))
        (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    manifest["ended"] = now()
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Read-only evidence: {output.resolve()} (USB {chosen})")
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--proxy-transport":
        proxy(*sys.argv[2:])
    else:
        sys.exit(main())
