#!/usr/bin/env python3
"""Opt-in Matrix reception checks through the real native worker and DPW1 relay.

LAB_RUN_SIMULATION=1 runs the fast acoustic waveform. The separate
LAB_RUN_LOW_RATE_SIMULATION=1 uses 6.25 Hz rate/spacing. Both check DATA,
physical quiet completion, plot delivery and replay without duplicate messages.
Set LAB_SIMULATION_WORKER to an existing absolute worker binary. Each run has
an explicit 120-second deadline. These fixtures do not measure GPU capacity.
"""
import base64
import json
import os
from pathlib import Path
import select
import struct
import subprocess
import sys
import time
import unittest

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_WORKER = ROOT / "build/dev-cli-web/datapump-worker"
RELAY = ROOT / "_zLab/worker_relay.py"


def frame(kind, payload=b""):
    return b"DPW1" + struct.pack("<II", kind, len(payload)) + payload


def string(value):
    data = value.encode("utf-8")
    return struct.pack("<I", len(data)) + data


class SimulationTest(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("LAB_RUN_SIMULATION") == "1", "explicit opt-in for bounded DSP work")
    def test_complete_message_via_relay(self):
        self.run_message("62.5")

    @unittest.skipUnless(os.environ.get("LAB_RUN_LOW_RATE_SIMULATION") == "1",
                         "explicit opt-in for the slower Matrix waveform")
    def test_low_rate_message_via_relay(self):
        self.run_message("6.25")

    def run_message(self, waveform):
        worker = Path(os.environ.get("LAB_SIMULATION_WORKER", DEFAULT_WORKER))
        if "LAB_SIMULATION_WORKER" in os.environ:
            self.assertTrue(worker.is_absolute() and worker.is_file(),
                            "LAB_SIMULATION_WORKER must name an existing absolute worker path")
        elif not worker.is_file():
            self.skipTest("build the native pipe worker first")
        proc = subprocess.Popen([sys.executable, str(RELAY), str(worker)],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
        snapshot = None
        deadline = time.monotonic() + 120

        def exact(size):
            out = bytearray()
            while len(out) < size:
                remaining = deadline - time.monotonic()
                if remaining <= 0 or not select.select([proc.stdout], [], [], remaining)[0]:
                    labels = [c.get("text", "") for c in (snapshot or {}).get("controls", [])
                              if c.get("kind") == "label"]
                    self.fail("simulation fixture deadline reached: " + repr(labels[-12:]))
                part = os.read(proc.stdout.fileno(), size - len(out))
                self.assertTrue(part, "relay output closed")
                out.extend(part)
            return bytes(out)

        def update():
            nonlocal snapshot
            magic, kind, length = struct.unpack("<4sII", exact(12))
            self.assertEqual(magic, b"DPW1")
            self.assertLessEqual(length, 8 * 1024 * 1024)
            payload = exact(length)
            if kind == 101:
                snapshot = json.loads(payload)
            elif kind == 103:
                self.fail("worker error: " + payload[4:].decode("utf-8", "replace"))

        def wait(predicate):
            while not predicate():
                update()

        def control(label):
            for item in snapshot["controls"]:
                if item.get("label", "").removesuffix(" →").removesuffix(" +") == label:
                    return item
            self.fail("Missing Matrix control " + repr(label))

        def event(kind, target, value="", flags=0):
            sequence = int(snapshot["ack"]) + 1
            payload = struct.pack("<IQQQIII", 1, int(snapshot["generation"]), sequence,
                                  int(target), kind, flags, 0) + string(value) + string("")
            proc.stdin.write(frame(2, payload))
            wait(lambda: int(snapshot["ack"]) >= sequence)

        def pixels(bitmap):
            if "rgbRuns" in bitmap:
                runs = base64.b64decode(bitmap["rgbRuns"], validate=True)
                self.assertEqual(len(runs) % 4, 0)
                result = b"".join(runs[i+1:i+4] * (runs[i]+1) for i in range(0, len(runs), 4))
            else:
                result = base64.b64decode(bitmap["rgb"], validate=True)
            self.assertEqual(len(result), bitmap["width"] * bitmap["height"] * 3)
            return result

        def completed():
            return any("Sim 1/1 words · closed" in c.get("text", "") for c in snapshot["controls"])

        try:
            wait(lambda: snapshot is not None)
            modem = next(c for c in snapshot["controls"] if any(
                option["id"] == "matrix" for option in c.get("options", [])))
            event(2, modem["id"], "matrix")
            event(3, control("Developer mode")["id"], flags=1)
            command = ("./datapump-gui --modem matrix --tx-power 1W --path-loss-db 4.21 "
                       "--noise-dbm-hz -73.5 --extra-margin-db 60 --oscillator crystal "
                       "--rf-oscillator crystal --spread-preset none --waveform " + waveform +
                       " --shift 0 --carrier auto --oscillator-environment verified-lock")
            event(1, control("Link command")["id"], command)
            event(4, control("Load")["id"])
            event(1, control("Message text")["id"], "t")
            wait(lambda: control("Run simulation")["enabled"])
            self.assertFalse(control("Attach file…")["enabled"])
            self.assertFalse(control("Replay")["enabled"])
            event(4, control("Run simulation")["id"])
            wait(completed)
            wait(lambda: any("Possible text · t" in " ".join(c.get("text", "") for c in row["cells"])
                             for row in control("Received signals").get("records", [])))
            wait(lambda: control("Replay")["enabled"])
            messages = control("Received signals").get("records", [])
            self.assertEqual(len(messages), 1, messages)
            rendered = " ".join(cell.get("text", "") for cell in messages[0]["cells"])
            self.assertIn("Possible text · t", rendered)
            self.assertIn("0101111111", control("Signal details")["text"])
            plots = [c for c in snapshot["controls"] if c.get("kind") == "bitmap" and
                     ("waterfall" in c.get("label", "").lower() or "trace" in c.get("label", "").lower())]
            self.assertGreaterEqual(len(plots), 2)
            self.assertTrue(all(any(pixels(c["bitmap"])) for c in plots),
                            "received samples did not reach a scope or waterfall")
            event(4, control("Replay")["id"])
            wait(lambda: any("Possible text · t" in " ".join(c.get("text", "") for c in row["cells"])
                             for row in control("Received signals").get("records", [])))
            replayed = control("Received signals").get("records", [])
            self.assertEqual([[c.get("text", "") for c in row["cells"]] for row in replayed],
                             [[c.get("text", "") for c in row["cells"]] for row in messages],
                             "replay changed or duplicated decoded content")
            event(4, control("Clear received")["id"])
            self.assertFalse(control("Received signals").get("records"))
            self.assertFalse(control("Replay")["enabled"], "cleared receive data remained replayable")
        finally:
            proc.stdin.close()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            proc.stdout.close()


if __name__ == "__main__":
    unittest.main()
