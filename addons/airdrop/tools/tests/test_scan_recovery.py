import importlib.util
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('scan', HERE/'run-awdl-scan-recovery.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
SCRIPT = m.files()['controller.sh'].decode()


class RecoveryControllerTests(unittest.TestCase):
    def test_refuses_unapproved_device_action(self):
        run = subprocess.run(['python3', str(HERE/'run-awdl-scan-recovery.py'), '--phase', 'run'], capture_output=True)
        self.assertEqual(run.returncode, 2)

    def test_cleanup_keeps_services_stopped_if_driver_still_owned(self):
        function = 'cleanup() {'+SCRIPT.split(' cleanup() {', 1)[1].split('\n trap cleanup EXIT', 1)[0]
        for safe in [True, False]:
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                (root/'visit').mkdir()
                (root/'visit/radio.toml').write_text('original')
                (root/'config').write_text('original')
                (root/'drop').touch()
                prelude = f'''p={folder}
addon_drop="$p/drop"; changed=1; traffic=; scan=
api() {{ :; }}
systemctl() {{ echo "service $*"; }}
send() {{ echo "command $1"; }}
sleep() {{ :; }}
rf_inactive() {{ {'true' if safe else 'false'}; }}
inactive() {{ {'true' if safe else 'false'}; }}
no_reader() {{ :; }}
identities() {{ :; }}
idle() {{ :; }}
link36() {{ :; }}
gateway() {{ :; }}
dmesg() {{ :; }}
journalctl() {{ :; }}
'''
                code = prelude+function.replace('/etc/owly/radio.toml', str(root/'config'))+'\ncleanup'
                run = subprocess.run(['sh', '-c', code], text=True, capture_output=True)
                self.assertEqual('service start' in run.stdout, safe)
                self.assertEqual(run.returncode == 0, safe, run.stdout+run.stderr)
                self.assertFalse((root/'drop').exists())


if __name__ == '__main__':
    unittest.main()
