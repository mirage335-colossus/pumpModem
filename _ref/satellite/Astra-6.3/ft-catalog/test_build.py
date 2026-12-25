"""Checks for the offline fact reducer. Requires no external data."""
import unittest
from datetime import date
from build import locator, pack, read_round, read_votes, reduce_votes, standard


class Catalog(unittest.TestCase):
    def test_cabrillo(self):
        valid = b'QSO: 14083 DG 2026-08-29 1200 K1SFA FN32 KI1G FN41'
        self.assertEqual(list(read_votes(valid, 2026, 'K1SFA')), [('KI1G', 10342, 10333)])
        for old, new in [(b'1200', b'1159'), (b'1200', b'1460'), (b'14083', b'144174'),
                         (b'DG', b'CW'), (b'K1SFA', b'W1AAA'), (b'KI1G', b'K1SFA'),
                         (b'KI1G', b'KI1G/P'), (b'FN41', b'RR73'), (b'FN41', b'XX99')]:
            self.assertFalse(list(read_votes(valid.replace(old, new), 2026, 'K1SFA')))
        self.assertEqual(locator('FN41XV'), 10342)
        for malformed in ('FN41X', 'FN41XX1', 'RR73', 'FN41ZZ'):
            self.assertFalse(locator(malformed))
        for malformed in ('W1ABC/P', '91XX', '<HASH>', '3D0ABC', 'K1', 'K1ABCD'):
            self.assertFalse(standard(malformed))

    def test_repetition_and_movement(self):
        voters = {('K1AAA', 100), ('K1BBB', 101), ('K1CCC', 102)}
        hf = {2026: voters}
        # A positive control keeps the output nonempty for every rejection.
        base = {'KI1G': {10342: hf}}
        self.assertEqual(reduce_votes(base, {}), [(pack('KI1G'), 10342, 20695)])
        for dubious in ({2026: voters, 2025: voters}, {2026: {('K1AAA', 100), ('K1BBB', 102)}},
                        {2026: {(x, 123) for x, _ in voters}}):
            claims = {1000: dubious}
            if dubious.get(2025):
                claims[1001] = {}
            self.assertEqual(reduce_votes(dict(base, W5RIR=claims), {}), reduce_votes(base, {}))

    def test_round_independence(self):
        row = (b'<td><a href="/get_log?month=1&call=KI1G&band=144&year=2026">KI1G</a></td>'
               b'<td>FN41aa</td><td>5</td>')
        self.assertEqual(list(read_round(row, 1, 144)), [('KI1G', 10342, date(2026, 1, 7))])
        self.assertFalse(list(read_round(row.replace(b'>5<', b'>4<'), 1, 144)))
        self.assertFalse(list(read_round(row, 1, 432)))
        votes = {'KI1G': {10342: {}}}
        dates = {date(2026, 1, 7), date(2026, 1, 14), date(2026, 2, 4)}
        with self.assertRaises(ValueError):
            reduce_votes(votes, {'KI1G': dates})
        dates.add(date(2026, 3, 4))
        self.assertEqual(len(reduce_votes(votes, {'KI1G': dates})), 1)


if __name__ == '__main__':
    unittest.main()
