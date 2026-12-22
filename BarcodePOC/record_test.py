"""Time-correlate Quest reader events with read-only MSFS VR focus for one test."""
import argparse
import csv
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import time

root = Path(__file__).resolve().parent
env = dict(os.environ, TEMP=str(root / "tmp"), TMP=str(root / "tmp"), ADB_MDNS_AUTO_CONNECT="0", ADB_MDNS="0")
package = "local.cockpitalign.qrtest"


def clock_ms():
    return time.time_ns() // 1_000_000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial", help="authorized Quest USB device")
    parser.add_argument("msfs_pid", type=int)
    parser.add_argument("--seconds", type=int, default=480, choices=range(1, 481), metavar="1..480")
    args = parser.parse_args()
    adb = [str(root / "tools/adb/adb.exe"), "-P", "5041", "-s", args.serial]

    def shell(*command, timeout=4):
        result = subprocess.run(adb + ["shell", *command], capture_output=True, text=True, env=env, timeout=timeout)
        if result.returncode:
            raise RuntimeError(result.stderr.strip() or result.stdout.strip() or "ADB command failed")
        return result.stdout

    def measure_offset():
        # Choose the narrowest host-time interval enclosing the device clock sample.
        measurements = []
        for _ in range(4):
            start = clock_ms()
            phone = shell("date", "+%s%3N").strip()
            finish = clock_ms()
            if len(phone) == 13 and phone.isdigit():
                measurements.append({"pc_minus_quest_ms": (start + finish) / 2 - int(phone),
                                     "round_trip_ms": finish - start, "pc_end_ms": finish})
        if not measurements:
            raise RuntimeError("Could not measure the Quest clock to millisecond resolution")
        return min(measurements, key=lambda row: row["round_trip_ms"])

    if not shell("pm", "path", package).startswith("package:"):
        raise RuntimeError("Install the test reader on the connected headset first")
    initial = measure_offset()
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    folder = root / "runs" / stamp
    folder.mkdir(parents=True)
    sync = folder / "clock.json"
    sync.write_text(json.dumps({"start": initial}, indent=2))
    print("Recording in", folder, flush=True)
    with (folder / "focus.csv").open("w") as focus, (folder / "reader.log").open("w") as events, \
            (folder / "activity.csv").open("w", newline="") as activity:
        writer = csv.writer(activity)
        writer.writerow(["pc_epoch_ms", "resumed_packages"])
        watch = subprocess.Popen([str(root / "output/FocusWatch.exe"), str(args.msfs_pid), str(args.seconds)],
                                 stdout=focus, env=env)
        logs = None
        try:
            logs = subprocess.Popen(adb + ["logcat", "-v", "epoch", "-T", "1", "CockpitQR:I", "*:S"],
                                    stdout=events, stderr=subprocess.STDOUT, env=env)
            end = time.monotonic() + args.seconds
            while time.monotonic() < end:
                try:
                    # Keep only resumed package names. No task history or screen contents are saved.
                    state = shell("dumpsys", "activity", "activities")
                    resumed = set()
                    for line in state.splitlines():
                        if re.search(r"(?:mResumedActivity|topResumedActivity|ResumedActivity|Resumed:)", line):
                            resumed.update(re.findall(r"\bu\d+\s+([a-zA-Z0-9_.]+)/", line))
                    writer.writerow([clock_ms(), " ".join(sorted(resumed)) or "unknown"])
                except (RuntimeError, subprocess.TimeoutExpired):
                    writer.writerow([clock_ms(), "unavailable"])
                activity.flush()
                time.sleep(min(2, max(0, end - time.monotonic())))
        finally:
            if logs is not None:
                logs.terminate()
                logs.wait()
            if watch.poll() is None:
                try:
                    watch.wait(timeout=1)
                except subprocess.TimeoutExpired:
                    watch.terminate()
                    watch.wait()
            try:
                final = measure_offset()
                sync.write_text(json.dumps({"start": initial, "end": final}, indent=2))
            except (RuntimeError, subprocess.TimeoutExpired):
                pass


if __name__ == "__main__":
    main()
