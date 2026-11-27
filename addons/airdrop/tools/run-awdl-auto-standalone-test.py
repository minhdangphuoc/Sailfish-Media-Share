#!/usr/bin/env python3
"""A3: approved disconnected auto-mode regression; --check is PC-only.
After cleanup the owner reconnects Wi-Fi for a separate recovery check.
"""
from pathlib import Path
import importlib.util
import subprocess

spec = importlib.util.spec_from_file_location(
    "connected", Path(__file__).with_name("run-awdl-auto-cleanup-test.py"))
connected = importlib.util.module_from_spec(spec)
spec.loader.exec_module(connected)


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Connected controller changed; review A3 adaptation: " + old[:60])
    return text.replace(old, new, 1)


DISCONNECTED = r'^[[:space:]]*Not connected\.?[[:space:]]*$'
ACTIVE = r'1c 00 03 00 01 0[12] (2c|95|06)'
HOLD_CHECK = r'''hold_active() {
 printf '%s\n' "$1" | grep -Eq "1c 00 03 00 01 0[12] $channel_hex"
}
''' 


def standalone_script():
    script = connected.SCRIPT
    script = replace_once(script, r"set to full scan)$'", r"set to full scan|kalIoctlByBssIdx:\(OID WARN\) ret\(10003\) time: [0-9]+ us)$'")
    start = script.index("ap=$(printf")
    end = script.index("diagnostic_phase=baseline", start)
    script = script[:start] + "printf '%s\\n' \"$link\" | grep -Eq '" + DISCONNECTED + "'\n" + script[end:]
    script = replace_once(script, "check_gateway\nsleep 2", "sleep 2")
    script = replace_once(script, " printf 'RESTORED_GATEWAY\\n'; check_gateway || recovery_rc=1",
                          " printf 'RESTORED_LINK_ONLY\\n'; iw dev wlan0 link")
    script = replace_once(script, r'\"presence\":\"fixed\"', r'\"presence\":\"standalone\"')
    role_check = r"""printf '%s\n' "$probe" | grep -Fq '\"presence\":\"standalone\"'"""
    script = replace_once(script, role_check, role_check + r"""
printf '%s\n' "$probe" | grep -Fq '\"associated\":false'""")
    script = replace_once(script, r"time: [0-9]+ us)$'", r"time: [0-9]+ us|mtk_cfg80211_sched_scan_start:\(SCN ERROR\) No match sets\. No need to do sched scan)$'")
    script = replace_once(script, r"No need to do sched scan)$'", r"No need to do sched scan|qmProcessBarFrame:\(QM WARN\) QM: \(Warning\) BAR for a NULL STA_REC, ucStaRecIdx = 254)$'")
    acquired = 'busctl --system get-property io.github.t4t5.Owly /io/github/t4t5/Owly io.github.t4t5.Owly.Radio1 Link'
    script = replace_once(script, acquired, 'acquired=$(' + acquired + ')\nprintf \'%s\\n\' "$acquired"\nprintf \'%s\\n\' "$acquired" | grep -Fq \'"managed_monitor" b true\'')
    old = ''' printf '%s\n' "$current" | grep -Fq "Connected to $ap "
 test "$(printf '%s\n' "$current" | awk '/freq:/ {print $2; exit}')" = "$freq"'''
    # The shell script contains literal backslash-n in printf formats.
    old = old.replace("%s\n", "%s\\n")
    script = replace_once(script, old, " printf '%s\\n' \"$current\" | grep -Eq '" + DISCONNECTED + "'")
    script = replace_once(script, "grep -q '1c 00 03 00 01 00'", 'hold_active "$hold"')
    script = replace_once(script, ' if test $((n % 5)) -eq 0; then check_gateway; fi\n', '')
    script = replace_once(script, "diagnostic_phase=recovery\ncheck_gateway", "diagnostic_phase=recovery\nprintf 'OWNER_RECONNECT_REQUIRED\\n'")
    script = script.replace("A2C_SCRIPT_COMPLETE", "A3_SCRIPT_COMPLETE")
    # Assert ownership and stopped state, not just printed diagnostic output.
    script = replace_once(script, "printf 'LEGACY_ACTIVE\\n'; /opt/awdl-mvp/vq wlan0 ce7 5e 03",
        "legacy=$(/opt/awdl-mvp/vq wlan0 ce7 5e 03)\nprintf 'LEGACY_MONITOR_INACTIVE\\n%s\\n' \"$legacy\"\nprintf '%s\\n' \"$legacy\" | grep -q '1c 00 02 00 02 00'")
    script = replace_once(script, "printf 'STANDALONE_STOPPED\\n'; /opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000",
        "stopped=$(/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000)\nprintf 'STANDALONE_STOPPED\\n%s\\n' \"$stopped\"\nprintf '%s\\n' \"$stopped\" | grep -q '1c 00 03 00 01 00'")
    script = replace_once(script, "printf 'INTERFACES_STOPPED\\n'; ip -o link show",
        "printf 'INTERFACES_STOPPED\\n'; ip -o link show\nif ip link show awdl0 >/dev/null 2>&1; then exit 73; fi")
    selected = r'''chosen=$(/opt/awdl-mvp/vq wlan0 ce7 5e 05020000000000)
printf 'SELECTED_HOLD\n%s\n' "$chosen"
channel_hex=$(printf '%s\n' "$chosen" | awk '/^1c 00 03 00 01 / {print $7; exit}')
case "$channel_hex" in 2c|95|06) ;; *) exit 74 ;; esac
''' + HOLD_CHECK + 'hold_active "$chosen"\n'
    script = replace_once(script, 'diagnostic_phase=sharing', selected + 'diagnostic_phase=sharing')
    script = replace_once(script, r'''printf '%s\n' "$hold" | hold_active "$hold"''', 'hold_active "$hold"')
    return script


SCRIPT = standalone_script()


def check():
    connected.check()
    subprocess.run(["sh", "-n"], input=SCRIPT, text=True, check=True)
    for pattern, cases in [
        (DISCONNECTED, [("Not connected.", True), ("Not connected", True),
                        ("Connected to 28:d1:27:5a:70:a8 (on wlan0)", False), ("", False)]),
        (ACTIVE, [("1c 00 03 00 01 01 2c", True), ("1c 00 03 00 01 02 2c", True),
                    ("1c 00 03 00 01 02 95", True), ("1c 00 03 00 01 02 06", True),
                    ("1c 00 03 00 01 00 2c", False), ("1c 00 03 00 01 02 24", False)]),
    ]:
        for output, passes in cases:
            result = subprocess.run(["grep", "-Eq", pattern], input=output+"\n", text=True)
            assert (result.returncode == 0) == passes, (pattern, output)
    for selected, state, passes in [('2c', '2c', True), ('95', '95', True), ('06', '06', True), ('2c', '06', False)]:
        shell = HOLD_CHECK + f"channel_hex={selected}\nhold_active '1c 00 03 00 01 02 {state}'\n"
        result = subprocess.run(['sh', '-s'], input=shell, text=True, capture_output=True)
        assert (result.returncode == 0) == passes, (selected, state)
    fatal = 'fatal() {' + SCRIPT.split('fatal() {', 1)[1].split('\nsleep 2\n', 1)[0]
    for line, stops in [
        ('[ 5.0] [wlan]kalIoctlByBssIdx:(OID WARN) ret(10003) time: 55 us', False),
        ('[ 5.0] [wlan]kalIoctlByBssIdx:(OID WARN) ret(10004) time: 55 us', True),
        ('[ 5.0] [wlan]mtk_cfg80211_sched_scan_start:(SCN ERROR) No match sets. No need to do sched scan', False),
        ('[ 5.0] [wlan]mtk_cfg80211_sched_scan_start:(SCN ERROR) request == NULL', True),
        ('[ 5.0] [wlan]qmProcessBarFrame:(QM WARN) QM: (Warning) BAR for a NULL STA_REC, ucStaRecIdx = 254', False),
        ('[ 5.0] [wlan]qmProcessBarFrame:(QM WARN) QM: (Warning) BAR for a NULL STA_REC, ucStaRecIdx = 255', True),
        ('[ 5.0] firmware assert: halted', True),
    ]:
        test = "dmesg() { printf '%s\\n' '" + line + "'; }\n" + fatal + '\ndiagnostic_start=0; fatal\n'
        result = subprocess.run(['sh', '-s'], input=test, text=True, capture_output=True)
        assert (result.returncode == 0) == stops, line
    assert '\ncheck_gateway\n' not in SCRIPT
    assert 'then check_gateway' not in SCRIPT
    assert '"managed_monitor" b true' in SCRIPT
    print("PC checks PASS: A3 shell syntax, 10 association/lease, 4 pinned-channel and 7 refusal/scan/BAR-filter cases, monitor ownership and no gateway checks while disconnected")


if __name__ == "__main__":
    # Shared runner supplies staging verification, evidence and restoration.
    connected.main(script=SCRIPT, experiment="awdl-auto-a3", complete_marker="A3_SCRIPT_COMPLETE", checker=check)
