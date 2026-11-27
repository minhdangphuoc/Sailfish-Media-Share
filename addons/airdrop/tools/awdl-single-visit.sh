#!/bin/sh
# Phone-side controller. Each phase requires its own approval; never invoked by --check.
set -eu
test "$#" = 2 && test "${2:-}" = --approved || { echo 'Separate owner approval required'; exit 2; }
p=/opt/awdl-offchannel-0016
stock_wake_diagnostic=0
monitor_control=0
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
unit=airdrop-boot-test-rollback.service
hook=/etc/systemd/system/sysinit.target.wants/$unit
working=7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c
candidate=b107d306a69f359c04230df66ca39ac9e3bd2e8214aaa1d83423d9e3ca412c55
oldnote=040000001400000003000000474e5500c5cd31a688004719420b44f8d9b416d9eff8c208
newnote=040000001400000003000000474e55008788487bc6fc0064ebdcc61af6cbf511d7cec598
hash() { test "$(sha256sum "$1" | awk '{print $1}')" = "$2"; }
note() { od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n'; }
vq() { /opt/awdl-mvp/vq wlan0 ce7 5e "$1"; }
query() {
 reply=$(vq "$1") || return 1
 printf '%s\n' "$reply"
 printf '%s\n' "$reply" | grep -Fq 'ack: 0 (ok)' || return 1
 hex=$(printf '%s\n' "$reply" | sed -n '/^[0-9a-f][0-9a-f] /p' | tr -d ' \n')
 test "${#hex}" = 56 || return 1
 test "$(printf %s "$hex" | cut -c1-10)" = "$2"
}
inactive() {
 query 03 1c00020002 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 00 || return 1
 test "$(printf %s "$hex" | cut -c33-34)" = 00 || return 1
 test "$(printf %s "$hex" | cut -c37-38)" = 00 || return 1
 query 05020000000000 1c00030001 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 00
}
link36() {
 link=$(iw dev wlan0 link); printf '%s\n' "$link"
 printf '%s\n' "$link" | grep -Fq 'Connected to 28:d1:27:5a:70:a8 ' || return 1
 freq=$(printf '%s\n' "$link" | awk '/freq:/ {print $2; exit}')
 case "$freq" in 5180|5180.0) ;; *) return 1;; esac
 test "$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')" = 192.168.31.1
}
gateway() {
 replies=$(ping -I wlan0 -c 3 -W 2 -w 10 192.168.31.1) || { printf '%s\n' "$replies"; return 1; }
 printf '%s\n' "$replies"
 printf '%s\n' "$replies" | grep -Eq '3 packets transmitted, 3 (packets )?received' || return 1
 ! printf '%s\n' "$replies" | grep -Fq 'DUP!'
}
guard_off() {
 test ! -e "$hook" || return 1
 if test "${1:-}" != allow-keep; then test ! -e /run/airdrop-test-keep || return 1; fi
 state=$(systemctl is-active "$unit" 2>/dev/null || true)
 case "$state" in inactive|unknown) ;; *) return 1;; esac
}
restore_guard_files() {
 for file in "$m.before-airdrop-test" /usr/local/sbin/airdrop-boot-test-rollback.sh /etc/systemd/system/$unit; do
  saved="$p/backup/$(basename "$file")"
  if test -e "$saved"; then cp -p "$saved" "$file"; else rm -f "$file"; fi
 done
 systemctl daemon-reload
}
app_closed() {
 rc=0; pgrep -x media-share >/dev/null || rc=$?
 test "$rc" = 1
}
no_reader() {
 # One native scan avoids thousands of shell forks; errors must not mean idle.
 test -c /dev/fw_log_ics || return 1
 rc=0
 users=$(fuser /dev/fw_log_ics 2>&1) || rc=$?
 test "$rc" = 1 && test -z "$users"
}
filter_diagnostics() {
 awk -v allow="$stock_wake_diagnostic" -v wake_log="$p/visit/known-stock-wake.txt" -v timer_log="$p/visit/known-timer-lateness.txt" '
 {
  message=$0
  sub(/^\[[^]]+\][ \t]+\[[^]]+\][ \t]+/, "", message)
  if (allow >= 1 && message ~ /^\[wlan\]\[[0-9]+\]soc7_0ForceEnableHostCsrIrq:\(HAL ERROR\) Polling conn_infra ID failed\. \(0xdeadfeed\)$/) {
   print $0 >> wake_log
   next
  }
  if (allow == 2 && message ~ /^\[wlan\]\[[0-9]+\]cnmTimerStartTimerList:\(CNM WARN\) Invalid NextExpiredSysTime: [0-9]+, currentSysTime: [0-9]+$/) {
   clocks=message
   sub(/^.*NextExpiredSysTime: /, "", clocks)
   split(clocks, value, ", currentSysTime: ")
   next_time=value[1]+0; current_time=value[2]+0
   late=current_time-next_time
   if (late < 0) late+=4294967296
   if (next_time <= 4294967295 && current_time <= 4294967295 && late > 0 && late <= 16) {
    print $0 >> timer_log
    next
   }
  }
  print
 }'
}
diagnostics() {
 dmesg > "$p/visit/dmesg-after.txt" || return 1
 awk -v start="$started" '{t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); if(t+0>=start) print}' "$p/visit/dmesg-after.txt" > "$p/visit/recent-dmesg.txt" || return 1
 : > "$p/visit/known-stock-wake.txt"
 : > "$p/visit/known-timer-lateness.txt"
 filter_diagnostics < "$p/visit/recent-dmesg.txt" > "$p/visit/checked-dmesg.txt" || return 1
 grep -Ei '(^|[^[:alnum:]_])BUG:|Kernel panic|assert|firmware.*reset|\[wlan\]\[[0-9]+\][^:]+:[[:space:]]*\([^)]*[[:space:]](WARN|ERROR)\)' "$p/visit/checked-dmesg.txt" && return 1
 test "$?" = 1
}
interfaces_idle() {
 inventory=$(iw dev) || return 1
 printf '%s\n' "$inventory"
 names=$(printf '%s\n' "$inventory" | awk '/Interface / {print $2}')
 for iface in $names; do
  case "$iface" in
   wlan0) ;;
   p2p0|p2p1)
    info=$(iw dev "$iface" info) || return 1
    test "$(printf '%s\n' "$info" | awk '/type / {print $2}')" = P2P-client || return 1
    test "$(iw dev "$iface" link)" = 'Not connected.' || return 1
    test -z "$(ip -o addr show dev "$iface")" || return 1
    ;;
   *) return 1;;
  esac
 done
 printf '%s\n' "$names" | grep -qx wlan0
}
baseline() {
 command -v pgrep; command -v fuser
 test "$(id -u)" = 0
 # This exact vendor tool sets a 2s SO_RCVTIMEO; the phone has no timeout utility.
 hash /opt/awdl-mvp/vq 2a881645e5e4dc891b8cfd42eb765bb8672c16ca364c3c87fc4fd7d75fa8ea56
 hash "$m" "$working"
 hash /usr/bin/owlyd f0c28be5e971d3ebff33ee532e1a8735813ee5eb37ece5ddd28bcb25b274d145
 hash /usr/bin/mediashare-airdropd 85dcfac7ec6b95a61079488be4bda30c95a229b9424dde70a9d02d8dea1f475a
 systemctl is-active owlyd.service mediashare-airdropd.service
 test "$(busctl --system --timeout=5 get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State)" = 's "idle"'
 app_closed
 guard_off "${1:-}"
 inactive
 interfaces_idle
 link36; gateway
 kernel=$(dmesg)
 ! printf '%s\n' "$kernel" | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}(assert|reset)'
}
case "${1:-}" in
 baseline)
  test "$(note)" = "$oldnote"; baseline allow-keep
  echo BASELINE_PASS
  ;;
 baseline-loaded)
  test "$(note)" = "$newnote"; baseline
  echo LOADED_BASELINE_PASS
  ;;
 arm)
  test "$(note)" = "$oldnote"; baseline allow-keep
  cd "$p"; sha256sum -c SHA256SUMS
  mkdir "$p/backup"
  cp -p "$m" "$p/backup/working.ko"
  cp -p /usr/bin/owlyd /usr/bin/mediashare-airdropd /etc/owly/radio.toml "$p/backup/"
  for file in "$m.before-airdrop-test" /usr/local/sbin/airdrop-boot-test-rollback.sh /etc/systemd/system/$unit; do
   if test -e "$file"; then cp -p "$file" "$p/backup/$(basename "$file")"; fi
  done
  if test -e /run/airdrop-test-keep; then cp -p /run/airdrop-test-keep "$p/backup/old-keep"; fi
  # If preparation fails before reboot, undo the module/hook changes immediately.
  undo_arm() {
   rc=$?; trap - EXIT
   if test "$rc" != 0; then
    cp -p "$p/backup/working.ko" "$m.restore" && mv -f "$m.restore" "$m"
    rm -f "$hook"; restore_guard_files; sync
    if test -e "$p/backup/old-keep"; then cp -p "$p/backup/old-keep" /run/airdrop-test-keep; fi
    echo 'ARM_FAILED: working module restored; inspect saved guard files before retry'
   fi
   exit "$rc"
  }
  trap undo_arm EXIT
  rm -f /run/airdrop-test-keep
  cp -p "$p/backup/working.ko" "$m.before-airdrop-test"
  cp "$p/boot-test-rollback.sh" /usr/local/sbin/airdrop-boot-test-rollback.sh
  chmod 755 /usr/local/sbin/airdrop-boot-test-rollback.sh
  cp "$p/airdrop-boot-test-rollback.service" /etc/systemd/system/$unit
  systemctl daemon-reload
  systemctl enable "$unit"
  test -L "$hook"
  cp -p "$p/wlan_awdl_offchannel_0016.stripped.ko" "$m.candidate"
  hash "$m.candidate" "$candidate"
  mv -f "$m.candidate" "$m"; sync
  echo 'ARMED: 300-second rollback to fresh working FIFO backup; rebooting once'
  reboot
  ;;
 verify)
  # Disarm by restoring working disk contents even if later health checks fail.
  test -d "$p/backup"
  test ! -e /run/airdrop-test-keep
  hash "$p/backup/working.ko" "$working"
  test "$(note)" = "$newnote"
  systemctl is-active "$unit"
  systemctl stop "$unit"
  hash "$m" "$working"
  restore_guard_files
  guard_off
  baseline
  cmp /etc/owly/radio.toml "$p/backup/radio.toml"
  echo 'BOOT_PASS: candidate loaded; working module restored on disk; guard disarmed'
  ;;
 visit)
  test "$(note)" = "$newnote"; baseline
  cd "$p"; sha256sum -c SHA256SUMS
  mkdir "$p/visit"
  started=$(awk '{print $1}' /proc/uptime)
  dmesg > "$p/visit/dmesg-before.txt"
  cp -p /etc/owly/radio.toml "$p/visit/radio.toml"
  systemctl show -p ActiveState -p UnitFileState -p ExecStart owlyd.service mediashare-airdropd.service > "$p/visit/services-before.txt"
  reader=; session=0; stopped=0
  cleanup() {
   rc=$?; trap - EXIT; trap '' HUP INT TERM; set +e
   safe=1; clean=0
   if test "$session" = 1; then
    if test "$monitor_control" = 0; then vq 042c000000 || clean=1; fi
    vq 0200000100 || clean=1
    inactive || { safe=0; clean=1; }
   fi
   if test -n "$reader"; then
    kill -TERM "$reader" 2>/dev/null
    wait "$reader" || clean=1
   fi
   no_reader || clean=1
   cmp /etc/owly/radio.toml "$p/visit/radio.toml" || { clean=1; safe=0; }
   if test "$stopped" = 1 && test "$safe" = 1; then
    systemctl start owlyd.service mediashare-airdropd.service || clean=1
    systemctl is-active owlyd.service mediashare-airdropd.service || clean=1
   fi
   link36 && gateway || clean=1
   diagnostics || clean=1
   test "$safe" = 1 || echo 'RECOVERY_REQUIRED: session still owns radio; services left stopped'
   test "$rc" != 0 || rc=$clean
   echo "VISIT_EXIT=$rc CLEANUP=$clean SAFE=$safe"
   exit "$rc"
  }
  trap cleanup EXIT
  trap 'exit 130' INT
  trap 'exit 143' HUP TERM
  stopped=1
  systemctl stop mediashare-airdropd.service owlyd.service
  app_closed; no_reader; inactive; link36
  "$p/awdl-visit-capture" -t 5 -o "$p/visit/visit.raw" 2> "$p/visit/collector.txt" &
  reader=$!
  n=0
  until grep -q '^READY ' "$p/visit/collector.txt"; do
   kill -0 "$reader"; n=$((n+1)); test "$n" -lt 10; sleep 0.1
  done
  diagnostics
  session=1
  if test "$monitor_control" = 1; then vq 0201030200; else vq 0201030201; fi
  query 03 1c00020002
  test "$(printf %s "$hex" | cut -c11-12)" = 01
  test "$(printf %s "$hex" | cut -c15-16)" = 02
  test "$(printf %s "$hex" | cut -c19-20)" = 24
  permission=01
  if test "$monitor_control" = 1; then permission=00; fi
  test "$(printf %s "$hex" | cut -c37-38)" = "$permission"
  kill -0 "$reader"
  # Exactly one request, no retries/renewals/injection and no USB timing dependency.
  if test "$monitor_control" = 0; then vq 042c001400; fi
  sleep 0.5
  query 03 1c00020002
  test "$(printf %s "$hex" | cut -c33-34)" = 00
  diagnostics
  if test "$monitor_control" = 1; then
   echo 'MONITOR_CONTROL_COMPLETE: no off-channel permission or op4 command'
  else
   echo 'REQUEST_COMPLETE: arrival/return evidence must be checked offline; not an RF PASS'
  fi
  ;;
 *) echo 'usage: awdl-single-visit.sh baseline|baseline-loaded|arm|verify|visit --approved'; exit 2;;
esac
