#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Runs the ESP-IDF test app on Espressif's QEMU and reports the Unity result.

    python tests/esp-idf/run_qemu.py <build dir> [--timeout <seconds>]

Run it in an ESP-IDF environment, after `idf.py -B <build dir> build`.
The exit code is 0 if the suite passed, and 1 if it failed, crashed or timed out.
"""
import argparse
import os
import re
import signal
import subprocess
import sys
import time

RESULT = re.compile(r"FREERTOS_MCPP_TEST_RESULT: (PASS|FAIL)")
# a failed configASSERT or another panic: the app halts (CONFIG_ESP_SYSTEM_PANIC_PRINT_HALT)
CRASH = re.compile(r"Guru Meditation|abort\(\) was called|assert failed|Backtrace:|Rebooting\.\.\.")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("build_dir")
    parser.add_argument("--timeout", type=float, default=300, help="seconds (default: 300)")
    args = parser.parse_args()

    project_dir = os.path.dirname(os.path.abspath(__file__))
    cmd = ["idf.py", "-C", project_dir, "-B", os.path.abspath(args.build_dir), "qemu"]
    # its own process group, so QEMU goes down with idf.py
    proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, start_new_session=True)
    deadline = time.monotonic() + args.timeout
    verdict = "timeout"
    os.set_blocking(proc.stdout.fileno(), False)
    pending = b""
    try:
        while verdict not in ("PASS", "FAIL", "exited") and time.monotonic() < deadline:
            chunk = proc.stdout.read()
            if not chunk:
                if proc.poll() is not None:
                    verdict = "crash" if verdict == "crash" else "exited"
                    break
                time.sleep(0.05)
                continue
            pending += chunk
            *lines, pending = pending.split(b"\n")
            for raw in lines:
                line = raw.decode(errors="replace").rstrip("\r")
                print(line, flush=True)
                match = RESULT.search(line)
                if match:
                    verdict = match.group(1)
                    break
                if verdict != "crash" and CRASH.search(line):
                    verdict = "crash"
                    # let the backtrace through
                    deadline = min(deadline, time.monotonic() + 2)
    finally:
        if proc.poll() is None:
            os.killpg(proc.pid, signal.SIGTERM)
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)

    if verdict == "PASS":
        return 0
    if verdict == "timeout":
        print(f"run_qemu: no result within {args.timeout:.0f} s", file=sys.stderr)
    elif verdict == "crash":
        print("run_qemu: the app crashed", file=sys.stderr)
    elif verdict == "exited":
        print(f"run_qemu: QEMU exited ({proc.returncode}) without a result", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
