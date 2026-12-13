"""Run on the host with Python's standard library."""
import csv
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from movesets import ROOT, compile_tables, load


class RequiredMoves(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "moves"
        shutil.copytree(ROOT / "moves", self.root)
        self.profile = self.root / "wrestlers" / "volt.csv"

    def change(self, path, index, column, value):
        with path.open(encoding="utf-8") as f:
            rows = list(csv.reader(f))
        if value is None:
            del rows[index]
        else:
            rows[index][column] = value
        with path.open("w", encoding="utf-8", newline="") as f:
            csv.writer(f).writerows(rows)

    def test_both_provenances_are_mandatory(self):
        original = self.profile.read_bytes()
        for index in [1, 17, 139]:
            self.profile.write_bytes(original)
            self.change(self.profile, index, 0, None)
            with self.assertRaisesRegex(ValueError, 'missing or extra'):
                compile_tables(self.root)

    def test_missing_profile(self):
        self.profile.unlink()
        with self.assertRaisesRegex(ValueError, 'missing profile'):
            load(self.root)

    def test_bad_assignments(self):
        original = self.profile.read_bytes()
        for index, column, value in [(1,0,'2'),(17,1,''),(10,1,'Bogus'),(29,1,'TwinLift'),
                                     (33,1,'Advance'),(5,1,'LIGHTNING_JAB')]:
            self.profile.write_bytes(original)
            self.change(self.profile, index, column, value)
            with self.assertRaises(ValueError):
                compile_tables(self.root)

    def test_signature_stays_on_its_own_button(self):
        thunder = self.root / 'wrestlers' / 'thunder.csv'
        self.change(thunder, 16, 1, 'ThunderFall')
        with self.assertRaisesRegex(ValueError, 'signature ThunderFall also on slot 16'):
            load(self.root)

    def test_duplicate_binding(self):
        self.change(self.root / 'slots.csv', 2, 2, 'A')
        with self.assertRaisesRegex(ValueError, 'duplicate binding'):
            load(self.root)

    def test_future_profile(self):
        shutil.copy(self.profile, self.profile.with_name('next.csv'))
        with (self.root / 'roster.csv').open('a') as f:
            f.write('NEXT_MODEL,next,BODY,45\n')
        tables = compile_tables(self.root)
        self.assertIn('[NEXT_MODEL] = {.set = SET_next', '\n'.join(tables['move_sets.inc']))


if __name__ == '__main__':
    unittest.main()
