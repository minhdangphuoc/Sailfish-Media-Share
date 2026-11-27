import hashlib
import importlib.util
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('census_install', TOOLS / 'run-awdl-census-install.py')
ci = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ci)
SCRIPT = (TOOLS / 'awdl-census-install.sh').read_text()


def sha(data):
    return hashlib.sha256(data).hexdigest()


class CensusInstallTests(unittest.TestCase):
    def test_no_device_action_without_phase_and_approval(self):
        for flags in ([], ['--phase', 'install'], ['--approved'], ['--phase', 'reboot']):
            run = subprocess.run(['python3', str(TOOLS / 'run-awdl-census-install.py'), *flags],
                                 capture_output=True)
            self.assertEqual(run.returncode, 2, flags)
        run = subprocess.run(['sh', str(TOOLS / 'awdl-census-install.sh'), 'install'], capture_output=True)
        self.assertEqual(run.returncode, 2)

    def test_bundle_hashes_and_tar(self):
        contents = ci.files()
        self.assertEqual(set(contents), {'candidate.ko', 'bin/awdl-census-ctl', 'bin/awdl-data-probe',
                                         'awdl-census-install.sh', 'SHA256SUMS'})
        self.assertIn(sha(contents['candidate.ko']), SCRIPT)
        self.assertIn(bytes.fromhex('26b97bb5b622dac6e06d4485a5dce4834d0413c9'), contents['candidate.ko'])
        self.assertIn('9ff1c64c7ad2ad78fc6db3117efa217431450de5', SCRIPT)
        self.assertGreater(len(ci.archive(contents)), 0)

    def test_script_never_loads_unloads_reboots_or_touches_radio(self):
        code = '\n'.join(l for l in SCRIPT.splitlines()
                         if not l.lstrip().startswith('#') and 'echo ' not in l)
        for word in ('insmod', 'rmmod', 'modprobe', 'systemctl reboot', 'shutdown', 'poweroff',
                     'systemctl restart', 'systemctl stop', 'systemctl start', 'iw dev wlan0 set',
                     'ip link set', '0601', '0603'):
            self.assertNotIn(word, code, word)
        for line in code.splitlines():
            if line.lstrip().startswith(('cp ', 'mv ', 'cat ')):
                self.assertNotIn('/usr/bin', line)
                self.assertNotIn('/etc/owly', line)

    def harness(self, root, phase, current, old=b'old', new=b'new'):
        (root / 'p').mkdir(exist_ok=True)
        (root / 'module').write_bytes(current)
        (root / 'p/candidate.ko').write_bytes(new)
        if phase == 'restore':
            (root / 'p/prior-on-disk.ko').write_bytes(old)
        code = SCRIPT.replace('p=/opt/awdl-census-0028', f'p={root}/p')
        code = code.replace('m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko', f'm={root}/module')
        code = code.replace('old=6ab1df6e8283a40709e88193d3104f649347471481f214bbed889e4f465754b0', f'old={sha(old)}')
        code = code.replace('new=589ee55b8afe398d8a91ae096e9b20b20be0d596d32f71ab181b25b87c5140df', f'new={sha(new)}')
        code = code.replace("programs='/usr/bin/media-share /usr/bin/mediashare-airdropd /usr/bin/owlyd /etc/owly/radio.toml'",
                            f"programs={root}/prog")
        (root / 'prog').write_text('x')
        stubs = ('common() { :; }\nloaded() { echo "$oldnote"; }\napp_closed() { :; }\nno_reader() { :; }\n'
                 'sync() { :; }\n')
        code = code.replace('case "$phase" in', stubs + 'case "$phase" in', 1)
        return subprocess.run(['sh', '-c', code, 'x', phase, '--approved'], capture_output=True, text=True)

    def test_install_swaps_atomically_and_keeps_old(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run = self.harness(root, 'install', b'old')
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn('INSTALL_0028_PASS_PENDING_REBOOT', run.stdout)
            self.assertEqual((root / 'module').read_bytes(), b'new')
            self.assertEqual((root / 'p/prior-on-disk.ko').read_bytes(), b'old')
            self.assertFalse((root / 'module.0028-next').exists())
            again = self.harness(root, 'install', b'new')
            self.assertNotEqual(again.returncode, 0)  # never overwrites the saved backup
            self.assertEqual((root / 'p/prior-on-disk.ko').read_bytes(), b'old')

    def test_install_refuses_unexpected_disk_module(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run = self.harness(root, 'install', b'something else')
            self.assertNotEqual(run.returncode, 0)
            self.assertEqual((root / 'module').read_bytes(), b'something else')
            self.assertFalse((root / 'p/prior-on-disk.ko').exists())

    def test_restore_puts_back_saved_module_only(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run = self.harness(root, 'restore', b'new')
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual((root / 'module').read_bytes(), b'old')
            self.assertIn('REBOOT_NEEDS_APPROVAL', run.stdout)
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'p').mkdir()
            (root / 'p/prior-on-disk.ko').write_bytes(b'corrupt')
            (root / 'module').write_bytes(b'new')
            code = SCRIPT.replace('p=/opt/awdl-census-0028', f'p={root}/p').replace(
                'm=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko', f'm={root}/module').replace(
                'case "$phase" in', 'common() { :; }\ncase "$phase" in', 1)
            run = subprocess.run(['sh', '-c', code, 'x', 'restore', '--approved'], capture_output=True)
            self.assertNotEqual(run.returncode, 0)
            self.assertEqual((root / 'module').read_bytes(), b'new')


if __name__ == '__main__':
    unittest.main()
