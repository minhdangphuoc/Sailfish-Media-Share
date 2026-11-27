#!/usr/bin/env python3
"""Temporary full add-on RF-preserving discovery, separately approved; --check is offline."""
import argparse,datetime,hashlib,importlib.util,json,subprocess
from pathlib import Path
HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('rf',HERE/'run-awdl-rf-monitor.py');rf=importlib.util.module_from_spec(spec);spec.loader.exec_module(rf)
rf.select_rx_diagnostic()
STAGE='/opt/awdl-addon-station-rf-execfix'
BUNDLE=rf.base.PROJECT/'scratchpad/out/awdl-addon-station-rf-20261113'


def script():
    meta=json.loads((BUNDLE/'verification.json').read_text())
    text=rf.script().split('case "${1:-}" in\n',1)[0].replace(rf.STAGE,STAGE)
    # Same exact stock wake/timer policy; additional RX text records require approval.
    needle='  print\n }'
    assert text.count(needle)==1
    text=text.replace(needle,'''  if (message ~ /^\\[wlan\\]\\[[0-9]+\\]qmHandleRxPackets:\\(RX WARN\\) Mark NULL the Packet for non-interesting type$/) {
   print $0 >> rx_log
   next
  }
'''+needle)
    text=text.replace('-v allow="$stock_wake_diagnostic"', '-v rx_log="$p/visit/recorded-monitor-rx.txt" -v allow="$stock_wake_diagnostic"')
    text=text.replace('cut -c15-16)" = 02', 'cut -c15-16)" = 01')
    return text+f'''
case "${{1:-}}" in
 baseline-loaded)
  test "$(note)" = "$newnote"; baseline
  ;;
 visit)
  test "$(note)" = "$newnote"; baseline
  cd "$p"; sha256sum -c SHA256SUMS
  mkdir "$p/visit"
  started=$(awk '{{print $1}}' /proc/uptime)
  dmesg > "$p/visit/dmesg-before.txt"
  systemctl show -p ActiveState -p UnitFileState -p ExecStart owlyd.service mediashare-airdropd.service > "$p/visit/services-before.txt"
  cp -p /etc/owly/radio.toml "$p/visit/radio.toml"
  : > "$p/visit/recorded-monitor-rx.txt"
  changed=0; restored=0
  owly_drop=/run/systemd/system/owlyd.service.d/awdl-rf-addon.conf
  addon_drop=/run/systemd/system/mediashare-airdropd.service.d/awdl-rf-addon.conf
  test ! -e "$owly_drop"; test ! -e "$addon_drop"
  test ! -e /run/systemd/system/owlyd.service.d/awdl-auto.conf
  test ! -e /run/systemd/system/mediashare-airdropd.service.d/awdl-auto.conf
  cleanup() {{
   exit_status=$?; trap - EXIT; trap '' HUP INT TERM; set +e
   safe=1; clean=0
   if test "$changed" = 1; then
    busctl --system --timeout=15 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Stop || clean=1
    systemctl stop mediashare-airdropd.service owlyd.service || clean=1
    send 0600000000 || clean=1
    n=0
    until rf_inactive; do
     n=$((n+1)); test "$n" -lt 10 || break; sleep 0.5
    done
    inactive && no_reader || {{ safe=0; clean=1; }}
    cp -p "$p/visit/radio.toml" /etc/owly/radio.toml || {{ safe=0; clean=1; }}
    rm -f "$owly_drop" "$addon_drop"
    systemctl daemon-reload || {{ safe=0; clean=1; }}
    cmp /etc/owly/radio.toml "$p/visit/radio.toml" || {{ safe=0; clean=1; }}
    if test "$safe" = 1; then
     systemctl start owlyd.service mediashare-airdropd.service || clean=1
     systemctl is-active owlyd.service mediashare-airdropd.service || clean=1
     restored=1
    fi
   fi
   link36 && gateway || clean=1
   diagnostics || clean=1
   hash "$m" "$working" || clean=1
   hash /usr/bin/owlyd f0c28be5e971d3ebff33ee532e1a8735813ee5eb37ece5ddd28bcb25b274d145 || clean=1
   hash /usr/bin/mediashare-airdropd 85dcfac7ec6b95a61079488be4bda30c95a229b9424dde70a9d02d8dea1f475a || clean=1
   test "$safe" = 1 || echo 'RECOVERY_REQUIRED: roles/reader/config uncertain; services left stopped'
   test "$exit_status" != 0 || exit_status=$clean
   echo "ADDON_RF_EXIT=$exit_status CLEANUP=$clean SAFE=$safe RESTORED=$restored"
   exit "$exit_status"
  }}
  trap cleanup EXIT
  trap 'exit 130' INT
  trap 'exit 143' HUP TERM
  hash "$p/owlyd" {meta['binaries']['owlyd']}
  hash "$p/mediashare-airdropd" {meta['binaries']['mediashare-airdropd']}
  test -x "$p/owlyd"; test -x "$p/mediashare-airdropd"
  changed=1
  systemctl stop mediashare-airdropd.service owlyd.service
  app_closed; inactive; no_reader; link36
  mkdir -p /run/systemd/system/owlyd.service.d /run/systemd/system/mediashare-airdropd.service.d
  printf '[Service]\\nExecStart=\\nExecStart=%s/owlyd\\n' "$p" > "$owly_drop"
  printf '[Service]\\nExecStart=\\nExecStart=%s/mediashare-airdropd\\nEnvironment=MEDIASHARE_AWDL_STATION_RF=1\\n' "$p" > "$addon_drop"
  cp "$p/radio-fixed-rf.toml" /etc/owly/radio.toml
  systemctl daemon-reload
  systemctl start owlyd.service mediashare-airdropd.service
  probe=$(busctl --system --timeout=10 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Probe)
  printf '%s\\n' "$probe"
  printf '%s\\n' "$probe" | grep -Fq '\\"available\\":true'
  diagnostics
  echo 'ADDON_SESSION_START'; date -u
  busctl --system --timeout=20 call org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 Start 'a{{sv}}' 3 name s 'JollaPhone2026' receive b true saveDir s '/home/defaultuser/Downloads'
  rf_active
  echo 'WATCH_MAC_NOW: JollaPhone2026; no transfer'
  end=$(( $(date +%s) + 60 ))
  n=0
  while test "$(date +%s)" -lt "$end"; do
   app_closed; link36; rf_active
   test "$(busctl --system --timeout=5 get-property org.mediashare.AirDrop /org/mediashare/AirDrop org.mediashare.AirDrop1 State)" = 's "running"'
   diagnostics
   if test $((n % 5)) = 0; then gateway; fi
   n=$((n+1)); sleep 2
  done
  echo "OBSERVATION_COMPLETE samples=$n"; date -u
  ;;
 *) echo 'usage: baseline-loaded|visit --approved'; exit 2;;
esac
'''


def files():
    meta=json.loads((BUNDLE/'verification.json').read_text())
    result={'awdl-single-visit.sh':script().encode(),'radio-fixed-rf.toml':(BUNDLE/'radio-fixed-rf.toml').read_bytes()}
    for name,digest in meta['binaries'].items():
        data=(BUNDLE/name).read_bytes()
        if hashlib.sha256(data).hexdigest()!=digest:raise ValueError('Changed binary '+name)
        result[name]=data
    result['SHA256SUMS']=''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n'for name,data in result.items()).encode()
    return result


def check():
    data=files()['awdl-single-visit.sh'];subprocess.run(['sh','-n'],input=data,check=True)
    subprocess.run(['python3','-m','unittest','discover','-s',str(HERE/'tests'),'-p','test_addon_rf.py'],check=True)
    print('PC PASS: full add-on controller, paired hashes and shell checks; no phone access')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true');parser.add_argument('--approved',action='store_true')
    parser.add_argument('--phase',choices=['stage','run','collect']);parser.add_argument('--usb',default='enx3a3fafa6fbc0')
    args=parser.parse_args()
    if args.check:check();return
    if not args.approved or not args.phase:parser.error('Separate approval for this full add-on experiment is required')
    spec=importlib.util.spec_from_file_location('usb',HERE/'collect-awdl-readonly.py');usb=importlib.util.module_from_spec(spec);spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb):parser.error('Invalid USB interface')
    output=rf.base.PROJECT/'scratchpad/out'/('awdl-addon-rf-'+args.phase+'-'+datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ'));output.mkdir()
    contents=files();(output/'controller.sh').write_bytes(contents['awdl-single-visit.sh']);(output/'controller.py').write_bytes(Path(__file__).read_bytes())
    def remote(label,command,data=None,timeout=35,required=True):
        try:r=subprocess.run(usb.ssh(args.usb)+[command],input=data,capture_output=True,timeout=timeout)
        except subprocess.TimeoutExpired as e:r=subprocess.CompletedProcess(command,124,e.stdout or b'',e.stderr or b'')
        (output/(label+'.stdout')).write_bytes(r.stdout);(output/(label+'.stderr')).write_bytes(r.stderr)
        if required and r.returncode:raise RuntimeError(f'{label} failed; preserve {output}; do not relaunch')
        return r
    print('Evidence:',output,flush=True)
    if args.phase=='stage':
        remote('baseline','sh -s -- baseline-loaded --approved',contents['awdl-single-visit.sh'])
        remote('stage-create',f'mkdir {STAGE}');remote('upload',f'tar -C {STAGE} -xf -',rf.base.archive(contents),90)
        remote('hashes',f'cd {STAGE} && sha256sum -c SHA256SUMS && test -x owlyd && test -x mediashare-airdropd');print('Staged only; no service/configuration changes')
    elif args.phase=='run':
        remote('hashes',f'cd {STAGE} && sha256sum -c -',contents['SHA256SUMS'])
        remote('launch',f'''set -eu
mkdir {STAGE}/visit-launched
nohup sh -c 'sh {STAGE}/awdl-single-visit.sh visit --approved; rc=$?; echo "$rc" > {STAGE}/visit-exit' > {STAGE}/visit-controller.log 2>&1 < /dev/null &
''');print('One local add-on session launched; collect after automatic cleanup')
    else:
        names=['visit-exit','visit-controller.log','visit/dmesg-before.txt','visit/dmesg-after.txt','visit/radio.toml','visit/services-before.txt','visit/recorded-monitor-rx.txt','visit/known-stock-wake.txt','visit/known-timer-lateness.txt']
        missing=[]
        for name in names:
            if remote(name.replace('/','-'),f'cat {STAGE}/{name}',required=False).returncode:missing.append(name)
        remote('journal','journalctl -b -u owlyd.service -u mediashare-airdropd.service --no-pager -n 1500',required=False)
        if missing or (output/'visit-exit.stdout').read_text().strip()!='0':raise RuntimeError(f'Incomplete/failed add-on run; inspect {output}; no repeat')
        print('Full session host checks completed; Mac observation still required')
if __name__=='__main__':main()
