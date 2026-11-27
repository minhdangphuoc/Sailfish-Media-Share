#!/bin/sh
# Install a locally prepared jp2601 bundle; no reload, timer or automatic reboot.
set -eu
test "$(id -u)" = 0
test "$(uname -r)" = 6.12.38-4k
test "$#" = 1
bundle=$(cd "$1" && pwd)
cd "$bundle"
sha256sum -c SHA256SUMS
for bin in owly owlyd mediashare-airdropd; do test -s "$bin"; done
test "$(sha256sum wlan_auto_fixed.ko | cut -d ' ' -f1)" = 1895f7c15472d9fb525c923b47c1bc0bd399fd0be3a0fea37652f8b33b276a4f
backup=/var/lib/mediashare-airdrop-install/backup-$(date -u +%Y%m%dT%H%M%SZ)
test ! -e "$backup"
mkdir -p "$backup"
chmod 700 /var/lib/mediashare-airdrop-install "$backup"
save() {
    if test -e "$1"; then
        mkdir -p "$backup/files$(dirname "$1")"
        cp -p "$1" "$backup/files$1"
        printf '%s\n' "$1" >> "$backup/existing-files"
    else
        printf '%s\n' "$1" >> "$backup/new-files"
    fi
}
for unit in guard radio addon; do
    systemctl disable --now "airdrop-candidate-$unit.service" 2>/dev/null || true
done
# Stop the add-on first so it can release its radio lease cleanly.
systemctl stop mediashare-airdropd.service 2>/dev/null || true
systemctl stop owlyd.service 2>/dev/null || true
for path in /usr/bin/owly /usr/bin/owlyd /usr/bin/mediashare-airdropd \
    /usr/lib/systemd/system/owlyd.service /usr/lib/systemd/system/mediashare-airdropd.service \
    /usr/share/dbus-1/system-services/io.github.t4t5.Owly.service \
    /usr/share/dbus-1/system-services/org.mediashare.AirDrop.service \
    /etc/dbus-1/system.d/io.github.t4t5.Owly.conf \
    /etc/dbus-1/system.d/org.mediashare.AirDrop.conf \
    /etc/connman/firewall.d/90-mediashare-airdrop-tcp-firewall.conf \
    /etc/connman/firewall.d/91-mediashare-airdrop-mdns-firewall.conf \
    /etc/owly/radio.toml \
    /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko; do save "$path"; done
if test -d /var/lib/mediashare-airdropd; then
    cp -a /var/lib/mediashare-airdropd "$backup/state"
fi
for bin in owly owlyd mediashare-airdropd; do install -m 755 "$bin" "/usr/bin/$bin"; done
for unit in owlyd mediashare-airdropd; do
    install -m 644 "packaging/$unit.service" "/usr/lib/systemd/system/$unit.service"
done
for name in io.github.t4t5.Owly org.mediashare.AirDrop; do
    install -m 644 "packaging/dbus-1/$name.service" "/usr/share/dbus-1/system-services/$name.service"
    install -m 644 "packaging/dbus-1/$name.conf" "/etc/dbus-1/system.d/$name.conf"
done
for name in 90-mediashare-airdrop-tcp-firewall 91-mediashare-airdrop-mdns-firewall; do
    install -m 644 "packaging/firewall.d/$name.conf" "/etc/connman/firewall.d/$name.conf"
done
mkdir -p /etc/owly
# Keep the selected presence mode and channel order on upgrades.
if test ! -e /etc/owly/radio.toml; then
    printf 'backend = "mediatek"\nstation = "wlan0"\n' > /etc/owly/radio.toml
fi
# Preserve the identity used in the successful app session when migrating.
mkdir -p /var/lib/mediashare-airdropd
chmod 700 /var/lib/mediashare-airdropd
if test ! -s /var/lib/mediashare-airdropd/service-id && test -s /opt/airdrop-test/state/service-id; then
    for name in service-id tls-cert.der tls-key.der; do
        test -s "/opt/airdrop-test/state/$name"
        cp -p "/opt/airdrop-test/state/$name" "/var/lib/mediashare-airdropd/$name"
    done
fi
if test -e /var/lib/mediashare-airdropd/tls-key.der; then
    chmod 600 /var/lib/mediashare-airdropd/tls-key.der
fi
module=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
install -m 644 wlan_auto_fixed.ko "$module.permanent-new"
mv -f "$module.permanent-new" "$module"
# Inactive test units must never restore over the permanent installation.
for unit in guard radio addon; do
    rm -f "/etc/systemd/system/airdrop-candidate-$unit.service"
done
systemctl daemon-reload
systemctl enable owlyd.service mediashare-airdropd.service
sync
printf '%s\n' "$backup" > /var/lib/mediashare-airdrop-install/latest-backup
printf 'Permanent files installed; reboot is required. Backup: %s\n' "$backup"
