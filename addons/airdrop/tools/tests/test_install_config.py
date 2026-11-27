"""Run the installer's config-writing block against temporary files only."""
from pathlib import Path
import subprocess
import tempfile
import unittest

INSTALLER = Path(__file__).resolve().parents[1] / 'install-permanent.sh'


class InstallConfigTests(unittest.TestCase):
    def install_config(self, original):
        script = INSTALLER.read_text().split('mkdir -p /etc/owly\n', 1)[1]
        script = script.split('# Preserve the identity', 1)[0]
        with tempfile.TemporaryDirectory() as folder:
            config = Path(folder) / 'radio.toml'
            if original is not None:
                config.write_bytes(original)
                config.chmod(0o600)
            subprocess.run(['sh', '-eu', '-c', script.replace('/etc/owly/radio.toml', str(config))], check=True)
            content = config.read_bytes()
            if original is not None:
                self.assertEqual(config.stat().st_mode & 0o777, 0o600)
            return content

    def test_upgrade_preserves_auto_channels_and_permissions(self):
        config = b'backend = "mediatek"\nstation = "wlan0"\npresence = "auto"\nchannels = [44, 149, 6]\n'
        self.assertEqual(self.install_config(config), config)

    def test_existing_configuration_is_not_silently_repaired(self):
        self.assertEqual(self.install_config(b''), b'')

    def test_first_install_keeps_legacy_defaults(self):
        self.assertEqual(self.install_config(None), b'backend = "mediatek"\nstation = "wlan0"\n')


if __name__ == '__main__':
    unittest.main()
