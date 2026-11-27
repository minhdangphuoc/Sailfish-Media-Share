#!/bin/sh
# Phone-side steps for installing the 0031 PN hardening module over the installed 0030.
# Every phase needs its own owner approval and is never run by --check.
#
#   preflight  read-only: confirm the phone is in the expected 0030 state
#   install    atomic on-disk replacement; keeps the old module; no reboot, no rollback
#   verify     read-only, after the separately approved reboot
#   restore    put the saved 0027 module back on disk (no reboot, no unload)
#
# No service, radio, config or program changes. The running module is never touched.
set -eu
test "$#" = 2 && test "$2" = --approved || { echo 'Separate owner approval required'; exit 2; }
phase=$1
p=/opt/awdl-fix-0031
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
old=d40b83143b9885c2bbd8eedf70451717aa4b917f138a76d2da26251300844104
new=da261a330c6f6d6fec74eebc1249cdedf198a09a70ea96cc8a1a17d15624079e
oldnote=040000001400000003000000474e55006fb4264346d764410887d383b5d7977c6d55412d
newnote=040000001400000003000000474e55005a4446a26c3b064dd87cf5eb47e43d3fe1b94d8e
programs='/usr/bin/media-share /usr/bin/mediashare-airdropd /usr/bin/owlyd /etc/owly/radio.toml'
hash() { test "$(sha256sum "$1" | cut -d ' ' -f1)" = "$2"; }
loaded() { od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n'; }
common() {
 test "$(id -u)" = 0
 test "$(uname -r)" = 6.12.38-4k
 test -f "$m"; test ! -L "$m"
}
services_active() {
 test "$(systemctl is-active mediashare-airdropd.service)" = active
 test "$(systemctl is-active owlyd.service)" = active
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
roles_off() {
 # Same read-only op6 query the earlier boot checks used: monitor and RF role off.
 reply=$(/opt/awdl-mvp/vq wlan0 ce7 5e 0602000000) || return 1
 printf '%s\n' "$reply" | grep -Fq 'ack: 0 (ok)' || return 1
 hex=$(printf '%s\n' "$reply" | sed -n '/^[0-9a-f][0-9a-f] /p' | tr -d ' \n')
 test "${#hex}" = 88 || return 1
 test "$(printf %s "$hex" | cut -c1-10)" = 2c00040001 || return 1
 test "$(printf %s "$hex" | cut -c11-12)" = 00 || return 1
 test "$(printf %s "$hex" | cut -c21-22)" = 00
}
case "$phase" in
 preflight)
  common
  date; cat /proc/sys/kernel/random/boot_id; uname -r
  hash "$m" "$old"
  test "$(loaded)" = "$oldnote"
  services_active
  app_closed
  no_reader
  roles_off
  sha256sum $programs
  iw dev wlan0 link || true
  echo PREFLIGHT_PASS_0030_LOADED_AND_ON_DISK
  ;;
 install)
  common
  test -d "$p"
  hash "$p/candidate.ko" "$new"
  hash "$m" "$old"
  test "$(loaded)" = "$oldnote"
  test ! -e "$p/prior-on-disk.ko"
  test ! -e "$m.0031-next"
  app_closed
  no_reader
  cp -a "$m" "$p/prior-on-disk.ko"
  hash "$p/prior-on-disk.ko" "$old"
  sha256sum $programs > "$p/unchanged.sha256"
  trap 'rm -f "$m.0031-next"' EXIT
  cp -a "$m" "$m.0031-next"
  cat "$p/candidate.ko" > "$m.0031-next"
  hash "$m.0031-next" "$new"
  sync
  mv -T "$m.0031-next" "$m"
  sync
  hash "$m" "$new"
  test "$(loaded)" = "$oldnote"
  sha256sum -c "$p/unchanged.sha256"
  echo INSTALL_0031_PASS_PENDING_REBOOT
  ;;
 verify)
  common
  date; cat /proc/sys/kernel/random/boot_id; uname -r
  hash "$m" "$new"
  test "$(loaded)" = "$newnote"
  sha256sum -c "$p/unchanged.sha256"
  services_active
  roles_off
  iw dev wlan0 link || true
  echo VERIFY_0031_PASS_LOADED_AND_ON_DISK
  ;;
 restore)
  common
  hash "$p/prior-on-disk.ko" "$old"
  test ! -e "$m.0031-restore"
  trap 'rm -f "$m.0031-restore"' EXIT
  cp -a "$m" "$m.0031-restore"
  cat "$p/prior-on-disk.ko" > "$m.0031-restore"
  hash "$m.0031-restore" "$old"
  sync
  mv -T "$m.0031-restore" "$m"
  sync
  hash "$m" "$old"
  echo RESTORE_0030_ON_DISK_PASS_REBOOT_NEEDS_APPROVAL
  ;;
 *) echo 'usage: awdl-0031-install.sh preflight|install|verify|restore --approved' >&2; exit 2 ;;
esac
