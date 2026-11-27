import importlib.util,io,tarfile,shlex,subprocess,tempfile,unittest
from pathlib import Path
TOOLS=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('addon_rf',TOOLS/'run-awdl-addon-rf-test.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
SCRIPT=m.script()
class AddonRFTests(unittest.TestCase):
 def test_no_implicit_or_boot_actions(self):
  for args in [[],['--phase','run'],['--phase','boot','--approved']]:
   r=subprocess.run(['python3',str(TOOLS/'run-awdl-addon-rf-test.py'),*args],capture_output=True)
   self.assertEqual(r.returncode,2)
  self.assertNotIn('send 020',SCRIPT);self.assertNotIn('ce7 5d',SCRIPT)
  self.assertIn('Environment=MEDIASHARE_AWDL_STATION_RF=1',SCRIPT)
  self.assertIn(' + 60 ',SCRIPT);self.assertIn('SAFE=$safe',SCRIPT)
 def test_paired_programs_are_executable_before_service_changes(self):
  with tarfile.open(fileobj=io.BytesIO(m.rf.base.archive(m.files())))as archive:
   for name in ['owlyd','mediashare-airdropd','awdl-single-visit.sh']:
    self.assertEqual(archive.getmember(name).mode,0o755)
   self.assertEqual(archive.getmember('radio-fixed-rf.toml').mode,0o600)
  self.assertLess(SCRIPT.index('test -x "$p/owlyd"'),SCRIPT.index('  changed=1'))
 def test_exact_receive_record_policy_and_unchanged_other_errors(self):
  functions='filter_diagnostics() {'+SCRIPT.split('filter_diagnostics() {',1)[1].split('\ninterfaces_idle() {',1)[0]
  prefix='[ 1.0] [ T1] [wlan][1]'
  cases=[('qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type',True),
         ('qmHandleRxPackets:(RX WARN) Mark NULL the Packet for non-interesting type EXTRA',False),
         ('other:(RX WARN) Mark NULL the Packet for non-interesting type',False),
         ('other:(HAL ERROR) fault',False),('other:(SW4 INFO) error:1',True),
         ('other:(INIT INFO) firmware assert',False),
         ('cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: 100, currentSysTime: 116',True),
         ('cnmTimerStartTimerList:(CNM WARN) Invalid NextExpiredSysTime: 100, currentSysTime: 117',False)]
  for message,passed in cases:
   with tempfile.TemporaryDirectory()as folder:
    (Path(folder)/'visit').mkdir()
    code=f'p={shlex.quote(folder)}\nstarted=0\nstock_wake_diagnostic=2\ndmesg() {{ printf "%s\\n" {shlex.quote(prefix+message)}; }}\n'
    run=subprocess.run(['sh','-c',code+functions+'\ndiagnostics'],capture_output=True)
    self.assertEqual(run.returncode==0,passed,message)
 def test_real_cleanup_restores_only_when_role_and_reader_safe(self):
  function='cleanup() {'+SCRIPT.split('  cleanup() {',1)[1].split('\n  trap cleanup EXIT',1)[0]
  for owned in [False,True]:
   with tempfile.TemporaryDirectory()as folder:
    root=Path(folder);(root/'visit').mkdir();(root/'visit/radio.toml').write_text('original\n');(root/'current').write_text('candidate\n')
    (root/'owly-drop').touch();(root/'addon-drop').touch()
    code=f'''
p={shlex.quote(folder)}
owly_drop="$p/owly-drop";addon_drop="$p/addon-drop";changed=1;restored=0
m=unused;working=unused
busctl() {{ :; }}
systemctl() {{ echo "service $*"; }}
send() {{ echo "stop $1"; }}
rf_inactive() {{ {'return 1' if owned else ':'}; }}
inactive() {{ {'return 1' if owned else ':'}; }}
no_reader() {{ :; }}
sleep() {{ :; }}
link36() {{ :; }}
gateway() {{ :; }}
diagnostics() {{ :; }}
hash() {{ :; }}
'''
    run=subprocess.run(['sh','-c',code+function.replace('/etc/owly/radio.toml',str(root/'current'))+'\ncleanup'],capture_output=True,text=True)
    self.assertIn('stop 0600000000',run.stdout)
    self.assertEqual((root/'current').read_text(),'original\n')
    self.assertFalse((root/'owly-drop').exists())
    self.assertEqual('service start' in run.stdout,not owned)
    self.assertEqual(run.returncode==0,not owned,run.stdout+run.stderr)
if __name__=='__main__':unittest.main()
