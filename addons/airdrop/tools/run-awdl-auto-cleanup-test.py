#!/usr/bin/env python3
"""Approved A2c only: temporary auto/ICS cleanup trial; restores permanent programs.
--check runs PC syntax/policy checks only. No radio action without --approved.
"""
from pathlib import Path
import argparse, datetime, importlib.util, json, subprocess

PROJECT = Path(__file__).resolve().parents[3]
BUNDLE = PROJECT / "scratchpad/out/awdl-auto-start-retry-20261113"

SCRIPT = r'''
set -eu
p=/opt/awdl-auto-start-retry
app_closed() {
 command -v pgrep >/dev/null || return 1
 rc=0
 pgrep -x media-share >/dev/null || rc=$?
 case "$rc" in
  1) return 0 ;;
  *) printf 'STOP: Media Share app is open, or process check failed\n'; return 1 ;;
 esac
}
app_closed
printf 'START_UTC '; date -u
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
test "$(sha256sum "$m" | awk 'NR==1 {print $1}')" = 7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c
note=$(od -An -v -tx1 /sys/module/wlan_drv_gen4m_6858/notes/.note.gnu.build-id | tr -d ' \n')
printf 'LOADED_NOTE %s\n' "$note"
test "$note" = 040000001400000003000000474e5500c5cd31a688004719420b44f8d9b416d9eff8c208
state=$(busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State)
test "$state" = 's "idle"'
link=$(iw dev wlan0 link); printf '%s\n' "$link"
ap=$(printf '%s\n' "$link" | awk '/Connected to / {print $3; exit}')
freq=$(printf '%s\n' "$link" | awk '/freq:/ {print $2; exit}')
gw=$(ip -4 route show default dev wlan0 | awk 'NR==1 {print $3}')
test -n "$ap"; test -n "$freq"; test -n "$gw"
diagnostic_phase=baseline
check_gateway() {
 printf 'GATEWAY_PHASE %s\n' "$diagnostic_phase"
 result=$(ping -I wlan0 -c 3 -W 2 "$gw") || { printf '%s\n' "$result"; return 1; }; printf '%s\n' "$result"
 if test "$diagnostic_phase" != sharing; then
  printf '%s\n' "$result" | grep -Eq '3 packets transmitted, 3 (packets )?received' || return 1
  if printf '%s\n' "$result" | grep -Fq 'DUP!'; then return 1; fi
 fi
}
diagnostic_start=$(awk 'NR==1 {print $1}' /proc/uptime)
fatal() {
 if dmesg | grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}assert|disagrees about version|Unknown symbol'; then return 0; fi
 dmesg | awk -v start="$diagnostic_start" '{ t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); if (t+0 >= start) print; }' | grep -E '\[wlan\].*(WARN|ERROR)' | grep -v -E '(qmHandleRxPackets:\(RX WARN\) Mark NULL the Packet for non-interesting type|cnmTimerStartTimerList:\(CNM WARN\) Invalid NextExpiredSysTime: [0-9]+, currentSysTime: [0-9]+|soc7_0ForceEnableHostCsrIrq:\(HAL ERROR\) Polling conn_infra ID failed\. \(0xdeadfeed\)|scanSetRequestChannel:\(SCN WARN\) No channel to scan, set to full scan)$'
}
check_gateway
sleep 2
app_closed
if fatal; then printf 'STOP: diagnostic before setup\n'; exit 70; fi
test ! -e /run/systemd/system/owlyd.service.d/awdl-mvp.conf
test ! -e /run/systemd/system/mediashare-airdropd.service.d/awdl-mvp.conf
mkdir -p "$p/backup" /run/systemd/system/owlyd.service.d /run/systemd/system/mediashare-airdropd.service.d
cp -p /etc/owly/radio.toml "$p/backup/radio.toml"
test "$(sha256sum "$p/owlyd" | awk 'NR==1 {print $1}')" = 017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce
test "$(sha256sum "$p/mediashare-airdropd" | awk 'NR==1 {print $1}')" = fe4c2f6e2aeade5748c7f329be74f53486071bb5dba5e1ec8fe5730566fac088
touch "$p/backup/config-saved"
cleanup() {
 set +e
 diagnostic_phase=recovery
 recovery_rc=0
 printf 'CLEANUP_UTC '; date -u
 busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
 systemctl stop mediashare-airdropd.service || recovery_rc=1
 systemctl stop owlyd.service || recovery_rc=1
 /opt/awdl-mvp/vq wlan0 ce7 5e 05000000000000
 /opt/awdl-mvp/vq wlan0 ce7 5d 00
 cp -p "$p/backup/radio.toml" /etc/owly/radio.toml || recovery_rc=1
 rm -f /run/systemd/system/owlyd.service.d/awdl-auto.conf /run/systemd/system/mediashare-airdropd.service.d/awdl-auto.conf
 systemctl daemon-reload || recovery_rc=1
 systemctl start owlyd.service mediashare-airdropd.service || recovery_rc=1
 printf 'RESTORED_SERVICES\n'; systemctl is-active owlyd.service mediashare-airdropd.service
 systemctl show -p ExecStart owlyd.service mediashare-airdropd.service
 printf 'RESTORED_CONFIG\n'; cat /etc/owly/radio.toml
 printf 'RESTORED_WIFI\n'; iw dev wlan0 link
 printf 'RESTORED_GATEWAY\n'; check_gateway || recovery_rc=1
 sha256sum "$m" /usr/bin/owlyd /usr/bin/mediashare-airdropd
 cmp /etc/owly/radio.toml "$p/backup/radio.toml" || recovery_rc=1
 systemctl is-active owlyd.service mediashare-airdropd.service || recovery_rc=1
 if fatal; then printf 'STOP: diagnostic during cleanup\n'; recovery_rc=1; fi
 return "$recovery_rc"
}
trap 'cleanup || exit 90' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
systemctl stop mediashare-airdropd.service
systemctl stop owlyd.service
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-auto-start-retry/owlyd\n' > /run/systemd/system/owlyd.service.d/awdl-auto.conf
printf '[Service]\nExecStart=\nExecStart=/opt/awdl-auto-start-retry/mediashare-airdropd\n' > /run/systemd/system/mediashare-airdropd.service.d/awdl-auto.conf
cp "$p/radio-auto.toml" /etc/owly/radio.toml
systemctl daemon-reload
systemctl start owlyd.service mediashare-airdropd.service
printf 'RADIO_PROBE\n'
probe=$(busctl --system call io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Probe)
printf '%s\n' "$probe"
printf '%s\n' "$probe" | grep -Fq '\"presence\":\"fixed\"'
printf 'ADDON_PROBE\n'
probe=$(busctl --system call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe)
printf '%s\n' "$probe"
printf '%s\n' "$probe" | grep -Fq '\"available\":true'
printf 'SESSION_START_UTC '; date -u
busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start 'a{sv}' 3 name s 'JollaPhone2026' receive b true saveDir s '/home/defaultuser/Downloads'
printf 'ACQUIRED_LINK\n'
busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Link
printf 'LEGACY_ACTIVE\n'; /opt/awdl-mvp/vq wlan0 ce7 5e 03
diagnostic_phase=sharing
end=$(( $(date +%s) + 60 )); n=0
while test "$(date +%s)" -lt "$end"; do
 app_closed
 printf 'SAMPLE_UTC '; date -u
 current=$(iw dev wlan0 link); printf '%s\n' "$current"
 printf '%s\n' "$current" | grep -Fq "Connected to $ap "
 test "$(printf '%s\n' "$current" | awk '/freq:/ {print $2; exit}')" = "$freq"
 state=$(busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 State)
 printf '%s\n' "$state"; test "$state" = 's "up"'
 hold=$(/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000)
 printf '%s\n' "$hold"; printf '%s\n' "$hold" | grep -q '1c 00 03 00 01 00'
 if fatal; then printf 'STOP: diagnostic during session\n'; exit 71; fi
 if test $((n % 5)) -eq 0; then check_gateway; fi
 n=$((n + 1)); sleep 2
done
printf 'OBSERVATION_COMPLETE samples=%s\n' "$n"
busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop
printf 'LEGACY_STOPPED\n'; /opt/awdl-mvp/vq wlan0 ce7 5e 03
printf 'STANDALONE_STOPPED\n'; /opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000
printf 'INTERFACES_STOPPED\n'; ip -o link show
diagnostic_phase=recovery
check_gateway
if fatal; then printf 'STOP: diagnostic after stop\n'; exit 72; fi
printf 'STOCK_RX_WARNING_COUNT '; dmesg | awk -v start="$diagnostic_start" '{ t=$0; sub(/^\[[ \t]*/, "", t); sub(/\].*/, "", t); if (t+0 >= start) print; }' | grep -Fc 'qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type' || true
printf 'A2C_SCRIPT_COMPLETE\n'
'''


def check():
    subprocess.run(["sh", "-n"], input=SCRIPT, text=True, check=True)
    # Exercise the actual helper in isolation, substituting ping only.
    helper = SCRIPT.split("check_gateway() {", 1)[1].split("\ndiagnostic_start=", 1)[0]
    helper = "check_gateway() {" + helper
    cases = [
        ("baseline", 3, False, 0, True), ("baseline", 3, True, 0, False),
        ("baseline", 2, False, 0, False), ("sharing", 2, False, 0, True),
        ("sharing", 3, True, 0, True), ("sharing", 0, False, 1, False),
        ("recovery", 3, False, 0, True), ("recovery", 3, True, 0, False),
    ]
    for phase, received, duplicates, ping_status, passed in cases:
        output = f"3 packets transmitted, {received} packets received"
        if duplicates: output += " (DUP!)"
        mock = f"ping() {{ printf '%s\\n' '{output}'; return {ping_status}; }}\n"
        test = mock + helper + f"\ndiagnostic_phase={phase}; gw=example; check_gateway\n"
        result = subprocess.run(["sh", "-s"], input=test, text=True, capture_output=True)
        assert (result.returncode == 0) == passed, (phase, received, duplicates, result.stdout)
    print("PC checks PASS: shell syntax and 8 actual gateway-helper cases")
    fatal = SCRIPT.split("fatal() {", 1)[1].split("\ncheck_gateway\n", 1)[0]
    fatal = "fatal() {" + fatal
    warnings = [
        ("[ 5.0] [wlan]qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type", False),
        ("[ 5.0] [wlan]cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: 1000, currentSysTime: 1020", False),
        ("[ 5.0] [wlan]cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: invalid, currentSysTime: 1020", True),
        ("[ 5.0] [wlan]cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: 1000, currentSysTime: 1020 unexpected", True),
        ("[ 5.0] [wlan]soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed)", False),
        ("[ 5.0] [wlan]soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadcafe)", True),
        ("[ 5.0] [wlan]soc7_0ForceEnableHostCsrIrq:(HAL ERROR) Polling conn_infra ID failed. (0xdeadfeed) unexpected", True),
        ("[ 5.0] [wlan]scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan", False),
        ("[ 5.0] [wlan]scanSetRequestChannel:(SCN WARN) No channel to scan, set to full scan unexpected", True),
        ("[ 5.0] [wlan]other:(RX WARN) unexpected", True),
        ("[ 5.0] [wlan]priv_driver_cmds:(REQ WARN) Cmd failed, status:-95", True),
        ("[ 5.0] firmware assert: stopped", True),
        ("[ 5.0] [wlan]ics:(ICS ERROR) failed", True),
    ]
    for warning, stops in warnings:
        test = "dmesg() { printf '%s\\n' '" + warning + "'; }\n" + fatal + "\ndiagnostic_start=0; fatal\n"
        result = subprocess.run(["sh", "-s"], input=test, text=True, capture_output=True)
        assert (result.returncode == 0) == stops, (warning, result.stdout)
    print("PC checks PASS: 13 actual diagnostic-filter cases")
    app = "app_closed() {" + SCRIPT.split("app_closed() {", 1)[1].split("\napp_closed\n", 1)[0]
    for status, passed in [(0, False), (1, True), (2, False)]:
        mock = f"pgrep() {{ return {status}; }}\n"
        result = subprocess.run(["sh", "-s"], input=mock+app+"\napp_closed\n", text=True, capture_output=True)
        assert (result.returncode == 0) == passed, (status, result.stdout)
    print("PC checks PASS: 3 app-presence policy cases")




def main(script=SCRIPT, experiment="awdl-auto-a2c", complete_marker="A2C_SCRIPT_COMPLETE", checker=check):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--approved", action="store_true")
    parser.add_argument("--reuse-stage", action="store_true", help="Revalidate existing staged bundle instead of creating a new stage")
    parser.add_argument("--usb", default="enxba369ab36e0c")
    args = parser.parse_args()
    checker()
    if args.check: return
    if not args.approved: parser.error("Obtain approval for this experiment, then pass --approved")
    spec = importlib.util.spec_from_file_location("e0", PROJECT / "addons/airdrop/tools/collect-awdl-readonly.py")
    e0 = importlib.util.module_from_spec(spec); spec.loader.exec_module(e0)
    evidence = PROJECT / "scratchpad/out" / (experiment + "-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ"))
    evidence.mkdir()
    def remote(name, command, timeout=30):
        result = subprocess.run(e0.ssh(args.usb) + ["sh", "-s"], input=command, text=True, capture_output=True, timeout=timeout)
        (evidence / name).write_text(result.stdout + "\n" + result.stderr)
        return result
    with (evidence / "local-hashes.txt").open("w") as log:
        subprocess.run(["sha256sum", "-c", "SHA256SUMS"], cwd=BUNDLE, stdout=log, check=True)
    result = remote("kernel-before.txt", "dmesg\n")
    if result.returncode: raise RuntimeError(result.stderr)
    if not args.reuse_stage:
        result = remote("stage-create.txt", "set -eu\ntest ! -e /opt/awdl-auto-start-retry\nmkdir /opt/awdl-auto-start-retry\n")
        if result.returncode: raise RuntimeError("Stage exists or creation failed; inspect before reuse")
        archive = subprocess.run(["tar", "-C", str(BUNDLE), "-cf", "-", "."], capture_output=True, check=True)
        subprocess.run(e0.ssh(args.usb) + ["tar", "-C", "/opt/awdl-auto-start-retry", "-xf", "-"], input=archive.stdout, check=True)
    result = remote("stage-hashes.txt", "set -eu\ncd /opt/awdl-auto-start-retry\nsha256sum -c SHA256SUMS\n")
    if result.returncode: raise RuntimeError("Staged hash check failed")
    (evidence / "controller.py").write_bytes(Path(__file__).read_bytes())
    (evidence / "remote-script.sh").write_text(script)
    result = remote("session.txt", script, 150)
    for name, command in [("kernel-after.txt", "dmesg\n"), ("journal.txt", "journalctl -u owlyd.service -u mediashare-airdropd.service -b --no-pager -n 900\n")]:
        remote(name, command)
    state = dict(exit_code=result.returncode, observation_complete="OBSERVATION_COMPLETE" in result.stdout,
                 script_complete=complete_marker in result.stdout, mac_observation="needs owner observation")
    (evidence / "state.json").write_text(json.dumps(state, indent=2) + "\n")
    print("Evidence:", evidence, "exit:", result.returncode)
    raise SystemExit(result.returncode)

if __name__ == "__main__": main()
