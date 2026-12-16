"""Desktop parser regression. No ESP32 or serial device is opened here."""
import csv
import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "OBC_HOST_PC"))
import serial_receiver as rx


def d_workload():
    # Independent list in transfer order. Use OBC_D_WIRE to check actual C++ output as well.
    sizes = [(3, 128), (4, 255), (5, 256), (6, 528), (7, 10240), (8, 65535),
             (9, 65535), (10, 129), (11, 257), (12, 1024), (14, 4096),
             (0, 1), (1, 63), (2, 127), (13, 7), (15, 64), (9, 1)]
    wire = bytearray()
    for index, size in sizes:
        wire.extend((index * 16, size // 256, size % 256))
        start = 65535 if (index, size) == (9, 1) else 0
        seed = (index // 4) * 61 + (index % 4) * 17
        wire.extend((p % 256) ^ (p // 256) ^ seed for p in range(start, start + size))
    return bytes(wire)


WIRE = d_workload()


class Port:
    def __init__(self, data=WIRE, mode="D", records=17, size=148246):
        token = (mode + (" 4\n" if mode == "D" else " 1\n")).encode()
        self.buf = bytearray(b"\xffESP boot\r\nOBC READY " + token)
        self.binary = b"OBC READY " + token + b"OBC BINARY " + token + data
        self.report = (f"OBC DONE {mode} records={records} payload={size} heap=90000 min_heap=87000 "
                       "peak=72000 waits=2 stack=1000 fault=0\n").encode()
        self.commands = []
        self.now = 0.0
        self.fragment = 197

    def read(self, size):
        count = min(self.fragment, size, len(self.buf))
        value = bytes(self.buf[:count])
        del self.buf[:count]
        self.now += count / 11520 if count else 0.2
        return value

    def write(self, command):
        self.commands.append(command)
        if command.startswith(b"START "):
            self.buf.extend(self.binary)
        if command == b"STATS\n":
            self.buf.extend(self.report)
        return len(command)


class ReceiverTest(unittest.TestCase):
    def receive(self, port, mode="D", stop=lambda: False):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.out = Path(folder.name)
        with patch.object(rx, "monotonic", lambda: port.now), redirect_stdout(io.StringIO()):
            return rx.capture(port, mode, 4 if mode == "D" else 1, self.out, stop)

    def test_d_files_order_and_totals(self):
        wire = Path(os.environ["OBC_D_WIRE"]).read_bytes() if "OBC_D_WIRE" in os.environ else WIRE
        self.assertEqual(wire, WIRE)
        port = Port(wire)
        self.assertEqual(self.receive(port), (17, 148246))
        self.assertEqual(port.commands, [b"START D\n", b"STATS\n"])
        self.assertEqual(len(list(self.out.glob("*.bin"))), 16)
        self.assertEqual((self.out / "device_stats.txt").read_bytes(), port.report)
        log = self.out / "transfer_log.csv"
        with log.open(newline="") as f:
            rows = list(csv.reader(f))
        self.assertEqual(rows[-1][2:], ["3", "2", "0x90", "0", "0", "1", "65535", "65536"])
        log.write_text(log.read_text().replace("65535,65536", "65534,65536"))
        with self.assertRaisesRegex(rx.CaptureError, "CSV metadata"):
            rx.verify_saved(self.out)
        (self.out / "S3_CH2.bin").write_bytes(b"")
        with self.assertRaisesRegex(rx.CaptureError, "Saved payload"):
            rx.verify_saved(self.out)

    def test_d_corruption_order_and_excess(self):
        for wire, error in [(WIRE[:3] + b"X" + WIRE[4:], "payload mismatch"),
                            (b"\x10" + WIRE[1:], "Unexpected Mode D header"),
                            (WIRE + b"!", "Extra bytes"), (WIRE[:-4], "Missing Mode D")]:
            with self.subTest(error=error), redirect_stderr(io.StringIO()), self.assertRaisesRegex(rx.CaptureError, error):
                self.receive(Port(wire))

    def test_c_one_byte_reads_stop_mid_record(self):
        port = Port(b"\x30\x00\x03abc\x00\x00\x01d", "C", 2, 4)
        port.fragment = 1
        self.assertEqual(self.receive(port, "C", lambda: port.commands and len(port.buf) <= 6), (2, 4))
        self.assertEqual(port.commands, [b"START C\n", b"STOP\n", b"STATS\n"])
        self.assertEqual((self.out / "S1_CH4.bin").read_bytes(), b"abc")
        self.assertEqual((self.out / "S1_CH1.bin").read_bytes(), b"d")
        self.assertGreaterEqual(port.now, 2.0)

    def test_sparse_idle_warning(self):
        port = Port(b"", "C", 0, 0)
        with redirect_stderr(io.StringIO()) as errors:
            self.assertEqual(self.receive(port, "C", lambda: port.now > 31), (0, 0))
        self.assertIn("No records", errors.getvalue())

    def test_bad_headers_and_truncation(self):
        for wire in [b"\x40\0\1", b"\4\0\1", b"\1\0\1", b"\0\0\0", b"\x10\0",
                     b"\0\0\2x", b"ERROR\n"]:
            port = Port(wire, "C")
            with self.subTest(wire=wire), redirect_stderr(io.StringIO()), self.assertRaises(rx.CaptureError):
                self.receive(port, "C")
            self.assertEqual(port.commands[:2], [b"START C\n", b"STOP\n"])
            self.assertEqual(port.commands.count(b"STOP\n"), 1)
            self.assertFalse((self.out / "S1_CH1.bin").read_bytes())

    def test_cancel_before_ready_and_stop_after_bad_start_reply(self):
        port = Port(b"", "C", 0, 0)
        with self.assertRaisesRegex(rx.CaptureError, "Cancelled"):
            self.receive(port, "C", lambda: True)
        self.assertFalse(port.commands)
        port.binary = b"wrong response\n"
        with self.assertRaises(rx.CaptureError):
            self.receive(port, "C")
        self.assertEqual(port.commands, [b"START C\n", b"STOP\n"])

    def test_report_after_truncated_payload(self):
        port = Port(WIRE[:20])
        port.report = port.report.replace(b"fault=0", b"fault=7")
        with redirect_stderr(io.StringIO()) as errors, self.assertRaisesRegex(rx.CaptureError, "Truncated"):
            self.receive(port)
        self.assertIn("Device fault 7", errors.getvalue())
        self.assertEqual((self.out / "device_stats.txt").read_bytes(), port.report)

    def test_handshake_failures(self):
        for boot in (b"OBC READY C 1\n", b"boot only\n"):
            port = Port()
            port.buf = bytearray(boot)
            with self.assertRaises(rx.CaptureError):
                self.receive(port)
            self.assertFalse(port.commands)
        port = Port()
        port.binary = b"wrong response\n"
        with self.assertRaises(rx.CaptureError):
            self.receive(port)
        self.assertEqual(port.commands, [b"START D\n"])

    def test_missing_malformed_or_inconsistent_stats(self):
        good = Port(b"", "C", 0, 0).report
        for report in [b"", b"not stats\n", good.replace(b"fault=0", b"fault=1"),
                       good.replace(b"records=0", b"records=1"), good + b"!"]:
            port = Port(b"", "C", 0, 0)
            port.report = report
            with self.subTest(report=report), self.assertRaises(rx.CaptureError):
                self.receive(port, "C", lambda: bool(port.commands))


if __name__ == "__main__":
    unittest.main()
