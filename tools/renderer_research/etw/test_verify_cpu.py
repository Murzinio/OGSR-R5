# Offline checks for verify_cpu.py: cascade/event pairing, queue-fence
# notification categories and CSV contract on synthetic ETW rows.
import copy
import io
import unittest

import verify_cpu as v


# Synthetic 512-group R4SUN/R4CAS lines with matching Direct3D11 event pairs.
def fixture():
    lines = []
    rows = []
    for group in range(512):
        frame, view = 100 + group // 2, ('pip', 'main')[group % 2]
        lines.append(f'R4SUN {frame} {view} 1000 ' + ' '.join(['1'] * 10))
        for index in range(3):
            t = (group * 3 + index) * 100 + 10
            lines.append(f'R4CAS {frame} {view} {index} 1 2 3 {t} {t+10} {t+11} {t+20}')
            values = {'context': 3, 'command_list': 4}
            rows.extend([(t+5, 7, 8, 'Direct3D11', 42, values),
                         (t+21, 7, 8, 'Direct3D11', 43, values.copy())])
    return lines, rows


# Synthetic verify_cpu checks against the 512-group fixture.
class VerifyTests(unittest.TestCase):
    # Build the fixture lines, rows and parsed cascade records once per test.
    def setUp(self):
        self.lines, self.rows = fixture()
        self.records = v.cascades(self.lines, 1000)

    # One interleaved DxgKrnl 178 row changes nothing: 768 cascades per view.
    def test_valid_and_interleaved_kernel(self):
        self.rows.insert(1, (16, 7, 9, 'DxgKrnl', 178, {}))
        self.assertEqual(v.verify(self.records, self.rows, 7)['cascades_by_view'], {'pip': 768, 'main': 768})

    # Omitted, rethreaded, misidentified, wrong-pid, mistimed and reordered pairs raise.
    def test_missing_and_mismatched_pairs(self):
        for change in ('omit', 'thread', 'identity', 'pid', 'early', 'next', 'reorder'):
            with self.subTest(change=change):
                rows = copy.deepcopy(self.rows)
                if change == 'omit': del rows[1]
                elif change == 'thread': rows[1] = rows[1][:2] + (99,) + rows[1][3:]
                elif change == 'identity': rows[1][5]['command_list'] = 99
                elif change == 'pid': rows[1] = (rows[1][0], 9) + rows[1][2:]
                elif change == 'early': rows[1] = (29,) + rows[1][1:]
                elif change == 'next': rows[1] = (110,) + rows[1][1:]
                elif change == 'reorder': rows[0], rows[1] = rows[1], rows[0]
                with self.assertRaises(ValueError): v.verify(self.records, rows, 7)

    # A second event pair at the same time makes the first cascade ambiguous: raises.
    def test_duplicate_candidate(self):
        records = self.records.copy()
        records[0] = ('pip', 10, 30, 30)
        rows = copy.deepcopy(self.rows)
        rows[0] = (30,) + rows[0][1:]
        rows[1] = (30,) + rows[1][1:]
        rows[2:2] = [rows[0], rows[1]]
        with self.assertRaises(ValueError): v.verify(records, rows, 7)

    # Wrong frequency, a missing record, swapped order and overlapping cascades raise.
    def test_log_contract(self):
        for change in ('frequency', 'missing', 'order', 'overlap'):
            with self.subTest(change=change):
                lines = self.lines.copy()
                if change == 'frequency': lines[0] = lines[0].replace('1000', '2000', 1)
                elif change == 'missing': del lines[1]
                elif change == 'order': lines[1], lines[2] = lines[2], lines[1]
                else: lines[2] = lines[2].replace('110 120 121 130', '20 120 121 130')
                with self.assertRaises(ValueError): v.cascades(lines, 1000)

    # Nine fence notifications classify 1 matched, 1 missing each side, 1 ambiguous, 1 reversed.
    def test_notification_categories(self):
        rows = self.rows.copy()
        # Append one DxgKrnl notification row for one (queue, fence) key.
        def add(eid, key, time):
            rows.append((time, 7, 8, 'DxgKrnl', eid, {'hw_queue': 1, 'progress_fence': key}))
        for eid, key, time in [(450,1,1),(451,1,2),(450,2,1),(451,3,1),
                               (450,4,1),(450,4,2),(451,4,3),(451,5,1),(450,5,2)]:
            add(eid, key, time)
        rows.sort(key=lambda r: r[0])
        self.assertEqual(v.verify(self.records, rows, 7)['queue_fence_keys'],
                         {'matched': 1, 'missing_450': 1, 'missing_451': 1, 'ambiguous': 1, 'reversed': 1})

    # One well-formed CSV row reads; wrong pid/version and out-of-order QPC raise.
    def test_csv_checks(self):
        header = ','.join(v.FIELDS) + '\n'
        good = '10,7,8,Direct3D11,42,0,3,4,,,,,,\n'
        self.assertEqual(len(v.read_events(io.StringIO(header + good), 7)), 1)
        for bad in (good.replace(',7,8,', ',9,8,'), good.replace(',42,0,', ',42,1,'), good + good.replace('10,', '9,', 1)):
            with self.assertRaises(ValueError): v.read_events(io.StringIO(header + bad), 7)


if __name__ == '__main__':
    unittest.main()
