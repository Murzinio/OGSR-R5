# Offline checks for verify.py marker validation on the twin fixture log.
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'overlap'))
from test_twin import fixture
sys.path.insert(0, str(HERE))
import verify


# Marker validation on the twin fixture: modes, mutations and CLI exits.
class MarkerTests(unittest.TestCase):
    # Build the fixture log and the pip 7 / main 3 marker records.
    def setUp(self):
        base, rows = fixture()
        self.base = base + '\n'.join(rows) + '\n'
        self.records = 'R4MARK 42 pip 7 7\nR4MARK 42 main 3 3\n'

    # Counts 7/3 pass present mode; zeros pass absent; each fails the other mode.
    def test_present_and_absent(self):
        self.assertEqual(verify.analyze((self.base + self.records).splitlines())['markers'][0]['original'], 7)
        zero = 'R4MARK 42 pip 0 0\nR4MARK 42 main 0 0\n'
        verify.analyze((self.base + zero).splitlines(), absent=True)
        with self.assertRaises(ValueError):
            verify.analyze((self.base + zero).splitlines())
        with self.assertRaises(ValueError):
            verify.analyze((self.base + self.records).splitlines(), absent=True)

    # Missing/duplicate/swapped-frame/mismatched/negative/oversized/trailing records raise.
    def test_invalid(self):
        for records in [self.records.splitlines()[0], self.records + self.records,
                        self.records.replace('pip 7 7', 'main 7 7'),
                        self.records.replace('42 pip', '43 pip'),
                        self.records.replace('7 7', '7 8'),
                        self.records.replace('7 7', '-1 -1'),
                        self.records.replace('7 7', '999999999 999999999'),
                        self.records.replace('7 7', '7 7 extra')]:
            with self.subTest(records=records), self.assertRaises(ValueError):
                verify.analyze((self.base + records).splitlines())
        with self.assertRaises(ValueError):
            verify.analyze(self.records.splitlines())

    # CLI exits 0 with 2 markers; --absent on present counts exits nonzero.
    def test_cli(self):
        with tempfile.TemporaryDirectory() as temp:
            log = Path(temp) / 'log.txt'
            log.write_text(self.base + self.records, encoding='utf-8')
            result = subprocess.run([sys.executable, '-B', str(HERE / 'verify.py'), str(log)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(len(json.loads(result.stdout)['markers']), 2)
            result = subprocess.run([sys.executable, '-B', str(HERE / 'verify.py'), str(log), '--absent'], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)


if __name__ == '__main__':
    unittest.main()
