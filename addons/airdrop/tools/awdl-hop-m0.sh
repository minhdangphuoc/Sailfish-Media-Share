#!/bin/sh
# Phone-side M0 controller (docs/airdrop-offchannel-hopping-design-20261118.md).
# Each phase needs its own explicit approval; never invoked by --check.
#   baseline  read-only identity/state check (driver 0032, router link, services)
#   run       visit window then paired control window; always cleans up
# The run phase is launched detached by the PC controller and owns its cleanup
# (own trap), so a lost USB link or PC does not leave the radio session open.
set -eu
test "$#" -ge 2 && test "${2:-}" = --approved || { echo 'Separate owner approval required'; exit 2; }
# Optional window parameters after --approved: --dwell-ms N --interval-ms N --visits N.
p=/opt/awdl-hop-m0
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
unit=airdrop-boot-test-rollback.service
hook=/etc/systemd/system/sysinit.target.wants/$unit
vermagic=6.12.38-4k
# Driver 0032: Build ID 6051cbac1220f8cff2c3883ec6787bf8b00f94bd, module file hash.
module=3d9415bef065cfb759fccdd460bd6d56c1219f609b2b1d2a88bd2b40224f92a1
newnote=040000001400000003000000474e55006051cbac1220f8cff2c3883ec6787bf8b00f94bd
# Window parameters (design M0 default): 28 requests of 100 ms to channel 44, one per second,
# inside the 30 s of the bounded collector (its hard limit is 30 s). M0b overrides them with
# --dwell-ms/--interval-ms/--visits; limits are the driver's (dwell 20..250 ms, home time
# between visits >= max(dwell, 50 ms)) plus the collector's 28 s of usable capture.
dwell=100
interval=1000
visits=28
visits_set=0
param_fail() { echo "REFUSED: $*"; exit 2; }
isint() { case "$1" in ''|*[!0-9]*) return 1;; esac; test "${#1}" -le 6; }
parse_params() {
 while test "$#" -gt 0; do
  test "$#" -ge 2 || param_fail "missing value for $1"
  case "$1" in
   --dwell-ms) dwell=$2;;
   --interval-ms) interval=$2;;
   --visits) visits=$2; visits_set=1;;
   *) param_fail "unknown option $1";;
  esac
  shift 2
 done
 isint "$dwell" && isint "$interval" && isint "$visits" || param_fail 'parameters must be integers'
 test "$dwell" -ge 20 && test "$dwell" -le 250 || param_fail 'dwell-ms must be 20..250'
 floor=$((dwell + 150)); test "$floor" -ge 250 || floor=250
 test "$interval" -ge "$floor" || param_fail "interval-ms must be >= $floor (max(dwell+150, 250))"
 homemin=$dwell; test "$homemin" -ge 50 || homemin=50
 test $((interval - dwell)) -ge "$homemin" || param_fail "interval-ms must leave home time >= $homemin ms after the dwell"
 test "$interval" -le 28000 || param_fail 'interval-ms must be <= 28000'
 # The collector captures 30 s: the visits must fit in 28 s of it.
 maxvisits=$((28000 / interval)); test "$maxvisits" -le 60 || maxvisits=60
 if test "$visits_set" = 0 && test "$visits" -gt "$maxvisits"; then visits=$maxvisits; fi
 test "$visits" -ge 1 && test "$visits" -le "$maxvisits" || param_fail "visits must be 1..$maxvisits for interval-ms $interval"
}
if test "$#" -ge 2; then shift 2; parse_params "$@"; else parse_params; fi
# op4 payload (gl_vendor.c awdl_offchan_ctrl): [u8 channel][u8 0][le16 dwell_ms], exactly 4 bytes.
# Channel 44 (2c), pad 00, dwell little-endian (100 ms = 64 00). Any other length or a non-zero
# pad byte is -EINVAL. Derived values: request bytes, wait before the home-state check
# (dwell + 100 ms, at least min(400, interval - 150) ms: 400 ms by default, always shorter than
# the interval), window length, ping count (10/s for the whole window plus 2 s margin).
derive_params() {
 visit=$(printf '042c00%02x%02x' $((dwell % 256)) $((dwell / 256)))
 wait_ms=$(( interval - 150 )); test "$wait_ms" -le 400 || wait_ms=400
 test "$wait_ms" -ge $((dwell + 100)) || wait_ms=$((dwell + 100))
 wait_s=$(awk -v m="$wait_ms" 'BEGIN{printf "%.3f", m/1000}')
 window_ms=$((visits * interval))
 ping_count=$(( (window_ms + 99) / 100 + 20 ))
 ping_limit=$(( (ping_count + 9) / 10 + 5 ))
}
derive_params
hash() { test "$(sha256sum "$1" | awk '{print $1}')" = "$2"; }
hash_any() { f=$1; shift; h=$(sha256sum "$f" | awk '{print $1}'); for x in "$@"; do test "$h" = "$x" && return 0; done; return 1; }
note() { od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n'; }
le32() { printf %s "$hex" | cut -c"$1-$(($1+7))" | awk '{print "0x" substr($0,7,2) substr($0,5,2) substr($0,3,2) substr($0,1,2)}'; }
now_up() { awk '{print $1}' /proc/uptime; }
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
roles_off() {
 # Read-only op6 query: monitor and RF role off.
 reply=$(vq 0602000000) || return 1
 printf '%s\n' "$reply" | grep -Fq 'ack: 0 (ok)' || return 1
 rhex=$(printf '%s\n' "$reply" | sed -n '/^[0-9a-f][0-9a-f] /p' | tr -d ' \n')
 test "${#rhex}" = 88 || return 1
 test "$(printf %s "$rhex" | cut -c1-10)" = 2c00040001 || return 1
 test "$(printf %s "$rhex" | cut -c11-12)" = 00 || return 1
 test "$(printf %s "$rhex" | cut -c21-22)" = 00
}
link36() {
 link=$(iw dev wlan0 link); printf '%s\n' "$link"
 printf '%s\n' "$link" | grep -Fq 'Connected to 28:d1:27:5a:70:a8 ' || return 1
 freq=$(printf '%s\n' "$link" | awk '/freq:/ {print $2; exit}')
 case "$freq" in 5180|5180.0|5825|5825.0) ;; *) return 1;; esac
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
 test ! -e /run/airdrop-test-keep || return 1
 state=$(systemctl is-active "$unit" 2>/dev/null || true)
 case "$state" in inactive|unknown) ;; *) return 1;; esac
}
app_closed() {
 rc=0; pgrep -x media-share >/dev/null || rc=$?
 test "$rc" = 1
}
no_reader() {
 test -c /dev/fw_log_ics || return 1
 rc=0
 users=$(fuser /dev/fw_log_ics 2>&1) || rc=$?
 test "$rc" = 1 && test -z "$users"
}
# Kernel log time (local_clock) stops in suspend, /proc/uptime does not, so a window start
# must be the timestamp of the newest dmesg line, never now_up.
klog_mark() { dmesg | tail -n 1 | awk '{t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); print t+0}'; }
fatal_since() {
 dmesg | awk -v start="$1" '{t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); if(t+0>=start) print}' \
  | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|assert|firmware.{0,60}reset'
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
# Longest run of unanswered 10/s pings. $1 = log, $2 = packets sent so far; the last
# two are still in flight and not counted. Prints the run length.
ping_burst() {
 awk -v sent="$2" '
  /(^|[ ])(icmp_)?seq=[0-9]+/ && !/no answer/ { match($0, /(icmp_)?seq=[0-9]+/); w=substr($0, RSTART, RLENGTH); sub(/^(icmp_)?seq=/, "", w); s=w+0; if ($0 !~ /icmp_seq=/) s=s+1; got[s]=1; if (s>max) max=s }
  END { top=sent-2; if (top<max) top=max; run=0; best=0
        for (i=1; i<=top; i++) { if (got[i]) run=0; else { run++; if (run>best) best=run } }
        print best }' "$1"
}
baseline() {
 command -v pgrep; command -v fuser
 test "$(id -u)" = 0
 test "$(uname -r)" = "$vermagic"
 # The phone has busybox ping, which accepts -i 0.1 (as root); its lines read seq=N from 0.
 ping -c 1 -W 2 -w 3 127.0.0.1 >/dev/null
 hash /opt/awdl-mvp/vq 2a881645e5e4dc891b8cfd42eb765bb8672c16ca364c3c87fc4fd7d75fa8ea56
 hash "$m" "$module"
 test "$(note)" = "$newnote"
 # Program identities as installed with driver 0032 (original and 16/18 Nov add-on builds).
 hash /usr/bin/owlyd 017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce
 hash_any /usr/bin/mediashare-airdropd 3122a9d5808c2ede659c2240c895d2f60104a8bd897898f5ba45873748f8703c f9909236ab9b496f583803b93082f84e77d0d4599f7351ed26529d5c9d9003ca 85dcfac7ec6b95a61079488be4bda30c95a229b9424dde70a9d02d8dea1f475a
 systemctl is-active owlyd.service mediashare-airdropd.service
 test "$(busctl --system --timeout=5 get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State)" = 's "idle"'
 app_closed
 guard_off
 inactive
 roles_off
 interfaces_idle
 link36; gateway
 ! fatal_since 0
}
# A finished child stays a zombie until waited for, so kill -0 alone cannot show it is gone.
alive() { st=$(sed -n 's/^State:[[:space:]]*\(.\).*/\1/p' "/proc/$1/status" 2>/dev/null); test -n "$st" && test "$st" != Z && test "$st" != X; }
abort() { echo "ABORT: $*"; exit 1; }
# One 30 s window. $1 = name, $2 = 1 visits allowed (and requested) / 0 control.
# Same loop, ping and collector in both; the control sends no op4.
window() {
 name=$1; allow=$2
 cur=$p/run/$name
 mkdir "$cur"
 wstart=$(now_up); kstart=$(klog_mark)
 dmesg > "$cur/dmesg-before.txt"
 : > "$cur/requests.tsv"; : > "$cur/status.tsv"
 echo "WINDOW_START $name visits_allowed=$allow uptime=$wstart"
 "$p/awdl-visit-capture" -t 30 -o "$cur/capture.raw" 2> "$cur/collector.txt" &
 reader=$!
 n=0
 until grep -q '^READY ' "$cur/collector.txt"; do
  alive "$reader" || abort 'reader gone before ready'
  n=$((n+1)); test "$n" -lt 20 || abort 'reader not ready'; sleep 0.1
 done
 session=1; vis_on=$allow
 if test "$allow" = 1; then vq 0201050201 || abort 'session start refused'; else vq 0201050200 || abort 'session start refused'; fi
 query 03 1c00020002 >/dev/null || abort 'status query failed'
 vis0=$(( $(le32 41) )); wd0=$(( $(le32 49) ))
 pstart=$(now_up)
 ping -I wlan0 -i 0.1 -c "$ping_count" -W 1 -w "$ping_limit" 192.168.31.1 > "$cur/ping.txt" 2>&1 &
 pinger=$!
 accepted=0; refused=0; refused_run=0; i=1
 while test "$i" -le "$visits"; do
  target=$(awk -v s="$pstart" -v i="$i" -v iv="$interval" 'BEGIN{printf "%.3f", s+(i-1)*iv/1000}')
  now=$(now_up)
  delay=$(awk -v t="$target" -v n="$now" 'BEGIN{d=t-n; if(d<0)d=0; printf "%.2f", d}')
  sleep "$delay"
  alive "$reader" || abort 'reader gone'
  before=$(now_up)
  if test "$allow" = 1; then
   rc=0; out=$(vq "$visit" 2>&1) || rc=$?
   if test "$rc" = 0; then printf '%s\n' "$out" | grep -Fq 'ack: 0 (ok)' || rc=1; fi
   ack=$(printf '%s\n' "$out" | grep -m1 '^ack:' || echo 'ack: none')
   after=$(now_up)
   if test "$rc" = 0; then
    accepted=$((accepted+1)); refused_run=0; kind=request
   else
    refused=$((refused+1)); refused_run=$((refused_run+1)); kind=refused
   fi
  else
   rc=0; after=$before; kind=control; ack=-
  fi
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$i" "$before" "$after" "$rc" "$kind" "$ack" >> "$cur/requests.tsv"
  sleep "$wait_s"
  # Lease renewal, then the strict state check: home again, counters as expected.
  if test "$allow" = 1; then vq 0201050201 >/dev/null || abort 'session renew failed'; else vq 0201050200 >/dev/null || abort 'session renew failed'; fi
  query 03 1c00020002 >/dev/null || abort 'status query failed'
  up=$(now_up)
  test "$(printf %s "$hex" | cut -c11-12)" = 01 || abort 'unexpected op state: session not active'
  test "$(printf %s "$hex" | cut -c15-16)" = 02 || abort 'unexpected op state: rx format'
  case "$(printf %s "$hex" | cut -c19-20)" in 24|a5) ;; *) abort 'unexpected op state: channel';; esac
  test "$(printf %s "$hex" | cut -c37-38)" = "0$allow" || abort 'unexpected op state: permission'
  vstate=$(printf %s "$hex" | cut -c33-34)
  test "$vstate" = 00 || abort "unexpected op state: visit state $vstate ${wait_ms} ms after request"
  nvis=$(( $(le32 41) - vis0 )); nwd=$(( $(le32 49) - wd0 ))
  printf '%s\t%s\t%s\t%s\t%s\n' "$i" "$up" "$vstate" "$nvis" "$nwd" >> "$cur/status.tsv"
  test "$nvis" = "$accepted" || abort "unexpected op state: visit counter $nvis, accepted $accepted"
  test "$nwd" = 0 || abort 'unexpected op state: watchdog return'
  test "$refused_run" -lt 2 || abort 'two refusals in a row'
  link36 >/dev/null || abort 'lost association'
  sent=$(awk -v a="$pstart" -v b="$up" -v c="$ping_count" 'BEGIN{n=int((b-a)*10); if(n>c)n=c; print n}')
  burst=$(ping_burst "$cur/ping.txt" "$sent")
  test "$burst" -le 3 || abort "ping loss burst $burst in a row"
  if fatal_since "$kstart"; then abort 'kernel BUG/assert/firmware assert'; fi
  echo "VISIT $i rc=$rc $ack state=$vstate visits=$nvis ping_burst=$burst"
  i=$((i+1))
 done
 wait "$pinger" || :
 pinger=
 wait "$reader" || abort 'reader ended with error'
 reader=
 if test "$allow" = 1; then vq 042c000000 || abort 'cancel failed'; fi
 vq 0200000100 || abort 'session stop failed'
 inactive || abort 'session still owns radio'
 session=0; vis_on=0
 dmesg > "$cur/dmesg-after.txt"
 grep 'packet loss' "$cur/ping.txt" || :
 echo "WINDOW_END $name accepted=$accepted refused=$refused"
}
case "${1:-}" in
 baseline)
  baseline
  echo BASELINE_PASS
  ;;
 run)
  baseline
  cd "$p"; sha256sum -c SHA256SUMS
  mkdir "$p/run"
  printf 'dwell_ms=%s\ninterval_ms=%s\nvisits=%s\nvisit_hex=%s\nwait_ms=%s\nwindow_ms=%s\nping_count=%s\n' \
   "$dwell" "$interval" "$visits" "$visit" "$wait_ms" "$window_ms" "$ping_count" > "$p/run/params.txt"
  echo "PARAMS dwell_ms=$dwell interval_ms=$interval visits=$visits visit=$visit wait_ms=$wait_ms ping_count=$ping_count"
  since=$(klog_mark)
  cp -p /etc/owly/radio.toml "$p/run/radio.toml"
  systemctl show -p ActiveState -p UnitFileState -p ExecStart owlyd.service mediashare-airdropd.service > "$p/run/services-before.txt"
  reader=; pinger=; session=0; vis_on=0; stopped=0; cur=$p/run
  cleanup() {
   rc=$?; trap - EXIT; trap '' HUP INT TERM; set +e
   safe=1; clean=0
   if test -n "$pinger"; then kill -TERM "$pinger" 2>/dev/null; wait "$pinger"; fi
   if test "$session" = 1; then
    if test "$vis_on" = 1; then vq 042c000000 || clean=1; fi
    vq 0200000100 || clean=1
    inactive || { safe=0; clean=1; }
   fi
   if test -n "$reader"; then
    kill -TERM "$reader" 2>/dev/null
    wait "$reader" || clean=1
   fi
   no_reader || clean=1
   cmp /etc/owly/radio.toml "$p/run/radio.toml" || { clean=1; safe=0; }
   if test "$stopped" = 1 && test "$safe" = 1; then
    systemctl start owlyd.service mediashare-airdropd.service || clean=1
    systemctl is-active owlyd.service mediashare-airdropd.service || clean=1
   fi
   link36 && gateway || clean=1
   dmesg > "$p/run/dmesg-final.txt"
   if fatal_since "$since"; then echo 'FATAL_KERNEL_MESSAGE'; clean=1; fi
   test "$safe" = 1 || echo 'RECOVERY_REQUIRED: session still owns radio; services left stopped'
   test "$rc" != 0 || rc=$clean
   echo "HOP_EXIT=$rc CLEANUP=$clean SAFE=$safe"
   exit "$rc"
  }
  trap cleanup EXIT
  trap 'exit 130' INT
  trap 'exit 143' HUP TERM
  stopped=1
  systemctl stop mediashare-airdropd.service owlyd.service
  app_closed; no_reader; inactive; link36
  window visit 1
  sleep 8
  link36 >/dev/null; gateway >/dev/null
  window control 0
  echo 'RUN_COMPLETE: evidence must be analysed on the PC; not an RF verdict'
  ;;
 *) echo 'usage: awdl-hop-m0.sh baseline|run --approved [--dwell-ms N --interval-ms N --visits N]'; exit 2;;
esac
