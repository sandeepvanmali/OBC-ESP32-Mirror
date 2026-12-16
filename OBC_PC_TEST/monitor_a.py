"""Record five consecutive complete Mode A cycles on the physical USB port."""
import argparse
import re
import time
import sys
from pathlib import Path

import serial

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "OBC_HOST_PC"))
from serial_receiver import reset_board


def monitor(port, output):
    deadline = time.monotonic() + 22
    cycles = successful = total = 0
    previous = current = None
    residual = False
    with output.open("x") as log, serial.Serial(port, 115200, timeout=0.5) as device:
        reset_board(device)
        ready = False
        while time.monotonic() < deadline:
            line = device.readline().decode("ascii", errors="replace").strip()
            if not line:
                continue
            if not ready:
                if not line.startswith("OBC A ESP32"):
                    continue
                ready = True
            print(line, flush=True)
            print(line, file=log, flush=True)
            if "OBC FAULT" in line or "pattern=FAIL" in line:
                raise RuntimeError("Device reported failure")
            if line.startswith("Cycle "):
                current = int(line.split()[1])
                if previous is not None and current != previous + 1:
                    raise RuntimeError("Missed cycle or reset")
                requested = []
                received = []
                status_count = 0
            if current is None:
                continue
            if "occupancy=" in line:
                status_count += 1
            selected = re.fullmatch(r"(S\d CH\d) occupancy=(\d+) equal=(\d+) READ=(\d+) (NORMAL|RESIDUAL)", line)
            if selected:
                address, occupancy, equal, length, kind = selected.groups()
                if occupancy != length or (int(length) < 128) != (kind == "RESIDUAL"):
                    raise RuntimeError("Selection disagrees with occupancy")
                if kind == "RESIDUAL":
                    if equal != "3":
                        raise RuntimeError("Incorrect residual timing")
                    residual = True
                requested.append((address, int(length)))
            result = re.fullmatch(r"(S\d CH\d) received=(\d+) SUCCESS", line)
            if result:
                received.append((result[1], int(result[2])))
            if not line.startswith("Successful="):
                continue
            summary = re.fullmatch(r"Successful=(\d+) failed=0 bytes=(\d+) pattern=PASS total=(\d+) "
                                   r"heap=(\d+) min_heap=(\d+) peak=(\d+)", line)
            size = sum(n for _, n in received)
            if (not summary or requested != received or status_count != 16 or
                    (int(summary[1]), int(summary[2])) != (len(requested), size) or
                    (previous is not None and int(summary[3]) != previous_total + size)):
                raise RuntimeError("Incomplete or inconsistent simulation output")
            previous_total = int(summary[3])
            successful += len(received)
            total += size
            cycles += 1
            previous, current = current, None
            if cycles >= 5 and residual:
                print(f"Mode A PASS {cycles} cycles, {successful} successful, 0 failed, {total} bytes")
                return
    raise RuntimeError("Missing cycles or residual flush. Reset the board to repeat Mode A.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    monitor(args.port, args.out)
