#!/usr/bin/env python3
"""Tests for tools/gen_lunar_holidays.py. Run: python3 -I tools/test_gen_lunar_holidays.py"""
import csv
import subprocess
import sys
import unittest
from datetime import date
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import gen_lunar_holidays as gen  # noqa: E402

FIXTURE = HERE / 'lunar_holidays_expected.csv'
KEYS = ('tet', 'lantern', 'hung_kings', 'mid_autumn', 'kitchen_gods')


class LunarHolidayTests(unittest.TestCase):
    def test_fixture_matches(self):
        with FIXTURE.open(newline='', encoding='utf-8') as f:
            rows = list(csv.DictReader(f))
        self.assertEqual(len(rows), 35)
        for row in rows:
            year = int(row['year'])
            got = gen.holiday_dates(year)
            for key in KEYS:
                with self.subTest(year=year, holiday=key):
                    self.assertEqual(got[key], date.fromisoformat(row[key]))

    def test_lunar_date_examples(self):
        self.assertEqual(gen.lunar_date(date(2026, 12, 1)), (23, 10, 2026, False))
        self.assertEqual(gen.lunar_date(date(2026, 12, 9)), (1, 11, 2026, False))
        self.assertEqual(gen.lunar_date(date(2026, 2, 17)), (1, 1, 2026, False))

    def test_generated_file_is_current(self):
        result = subprocess.run([sys.executable, '-I', str(HERE / 'gen_lunar_holidays.py'), '--check'],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
