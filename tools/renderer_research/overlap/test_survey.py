# Tests survey range calculation over slot models, counting eligible and visible runs and rejecting shortened, shifted, reversed, duplicated, or malformed rows.
import unittest
from survey import ranges


# Survey range tests.
class SurveyTests(unittest.TestCase):
    # 16-slot model (slot 2 fallback) and survey rows for frame 44.
    def setUp(self):
        slots = [{} for _ in range(16)]
        slots[2] = {'fallback': 'unsupported'}
        self.model = dict(frame=44, original=[dict(scope=['opaque', 'pip', 'static'], slots=slots)])
        self.rows = [['44', '0', str(i), str(i if i != 5 else 0)] for i in range(16) if i != 2]
        self.rows.append(['end', '15'])

    # 15 eligible, 13 visible, longest run 10; firsts are 8, 7, 6.
    def test_runs(self):
        result = ranges(self.model, 'pip', self.rows)
        self.assertEqual((result['eligible'], result['visible'], result['longest']), (15, 13, 10))
        self.assertEqual([x['first'] for x in result['candidates']], [8, 7, 6])
        for row in self.rows[5:-1]:
            row[3] = '0'
        self.assertEqual(ranges(self.model, 'pip', self.rows)['longest'], 2)

    # Shortened/shifted/reversed/duplicated rows and bad fields raise.
    def test_bad_rows(self):
        for bad in (self.rows[:-1], self.rows[1:], self.rows[::-1], self.rows + self.rows):
            with self.assertRaises(ValueError):
                ranges(self.model, 'pip', bad)
        for index, value in enumerate(('45', '1', '2', str(2**64))):
            rows = [r[:] for r in self.rows]
            rows[0][index] = value
            with self.assertRaises(ValueError):
                ranges(self.model, 'pip', rows)
