#!/bin/sh
# Owner-approved, USB-only diagnostic. Always restore the module and reboot.
set -eu
probe_tx=0
case "${1:-}" in
    "") ;;
    --tx) probe_tx=1 ;;
    *) echo 'usage: run-monitor-probe-test.sh [--tx]' >&2; exit 2 ;;
esac
case "${SSH_CONNECTION:-}" in
    *" 192.168.2.16 22") ;;
    *) echo 'Independent USB SSH is required' >&2; exit 2 ;;
esac
systemctl is-active --quiet airdrop-boot-test-rollback.service
case "$(dbus-send --system --print-reply --dest=com.nokia.mce /com/nokia/mce/request com.nokia.mce.request.get_tklock_mode)" in
    *'string "unlocked"'*) ;;
    *) echo 'Owner must unlock phone' >&2; exit 2 ;;
esac
probe_dir=/home/defaultuser
probe_cap_pid=
probe_attempted=0
finish() {
    probe_rc=$?
    trap - EXIT
    set +e
    if test "$probe_attempted" = 1; then
        "$probe_dir/vq" wlan0 ce7 5d 00 >> "$probe_dir/monitor-v2-disable.log" 2>&1
    fi
    if test -n "$probe_cap_pid"; then
        kill "$probe_cap_pid" 2>/dev/null
        wait "$probe_cap_pid" 2>/dev/null
    fi
    ip link set wlan0 promisc off
    printf 'controller_rc=%s\n' "$probe_rc" > "$probe_dir/monitor-v2-controller-result.log"
    dmesg > "$probe_dir/monitor-v2-dmesg.log"
    systemctl stop airdrop-boot-test-rollback.service
    sha256sum /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
    sync
    reboot
    exit "$probe_rc"
}
trap finish EXIT
if "$probe_dir/vq" wlan0 ce7 5d 02 > "$probe_dir/monitor-v2-invalid.log" 2>&1; then
    echo 'Invalid input unexpectedly accepted' >&2
    exit 2
fi
grep -q 'ack: -22' "$probe_dir/monitor-v2-invalid.log"
iw dev wlan0 link > "$probe_dir/monitor-v2-before-link.log"
probe_gateway=$(ip -4 route show table all default dev wlan0 | awk '/via/{print $3;exit}')
case "$probe_gateway" in ""|*[!0-9.]*) probe_gateway= ;; esac
ping_gateway() {
    if test -n "$probe_gateway"; then
        ping -c 1 -W 1 "$probe_gateway" > "$probe_dir/monitor-v2-$1-ping.log" 2>&1 || true
    fi
}
ping_gateway before
ip link set wlan0 promisc on
"$probe_dir/icsdump-early-rx" -T -t 20 -w "$probe_dir/monitor-v2.pcap" -W "$probe_dir/monitor-v2.raw" > "$probe_dir/monitor-v2.log" 2>&1 &
probe_cap_pid=$!
sleep 3
date +%s > "$probe_dir/monitor-v2-enable-time"
probe_attempted=1
"$probe_dir/vq" wlan0 ce7 5d 01 > "$probe_dir/monitor-v2-enable.log" 2>&1
sleep 4
iw dev wlan0 link > "$probe_dir/monitor-v2-during-link.log"
ping_gateway during
if test "$probe_tx" = 1; then
    probe_mac=$(tr -d ':\n' < /sys/class/net/wlan0/address)
    case "$probe_mac" in
        ""|*[!0-9a-fA-F]*) echo 'Invalid station MAC' >&2; exit 2 ;;
    esac
    test "${#probe_mac}" = 12
    # Both frames fit the verified 60-byte TX snapshot, including payload.
    probe_action="d0000000ffffffffffff${probe_mac}002500ff9473b0077f0017f2080001000102030405060708090a0b0c0d0e0f101112"
    probe_data="08000000ffffffffffff${probe_mac}002500ff9473e007aaaa0300000088b5000102030405060708090a0b0c0d0e0f"
    printf 'action %s\ndata %s\n' "$probe_action" "$probe_data" > "$probe_dir/monitor-v2-tx-frames.txt"
    "$probe_dir/vq" wlan0 ce7 5a "$probe_action" > "$probe_dir/monitor-v2-tx-action.log" 2>&1
    grep -q 'ack: 0' "$probe_dir/monitor-v2-tx-action.log"
    sleep 1
    "$probe_dir/vq" wlan0 ce7 5a "$probe_data" > "$probe_dir/monitor-v2-tx-data.log" 2>&1
    grep -q 'ack: 0' "$probe_dir/monitor-v2-tx-data.log"
fi
sleep 5
"$probe_dir/vq" wlan0 ce7 5d 00 > "$probe_dir/monitor-v2-disable.log" 2>&1
probe_attempted=0
date +%s > "$probe_dir/monitor-v2-disable-time"
wait "$probe_cap_pid"
probe_cap_pid=
iw dev wlan0 link > "$probe_dir/monitor-v2-after-link.log"
ping_gateway after
grep -E 'host_frames=|early_mgmt=' "$probe_dir/monitor-v2.log" || true
