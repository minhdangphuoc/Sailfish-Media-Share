#!/usr/bin/env python3
"""Prepare/check offline; approved stage/run compare ordinary UDP and ICMP over router Wi-Fi."""
import argparse
import datetime
import hashlib
import importlib.util
import io
import json
import secrets
import subprocess
import tarfile
import time
from pathlib import Path

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('scan',HERE/'run-awdl-scan-recovery.py')
scan=importlib.util.module_from_spec(spec)
spec.loader.exec_module(scan)
BUNDLE=scan.BUNDLE.parent/'awdl-data-drain-0019-20261114'
STAGE='/opt/awdl-data-drain-0019-20261114-r1'
PEER='192.168.31.239'
# Optional exact current monitor geometry (32 hex digits, --expect-geometry); by default
# the driver's own gate decides and the controller only needs a valid snapshot.
EXPECT_GEOMETRY=None


def files():
    config=json.loads((BUNDLE/'config.json').read_text())
    data=scan.files()
    controller=data.pop('controller.sh').decode().replace(scan.STAGE,STAGE)
    controller=controller.replace('newnote=040000001400000003000000474e5500bae9b11cac07f6097b3c090155b50cfa43e5a76e',
                                  'newnote=040000001400000003000000474e55006f0b8adbfa43681a9741db19b89354d6b20a00b3')
    controller=controller.replace('traffic=; scan=; changed=0','traffic=; scan=; udp=; changed=0')
    controller=controller.replace('  if test -n "$scan"; then wait "$scan"; fi',
        '  if test -n "$udp"; then kill -TERM "$udp" 2>/dev/null; wait "$udp"; fi\n  if test -n "$scan"; then wait "$scan"; fi')
    # Keep the original strict failure record; add only the reviewed stock scan fallback text.
    controller=controller.replace("sed -E '",r"sed -E '/\[wlan\]\[[0-9]+\]scanSetRequestChannel:\(SCN WARN\) No channel to scan, set to full scan$/d; ",1)
    # The first filter already checks timer lateness; never erase its rejects.
    timer_rule = r'/\[wlan\]\[[0-9]+\]cnmTimerStartTimerList:\(CNM WARN\) Invalid NextExpiredSysTime: [0-9]+, currentSysTime: [0-9]+$/d; '
    assert controller.count(timer_rule) == 1
    controller = controller.replace(timer_rule, '', 1)
    begin=controller.index('  diagnostics || {')
    end=controller.index('\n  samples=',begin)
    diagnostics=controller[begin:end]
    controller=controller[:begin]+'  traffic_diagnostics\n  no_duplicates'+controller[end:]
    helper='''traffic_diagnostics() {
'''+diagnostics+'''
}
no_duplicates() {
 test -r "$p/visit/$window-ping.txt"; test -r "$p/visit/$window-udp.jsonl"
 grep -Eq 'DUP!|"duplicate":true' "$p/visit/$window-ping.txt" "$p/visit/$window-udp.jsonl" && return 1
 test "$?" = 1
}
'''
    helper += """wait_rf_ready() {
 ready_deadline=$(( $(awk '{print int($1)}' /proc/uptime) + 8 ))
 while test "$(awk '{print int($1)}' /proc/uptime)" -lt "$ready_deadline"; do
  query 0602000000 2c00040001 88 || return 1
  test "$(printf %s "$hex" | cut -c11-12)" = 00 || return 1
  test "$(printf %s "$hex" | cut -c21-22)" = 00 || return 1
  if test "$(printf %s "$hex" | cut -c19-20)" = 01; then
   {expect_current}
   echo STATION_READY_BEFORE_START
   return 0
  fi
  sleep 0.5
 done
 echo STATION_READY_TIMEOUT
 return 1
}
""".replace('{expect_current}','test "$(printf %s "$hex" | cut -c57-88)" = '+EXPECT_GEOMETRY+' || return 1'
              if EXPECT_GEOMETRY else 'true')
    controller=controller.replace('case "$1" in\n',helper+'case "$1" in\n',1)
    controller=controller.replace(" api Start 'a{sv}'", " wait_rf_ready\n api Start 'a{sv}'", 1)
    baseline=''' window=baseline
 "$p/awdl-data-probe" PEER 41494 TOKEN 300 200 wlan0 > "$p/visit/baseline-udp.jsonl" & udp=$!
 ping -I wlan0 -c 60 -W 2 -w 65 PEER > "$p/visit/baseline-ping.txt" & traffic=$!
 baseline_end=$(( $(date +%s) + 62 ))
 while test "$(date +%s)" -lt "$baseline_end"; do
  app_closed; idle; link36; traffic_diagnostics; no_duplicates
  sleep 2
 done
 wait "$udp"; udp=
 wait "$traffic"; traffic=
 grep -Eq '60 packets transmitted, 60 (packets )?received' "$p/visit/baseline-ping.txt"
 echo NORMAL_WIFI_CONTROL_COMPLETE
'''
    controller=controller.replace(' changed=1\n systemctl stop',baseline+' changed=1\n systemctl stop',1)
    original=' ping -I wlan0 -c 120 -W 2 -w 125 192.168.31.1 > "$p/visit/ping.txt" & traffic=$!'
    assert original in controller
    controller=controller.replace(original,''' window=monitor
 "$p/awdl-data-probe" PEER 41495 TOKEN 300 200 wlan0 > "$p/visit/monitor-udp.jsonl" & udp=$!
 ping -I wlan0 -c 60 -W 2 -w 65 PEER > "$p/visit/monitor-ping.txt" & traffic=$!''')
    controller=controller.replace(' + 120 ',' + 62 ')
    controller=controller.replace(' wait "$traffic"; traffic=\n wait "$scan";', ' wait "$udp"; udp=\n wait "$traffic"; traffic=\n wait "$scan";')
    controller=controller.replace(' ! grep -Fq \'DUP!\' "$p/visit/ping.txt"',' no_duplicates')
    controller=controller.replace('120 packets transmitted, 120','60 packets transmitted, 60').replace('"$p/visit/ping.txt"','"$p/visit/monitor-ping.txt"')
    controller=controller.replace('PEER',PEER).replace('TOKEN',config['token'])
    old_stop='  if test -n "$udp"; then kill -TERM "$udp" 2>/dev/null; wait "$udp"; fi'
    new_stop='''  if test -n "$udp"; then
   udp_signal=INT
   if dmesg > "$p/visit/abort-dmesg.txt" && awk -v start="$started" '{t=$0;sub(/^\\[[ \\t]*/,"",t);sub(/\\].*/,"",t);if(t+0>=start)print}' "$p/visit/abort-dmesg.txt" > "$p/visit/abort-recent.txt" && filter_diagnostics < "$p/visit/abort-recent.txt" > "$p/visit/abort-filtered.txt"; then
    abort_status=0
    grep -Eiq '(^|[^[:alnum:]_])BUG:|Kernel panic|FW.{0,60}assert|firmware.{0,60}(assert|reset)|\\[wlan\\]\\[[0-9]+\\][^:]+:[[:space:]]*\\([^)]*[[:space:]]ERROR\\)' "$p/visit/abort-filtered.txt" || abort_status=$?
    test "$abort_status" != 1 || udp_signal=TERM
   fi
   echo "UDP_ABORT_SIGNAL=$udp_signal"; date -u
   kill -"$udp_signal" "$udp" 2>/dev/null
   wait "$udp"
  fi'''
    assert old_stop in controller
    controller=controller.replace(old_stop,new_stop,1)
    data['controller.sh']=controller.encode()
    probe=(BUNDLE/'awdl-data-probe').read_bytes()
    if hashlib.sha256(probe).hexdigest()!=config['probe_sha256']:
        raise ValueError('Probe differs from prepared binary')
    data['awdl-data-probe']=probe
    data.pop('SHA256SUMS')
    data['SHA256SUMS']=''.join(f'{hashlib.sha256(value).hexdigest()}  {name}\n' for name,value in data.items()).encode()
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--prepare',action='store_true')
    p.add_argument('--check',action='store_true')
    p.add_argument('--phase',choices=['stage','run','collect'])
    p.add_argument('--approved',action='store_true')
    p.add_argument('--usb',default='enxca6f9409a98d')
    p.add_argument('--expect-geometry',help='32 hex digits: require this exact current monitor geometry')
    args=p.parse_args()
    global EXPECT_GEOMETRY
    if args.expect_geometry:
        if len(args.expect_geometry)!=32 or any(c not in '0123456789abcdef' for c in args.expect_geometry):
            p.error('--expect-geometry must be 32 lowercase hex digits')
        EXPECT_GEOMETRY=args.expect_geometry
    if args.prepare:
        BUNDLE.mkdir(exist_ok=True)
        if (BUNDLE/'config.json').exists(): p.error('Prepared bundle already exists; preserve it')
        cc=Path('/home/minhdang/Work/airdrop-work/toolchain/x/aarch64-linux-musl-cross/bin/aarch64-linux-musl-gcc')
        subprocess.run([str(cc),'-std=c11','-static','-Os','-Wall','-Wextra','-Werror',str(HERE/'awdl-data-probe.c'),'-o',str(BUNDLE/'awdl-data-probe')],check=True)
        (BUNDLE/'config.json').write_text(json.dumps(dict(peer=PEER,token=secrets.token_hex(8),probe_sha256=hashlib.sha256((BUNDLE/'awdl-data-probe').read_bytes()).hexdigest()),indent=2)+'\n')
        for name,value in files().items(): (BUNDLE/name).write_bytes(value)
        print(BUNDLE)
        return
    if not args.check and (not args.phase or not args.approved):
        p.error('Explicit approval required for device phases; --prepare/--check are offline')
    contents=files()
    if args.check:
        subprocess.run(['sh','-n'],input=contents['controller.sh'],check=True)
        subprocess.run(['python3','-m','unittest','discover','-s',str(HERE/'tests'),'-p','test_data_*.py'],check=True)
        print('PC checks passed; no phone access')
        return
    spec=importlib.util.spec_from_file_location('usb',HERE/'collect-awdl-readonly.py')
    usb=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(usb)
    if not usb.usb_name(args.usb): p.error('Invalid USB interface')
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    out=BUNDLE.parent/f'awdl-data-comparison-{args.phase}-{stamp}'
    out.mkdir()
    (out/'controller.sh').write_bytes(contents['controller.sh'])
    def remote(label,command,data=None):
        r=subprocess.run(usb.ssh(args.usb)+[command],input=data,capture_output=True,timeout=90)
        (out/(label+'.stdout')).write_bytes(r.stdout)
        (out/(label+'.stderr')).write_bytes(r.stderr)
        r.check_returncode()
        return r
    if args.phase=='stage':
        remote('baseline','sh -s -- baseline --approved',contents['controller.sh'])
        archive=io.BytesIO()
        with tarfile.open(fileobj=archive,mode='w') as tar:
            for name,value in contents.items():
                entry=tarfile.TarInfo(name);entry.size=len(value);entry.mode=0o600 if name=='SHA256SUMS' else 0o700
                tar.addfile(entry,io.BytesIO(value))
        remote('upload',f'mkdir {STAGE} && tar -C {STAGE} -xf -',archive.getvalue())
        remote('hashes',f'cd {STAGE} && sha256sum -c SHA256SUMS')
    elif args.phase=='run':
        remote('hashes',f'cd {STAGE} && sha256sum -c -',contents['SHA256SUMS'])
        config=json.loads((BUNDLE/'config.json').read_text());processes=[]
        try:
            for name,port in [('baseline',41494),('monitor',41495)]:
                log=out/(name+'-server.jsonl')
                with log.open('wb') as output:
                    process=subprocess.Popen(['python3',str(HERE/'awdl-data-echo.py'),'--bind',PEER,'--port',str(port),'--token',config['token'],'--seconds','180'],stdout=output,stderr=output,start_new_session=True)
                processes.append(process)
                until=time.monotonic()+3
                while not log.stat().st_size and process.poll() is None and time.monotonic()<until: time.sleep(.05)
                first=log.read_text().splitlines()
                if process.poll() is not None or not first or json.loads(first[0]).get('event')!='ready':
                    raise RuntimeError('Host UDP listener failed before phone experiment; inspect log')
            (out/'servers.json').write_text(json.dumps([process.pid for process in processes])+'\n')
            remote('launch',f'''set -eu
test ! -e {STAGE}/launched
mkdir {STAGE}/launched
nohup sh -c 'sh {STAGE}/controller.sh run --approved; code=$?; echo "$code" > {STAGE}/exit' > {STAGE}/controller.log 2>&1 < /dev/null &
''')
        except BaseException:
            for process in processes:
                if process.poll() is None: process.terminate()
            raise
    else:
        remote('evidence.tar.gz',f'test -f {STAGE}/exit && tar -C {STAGE} -czf - .')
    print(out)


if __name__=='__main__':
    main()
