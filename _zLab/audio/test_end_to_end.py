#!/usr/bin/env python3
"""Opt-in Matrix duplex through the real worker, relay and fake audio companion.

Set LAB_RUN_LIVE_E2E=1, LAB_AUDIO_WORKER and LAB_FAKE_AUDIO. The worker runs
native Matrix DSP, while the companion loops scheduled PCM into dated input
in real time. No physical sound card, network or GPU is qualified here.
Separate cancellation and EOF cases preserve the incomplete-result contract.
"""
import json
import os
from pathlib import Path
import select
import struct
import subprocess
import sys
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
RELAY = ROOT / '_zLab/worker_relay.py'
TRANSPORT = ROOT / '_zLab/audio/transport.py'
MAX_FRAME = 8 * 1024 * 1024


def frame(magic, kind, payload=b''):
    return struct.pack('<4sII', magic, kind, len(payload)) + payload


def text(value):
    value = value.encode('utf-8')
    return struct.pack('<I', len(value)) + value


class Driver:
    def __init__(self, worker, local, timeout=90, extra_env=None):
        remote = [sys.executable, str(RELAY), '--live', '--file-channel', worker]
        # Local byte/frame limits bound this short real-time capture. Receiver
        # completion still comes from Matrix's physically scored quiet.
        local = [local, '--device', 'fake', '--capture-bytes', str(64 * 1024 * 1024),
                 '--playback-bytes', str(4 * 1024 * 1024), '--capture-frames', '3600000',
                 '--playback-prebuffer-frames', '4096']
        argv = [sys.executable, str(TRANSPORT), '--max-clock-offset', '0.2',
                '--local-utc-uncertainty', '0.001', '--remote-clock-drift-ppm', '10',
                '--remote-json', json.dumps(remote), '--local-json', json.dumps(local)]
        if os.environ.get('LAB_LIVE_DEBUG') == '1':
            argv.extend(('--debug-child-stderr', '--debug-audio-summary'))
        self.proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.PIPE, bufsize=0,
                                     env={**os.environ, **(extra_env or {})})
        self.deadline = time.monotonic() + timeout
        self.snapshot = None
        self.last = []

    def read_exact(self, count):
        out = bytearray()
        while len(out) < count:
            remaining = self.deadline - time.monotonic()
            if remaining <= 0 or not select.select([self.proc.stdout], [], [], remaining)[0]:
                raise AssertionError('live integration deadline; last UI: ' + repr(self.last[-8:]))
            data = os.read(self.proc.stdout.fileno(), count - len(out))
            if not data:
                error = self.proc.stderr.read(8192).decode('utf-8', 'replace')
                raise AssertionError('live transport closed: ' + error + '; last UI: ' + repr(self.last[-8:]))
            out.extend(data)
        return bytes(out)

    def update(self):
        magic, kind, size = struct.unpack('<4sII', self.read_exact(12))
        if magic != b'DPW1' or size > MAX_FRAME:
            raise AssertionError('invalid live output frame')
        payload = self.read_exact(size)
        if kind == 101:
            self.snapshot = json.loads(payload)
            # Keep only a short bounded diagnostic summary; no credentials.
            labels = [item.get('text', '') for item in self.snapshot.get('controls', [])
                      if item.get('kind') == 'label' and item.get('text')]
            self.last = (self.last + labels)[-16:]
            if os.environ.get('LAB_LIVE_TRACE') == '1':
                important = [v for v in labels if any(k in v for k in ('Matrix ', 'TX:', 'quiet', 'error', 'failed'))]
                cancel = next((v for v in self.snapshot['controls'] if v.get('label') == 'Cancel'), {})
                transition = (tuple(important), cancel.get('enabled'))
                if important and transition != getattr(self, '_previous_labels', None):
                    print('live fixture:', ' | '.join(important), 'Cancel:', cancel.get('enabled'), file=sys.stderr, flush=True)
                    if (os.environ.get('LAB_LIVE_TRACE_ALL') == '1' and
                            getattr(self, '_previous_cancel', False) and not cancel.get('enabled')):
                        print('live fixture labels on stop:', repr(labels), file=sys.stderr, flush=True)
                    self._previous_labels = transition
                    self._previous_cancel = cancel.get('enabled')
        elif kind == 103:
            raise AssertionError('native operation error: ' + payload[4:].decode('utf-8', 'replace'))
        elif kind == 104:
            raise AssertionError('native worker closed before completion')

    def wait(self, predicate):
        while not predicate():
            self.update()

    def control(self, label):
        return next((item for item in self.snapshot['controls']
                     if item.get('label', '').removesuffix(' →').removesuffix(' +') == label), None)

    def event(self, kind, target, value='', flags=0):
        sequence = int(self.snapshot['ack']) + 1
        payload = struct.pack('<IQQQIII', 1, int(self.snapshot['generation']), sequence,
                              int(target), kind, flags, 0) + text(value) + text('')
        self.proc.stdin.write(frame(b'DPL1', 0, frame(b'DPW1', 2, payload)))
        self.wait(lambda: int(self.snapshot['ack']) >= sequence)

    def page(self, name):
        tab = next(item for item in self.snapshot['tabs'] if item['label'] == name)
        self.event(11, tab['id'])
        self.wait(lambda: any(item['label'] == name and item['selected'] for item in self.snapshot['tabs']))

    def edit(self, label, value, kind=1):
        control = self.control(label)
        if control is None:
            raise AssertionError('missing control: ' + label)
        self.event(kind, control['id'], value)

    def close(self):
        self.proc.stdin.close()
        try:
            self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.proc.stdout.close()
        if os.environ.get('LAB_LIVE_DEBUG') == '1':
            diagnostics = self.proc.stderr.read(16384).decode('utf-8', 'replace')
            if diagnostics:
                print('fake-device diagnostics:', diagnostics, file=sys.stderr, flush=True)
        self.proc.stderr.close()


class MatrixLiveEndToEnd(unittest.TestCase):
    def start(self, **kwargs):
        worker = Path(os.environ.get('LAB_AUDIO_WORKER', ''))
        companion = Path(os.environ.get('LAB_FAKE_AUDIO', ''))
        self.assertTrue(worker.is_file(), 'LAB_AUDIO_WORKER must name the lab worker')
        self.assertTrue(companion.is_file(), 'LAB_FAKE_AUDIO must name the fake native companion')
        self.assertNotIn('LAB_AUDIO_FIXTURE_PREHISTORY_SECONDS', os.environ,
                         'real-time fixture must not inject receiver prehistory')
        driver = Driver(str(worker), str(companion), **kwargs)
        self.addCleanup(driver.close)
        driver.wait(lambda: driver.snapshot is not None)
        modem = next(c for c in driver.snapshot['controls'] if any(
            option['id'] == 'matrix' for option in c.get('options', [])))
        driver.event(2, modem['id'], 'matrix')
        return driver

    def configure(self, driver):
        driver.event(3, driver.control('Developer mode')['id'], flags=1)
        command = ('./datapump-gui --modem matrix --tx-power 1W --path-loss-db 4.21 '
                   '--noise-dbm-hz -73.5 --extra-margin-db 60 --oscillator crystal '
                   '--rf-oscillator crystal --spread-preset none --waveform 62.5 '
                   '--shift 0 --carrier auto --oscillator-environment verified-lock')
        driver.edit('Link command', command)
        driver.event(4, driver.control('Load')['id'])
        driver.edit('Operation', 'duplex', 2)
        driver.edit('Message text', 't')
        driver.wait(lambda: bool(driver.control('Transmit') and driver.control('Transmit')['enabled']))

    @unittest.skipUnless(os.environ.get('LAB_RUN_LIVE_E2E') == '1',
                         'explicit opt-in for bounded Matrix live DSP')
    def test_matrix_word_and_quiet_through_dated_loopback(self):
        driver = self.start()
        self.configure(driver)
        driver.event(4, driver.control('Transmit')['id'])
        driver.wait(lambda: any('Possible text · t' in ' '.join(c.get('text', '') for c in row['cells'])
                                for row in driver.control('Received signals').get('records', [])))
        rows = driver.control('Received signals')['records']
        self.assertEqual(len(rows), 1, rows)
        description = ' '.join(c.get('text', '') for c in rows[0]['cells'])
        self.assertIn('Possible text · t', description)
        # MessageHistory only publishes this final label on Decision::complete.
        # Incoming DATA and the first of two quiet slots have distinct labels.
        self.assertNotIn('Incoming', description)
        self.assertNotIn('Awaiting second quiet', description)
        self.assertIn('0101111111', driver.control('Signal details')['text'])
        driver.wait(lambda: not driver.control('Cancel')['enabled'])
        driver.wait(lambda: any('Matrix receiving' in c.get('text', '')
                                for c in driver.snapshot['controls']))
        self.assertEqual(len(driver.control('Received signals')['records']), 1)

    @unittest.skipUnless(os.environ.get('LAB_RUN_LIVE_CANCEL') == '1',
                         'explicit opt-in for cancellation before scheduled DATA')
    def test_cancel_before_data_does_not_complete_a_message(self):
        driver = self.start(timeout=45)
        self.configure(driver)
        driver.event(4, driver.control('Transmit')['id'])
        driver.wait(lambda: driver.control('Cancel')['enabled'])
        driver.event(4, driver.control('Cancel')['id'])
        driver.wait(lambda: not driver.control('Cancel')['enabled'])
        self.assertFalse(driver.control('Received signals').get('records'))

    @unittest.skipUnless(os.environ.get('LAB_RUN_LIVE_EOF') == '1',
                         'explicit opt-in for an incomplete physical capture')
    def test_early_capture_eof_does_not_complete_a_message(self):
        driver = self.start(timeout=30, extra_env={'LAB_AUDIO_FIXTURE_EOF_FRAMES': '3000'})
        driver.wait(lambda: any('physical capture ended before its planned cutoff' in c.get('text', '').lower()
                               for c in driver.snapshot['controls']))
        self.assertFalse(driver.control('Received signals').get('records'))


if __name__ == '__main__':
    unittest.main()
