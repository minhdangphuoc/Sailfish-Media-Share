#!/bin/sh
# One bounded standalone (no router) AirDrop session on the installed stack.
# Runs on the phone, detached, log to stdout. Uses only installed programs.
# Disconnects the router Wi-Fi through connman, starts the add-on (presence
# "auto" picks standalone), samples 60 s, stops, and ALWAYS reconnects the
# same connman service and checks association, gateway and services.
SVC=/net/connman/service/wifi_5056a807004e_43617463684d656c66596f7543616e_managed_psk
BUILD=040000001400000003000000474e55006051cbac1220f8cff2c3883ec6787bf8b00f94bd
VQ=/opt/awdl-mvp/vq
OWLY='io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1'
ADD='org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1'
DURATION=${DURATION:-60}
disconnected=0
orig_auto=
since=$(awk 'NR==1 {print $1}' /proc/uptime)

kernel_since() {
 dmesg | awk -v start="$since" '{ t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); if (t+0 >= start) print; }'
}
fatal() {
 kernel_since | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}assert'
}
cleanup() {
 set +e
 trap '' EXIT HUP INT TERM PIPE
 printf 'CLEANUP_UTC '; date -u
 busctl --system --timeout=15 call $ADD Stop; echo "addon_stop_rc=$?"
 sleep 1
 st=$($VQ wlan0 ce7 5e 05020000000000); printf 'OP5_AFTER_STOP\n%s\n' "$st"
 if ! printf '%s\n' "$st" | grep -q '1c 00 03 00 01 00'; then
  printf 'OP5_STILL_ACTIVE: sending op5 stop\n'
  $VQ wlan0 ce7 5e 05000000000000
  sleep 1; $VQ wlan0 ce7 5e 05020000000000
 fi
 printf 'OP6_AFTER_STOP\n'; $VQ wlan0 ce7 5e 0602000000
 printf 'AWDL0_AFTER_STOP\n'; ip -o link show awdl0 2>&1
 if test -n "$orig_auto"; then
  busctl --system call net.connman "$SVC" net.connman.Service SetProperty sv AutoConnect b "$orig_auto"
  echo "autoconnect_restore_rc=$? to=$orig_auto"
 fi
 if test "$disconnected" = 1 || ! iw dev wlan0 link | grep -q 'Connected to'; then
  ok=0
  for attempt in 1 2 3; do
   printf 'RECONNECT_ATTEMPT %s ' "$attempt"; date -u
   busctl --system --timeout=30 call net.connman "$SVC" net.connman.Service Connect
   echo "connect_rc=$?"
   i=0
   while test $i -lt 30; do
    if iw dev wlan0 link | grep -q 'Connected to' && ip -4 route show default dev wlan0 | grep -q via; then ok=1; break; fi
    sleep 1; i=$((i+1))
   done
   test $ok = 1 && break
  done
  echo "reconnected=$ok"
 fi
 sleep 2
 printf 'FINAL_LINK\n'; iw dev wlan0 link
 printf 'FINAL_SERVICE_STATE '; busctl --system call net.connman "$SVC" net.connman.Service GetProperties | grep -o '"State" s "[^"]*"\|"AutoConnect" b [a-z]*' | tr '\n' ' '; echo
 gw=$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')
 printf 'FINAL_GATEWAY %s\n' "$gw"
 test -n "$gw" && ping -I wlan0 -c 3 -W 2 "$gw"
 printf 'FINAL_SERVICES '; systemctl is-active owlyd.service mediashare-airdropd.service | tr '\n' ' '; echo
 printf 'FINAL_OWLY_STATE '; busctl --system get-property $OWLY State
 printf 'FINAL_ADDON_STATE '; busctl --system get-property $ADD State
 printf 'FINAL_OP5 '; $VQ wlan0 ce7 5e 05020000000000 | grep '^1c'
 printf 'FATAL_CHECK '; if fatal; then echo FOUND; else echo none; fi
 printf 'END_UTC '; date -u
 echo STANDALONE_ONCE_DONE
}

set -u
printf 'START_UTC '; date -u
printf 'SINCE_UPTIME %s\n' "$since"
note=$(od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n')
printf 'LOADED_NOTE %s\n' "$note"
if test "$note" != "$BUILD"; then echo 'STOP: unexpected driver'; echo STANDALONE_ONCE_DONE; exit 2; fi
if pgrep -x media-share >/dev/null; then echo 'STOP: Media Share app is open'; echo STANDALONE_ONCE_DONE; exit 2; fi
test "$(busctl --system get-property $OWLY State)" = 's "idle"' || { echo 'STOP: owly not idle'; echo STANDALONE_ONCE_DONE; exit 2; }
test "$(busctl --system get-property $ADD State)" = 's "idle"' || { echo 'STOP: add-on not idle'; echo STANDALONE_ONCE_DONE; exit 2; }
iw dev wlan0 link | grep -q 'SSID: CatchMelfYouCan' || { echo 'STOP: not on the expected SSID'; echo STANDALONE_ONCE_DONE; exit 2; }
printf 'OP5_BEFORE\n'; $VQ wlan0 ce7 5e 05020000000000
printf 'OP6_BEFORE\n'; $VQ wlan0 ce7 5e 0602000000

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP PIPE

orig_auto=$(busctl --system call net.connman "$SVC" net.connman.Service GetProperties | grep -o '"AutoConnect" b [a-z]*' | awk '{print $3}')
printf 'ORIG_AUTOCONNECT %s\n' "$orig_auto"
case "$orig_auto" in true|false) ;; *) orig_auto=; echo 'STOP: AutoConnect unreadable'; exit 3 ;; esac
busctl --system call net.connman "$SVC" net.connman.Service SetProperty sv AutoConnect b false
echo "autoconnect_off_rc=$?"
printf 'DISCONNECT_UTC '; date -u
disconnected=1
busctl --system --timeout=20 call net.connman "$SVC" net.connman.Service Disconnect
i=0
while test $i -lt 15 && iw dev wlan0 link | grep -q 'Connected to'; do sleep 1; i=$((i+1)); done
printf 'LINK_AFTER_DISCONNECT\n'; iw dev wlan0 link
iw dev wlan0 link | grep -q 'Not connected' || { echo 'STOP: still associated'; exit 3; }
sleep 5
printf 'LINK_BEFORE_START\n'; iw dev wlan0 link
printf 'OWLY_PROBE\n'; busctl --system call $OWLY Probe
printf 'ADDON_PROBE\n'; busctl --system call $ADD Probe
printf 'SESSION_START_UTC '; date -u
start_epoch=$(date +%s)
busctl --system --timeout=30 call $ADD Start 'a{sv}' 3 name s 'JollaPhone2026' receive b true saveDir s '/home/defaultuser/Downloads'
rc=$?
echo "start_rc=$rc"
test $rc = 0 || exit 4
printf 'OWLY_LINK\n'; busctl --system get-property $OWLY Link
printf 'ADDON_STATE '; busctl --system get-property $ADD State
end=$(( $(date +%s) + DURATION )); n=0
while test "$(date +%s)" -lt "$end"; do
 printf 'SAMPLE %s ' "$n"; date -u +%T
 printf ' owly=%s addon=%s\n' "$(busctl --system get-property $OWLY State)" "$(busctl --system get-property $ADD State)"
 printf ' wlan0=%s\n' "$(iw dev wlan0 link | head -1)"
 printf ' op5=%s\n' "$($VQ wlan0 ce7 5e 05020000000000 | grep -E '^(1c|00) ' | tr '\n' ' ')"
 ip -s -o link show awdl0 2>&1 | sed 's/^/ awdl0=/' | head -1
 if iw dev wlan0 link | grep -q 'Connected to'; then echo 'STOP: wlan0 reassociated during session'; exit 5; fi
 if fatal; then echo 'STOP: kernel BUG/assert'; exit 6; fi
 n=$((n+1)); sleep 3
done
printf 'OBSERVATION_COMPLETE samples=%s\n' "$n"
printf 'OWLY_STATS\n'; journalctl -u owlyd -u mediashare-airdropd --no-pager -o short-precise --since "@$start_epoch" | grep -Ei 'stats|peer|standalone|channel|error|warn' | tail -80
printf 'KERNEL_AWDL_LINES\n'; kernel_since | grep -Ei 'awdl|standalone|ics' | tail -60
exit 0
