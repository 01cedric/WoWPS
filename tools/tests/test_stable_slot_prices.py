import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'local_realm'))
from extract_stable_slot_prices import extract, read_stable_slot_prices


def dbc(rows):
    return struct.pack('<4s4I', b'WDBC', len(rows), 2, 8, 1) + b''.join(
        struct.pack('<2I', *row) for row in rows) + b'\0'


class StableSlotPricesTests(unittest.TestCase):
    def test_exact_supplied_prices_no_level_or_premium_inference(self):
        data = dbc([(4, 0xffffffff), (2, 0), (1, 123), (3, 987654), (0, 17), (5, 999)])
        out = read_stable_slot_prices(data)
        self.assertEqual(out['rows'], [{'slot': 1, 'price': 123}, {'slot': 2, 'price': 0},
                                     {'slot': 3, 'price': 987654}, {'slot': 4, 'price': 0xffffffff}])
        self.assertEqual(out['ignoredSlotIds'], [0, 5])
        self.assertEqual(out['stableSlotPricesDbcSha256'], hashlib.sha256(data).hexdigest())
        self.assertFalse(out['originalClientVerified'])
        self.assertEqual(out['sourceBytes'], len(data))

    def test_all_truncations_and_trailing_bytes(self):
        data = dbc([(1, 1), (2, 2), (3, 3), (4, 4)])
        for size in range(len(data)):
            with self.subTest(size=size), self.assertRaises(ValueError):
                read_stable_slot_prices(data[:size])
        with self.assertRaises(ValueError):
            read_stable_slot_prices(data + b'\0')

    def test_layout_and_bounded_length_refusal(self):
        data = dbc([(1, 1), (2, 2), (3, 3), (4, 4)])
        for offset, value in [(4, 0xffffffff), (8, 3), (12, 12), (16, 0xffffffff)]:
            bad = bytearray(data); struct.pack_into('<I', bad, offset, value)
            with self.assertRaises(ValueError):
                read_stable_slot_prices(bad)
        with self.assertRaises(ValueError):
            read_stable_slot_prices(b'WDB2' + data[4:])

    def test_missing_and_duplicate_ids(self):
        for rows in [[(1, 1), (2, 2), (3, 3)], [(1, 1), (2, 2), (3, 3), (4, 4), (1, 9)]]:
            with self.assertRaises(ValueError):
                read_stable_slot_prices(dbc(rows))

    def test_failed_extract_preserves_existing_output(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'StableSlotPrices.dbc'
            output = Path(directory) / 'prices.json'
            source.write_bytes(b'bad'); output.write_bytes(b'previous catalog')
            with self.assertRaises(ValueError):
                extract(source, output)
            self.assertEqual(output.read_bytes(), b'previous catalog')
            source.write_bytes(dbc([(1, 7), (2, 8), (3, 9), (4, 10)]))
            self.assertEqual(json.loads(json.dumps(extract(source, output))), json.loads(output.read_text()))

    def test_cli_does_not_overwrite_input(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'StableSlotPrices.dbc'
            original = dbc([(1, 7), (2, 8), (3, 9), (4, 10)])
            source.write_bytes(original)
            script = Path(__file__).resolve().parents[1] / 'local_realm/extract_stable_slot_prices.py'
            result = subprocess.run([sys.executable, str(script), str(source), '--output', str(source)],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('must not overwrite', result.stderr)
            self.assertEqual(source.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
