#!/usr/bin/env python3
"""Extract and exercise the actual bounded RX observer; no device access."""
import argparse,json,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('tree',type=Path);p.add_argument('--probe',action='store_true');a=p.parse_args()
s=(a.tree/'nic/nic_rx.c').read_text();start=s.index('/* Observation only:');end=s.index('static void nicRxExportAwdl(',start)
with tempfile.TemporaryDirectory(prefix='awdl-rx-diag-') as work:
 path=Path(work);(path/'observer.h').write_text(s[start:end])
 for fixture in ['test_awdl_rx_diag.c'] + (['test_awdl_probe_trace.c'] if a.probe else []):
  subprocess.run(['cc','-std=gnu11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-pthread','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+work,'-I'+str(a.tree/'include/nic'),str(Path(__file__).with_name(fixture)),'-o',str(path/'test')],check=True)
  command=[str(path/'test')]
  if fixture=='test_awdl_probe_trace.c':command.append(str(path/'producer.log'))
  subprocess.run(command,check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
  if fixture=='test_awdl_probe_trace.c':
   result=subprocess.run(['python3',str(Path(__file__).resolve().parents[2]/'tools/decode-awdl-probe-trace.py'),str(path/'producer.log')],check=True,capture_output=True,text=True)
   decoded=json.loads(result.stdout)
   assert decoded['complete'] and decoded['epochs'][0]['counts']==dict(decoded_ingress=1,sanity_drop=0,host_candidate=1,queue_null=0)
   print('PASS: actual producer records decode as one complete ingress/host epoch')
