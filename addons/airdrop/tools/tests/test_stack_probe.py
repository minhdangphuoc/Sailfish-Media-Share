import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]


class StackProbeTests(unittest.TestCase):
    def test_actual_parser_and_rejecting_cli(self):
        with tempfile.TemporaryDirectory() as folder:
            parser = Path(folder) / 'parser'
            binary = Path(folder) / 'stack'
            for source, target in [(TOOLS / 'tests/test_stack_probe.c', parser),
                                   (TOOLS / 'awdl-stack-probe.c', binary)]:
                subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                                '-Werror', '-fsanitize=address,undefined',
                                '-fno-sanitize-recover=all', str(source), '-o', str(target)], check=True)
            subprocess.run([str(parser)], check=True)
            good = ['192.168.31.239', '41495', '0123456789abcdef', '35', 'wlan0']
            for index, value in [(0, '10.0.0.1'), (1, '0'), (1, '65536'),
                                 (2, 'wrong'), (3, '0'), (3, '91'), (4, 'eth0')]:
                args = good.copy()
                args[index] = value
                result = subprocess.run([str(binary), *args], capture_output=True, text=True)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertNotIn('"event":"ready"', result.stdout)


if __name__ == '__main__':
    unittest.main()
