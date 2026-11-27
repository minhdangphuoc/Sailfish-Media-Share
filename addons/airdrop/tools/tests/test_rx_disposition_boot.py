import importlib.util
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('drop_boot',TOOLS/'run-awdl-rx-disposition-boot.py')
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
SCRIPT=m.files()['awdl-single-visit.sh'].decode()


class DispositionBootTests(unittest.TestCase):
    def test_no_unapproved_device_or_radio_phase(self):
        for flags in [[], ['--phase','boot'], ['--phase','visit','--approved']]:
            run=subprocess.run(['python3',str(TOOLS/'run-awdl-rx-disposition-boot.py'),*flags],capture_output=True)
            self.assertEqual(run.returncode,2)
        self.assertNotIn('\n visit)\n',SCRIPT)
        self.assertNotIn('0601030200',SCRIPT)

    def test_verification_restores_disk_before_health_checks(self):
        section=SCRIPT.split('\n verify)\n',1)[1].split('\n  ;;',1)[0]
        self.assertLess(section.index('systemctl stop "$unit"'),section.index('baseline'))
        self.assertLess(section.index('hash "$m" "$working"'),section.index('baseline'))
        self.assertIn('query 0602000000',section)

    def test_real_restore_action_recovers_backup_and_removes_hook(self):
        function='restore() {'+(TOOLS/'boot-test-rollback.sh').read_text().split('restore() {',1)[1].split('\ncase ',1)[0]
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);(root/'backup').write_text('0018');(root/'module').write_text('0019');(root/'hook').touch()
            code=f'module={root}/module\nbackup={root}/backup\nkeepfile={root}/keep\nsync() {{ :; }}\n'
            code+=function.replace('/etc/systemd/system/sysinit.target.wants/airdrop-boot-test-rollback.service',str(root/'hook'))+'\nrestore\n'
            run=subprocess.run(['sh','-c',code],capture_output=True)
            self.assertEqual(run.returncode,0,run.stderr)
            self.assertEqual((root/'module').read_text(),'0018')
            self.assertFalse((root/'hook').exists())


if __name__=='__main__':unittest.main()
