#!/usr/bin/env python3
"""A4: separately approved connected session after standalone; --check is PC-only.
Records normal-mode segmented capture drops as a limitation; no transfer claim.
"""
from pathlib import Path
import importlib.util
import subprocess

spec = importlib.util.spec_from_file_location(
    "connected", Path(__file__).with_name("run-awdl-auto-cleanup-test.py"))
connected = importlib.util.module_from_spec(spec)
spec.loader.exec_module(connected)

old = r"set to full scan)$'"
new = r"set to full scan|kalDevReadData:\(HAL WARN\) Skip Segmented Data, Port\[0\] SDL0\[[1-9][0-9]*\] LS0\[[01]\] Mo\[0\])$'"
assert connected.SCRIPT.count(old) == 1, "Review connected diagnostic filter before A4"
SCRIPT = connected.SCRIPT.replace(old, new).replace("A2C_SCRIPT_COMPLETE", "A4_SCRIPT_COMPLETE")


def check():
    connected.check()
    subprocess.run(["sh", "-n"], input=SCRIPT, text=True, check=True)
    fatal = 'fatal() {' + SCRIPT.split('fatal() {', 1)[1].split('\ncheck_gateway\n', 1)[0]
    warning = '[ 5.0] [wlan]kalDevReadData:(HAL WARN) Skip Segmented Data, '
    cases = [
        (warning+'Port[0] SDL0[2352] LS0[0] Mo[0]', False),
        (warning+'Port[0] SDL0[1524] LS0[1] Mo[0]', False),
        (warning+'Port[1] SDL0[2352] LS0[0] Mo[0]', True),
        (warning+'Port[0] SDL0[2352] LS0[0] Mo[1]', True),
        (warning+'Port[0] SDL0[0] LS0[0] Mo[0]', True),
        ('[ 5.0] firmware assert: halted', True),
        ('[ 5.0] [wlan]other:(HAL ERROR) unexpected', True),
    ]
    for line, stops in cases:
        mock = "dmesg() { printf '%s\\n' '" + line + "'; }\n"
        result = subprocess.run(['sh', '-s'], input=mock+fatal+'\ndiagnostic_start=0; fatal\n', text=True, capture_output=True)
        assert (result.returncode == 0) == stops, line
    print('PC checks PASS: A4 shell syntax and 7 segmented-capture/stop-policy cases')


if __name__ == "__main__":
    connected.main(script=SCRIPT, experiment="awdl-auto-a4",
                   complete_marker="A4_SCRIPT_COMPLETE", checker=check)
