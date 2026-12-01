#!/bin/sh
# Developer install on a device, run as root (devel-su).
# Usage: install-dev.sh <path-to-mediashare-btd> [<dir with the P2P wpa_supplicant and wpa_cli>]
set -e
BIN="$1"
P2P="$2"
DIR="$(cd "$(dirname "$0")" && pwd)"
[ -x "$BIN" ] || { echo "usage: $0 <mediashare-btd binary> [<p2p supplicant dir>]"; exit 2; }
install -D -m 755 "$BIN" /usr/bin/mediashare-btd
install -D -m 755 "$DIR/../p2p/udhcpc-script" /usr/libexec/mediashare-btd/udhcpc-script
if [ -n "$P2P" ]; then
    install -D -m 755 "$P2P/wpa_supplicant" /usr/libexec/mediashare-btd/wpa_supplicant
    install -D -m 755 "$P2P/wpa_cli" /usr/libexec/mediashare-btd/wpa_cli
fi
install -D -m 644 "$DIR/mediashare-btd.service" /usr/lib/systemd/system/mediashare-btd.service
install -D -m 644 "$DIR/org.mediashare.Bluetooth.service" /usr/share/dbus-1/system-services/org.mediashare.Bluetooth.service
install -D -m 644 "$DIR/org.mediashare.Bluetooth.conf" /etc/dbus-1/system.d/org.mediashare.Bluetooth.conf
systemctl daemon-reload
systemctl reload dbus.service 2>/dev/null || systemctl kill -s HUP dbus.service || true
echo installed
