import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "monitor"))
from RangeGraph import sample


class DirectionTests(unittest.TestCase):
    def test_direction(self):
        row = dict(time="2026-01-01T12:00:00", port="COM17", status="OK",
                   local_tx_dbm="0", peer_tx_dbm="10", local_rssi_dbm="-71",
                   peer_rssi_dbm="-83", local_snr_db="9", peer_snr_db="7",
                   success_percent="100", timeouts="0", probe="1")
        forward = [(0, -83, 7), (10, -71, 9)]
        self.assertEqual(sample(dict(row, usb_board="1"))[1], forward)
        self.assertEqual(sample(dict(row, usb_board="2"))[1], forward[::-1])
        self.assertEqual(sample(dict(row, port="COM4"))[1], forward[::-1])
        self.assertEqual(sample(dict(row, port="COM4", usb_board="1"))[1], forward)
        self.assertIsNone(sample(dict(row, status="TIMEOUT", usb_board="1"))[1][0][1])


if __name__ == "__main__":
    unittest.main()
