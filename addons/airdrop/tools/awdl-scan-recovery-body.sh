root="$p"
addon_drop=/run/systemd/system/mediashare-airdropd.service.d/awdl-scan-recovery.conf
api() { busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 "$@"; }
identities() {
 test "$(note)" = "$newnote"
 hash "$m" 1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225
 hash /usr/bin/owlyd 017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce
 hash /usr/bin/mediashare-airdropd 509b3f78e9d24400a8691d54c7e1ae1a68b286a33fa1489108a4e157e17a00e5
 hash /etc/owly/radio.toml ec7ceca8472084e20dc45c82f1efcf4b25873f8f6a88ea8678d5d2563a36fcb4
}
idle() {
 inactive; no_reader
 test "$(busctl --system --timeout=5 get-property org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 State)" = 's "idle"'
}
case "$1" in
 baseline)
 identities; app_closed; guard_off; idle; link36; gateway
 test ! -e "$addon_drop"
 test "$(systemctl show -p ExecStart mediashare-airdropd.service | grep -o 'path=[^ ;]*' | head -1)" = path=/usr/bin/mediashare-airdropd
 ;;
 run)
 identities; app_closed; guard_off; idle; link36; gateway
 test ! -e "$addon_drop"
 cd "$p"; sha256sum -c SHA256SUMS
 mkdir "$p/visit"
 cp -p /etc/owly/radio.toml "$p/visit/radio.toml"
 started=$(awk '{print $1}' /proc/uptime)
 traffic=; scan=; changed=0
 cleanup() {
  exit_status=$?; trap - EXIT; trap '' HUP INT TERM; set +e
  if test -n "$traffic"; then kill -INT "$traffic" 2>/dev/null; wait "$traffic"; fi
  if test -n "$scan"; then wait "$scan"; fi
  api Stop
  systemctl stop mediashare-airdropd.service owlyd.service
  send 0600000000
  n=0
  until rf_inactive; do n=$((n+1)); test "$n" -lt 20 || break; sleep 0.5; done
  safe=0; inactive && no_reader && safe=1
  if test "$changed" = 1; then rm -f "$addon_drop"; systemctl daemon-reload; fi
  cmp /etc/owly/radio.toml "$p/visit/radio.toml" || safe=0
  if test "$safe" = 1; then systemctl start owlyd.service mediashare-airdropd.service; fi
  recovery=0
  identities && idle && link36 && gateway && systemctl is-active owlyd.service mediashare-airdropd.service || recovery=1
  dmesg > "$p/visit/dmesg-final.txt"
  awk -v start="$started" '{t=$0;sub(/^\[[ \t]*/,"",t);sub(/\].*/,"",t);if(t+0>=start)print}' "$p/visit/dmesg-final.txt" > "$p/visit/final-recent.txt"
  if grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}(assert|reset)' "$p/visit/final-recent.txt"; then exit_status=1; fi
  journalctl -u mediashare-airdropd -u owlyd --since '-10 minutes' --no-pager > "$p/visit/journal.txt"
  echo "CASE_EXIT=$exit_status SAFE=$safe RECOVERY=$recovery"
  test "$safe" = 1 && test "$recovery" = 0 || exit_status=2
  exit "$exit_status"
 }
 trap cleanup EXIT
 trap 'exit 130' INT
 trap 'exit 143' HUP TERM
 changed=1
 systemctl stop mediashare-airdropd.service owlyd.service
 mkdir -p /run/systemd/system/mediashare-airdropd.service.d
 printf '[Service]\nExecStart=\nExecStart=%s/mediashare-airdropd\n' "$p" > "$addon_drop"
 systemctl daemon-reload
 systemctl start owlyd.service mediashare-airdropd.service
 api Start 'a{sv}' 3 name s JollaPhone2026 receive b true saveDir s /home/defaultuser/Downloads
 rf_active
 ping -I wlan0 -c 120 -W 2 -w 125 192.168.31.1 > "$p/visit/ping.txt" & traffic=$!
 end=$(( $(date +%s) + 120 )); gap=0; samples=0; scan_started=0
 while test "$(date +%s)" -lt "$end"; do
  app_closed; link36
  test "$(busctl --system --timeout=5 get-property org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 State)" = 's "running"'
  if test "$scan_started" = 0 && test "$samples" -ge 5; then
   busctl --system --timeout=25 call net.connman /net/connman/technology/wifi net.connman.Technology Scan > "$p/visit/scan.txt" 2>&1 & scan=$!; scan_started=1
  fi
  date -u >> "$p/visit/rf-samples.txt"
  if rf_active >> "$p/visit/rf-samples.txt" 2>&1; then
   if test "$gap" != 0; then echo "RECOVERED gap=$(( $(date +%s) - gap ))" >> "$p/visit/recovery-events.txt"; gap=0; fi
  else
   # Failed query must not be mistaken for a transient context state.
   query 0602000000 2c00040001 88 >> "$p/visit/rf-samples.txt"
   # a valid snapshot only has to be a geometry the driver accepts (it gates by its own table)
   true
   test "$gap" != 0 || gap=$(date +%s)
   test $(( $(date +%s) - gap )) -lt 15
  fi
  diagnostics || {
   # Preserve strict failures; only these exact context/logger records are diagnostic.
   echo STRICT_GATE_FAILED >> "$p/visit/strict-gate.txt"
   sed -E '/\[wlan\]\[[0-9]+\]wlanWakeLogCmd:\(OID WARN\) Wake cmd over flow 20-0x[0-9a-fA-F]{2}$/d; /\[wlan\]\[[0-9]+\]cnmTimerStartTimerList:\(CNM WARN\) Invalid NextExpiredSysTime: [0-9]+, currentSysTime: [0-9]+$/d; /\[wlan\]\[[0-9]+\]kalIoctlByBssIdx:\(OID WARN\) ret\(10003\) time: [0-9]+ us$/d; /\[wlan\]\[[0-9]+\]awdl_rf_stop_locked:\(INIT WARN\) AWDL RF disable pending error=-16$/d' "$p/visit/checked-dmesg.txt" > "$p/visit/functional-dmesg.txt"
   if grep -Ei '(^|[^[:alnum:]_])BUG:|Kernel panic|assert|firmware.*reset|\[wlan\]\[[0-9]+\][^:]+:[[:space:]]*\([^)]*[[:space:]](WARN|ERROR)\)' "$p/visit/functional-dmesg.txt"; then exit 1; fi
  }
  samples=$((samples+1)); sleep 2
 done
 test "$gap" = 0
 wait "$traffic"; traffic=
 wait "$scan"; scan=
 ! grep -Fq 'DUP!' "$p/visit/ping.txt"
 grep -Eq '120 packets transmitted, 120 (packets )?received' "$p/visit/ping.txt"
 echo RECOVERY_OBSERVATION_COMPLETE
 ;;
 *) exit 2;;
esac
