#!/bin/sh
# Owner-approved AWDL peer test; one ICS reader, then restore and reboot.
set -eu
test_dir=/home/defaultuser/fixed-discovery-rxwait
test_peer_ip=
test_peer_mac=
lease_seconds=45
samples='1 2 3 4 5 6'
allow_echo=0
receive_mode=0
send_mode=0
send_file=/home/defaultuser/airdrop-return-test.png
case "${1:-}" in
    "") test "$#" = 0 ;;
    --ipv6|--ipv6-sync|--ipv6-echo|--receive|--send)
        test "$#" = 3
        test_peer_ip=$2
        test_peer_mac=$3
        case "$test_peer_ip" in fe80::*) ;; *) exit 2 ;; esac
        case "$test_peer_ip" in *[!0-9a-fA-F:]*) exit 2 ;; esac
        case "$test_peer_mac" in *[!0-9a-f:]*) exit 2 ;; esac
        test "${#test_peer_mac}" = 17
        command -v ping6 >/dev/null
        test_dir=/home/defaultuser/fixed-ipv6
        lease_seconds=60
        if test "$1" != --ipv6; then
            test_dir=/home/defaultuser/fixed-ipv6-sync
            lease_seconds=75
            samples='1 2 3 4 5 6 7 8 9 10'
        fi
        if test "$1" = --ipv6-echo; then
            command -v ip6tables >/dev/null
            command -v ip6tables-save >/dev/null
            test_dir=/home/defaultuser/fixed-ipv6-echo
            allow_echo=1
        fi
        if test "$1" = --receive; then
            command -v ip6tables >/dev/null
            command -v ip6tables-save >/dev/null
            test_dir=/home/defaultuser/fixed-receiver
            lease_seconds=120
            samples='1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18'
            receive_mode=1
        fi
        if test "$1" = --send; then
            test_dir=/home/defaultuser/fixed-sender
            lease_seconds=120
            samples='1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18'
            send_mode=1
            test "$(sha256sum "$send_file" | cut -d ' ' -f1)" = f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720
        fi
        ;;
    *) echo 'usage: run-fixed-discovery-test.sh [--ipv6|--ipv6-sync|--ipv6-echo|--receive|--send LINK_LOCAL MAC]' >&2; exit 2 ;;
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
test ! -e /sys/class/net/awdl0
test ! -e /run/owly-fixed-test
test "$(sha256sum /home/defaultuser/owlyd-fixed149-rxwait | cut -d ' ' -f1)" = b33797c1787b84e80ca130fc80cf546a12b0614b73f4c729b3306c0f6032b267
test "$(sha256sum /home/defaultuser/owly-fixed149-rxwait | cut -d ' ' -f1)" = 624243fb3a1f115b14a55b5de2abff853140dce10eee70cc5355739ad8ac874e
iw dev wlan0 link | grep -q 'freq: 5745'
test ! -e /etc/owly || test -d /etc/owly
test ! -L /etc/owly
test ! -e "$test_dir"
test -z "$(pidof owlyd owlyd-fixed149-rxwait icsdump icsdump-early-rx icsdump-host-rx || true)"
mkdir -m 700 "$test_dir"
bus_pid=
daemon_pid=
lease_pid=
receiver_pid=
sender_pid=
sender_started=0
monitor_attempted=0
config_mounted=0
config_created=0
echo_rule_added=0
receiver_rule_added=0
test_local_ip=
echo_rule() {
    ip6tables "$@" -i awdl0 -s "$test_peer_ip/128" -d "$test_local_ip/128" -p ipv6-icmp --icmpv6-type 128 -j ACCEPT
}
receiver_rule() {
    ip6tables "$@" -i awdl0 ! -s "$test_peer_ip/128" -d "$test_local_ip/128" -p tcp --dport 8771 -j DROP
}
finish() {
    test_rc=$?
    trap - EXIT
    set +e
    if test "$monitor_attempted" = 1; then
        /home/defaultuser/vq wlan0 ce7 5d 00 >> "$test_dir/disable.log" 2>&1
    fi
    if test "$echo_rule_added" = 1; then
        echo_rule -D INPUT
        ip6tables-save -c > "$test_dir/firewall-after-cleanup.rules"
    fi
    if test -n "$receiver_pid"; then kill "$receiver_pid" 2>/dev/null; wait "$receiver_pid" 2>/dev/null; fi
    if test -n "$sender_pid"; then
        kill "$sender_pid" 2>/dev/null
        wait "$sender_pid" 2>/dev/null
        printf 'sender_rc=%s\n' "$?" > "$test_dir/sender-result.log"
    fi
    if test "$receiver_rule_added" = 1; then
        receiver_rule -D INPUT
        ip6tables-save -c > "$test_dir/firewall-after-cleanup.rules"
    fi
    if test "$receive_mode" = 1; then
        find "$test_dir/received" -type f -exec sha256sum {} \; > "$test_dir/received-sha256.log"
    fi
    if test -n "$lease_pid"; then kill "$lease_pid" 2>/dev/null; wait "$lease_pid" 2>/dev/null; fi
    if test -n "$daemon_pid"; then kill "$daemon_pid" 2>/dev/null; wait "$daemon_pid" 2>/dev/null; fi
    if test -n "$bus_pid"; then kill "$bus_pid" 2>/dev/null; wait "$bus_pid" 2>/dev/null; fi
    ip link set wlan0 promisc off
    if test "$config_mounted" = 1; then umount /etc/owly; fi
    if test "$config_created" = 1; then rmdir /etc/owly; fi
    dmesg > "$test_dir/dmesg.log"
    printf 'controller_rc=%s\n' "$test_rc" > "$test_dir/result.log"
    systemctl stop airdrop-boot-test-rollback.service
    sync
    reboot
    exit "$test_rc"
}
trap finish EXIT
mkdir -m 700 /run/owly-fixed-test
mkdir /run/owly-fixed-test/config
printf 'backend = "mediatek"\nstation = "wlan0"\n' > /run/owly-fixed-test/config/radio.toml
if test ! -d /etc/owly; then mkdir /etc/owly; config_created=1; fi
# A bind mount leaves any original settings untouched, including after a crash/reboot.
mount --bind /run/owly-fixed-test/config /etc/owly
config_mounted=1
dbus-daemon --session --nofork --print-address=1 > "$test_dir/bus-address" 2> "$test_dir/bus.log" &
bus_pid=$!
for attempt in 1 2 3 4 5; do
    test ! -s "$test_dir/bus-address" || break
    kill -0 "$bus_pid"
    sleep 1
done
bus_address=$(head -n 1 "$test_dir/bus-address")
case "$bus_address" in unix:*) ;; *) exit 2 ;; esac
RUST_LOG=info,owly_radio=debug /home/defaultuser/owlyd-fixed149-rxwait --bus "$bus_address" > "$test_dir/daemon.log" 2>&1 &
daemon_pid=$!
sleep 2
kill -0 "$daemon_pid"
/home/defaultuser/owly-fixed149-rxwait --bus "$bus_address" doctor --json > "$test_dir/probe.json"
ip link set wlan0 promisc on
/home/defaultuser/owly-fixed149-rxwait --bus "$bus_address" radio up --for "$lease_seconds" > "$test_dir/radio.log" 2>&1 &
lease_pid=$!
for attempt in 1 2 3 4 5 6 7 8 9 10; do
    test ! -e /sys/class/net/awdl0 || break
    kill -0 "$lease_pid"
    sleep 1
done
test -e /sys/class/net/awdl0
sleep 2
kill -0 "$lease_pid"
grep -q 'fixed mode up on wlan0, channel 149' "$test_dir/daemon.log"
ip -6 address show dev awdl0 > "$test_dir/awdl-address.log"
if test "$allow_echo" = 1 || test "$receive_mode" = 1; then
    test_local_ip=$(awk '/inet6/{print $2;exit}' "$test_dir/awdl-address.log" | cut -d / -f 1)
    case "$test_local_ip" in fe80::*) ;; *) exit 2 ;; esac
    case "$test_local_ip" in *[!0-9a-fA-F:]*) exit 2 ;; esac
    ip6tables-save -c > "$test_dir/firewall-before.rules"
    if test "$allow_echo" = 1; then
        if ! echo_rule -C INPUT; then
            echo_rule -I INPUT 1
            echo_rule_added=1
        fi
    fi
    if test "$receive_mode" = 1; then
        mkdir -m 700 "$test_dir/received" "$test_dir/state"
        if ! receiver_rule -C INPUT; then
            receiver_rule -I INPUT 1
            receiver_rule_added=1
        fi
    fi
fi
date +%s > "$test_dir/enable-time"
monitor_attempted=1
/home/defaultuser/vq wlan0 ce7 5d 01 > "$test_dir/enable.log" 2>&1
grep -q 'ack: 0' "$test_dir/enable.log"
for sample in $samples; do
    sleep 5
    kill -0 "$daemon_pid"
    kill -0 "$lease_pid"
    /home/defaultuser/owly-fixed149-rxwait --bus "$bus_address" radio peers > "$test_dir/peers-$sample.log"
    if test -n "$receiver_pid"; then kill -0 "$receiver_pid"; fi
    if test -n "$test_peer_mac" && grep -qF "$test_peer_mac " "$test_dir/peers-$sample.log"; then
        if test "$send_mode" = 1 && test "$sender_started" = 0; then
            sha256sum "$send_file" > "$test_dir/source-sha256.log"
            RUST_LOG=info,owly_airdrop=debug /home/defaultuser/owly-fixed149-rxwait --bus "$bus_address" send --iface awdl0 --name 'Jolla AirDrop Test' --to "$test_peer_mac" --seconds 30 "$send_file" > "$test_dir/sender.log" 2>&1 < /dev/null &
            sender_pid=$!
            sender_started=1
            date +%s > "$test_dir/ready-for-mac-accept"
        fi
        if test "$receive_mode" = 1 && test -z "$receiver_pid"; then
            XDG_STATE_HOME="$test_dir/state" /home/defaultuser/owly-fixed149-rxwait --bus "$bus_address" receive --iface awdl0 --name 'Jolla AirDrop Test' --dir "$test_dir/received" --port 8771 --accept > "$test_dir/receiver.log" 2>&1 < /dev/null &
            receiver_pid=$!
            sleep 2
            kill -0 "$receiver_pid"
            grep -q 'receiving as' "$test_dir/receiver.log"
            date +%s > "$test_dir/ready-for-mac-send"
        fi
        if test ! -e "$test_dir/ready-for-mac-ping"; then
            date +%s > "$test_dir/ready-for-mac-ping"
        fi
    fi
    if test -n "$test_peer_ip" && test "$receive_mode" = 0 && test "$send_mode" = 0 && { test "$sample" = 2 || test "$sample" = 4; }; then
        if grep -qF "$test_peer_mac " "$test_dir/peers-$sample.log"; then
            if test "$sample" = 2; then ping_size=16; else ping_size=384; fi
            ping_rc=0
            ping6 -I awdl0 -c 2 -W 1 -w 4 -s "$ping_size" "$test_peer_ip%awdl0" > "$test_dir/ping-$ping_size.log" 2>&1 || ping_rc=$?
            printf 'ping_rc=%s\n' "$ping_rc" >> "$test_dir/ping-$ping_size.log"
        else
            printf 'Expected Mac peer absent; ping skipped\n' > "$test_dir/ping-skipped-$sample.log"
        fi
    fi
    if test -n "$sender_pid" && ! kill -0 "$sender_pid" 2>/dev/null; then
        sender_rc=0
        wait "$sender_pid" || sender_rc=$?
        sender_pid=
        printf 'sender_rc=%s\n' "$sender_rc" > "$test_dir/sender-result.log"
        test "$sender_rc" = 0
        grep -q '^delivered$' "$test_dir/sender.log"
        break
    fi
done
if test "$send_mode" = 1; then
    test -s "$test_dir/sender-result.log"
    grep -q '^sender_rc=0$' "$test_dir/sender-result.log"
fi
ip -s link show dev awdl0 > "$test_dir/awdl-link-stats.log"
ip -6 neigh show dev awdl0 > "$test_dir/awdl-neighbours.log"
if test "$allow_echo" = 1 || test "$receive_mode" = 1; then
    ip6tables-save -c > "$test_dir/firewall-after-pings.rules"
fi
/home/defaultuser/vq wlan0 ce7 5d 00 > "$test_dir/disable.log" 2>&1
grep -q 'ack: 0' "$test_dir/disable.log"
monitor_attempted=0
date +%s > "$test_dir/disable-time"
iw dev wlan0 link > "$test_dir/after-link.log"
