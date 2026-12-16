"""Receive compact ESP32 records. On-wire IDs are zero-based, filenames and CSV IDs one-based."""
import argparse
import csv
import re
import signal
import sys
from contextlib import ExitStack
from datetime import datetime
from pathlib import Path
from time import monotonic, sleep

WORKLOAD = (1, 63, 127, 128, 255, 256, 528, 10240, 65535, 65536, 129, 257, 1024, 7, 4096, 64)
COLUMNS = ["Time_s", "Record_number", "Slave", "Channel", "Packed_header", "ACK",
           "Flags", "Payload_bytes", "Channel_file_offset", "Cumulative_channel_bytes"]


class CaptureError(RuntimeError):
    pass


class RecordTimeout(CaptureError):
    pass


def expected_records():
    # The initial residuals reach three observations in cycle 3. The last
    # byte of a previously full BRAM is first observed in cycle 2.
    for index, size in enumerate(WORKLOAD):
        if size >= 128:
            yield index, min(size, 65535)
    for index, size in enumerate(WORKLOAD):
        if size < 128:
            yield index, size
    yield WORKLOAD.index(65536), 1


def pattern(index, offset, size):
    slave, channel = divmod(index, 4)
    seed = slave * 61 + channel * 17
    return bytes((p ^ (p >> 8) ^ (p >> 16) ^ (p >> 24) ^ seed) & 255
                 for p in range(offset, offset + size))


def filename(index):
    slave, channel = divmod(index, 4)
    return f"S{slave + 1}_CH{channel + 1}.bin"


def send(port, command):
    if port.write(command) != len(command):
        raise CaptureError(f"Short command write for {command!r}")


def line(port, deadline, cancelled=None):
    # Read up to the newline only. The first binary byte may follow immediately.
    data = bytearray()
    while monotonic() < deadline:
        if cancelled and cancelled():
            raise CaptureError("Cancelled before START")
        char = port.read(1)
        if len(data) < 256:
            data.extend(char)
        if char == b"\n":
            return bytes(data)
    raise CaptureError("Timed out waiting for device reply. Check mode and port, or press EN.")


class Stream:
    def __init__(self, port, mode, slaves, stop_requested):
        self.port, self.mode, self.slaves = port, mode, slaves
        self.stop_requested = stop_requested
        self.started = False
        self.stop_deadline = None

    def handshake(self):
        token = f"{self.mode} {self.slaves}\n".encode()
        ready = b"OBC READY " + token
        deadline = monotonic() + 12
        while True:
            reply = line(self.port, deadline, self.stop_requested)
            if reply == ready:
                break
            if reply.startswith((b"OBC READY ", b"OBC FAULT", b"OBC ERROR")):
                raise CaptureError(f"Expected {ready!r}, got {reply!r}")
            # Bootloader text and partial lines are allowed only before READY.
        if self.stop_requested():
            raise CaptureError("Cancelled before START")
        self.started = True
        send(self.port, f"START {self.mode}\n".encode())
        deadline = monotonic() + 12
        while True:
            reply = line(self.port, deadline)
            if reply != ready:
                if reply != b"OBC BINARY " + token:
                    raise CaptureError(f"Unexpected START response {reply!r}")
                return

    def stop(self):
        # STOP can follow a full scheduled pass. Allow 15 s per selected
        # channel (5.69 s ideal maximum UART time), plus FIFO drain and margin.
        self.stop_deadline = monotonic() + 30 + 15 * 4 * self.slaves
        send(self.port, b"STOP\n")

    def exact(self, size, boundary=False):
        buf = bytearray()
        last = monotonic()
        while len(buf) < size:
            # SIGINT only sets a flag. Finish any partial record while the FIFO drains.
            if self.mode == "C" and self.stop_deadline is None and self.stop_requested():
                self.stop()
                last = monotonic()
            chunk = self.port.read(min(1024, size - len(buf)))
            now = monotonic()
            if self.stop_deadline is not None and now >= self.stop_deadline:
                raise CaptureError("Timed out draining after STOP")
            if chunk:
                buf.extend(chunk)
                last = now
            elif boundary and not buf and self.mode == "C":
                if self.stop_deadline is not None and now - last >= 2:
                    return None
                if now - last >= 30:
                    print("No records for 30s. Check input or a capture fault. Ctrl-C to stop and check totals.",
                          file=sys.stderr)
                    last = now
            elif now - last >= (12 if boundary and not buf else 3):
                if boundary and not buf:
                    raise RecordTimeout("Missing Mode D record")
                raise RecordTimeout(f"Truncated {'header' if boundary else 'payload'} ({len(buf)}/{size} bytes)")
        return bytes(buf)


def finish(port, mode, out, records, payload):
    if mode == "D" and port.read(1):
        raise CaptureError("Extra bytes after the Mode D workload")
    send(port, b"STATS\n")
    reply = line(port, monotonic() + 5)
    match = re.fullmatch(rb"OBC DONE ([CD]) records=(\d+) payload=(\d+) heap=\d+ min_heap=\d+ "
                         rb"peak=\d+ waits=\d+ stack=\d+ fault=(\d+)\n", reply)
    if not match:
        raise CaptureError(f"Malformed device report {reply!r}")
    with (out / "device_stats.txt").open("xb") as stats:
        stats.write(reply)
    print(reply.decode().rstrip())
    if int(match[4]):
        raise CaptureError(f"Device fault {int(match[4])}. See device_stats.txt")
    if match[1] != mode.encode() or (int(match[2]), int(match[3])) != (records, payload):
        raise CaptureError("Device mode or record/byte totals disagree with capture")
    if port.read(1):
        raise CaptureError("Unexpected bytes after the device report")


def verify_saved(out):
    for index, size in enumerate(WORKLOAD):
        if (out / filename(index)).read_bytes() != pattern(index, 0, size):
            raise CaptureError(f"Saved payload mismatch for {filename(index)}")
    with (out / "transfer_log.csv").open(newline="") as handle:
        rows = csv.reader(handle, strict=True)
        if next(rows, None) != COLUMNS:
            raise CaptureError("Invalid CSV column names")
        offsets = [0] * len(WORKLOAD)
        previous = 0.0
        for number, (index, size) in enumerate(expected_records(), 1):
            row = next(rows, [])
            offset = offsets[index]
            expected = [number, index // 4 + 1, index % 4 + 1, f"0x{index << 4:02X}",
                        0, 0, size, offset, offset + size]
            if not row or row[1:] != list(map(str, expected)):
                raise CaptureError(f"CSV metadata mismatch in record {number}")
            if not re.fullmatch(r"[0-9]+\.[0-9]{6}", row[0]) or float(row[0]) < previous:
                raise CaptureError(f"Invalid timestamp in record {number}")
            previous = float(row[0])
            offsets[index] += size
        if next(rows, None) is not None:
            raise CaptureError("Unexpected extra CSV row")


def capture(port, mode, slaves, out, stop_requested=lambda: False):
    """Capture into an existing empty directory. port.read must have a short timeout."""
    if mode not in ("C", "D") or not 1 <= slaves <= 4 or (mode == "D" and slaves != 4):
        raise CaptureError("Invalid mode or slave count")
    records = total = 0
    offsets = [0] * (slaves * 4)
    plan = list(expected_records()) if mode == "D" else None
    stream = Stream(port, mode, slaves, stop_requested)
    try:
        with ExitStack() as files:
            outputs = [files.enter_context((out / filename(i)).open("xb")) for i in range(len(offsets))]
            log = files.enter_context((out / "transfer_log.csv").open("x", newline=""))
            writer = csv.writer(log)
            writer.writerow(COLUMNS)
            stream.handshake()
            print("Mode D • internal data over UART" if plan else "Mode C • physical SPI capture. Ctrl-C to stop.")
            start = last_report = monotonic()
            while plan is None or records < len(plan):
                header = stream.exact(3, boundary=True)
                if header is None:
                    break
                packed = header[0]
                index = packed >> 4
                slave, channel = divmod(index, 4)
                length = int.from_bytes(header[1:], "big")
                if slave >= slaves or packed & 0x0F or length == 0:
                    raise CaptureError(f"Invalid address, ACK, flags or length at record {records+1}: {header.hex()}")
                if plan and (index, length) != plan[records]:
                    raise CaptureError(f"Unexpected Mode D header at record {records+1}: {header.hex()}")
                data = stream.exact(length)
                offset = offsets[index]
                if plan and data != pattern(index, offset, length):
                    raise CaptureError(f"Mode D payload mismatch at record {records+1} in {filename(index)}")
                if outputs[index].write(data) != length:
                    raise OSError("Short channel file write")
                now = monotonic()
                writer.writerow([f"{now-start:.6f}", records+1, slave+1, channel+1,
                                 f"0x{packed:02X}", 0, 0, length, offset, offset+length])
                offsets[index] += length
                records += 1
                total += length
                if now - last_report >= 1:
                    print(f"{records:,} records, {total:,} payload bytes")
                    last_report = now
        finish(port, mode, out, records, total)
        if plan:
            verify_saved(out)
            print("Mode D verified all 16 channel files and the complete CSV log.")
        return records, total
    except RecordTimeout:
        # A fault can silence the board mid-frame. Keep the capture failed
        # even if an out-of-band report arrives after the stalled session.
        try:
            if mode == "C":
                if stream.stop_deadline is None:
                    stream.stop()
                quiet = monotonic()
                while monotonic() - quiet < 2:
                    if port.read(1):
                        raise CaptureError("Unexpected data while waiting for silence")
            finish(port, mode, out, records, total)
        except (CaptureError, OSError) as error:
            print(f"After record timeout. {error}", file=sys.stderr)
        raise
    finally:
        if stream.started and mode == "C" and stream.stop_deadline is None:
            # A malformed record or disk error must not leave SPI collection running.
            try:
                stream.stop()
            except (OSError, CaptureError) as error:
                print(f"STOP failed. Reset the ESP32. {error}", file=sys.stderr)
        print(f"Received {records:,} complete records and {total:,} payload bytes in {out}")


def reset_board(port):
    """Classic CP2102 auto-reset. Drain any stale adapter input before releasing EN."""
    port.dtr = False
    port.rts = True
    try:
        sleep(0.15)
        port.reset_input_buffer()
        deadline = monotonic() + 0.6
        while monotonic() < deadline and port.read(4096):
            pass
        port.reset_input_buffer()
    finally:
        port.rts = False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--mode", choices=("C", "D"), required=True)
    parser.add_argument("--reset", action="store_true", help="Pulse EN via RTS before handshake on a CP2102 board")
    parser.add_argument("--slaves", type=int, choices=range(1, 5), help="Default C=1, D=4")
    parser.add_argument("--out", type=Path, default=Path("captures") / datetime.now().strftime("%Y%m%d_%H%M%S"),
                        help="New session directory")
    args = parser.parse_args()
    slaves = args.slaves or (4 if args.mode == "D" else 1)
    if args.mode == "D" and slaves != 4:
        parser.error("Mode D requires four logical slaves")
    stopping = False

    def request_stop(*_):
        nonlocal stopping
        stopping = True

    try:
        import serial
        args.out.mkdir(parents=True, exist_ok=False)
        with serial.Serial(args.port, 115200, bytesize=serial.EIGHTBITS, parity=serial.PARITY_NONE,
                           stopbits=serial.STOPBITS_ONE, timeout=0.2, write_timeout=2,
                           xonxoff=False, rtscts=False, dsrdtr=False) as port:
            if args.reset:
                reset_board(port)
            print(f"Waiting for READY on {port.port}. Press EN if the board did not reset.")
            if args.mode == "C":
                signal.signal(signal.SIGINT, request_stop)
            capture(port, args.mode, slaves, args.out, lambda: stopping)
    except (CaptureError, ImportError, OSError, ValueError, csv.Error, KeyboardInterrupt) as error:
        print(f"Capture incomplete. {error or 'Interrupted'}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
