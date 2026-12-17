"""Fast CLI text/files with optional encryption and observed physical completion."""
import json
import math
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest


PUMP = str(pathlib.Path(sys.argv.pop(1)).resolve())
SOURCE_BYTES = b"\x00\x00fast fixed intervals\xff\x80" + bytes(range(32)) + b"\x00\x00"
FAST_WAV_HEADER_SIZE = 60
FAST_WAV_DATA_SIZE_OFFSET = FAST_WAV_HEADER_SIZE - 4
WAVEFORM_NONCE_CODE_BITS = 60 * 8  # Fixed RS(60, 20) bootstrap word.
# General CLI round trips exercise the same framing with a short RRC. The
# dedicated bulk and dense-QAM cases below retain the standard cable geometry.
PROFILE = ("--profile", "wire", "--qam", "4", "--interleave", "1",
           "--symbol-rate", "12000", "--rolloff", "0.2")


def expected_single_carrier_samples(info, intervals, rolloff, quiet_samples, minimum_training_seconds=20,
                                    *, terminal_symbols=64):
    marker_symbols = 64  # Current locally configured short sync marker.
    pilot_symbols = 16
    baud = info["symbol_rate"]
    training = max(2048, math.ceil(minimum_training_seconds * baud / marker_symbols) * marker_symbols)
    bits_per_label = info["constellation"].bit_length() - 1
    nonce_labels = (WAVEFORM_NONCE_CODE_BITS + bits_per_label - 1) // bits_per_label
    pilot_stride = info["pilot_spacing_symbols"]
    nonce_groups = (nonce_labels + pilot_stride - 1) // pilot_stride
    nonce_symbols = marker_symbols + nonce_labels + nonce_groups * pilot_symbols
    markers = (intervals + info["marker_spacing_intervals"] - 1) // info["marker_spacing_intervals"]
    data_and_pilots = info["interval_symbols"] - marker_symbols
    # Include the carried terminal and the profile's two-sided pulse support.
    # With zero terminal symbols this gives the end of the last DATA pulse.
    symbols = (training + nonce_symbols + intervals * data_and_pilots +
               markers * marker_symbols + terminal_symbols + 2 * math.ceil(6.4 / rolloff) - 1)
    return math.floor(symbols * info["sample_rate"] / baud) + 1 + quiet_samples


class CommandRouting(unittest.TestCase):
    def test_retired_commands_cannot_start_a_different_modem(self):
        with tempfile.TemporaryDirectory() as directory:
            output = pathlib.Path(directory) / "unexpected.wav"
            for command in ("tx", "rx", "listen", "simulate", "estimate", "analyze-link",
                            "status-tx", "status-rx", "--tx", "--rx"):
                with self.subTest(command=command):
                    result = subprocess.run([PUMP, command, "--output", str(output), "--help"],
                                            capture_output=True, timeout=5)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(b"Robust Modem has been retired", result.stderr)
                    self.assertFalse(output.exists())
        info = subprocess.run([PUMP, "fast-info", "--estimate-bytes", "10"],
                              check=True, capture_output=True, timeout=10)
        self.assertEqual(json.loads(info.stdout)["format"], "capacity")


class FastCLI(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="datapump-fast-cli-")
        cls.addClassCleanup(cls.temporary.cleanup)
        cls.directory = pathlib.Path(cls.temporary.name)
        cls.key = cls.directory / "fast.key"
        cls.source = cls.directory / "source.bin"
        cls.wave = cls.directory / "source.wav"
        cls.plain_wave = cls.directory / "source-plain.wav"
        cls.source.write_bytes(SOURCE_BYTES)
        # One production-size keyring provides independent right/wrong keys.
        # No reduced keyfile policy or plaintext export is exposed to the CLI.
        generated = subprocess.run(
            [PUMP, "keygen", "--output", str(cls.key), "--key-names", "Fast,Other"],
            capture_output=True, timeout=90)
        if generated.returncode:
            raise AssertionError(generated.stderr.decode(errors="replace"))
        cls.key_options = ("--keyfile", cls.key, "--key-name", "Fast")
        transmitted = subprocess.run(
            [PUMP, "fast-tx", "--input", str(cls.source), "--output", str(cls.wave),
             *map(str, cls.key_options), *PROFILE, "--json"],
            capture_output=True, timeout=90)
        if transmitted.returncode:
            raise AssertionError(transmitted.stderr.decode(errors="replace"))
        cls.tx = json.loads(transmitted.stdout)
        plain = subprocess.run(
            [PUMP, "fast-tx", "--text", "short public fixture", "--output", str(cls.plain_wave),
             *PROFILE, "--json"], capture_output=True, timeout=90)
        if plain.returncode:
            raise AssertionError(plain.stderr.decode(errors="replace"))
        cls.plain_tx = json.loads(plain.stdout)

    def test_capacity_bulk_default(self):
        info = json.loads(self.run_pump("fast-info", "--estimate-bytes", "50000000").stdout)
        self.assertEqual(info["format"], "capacity")
        self.assertEqual(info["constellation"], 4194304)
        self.assertEqual(info["code_rate"], "8/9")
        self.assertEqual(info["marker_spacing_intervals"], 16)
        self.assertEqual(info["cycle_intervals"], 146)
        self.assertAlmostEqual(info["occupied_bandwidth_hz"], 18000, delta=1)
        self.assertEqual(info["symbol_rate"], 18000 / 1.02)
        self.assertLess(info["rs_parity_data_ratio"], 0.0031)
        intervals = 146 * (2 + 50_000_000 // 28_679)
        # Use the compiled schedule's complete per-interval symbol count;
        # count recurring short markers and the carried terminal independently.
        samples = expected_single_carrier_samples(info, intervals, .02, 300_000)
        self.assertEqual(info["estimated_intervals"], intervals)
        self.assertEqual(info["estimated_samples"], samples)
        self.assertAlmostEqual(info["estimated_source_bps"], 8 * 50_000_000 * 48_000 / samples)

    def test_dense_cable_long_burst_reserve(self):
        dense = ("--profile", "wire", "--expected-snr", "70", "--qam", 4194304)
        legacy = json.loads(self.run_pump("fast-info", "--profile", "wire", "--expected-snr", "65").stdout)
        self.assertEqual(legacy["constellation"], 1048576)
        self.assertEqual(legacy["burst_parity_cycles"], 3)
        at_cutoff, above_cutoff = (
            json.loads(self.run_pump("fast-info", *dense, "--estimate-bytes", size).stdout)
            for size in (25_000_000, 25_000_001)
        )
        self.assertFalse(at_cutoff["snr_preset_unmodified"])
        self.assertEqual(at_cutoff["modulation"], "qam")
        self.assertEqual(at_cutoff["constellation"], 4194304)
        self.assertEqual(at_cutoff["code_rate"], "8/9")
        self.assertEqual(at_cutoff["amplitude"], .28)
        self.assertEqual(at_cutoff["burst_data_cycles"], 255)
        self.assertEqual(at_cutoff["burst_parity_cycles"], 4)
        self.assertEqual(above_cutoff["estimated_intervals"] - at_cutoff["estimated_intervals"],
                         3 * at_cutoff["cycle_intervals"])
        explicit_code = json.loads(self.run_pump("fast-info", "--profile", "wire", "--expected-snr", 70,
                                                "--code-rate", "8/9").stdout)
        for field in ("modulation", "constellation", "code_rate", "amplitude", "burst_parity_cycles"):
            self.assertEqual(explicit_code[field], at_cutoff[field])
        explicit_amplitude = json.loads(self.run_pump("fast-info", "--profile", "wire", "--expected-snr", 70,
                                                     "--amplitude", .24).stdout)
        self.assertEqual(explicit_amplitude["modulation"], "qam")
        self.assertEqual(explicit_amplitude["amplitude"], .24)

    def test_tested_cable_apsk_long_burst_reserve(self):
        options = ("--profile", "wire", "--expected-snr", 70, "--sample-rate", 44100, *self.key_options)
        at_cutoff, above_cutoff, bulk = (
            json.loads(self.run_pump("fast-info", *options, "--estimate-bytes", size).stdout)
            for size in (25_000_000, 25_000_001, 50_000_000)
        )
        self.assertTrue(at_cutoff["snr_preset_unmodified"])
        self.assertTrue(at_cutoff["encrypted"])
        self.assertEqual(at_cutoff["modulation"], "apsk")
        self.assertEqual(at_cutoff["constellation"], 1 << 24)
        self.assertEqual(at_cutoff["code_rate"], "6/7")
        self.assertEqual(at_cutoff["burst_data_cycles"], 255)
        self.assertEqual(at_cutoff["burst_parity_cycles"], 8)
        private_mac_bytes = 32
        for size, info, repair_rows in ((25_000_000, at_cutoff, 1),
                                        (25_000_001, above_cutoff, 8)):
            with self.subTest(size=size):
                source_rows = 2 + (size + private_mac_bytes) // info["source_bytes_per_cycle"]
                self.assertLess(source_rows, info["burst_data_cycles"])
                self.assertEqual(info["estimated_intervals"], (source_rows + repair_rows) * info["cycle_intervals"])
        self.assertGreater(bulk["estimated_source_bps"], 300_000)

    def test_cable_apsk_admission(self):
        info = json.loads(self.run_pump("fast-info", "--cable-apsk", "--sample-rate", 44100,
                                       "--estimate-bytes", 50_000_000).stdout)
        self.assertEqual(info["modulation"], "apsk")
        self.assertEqual(info["waveform"], "single-carrier")
        self.assertEqual(info["constellation"], 1 << 24)
        self.assertEqual(info["code_rate"], "5/6")
        self.assertEqual(info["ldpc_blocks_per_cycle"], 16)
        self.assertEqual(info["burst_data_cycles"], 255)
        self.assertEqual(info["burst_parity_cycles"], 3)
        self.assertEqual(info["marker_spacing_intervals"], 64)
        self.assertEqual(info["audio_channels"], "left")
        self.assertEqual(info["sample_rate"], 44100)
        self.assertAlmostEqual(info["occupied_bandwidth_hz"], 17450, delta=.001)
        self.assertEqual(info["expected_snr_db"], 70)
        self.assertFalse(info["snr_preset_unmodified"])
        self.assertGreater(info["estimated_source_bps"], 300_000)
        for options in (("--profile", "ssb"), ("--expected-snr", 69.99),
                        ("--qam", 4194304), ("--fsk-mode", "2-62.5spacing_31.25rate-FSK"),
                        ("--code-rate", "8/9"), ("--ofdm-fft", 8192),
                        ("--delay-ms", .5)):
            with self.subTest(options=options):
                self.run_pump("fast-info", "--cable-apsk", *options, ok=False)
        self.run_pump("fast-info", "--qam", 1 << 24, ok=False)

    def test_cable_apsk_encrypted_s16_wav(self):
        common_options = ("--profile", "wire", "--sample-rate", 44100, *self.key_options)
        for name, mode in (("tested", ("--expected-snr", 70)), ("fixed", ("--cable-apsk",))):
            with self.subTest(name=name):
                options = (*common_options, *mode)
                wave = self.directory / f"cable-apsk-{name}.wav"
                out = self.directory / f"cable-apsk-{name}.bin"
                self.run_pump("fast-tx", *options, "--input", self.source, "--output", wave)
                with wave.open("rb") as stream:
                    header = stream.read(FAST_WAV_HEADER_SIZE)
                self.assertEqual(struct.unpack_from("<HHIIHH", header, 20),
                                 (1, 1, 44100, 88200, 2, 16))
                received = json.loads(self.run_pump("fast-rx", *options, "--input", wave, "--save", out,
                                                   "--json").stdout)
                self.assertTrue(received["complete"] and received["physical_complete"])
                self.assertTrue(received["encrypted"] and received["authenticated"])
                self.assertEqual(received["ldpc_failed_frames"], 0)
                self.assertEqual(out.read_bytes(), SOURCE_BYTES)

    def test_fsk_catalog_cli_admission(self):
        modes = (
            ("4-31.25spacing_31.25rate-FSK", 4, 31.25),
            ("2-62.5spacing_31.25rate-FSK", 2, 62.5),
        )
        for mode, tones, spacing in modes:
            with self.subTest(mode=mode):
                info = json.loads(self.run_pump("fast-info", "--profile", "wire", "--fsk-mode", mode).stdout)
                self.assertEqual(info["modulation"], "fsk")
                self.assertEqual(info["waveform"], "fsk")
                self.assertEqual(info["fsk_mode"], mode)
                self.assertNotIn("constellation", info)
                self.assertEqual(info["fsk_tones"], tones)
                self.assertAlmostEqual(info["fsk_spacing_hz"], spacing)
                self.assertEqual(info["symbol_rate"], 31.25)
                self.assertEqual(info["code_rate"], "1/2")
        self.run_pump("fast-info", "--profile", "ssb", "--fsk-mode", "8-62.5spacing_31.25rate-FSK", ok=False)
        self.run_pump("fast-info", "--fsk-mode", modes[0][0], "--qam", "16", ok=False)
        self.run_pump("fast-info", "--fsk-mode", modes[0][0], "--expected-snr", "-6", ok=False)
        admitted = json.loads(self.run_pump("fast-info", "--fsk-mode", modes[0][0],
                                            "--expected-snr", "30").stdout)
        self.assertEqual(admitted["modulation"], "fsk")
        self.assertEqual(admitted["expected_snr_db"], 30)
        self.assertFalse(admitted["snr_preset_unmodified"])
        self.run_pump("fast-info", "--fsk-mode", modes[0][0], "--code-rate", "3/4", ok=False)
        self.run_pump("fast-info", "--fsk-mode", modes[0][0], "--interleave", "2", ok=False)

    def test_local_output_routing(self):
        for profile in ("wire", "ssb", "fm", "acoustic", "acoustic-short"):
            for flag, mono, channels in (("--mono", True, "left"), ("--right-mono", True, "right"), ("--stereo", False, "stereo")):
                report = json.loads(self.run_pump("fast-info", "--profile", profile, flag).stdout)
                self.assertEqual(report["mono"], mono)
                self.assertEqual(report["audio_channels"], channels)
        self.run_pump("fast-info", "--mono", "--stereo", ok=False)
        self.run_pump("fast-info", "--mono", "--right-mono", ok=False)
        self.run_pump("fast-info", "--right-mono", "--stereo", ok=False)

    def test_recorded_wav_epoch_override(self):
        source = self.wave.read_bytes()
        # The Fast writer puts its optional dpfe chunk between fmt and data.
        # Remove only that chunk to model a radio/cassette recorder's WAV.
        self.assertEqual(source[36:40], b"dpfe")
        plain = bytearray(source[:36] + source[52:])
        struct.pack_into("<I", plain, 4, len(plain) - 8)
        recorded = self.directory / "recorded-without-epoch.wav"
        recorded.write_bytes(plain)
        expected_epoch = int(self.tx["waveform_epoch"])
        self.assertGreater(expected_epoch, 2 ** 53)
        replay = self.run_pump("fast-rx", "--input", recorded, "--epoch", str(expected_epoch),
                               *self.key_options, *PROFILE, "--json")
        result = json.loads(replay.stdout)
        self.assertTrue(result["complete"])
        self.assertEqual(result["waveform_epoch"], str(expected_epoch))
        self.run_pump("fast-rx", "--input", recorded, "--epoch", str(expected_epoch ^ 1),
                      *self.key_options, *PROFILE, "--json", ok=False)
        self.run_pump("fast-rx", "--input", self.wave, "--epoch", str(expected_epoch ^ 1),
                      *self.key_options, *PROFILE, "--json", ok=False)
        self.run_pump("fast-rx", "--input", recorded, "--epoch", "0",
                      *self.key_options, *PROFILE, ok=False)

    def test_short_acoustic_profile_is_separate(self):
        # A representative 63-byte text encoded to 116 bytes in the room tests.
        options = (*self.key_options, "--estimate-bytes", "116")
        bulk = json.loads(self.run_pump("fast-info", "--profile", "acoustic", "--expected-snr", "25", *options).stdout)
        short = json.loads(self.run_pump("fast-info", "--profile", "acoustic-short", "--expected-snr", "22", *options).stdout)
        self.assertEqual(short["profile"], "acoustic-short")
        self.assertEqual(short["format"], "capacity")
        self.assertEqual(short["waveform"], "ofdm")
        self.assertEqual(short["expected_snr_db"], 22)
        self.assertTrue(short["snr_preset_unmodified"])
        self.assertGreaterEqual(short["ofdm_training_blocks"], 6)
        self.assertLessEqual(short["ofdm_training_blocks"], 16)
        self.assertEqual(short["ldpc_frame_bits"], 1944)
        self.assertGreaterEqual(short["estimated_seconds"], 10)
        self.assertLess(short["estimated_seconds"], 13)
        self.assertEqual(bulk["profile"], "acoustic")
        self.assertEqual(bulk["waveform"], "ofdm")
        self.assertEqual(bulk["expected_snr_db"], 25)
        self.assertTrue(bulk["snr_preset_unmodified"])
        self.assertNotIn("ldpc_frame_bits", bulk)
        self.assertLess(short["estimated_seconds"], bulk["estimated_seconds"])
        for rate, systematic_bits in (("1/2", 7200), ("2/3", 10800), ("3/4", 11880)):
            report = json.loads(self.run_pump("fast-info", "--profile", "acoustic-short", "--code-rate", rate).stdout)
            parity = report["rs_parity_bytes"]
            aligned_bytes = (systematic_bits // 8) & ~1
            self.assertAlmostEqual(report["rs_parity_data_ratio"], parity / (aligned_bytes - parity))
        for rate in ("7/9", "8/9", "9/10"):
            self.run_pump("fast-info", "--profile", "acoustic-short", "--code-rate", rate, ok=False)

    def test_short_acoustic_default_minimum_and_first_source_area(self):
        args = ("--profile", "acoustic-short", "--expected-snr", "-6")
        info = json.loads(self.run_pump("fast-info", *args, "--estimate-bytes", "60").stdout)
        self.assertEqual(info["waveform"], "single-carrier")
        self.assertEqual(info["constellation"], 4)
        self.assertEqual(info["code_rate"], "2/3")
        self.assertEqual(info["ldpc_blocks_per_cycle"], 1)
        self.assertEqual(info["ldpc_frame_bits"], 1944)
        self.assertEqual(info["source_bytes_per_group"], 94)
        self.assertEqual(info["source_bytes_per_cycle"], 93)
        self.assertEqual(info["cycle_intervals"], 1)
        self.assertEqual(info["estimated_intervals"], 1)
        self.assertEqual(info["pilot_spacing_symbols"], 32)
        self.assertAlmostEqual(info["symbol_rate"], 918.030, places=3)
        self.assertAlmostEqual(info["selected_band_snr_db_assumed"], 6.01, places=2)
        # The first fixed source cycle carries its 32-byte salt/header and
        # protected source area. The separate waveform nonce, three seconds of
        # acquisition training and the profile's quiet tail also consume time.
        quiet_samples = 323_418
        samples = expected_single_carrier_samples(info, 1, .20, quiet_samples, minimum_training_seconds=3)
        self.assertEqual(info["estimated_samples"], samples)
        self.assertAlmostEqual(info["estimated_seconds"], samples / 48_000)
        self.assertGreaterEqual(info["estimated_seconds"], 10)
        self.assertLess(info["estimated_seconds"], 13)
        self.assertNotIn("inner_code", info)
        self.assertTrue(info["snr_preset_unmodified"])
        keyed = json.loads(self.run_pump("fast-info", *args, *self.key_options,
                                        "--estimate-bytes", "60").stdout)
        self.assertEqual(keyed["source_bytes_per_group"], 112)
        self.assertEqual(keyed["source_bytes_per_cycle"], 111)
        self.assertEqual(keyed["estimated_intervals"], 2)
        self.assertEqual(keyed["estimated_samples"],
                         expected_single_carrier_samples(keyed, 2, .20, quiet_samples, minimum_training_seconds=3))
        self.assertGreater(keyed["estimated_seconds"], info["estimated_seconds"])
        stronger = json.loads(self.run_pump("fast-info", *args, "--code-rate", "1/2").stdout)
        self.assertEqual(stronger["code_rate"], "1/2")
        self.assertEqual(stronger["ldpc_frame_bits"], 1944)
        self.assertFalse(stronger["snr_preset_unmodified"])
        for rate in ("7/9", "8/9", "9/10"):
            self.run_pump("fast-info", *args, "--code-rate", rate, ok=False)
        self.run_pump("fast-info", *args, "--interleave", "17", ok=False)
        self.run_pump("fast-info", *args, "--qam", "16", ok=False)

    def test_acoustic_profile(self):
        info = json.loads(self.run_pump("fast-info", "--profile", "acoustic").stdout)
        self.assertEqual(info["profile"], "acoustic")
        self.assertEqual(info["format"], "capacity")
        self.assertEqual(info["constellation"], 16)
        self.assertEqual(info["code_rate"], "3/4")
        self.assertEqual(info["ldpc_blocks_per_cycle"], 8)
        self.assertEqual(info["symbol_rate"], 48000 / 32768)
        self.assertEqual(info["waveform"], "ofdm")
        self.assertEqual(info["ofdm_fft_size"], 32768)
        self.assertEqual(info["ofdm_receiver_memory_samples"], 4096)
        self.assertGreater(info["occupied_bandwidth_hz"], 17480)
        self.assertLessEqual(info["occupied_bandwidth_hz"], 17500)
        self.assertEqual(info["amplitude"], .40)
        self.assertNotIn("marker_spacing_intervals", info)
        self.assertNotIn("pilot_spacing_symbols", info)
        self.assertTrue(info["mono"])
        implied = json.loads(self.run_pump("fast-info", "--profile", "acoustic",
                                         "--qam", "16").stdout)
        self.assertEqual(implied, info)
        self.assertEqual(json.loads(self.run_pump("fast-info", "--profile", "acoustic").stdout), info)
        self.assertEqual(info["ofdm_pilot_stride"], 16)
        dense = json.loads(self.run_pump("fast-info", "--profile", "acoustic",
                                        "--qam", "64", "--stereo").stdout)
        self.assertEqual(dense["constellation"], 64)
        self.assertEqual(dense["code_rate"], "3/4")
        self.assertEqual(dense["waveform"], "ofdm")
        self.assertFalse(dense["mono"])
        half = json.loads(self.run_pump("fast-info", "--profile", "acoustic",
                                      "--code-rate", "1/2", "--interleave", "1").stdout)
        self.assertEqual(half["profile"], "acoustic")
        self.assertEqual(half["code_rate"], "1/2")
        self.assertEqual(half["rs_parity_bytes"], 16)
        self.assertAlmostEqual(half["rs_parity_data_ratio"], 16 / 4034, delta=5e-9)
        two_thirds = json.loads(self.run_pump("fast-info", "--profile", "acoustic",
            "--code-rate", "2/3", "--interleave", "4").stdout)
        self.assertEqual(two_thirds["code_rate"], "2/3")
        self.assertEqual(two_thirds["rs_parity_bytes"], 68)
        self.assertEqual(two_thirds["source_bytes_per_cycle"], 21499)

    def test_declared_spread_selects_profile_and_binds_wav(self):
        declaration = ("--profile", "acoustic", "--delay-ms", "20", "--spread-margin", "2")
        clean = json.loads(self.run_pump("fast-info", "--profile", "acoustic", "--expected-snr", "25",
                                         "--estimate-bytes", "64", *self.key_options).stdout)
        spread = json.loads(self.run_pump("fast-info", *declaration,
                                          "--estimate-bytes", "64", *self.key_options).stdout)
        self.assertNotIn("receiver_assumptions", clean)
        self.assertEqual(spread["receiver_assumptions"], {"delay_ms": 20, "doppler_hz": 0, "margin": 2})
        self.assertEqual(spread["expected_snr_db"], 25)
        self.assertTrue(spread["snr_preset_unmodified"])
        self.assertEqual(spread["waveform"], "ofdm")
        self.assertEqual((clean["ofdm_fft_size"], clean["ldpc_blocks_per_cycle"]), (32768, 16))
        self.assertEqual(clean["code_rate"], "1/2")
        self.assertEqual(spread["ofdm_fft_size"], 8192)
        self.assertTrue(spread["ofdm_long_delay"])
        self.assertEqual(spread["symbol_rate"], spread["sample_rate"] / spread["ofdm_fft_size"])
        # The long-delay preset needs more training but uses fewer LDPC
        # blocks per cycle, so the total duration of a short file can shrink.
        self.assertGreaterEqual(clean["estimated_seconds"], 20)
        self.assertGreaterEqual(spread["estimated_seconds"], 40)

        moving_cases = ((0.5, 0.25, 2, "ofdm"),
                        (1, 0.5, 2, "single-carrier"),
                        (6, 10, 1, "parallel-fsk"))
        for delay_ms, doppler_hz, margin, waveform in moving_cases:
            with self.subTest(delay_ms=delay_ms, doppler_hz=doppler_hz, margin=margin):
                moving = json.loads(self.run_pump("fast-info", "--profile", "acoustic",
                                                 "--expected-snr", "26", "--delay-ms", str(delay_ms),
                                                 "--doppler-hz", str(doppler_hz),
                                                 "--spread-margin", str(margin)).stdout)
                self.assertEqual(moving["receiver_assumptions"],
                                 {"delay_ms": delay_ms, "doppler_hz": doppler_hz, "margin": margin})
                self.assertEqual(moving["profile"], "acoustic")
                self.assertEqual(moving["expected_snr_db"], 26)
                self.assertTrue(moving["snr_preset_unmodified"])
                self.assertEqual(moving["waveform"], waveform)
                if waveform == "ofdm":
                    self.assertTrue(moving["ofdm_long_delay"])
                    self.assertEqual(moving["ofdm_fft_size"], 8192)
                    self.assertEqual(moving["symbol_rate"], moving["sample_rate"] / 8192)
                elif waveform == "single-carrier":
                    self.assertEqual(moving["constellation"], 4)
                    self.assertEqual(moving["carrier_hz"], 1500)
                    self.assertEqual(moving["symbol_rate"], 125)
                    self.assertEqual(moving["code_rate"], "1/2")
                    self.assertEqual(moving["ldpc_blocks_per_cycle"], 4)
                else:
                    self.assertEqual(moving["fsk_tones"], 2)
                    self.assertEqual(moving["fsk_groups"], 32)
                    self.assertEqual(moving["fsk_spacing_hz"], 125)
                    self.assertEqual(moving["symbol_rate"], 15.625)

        radio = json.loads(self.run_pump("fast-info", "--profile", "ssb", "--delay-ms", "1",
                                          "--doppler-hz", "0.5", "--expected-snr", "20").stdout)
        self.assertEqual(radio["receiver_assumptions"], {"delay_ms": 1, "doppler_hz": 0.5, "margin": 1})
        self.assertEqual(radio["waveform"], "single-carrier")
        self.assertTrue(radio["snr_preset_unmodified"])

        wire_options = ("--profile", "wire", "--expected-snr", "62")
        wire = json.loads(self.run_pump("fast-info", *wire_options).stdout)
        native_wire = json.loads(self.run_pump("fast-info", *wire_options, "--sample-rate", "44100").stdout)
        self.assertEqual(wire["snr_reference_bandwidth_hz"], 17450)
        self.assertAlmostEqual(wire["occupied_bandwidth_hz"], 17450, places=5)
        self.assertEqual(wire["constellation"], 262144)
        self.assertEqual(native_wire["sample_rate"], 44100)
        self.assertTrue(native_wire["snr_preset_unmodified"])
        for field in ("symbol_rate", "carrier_hz", "occupied_bandwidth_hz", "code_rate", "cycle_intervals"):
            self.assertEqual(native_wire[field], wire[field])
        for spread_option in ("--delay-ms", "--doppler-hz"):
            self.run_pump("fast-info", *wire_options, spread_option, "1", ok=False)
        for sample_rate in ("44100", "48000"):
            tested_wire = json.loads(self.run_pump(
                "fast-info", "--profile", "wire", "--expected-snr", "70",
                "--sample-rate", sample_rate).stdout)
            self.assertTrue(tested_wire["snr_preset_unmodified"])
            self.assertEqual(tested_wire["modulation"], "apsk")
            self.assertEqual(tested_wire["constellation"], 1 << 24)
            self.assertEqual(tested_wire["burst_parity_cycles"], 8)
            self.assertEqual(tested_wire["code_rate"], "6/7")
            self.assertEqual(tested_wire["snr_reference_bandwidth_hz"], 17450)
            self.assertAlmostEqual(tested_wire["symbol_rate"], wire["symbol_rate"])

        wave = self.directory / "declared-spread.wav"
        destination = self.directory / "declared-spread.txt"
        message = "Match the channel declaration at both ends."
        self.run_pump("fast-tx", "--text", message, "--output", wave,
                      *declaration, *self.key_options)
        result = json.loads(self.run_pump("fast-rx", "--input", wave, "--save", destination,
                                          *declaration, *self.key_options, "--json").stdout)
        self.assertTrue(result["physical_complete"])
        self.assertTrue(result["authenticated"])
        self.assertEqual(destination.read_text(), message)

        rejected = self.directory / "incompatible-spread.wav"
        self.run_pump("fast-tx", "--text", message, "--output", rejected, *declaration,
                      "--ofdm-fft", "4096", "--ofdm-equalizer-memory", "512", ok=False)
        self.assertFalse(rejected.exists())

    def test_radio_capacity_defaults(self):
        source_bytes = 50_000_000
        for profile in ("ssb", "fm"):
            info = json.loads(self.run_pump("fast-info", "--profile", profile,
                                          "--estimate-bytes", str(source_bytes)).stdout)
            self.assertEqual(info["format"], "capacity")
            self.assertEqual(info["constellation"], 4 if profile == "ssb" else 64)
            self.assertEqual(info["code_rate"], "1/2" if profile == "ssb" else "3/4")
            self.assertAlmostEqual(info["occupied_bandwidth_hz"], 2400)
            self.assertAlmostEqual(info["symbol_rate"], 2400 / 1.1)
            self.assertEqual(info["marker_spacing_intervals"], 1 if profile == "ssb" else 4)
            self.assertEqual(info["pilot_spacing_symbols"], 16 if profile == "ssb" else 64)
            if profile == "ssb":
                self.assertEqual(info["ldpc_frame_bits"], 16200)
                self.assertEqual(info["ldpc_blocks_per_cycle"], 1)
                self.assertEqual(info["cycle_intervals"], 10)
                self.assertEqual(info["source_bytes_per_cycle"], 863)
                intervals = 10 * (2 + source_bytes // 863)
                # The 48 kHz waveform appends the exact profile-specific physical quiet tail.
                quiet_samples = 302_126
                samples = expected_single_carrier_samples(info, intervals, .10, quiet_samples)
                self.assertEqual(info["estimated_intervals"], intervals)
                self.assertEqual(info["estimated_samples"], samples)
                self.assertAlmostEqual(info["estimated_source_bps"], 8 * source_bytes * 48000 / samples)
            else:
                intervals = 146 * (2 + source_bytes // 24_191)
                samples = expected_single_carrier_samples(info, intervals, .10, 311_698)
                self.assertEqual(info["estimated_intervals"], intervals)
                self.assertEqual(info["estimated_samples"], samples)
                self.assertAlmostEqual(info["estimated_source_bps"], 8 * source_bytes * 48000 / samples)

    def test_ssb_short_default_promotes_manual_long_geometry(self):
        short = json.loads(self.run_pump("fast-info", "--profile", "ssb",
                                        "--estimate-bytes", "50000000").stdout)
        self.assertEqual(short["ldpc_frame_bits"], 16200)
        self.assertEqual((short["constellation"], short["code_rate"], short["ldpc_blocks_per_cycle"]),
                         (4, "1/2", 1))

        long = json.loads(self.run_pump("fast-info", "--profile", "ssb", "--qam", "4096",
                                        "--code-rate", "8/9", "--interleave", "8",
                                        "--estimate-bytes", "50000000").stdout)
        self.assertEqual(long["ldpc_frame_bits"], 64800)
        self.assertEqual((long["constellation"], long["code_rate"], long["ldpc_blocks_per_cycle"]),
                         (4096, "8/9", 8))
        self.assertGreater(long["estimated_source_bps"], short["estimated_source_bps"])

        restored = json.loads(self.run_pump("fast-info", "--profile", "ssb",
                                           "--estimate-bytes", "50000000").stdout)
        self.assertEqual(restored["ldpc_frame_bits"], 16200)
        self.assertEqual((restored["constellation"], restored["code_rate"], restored["ldpc_blocks_per_cycle"]),
                         (4, "1/2", 1))

    def test_expected_snr_presets_and_overrides(self):
        for profile, supported_snr, reference in (("wire", 25, 17450), ("acoustic", 0, 17500),
                                                   ("acoustic", 30, 17500), ("acoustic-short", 0, 17500),
                                                   ("acoustic-short", 30, 17500), ("ssb", 0, 2400),
                                                   ("fm", 3, 2400)):
            with self.subTest(profile=profile, snr=supported_snr):
                args = ("--profile", profile, "--expected-snr", supported_snr)
                info = json.loads(self.run_pump("fast-info", *args).stdout)
                self.assertEqual(info["expected_snr_db"], supported_snr)
                self.assertEqual(info["snr_reference_bandwidth_hz"], reference)
                self.assertTrue(info["snr_preset_unmodified"])
                if profile == "ssb":
                    self.assertEqual(info["ldpc_frame_bits"], 64800)
                self.assertLessEqual(info["occupied_bandwidth_hz"], reference)
                self.assertGreaterEqual(info["selected_band_snr_db_assumed"], 6)
                manual = json.loads(self.run_pump("fast-info", "--qam", "4", *args).stdout)
                self.assertEqual(manual["constellation"], 4)
                self.assertEqual(manual["symbol_rate"], info["symbol_rate"])
        fm_zero = self.run_pump("fast-info", "--profile", "fm", "--expected-snr", "0", ok=False)
        self.assertIn(b"No qualified complete-receiver Auto preset", fm_zero.stderr)
        for args in (("--expected-snr", "20", "--qam", "4194304"),
                     ("--profile", "acoustic", "--expected-snr", "-27"),
                     ("--profile", "ssb", "--expected-snr", "-20"),
                     ("--profile", "fm", "--expected-snr", "-20"),
                     ("--profile", "acoustic", "--expected-snr", "31"),
                     ("--profile", "acoustic-short", "--expected-snr", "31"),
                     ("--profile", "fm", "--expected-snr", "-21"),
                     ("--expected-snr", "nan")):
            self.run_pump("fast-info", *args, ok=False)

    def test_acoustic_ofdm_geometry_validation(self):
        acoustic = ("--profile", "acoustic")
        for name, value in (("ofdm-fft", "3000"), ("ofdm-equalizer-memory", "0"),
                            ("ofdm-equalizer-memory", "65536"), ("ofdm-low", "19000"),
                            ("ofdm-high", "24000"), ("ofdm-pilots", "1"),
                            ("ofdm-pilots", "33"), ("sample-rate", "44100"),
                            ("symbol-rate", "2000"), ("marker-spacing", "4")):
            with self.subTest(name=name, value=value):
                self.run_pump("fast-info", *acoustic, "--" + name, value, ok=False)
        self.run_pump("fast-info", "--profile", "wire", "--ofdm-fft", "8192", ok=False)
        info = json.loads(self.run_pump("fast-info", *acoustic, "--ofdm-fft", "16384",
                                       "--ofdm-equalizer-memory", "2048", "--estimate-bytes", "100000").stdout)
        self.assertEqual(info["ofdm_fft_size"], 16384)
        self.assertEqual(info["ofdm_receiver_memory_samples"], 2048)
        self.assertEqual(info["symbol_rate"], 48000 / 16384)
        self.assertGreater(info["estimated_seconds"], 6.25)

    def test_capacity_source_and_geometry(self):
        # Exercise the public CLI, S16 WAV, LDPC/RS, source endpoint, and an
        # independent source-byte comparison rather than only codec roundtrips.
        source = self.directory / "capacity-source.bin"
        payload = bytes(range(256)) * 17 + bytes(1000)
        source.write_bytes(payload)
        for order, rate, keyed in ((4096, "7/9", False), (16384, "9/10", True)):
            options = ("--qam", str(order), "--code-rate", rate)
            keys = self.key_options if keyed else ()
            wave = self.directory / f"capacity-{order}.wav"
            if not keyed:
                self.run_pump("fast-tx", *options, *keys, "--input", source, "--output", wave, ok=False)
                self.assertFalse(wave.exists())
                continue
            info = json.loads(self.run_pump("fast-info", *options, *keys,
                                          "--estimate-bytes", len(payload)).stdout)
            self.assertEqual(info["format"], "capacity")
            # 16384-QAM uses 14-bit labels. Each 2048-bit interval fits nine
            # full blocks of sixteen labels with two reserved anchor labels
            # per block. The final two labels cannot hold a three-label anchor.
            useful_bits = 9 * 14 * 14
            self.assertEqual(info["cycle_intervals"], math.ceil(4 * 64_800 / useful_bits))
            self.assertEqual(info["ldpc_blocks_per_cycle"], 4)
            self.assertLess(info["rs_parity_data_ratio"], .0031)
            self.assertGreaterEqual(info["rs_parity_data_ratio"], .003)
            wave = self.directory / f"capacity-{order}.wav"
            out = self.directory / f"capacity-{order}.bin"
            self.run_pump("fast-tx", *options, *keys, "--input", source, "--output", wave)
            self.assertEqual((wave.stat().st_size - FAST_WAV_HEADER_SIZE) // 2, info["estimated_samples"])
            received = json.loads(self.run_pump("fast-rx", *options, *keys,
                                              "--input", wave, "--save", out, "--json").stdout)
            self.assertTrue(received["complete"] and received["physical_complete"])
            self.assertEqual(received["authenticated"], keyed)
            self.assertEqual(out.read_bytes(), payload)
        for args in (("--apsk", "256"),
                     ("--interleave", "17"),
                     ("--code-rate", "7/8"),
                     ("--rs", "high-rate"),
                     ("--qam", "4096", "--marker-spacing", "0")):
            self.run_pump("fast-info", *args, ok=False)

    def test_capacity_dense_qam_s16_wav(self):
        # Keep the production baud, rolloff, pilot/marker spacing and depth.
        # Both the bootstrap and final source cycle must survive actual S16
        # quantization at each advertised audio rate, with either integrity mode.
        source = self.directory / "dense-source.bin"
        payload = bytes(range(98)) + b"\x80\x00"
        source.write_bytes(payload)
        for order, rate in ((1048576, "9/10"), (4194304, "8/9")):
            for sample_rate in (48000, 44100):
                for keyed in (False, True):
                    with self.subTest(order=order, rate=rate, sample_rate=sample_rate, keyed=keyed):
                        options = ("--qam", order,
                                   "--code-rate", rate, "--sample-rate", sample_rate)
                        keys = self.key_options if keyed else ()
                        if not keyed:
                            wave = self.directory / f"dense-{order}-{sample_rate}-{keyed}.wav"
                            self.run_pump("fast-tx", "--qam", order, "--code-rate", rate,
                                          "--sample-rate", sample_rate, "--input", source,
                                          "--output", wave, ok=False)
                            self.assertFalse(wave.exists())
                            continue
                        name = f"dense-{order}-{sample_rate}-{keyed}"
                        wave = self.directory / f"{name}.wav"
                        out = self.directory / f"{name}.bin"
                        info = json.loads(self.run_pump("fast-info", *options, *keys,
                                                      "--estimate-bytes", len(payload)).stdout)
                        self.run_pump("fast-tx", *options, *keys,
                                      "--input", source, "--output", wave)
                        with wave.open("rb") as stream:
                            header = stream.read(FAST_WAV_HEADER_SIZE)
                        self.assertEqual(struct.unpack_from("<HHIIHH", header, 20),
                                         (1, 1, sample_rate, sample_rate * 2, 2, 16))
                        self.assertEqual(struct.unpack_from("<4sI", header, 36), (b"dpfe", 8))
                        self.assertEqual(struct.unpack_from("<4s", header, FAST_WAV_DATA_SIZE_OFFSET - 4), (b"data",))
                        self.assertEqual((wave.stat().st_size - FAST_WAV_HEADER_SIZE) // 2, info["estimated_samples"])
                        received = json.loads(self.run_pump("fast-rx", *options, *keys,
                                                          "--input", wave, "--save", out, "--json").stdout)
                        self.assertTrue(received["complete"] and received["physical_complete"])
                        self.assertEqual(received["encrypted"], keyed)
                        self.assertEqual(received["authenticated"], keyed)
                        self.assertEqual(received["ldpc_frames"], 8)
                        self.assertEqual(received["ldpc_failed_frames"], 0)
                        self.assertEqual(received["source_bytes"], len(payload))
                        self.assertEqual(out.read_bytes(), payload)

    def test_capacity_rs_ratio_excludes_alignment_byte(self):
        info = json.loads(self.run_pump("fast-info",
                                      "--code-rate", "3/4", "--interleave", "1").stdout)
        # K=48600 gives 6075 systematic bytes. GF(65536) uses 6074 bytes:
        # 20 parity bytes and 6054 data bytes, with one separate alignment byte.
        self.assertEqual(info["rs_parity_bytes"], 20)
        self.assertAlmostEqual(info["rs_parity_data_ratio"], 20 / 6054, delta=5e-9)

    def run_pump(self, *args, ok=True):
        result = subprocess.run([PUMP, *map(str, args)], capture_output=True, timeout=90)
        self.assertEqual(result.returncode, 0 if ok else 2,
                         result.stderr.decode(errors="replace") + result.stdout.decode(errors="replace"))
        return result

    def test_profiles_and_fixed_geometry(self):
        for profile in ("wire", "ssb", "fm", "acoustic", "acoustic-short"):
            with self.subTest(profile=profile):
                report = json.loads(self.run_pump("fast-info", "--profile", profile).stdout)
                self.assertEqual(report["profile"], profile)
                self.assertEqual(report["physical_interval_bits"], 2048)
                self.assertGreater(report["cycle_intervals"], 0)
                self.assertGreater(report["ciphertext_bytes"], 0)
                self.assertFalse(report["encrypted"])
                self.assertFalse(report["confidential"])
                self.assertTrue(report["ciphertext_randomized"])
                self.assertEqual(report["security_mode"], "amateur-zeros")
                self.assertNotIn("packet_bytes", report)
                self.assertEqual(report["format"], "capacity")
        encrypted = json.loads(self.run_pump("fast-info", *self.key_options).stdout)
        self.assertTrue(encrypted["encrypted"])
        self.assertEqual(encrypted["security_mode"], "confidential")
        public = json.loads(self.run_pump("fast-info", "--amateur-zeros").stdout)
        self.assertFalse(public["encrypted"])
        self.assertEqual(public["security_mode"], "amateur-zeros")
        alias = json.loads(self.run_pump("fast-info", "--no-encryption").stdout)
        self.assertEqual(alias["security_mode"], "amateur-zeros")

    def test_help_and_invalid_local_options(self):
        help_text = self.run_pump("fast-tx", "--help").stdout
        self.assertIn(b"2048", help_text)
        self.assertIn(b"EOF/cancellation is not physical end", help_text)
        self.assertIn(b"--mono", help_text)
        self.assertIn(b"--stereo", help_text)
        self.assertIn(b"acoustic-short", help_text)
        for option, value in (("profile", "unknown"), ("apsk", "32"),
                              ("interleave", "0"), ("interleave", "17"),
                              ("sample-rate", "8000"), ("sample-rate", "192001"),
                              ("code-rate", "2/5"),
                              ("delay-ms", "-0.01"), ("doppler-hz", "nan"),
                              ("doppler-hz", "1001"), ("spread-margin", "3.01"),
                              ("quota-mb", "0"), ("quota-mb", "16385"),
                              ("qam", "18446744073709551616")):
            with self.subTest(option=option, value=value):
                self.run_pump("fast-info", "--" + option, value, ok=False)
        self.run_pump("fast-info", "--snr", "40", ok=False)
        self.run_pump("fast-info", "--format", "classic", ok=False)
        self.run_pump("fast-info", "--apsk", "4", ok=False)
        self.run_pump("fast-info", "--interleave", ok=False)
        self.run_pump("fast-tx", "--input", self.source, "--output", self.directory / "no-key.wav", "--encrypt", ok=False)
        self.run_pump("fast-info", "--encrypt", ok=False)
        self.run_pump("fast-info", "--encrypt", "--no-encryption", *self.key_options, ok=False)
        self.run_pump("fast-info", "--keyfile", self.key, "--no-encryption", ok=False)
        self.run_pump("fast-info", "--key-name", "Fast", ok=False)
        self.run_pump("fast-info", "--pad", self.directory / "orphan.pad", ok=False)
        self.run_pump("fast-info", "--no-encryption", "--key-name", "ignored",
                      "--pad", self.directory / "ignored.pad", ok=False)
        self.run_pump("fast-tx", "--text", "one", "--input", self.source,
                      "--output", self.directory / "two-sources.wav", ok=False)
        self.run_pump("fast-tx", "--output", self.directory / "no-source.wav", ok=False)
        self.run_pump("fast-rx", "--input", self.wave, "--text", "invalid", ok=False)
        self.run_pump("fast-tx", "--text", "x" * 32769,
                      "--output", self.directory / "too-large.wav", ok=False)
        self.run_pump("fast-tx", "--text", "é" * 16385,
                      "--output", self.directory / "utf8-too-large.wav", ok=False)

    def test_streamed_encrypted_wav_and_explicit_save(self):
        # The Fast and Other entries and fixed framing add 365 bytes.
        self.assertEqual(self.key.stat().st_size, 16 * 1024 * 1024 + 365)
        self.assertEqual(self.tx["source_bytes"], len(SOURCE_BYTES))
        self.assertFalse(self.tx["complete"])
        self.assertTrue(self.tx["encrypted"])
        destination = self.directory / "received.bin"
        result = json.loads(self.run_pump("fast-rx", "--input", self.wave,
            "--save", destination, *self.key_options, *PROFILE, "--json").stdout)
        self.assertTrue(result["physical_complete"])
        self.assertTrue(result["complete"])
        self.assertFalse(result["cancelled"])
        self.assertEqual(result["source_bytes"], len(SOURCE_BYTES))
        self.assertEqual(destination.read_bytes(), SOURCE_BYTES)
        self.assertTrue(result["is_attachment"])
        self.assertEqual(result["filename"], self.source.name)
        self.assertGreater(result["authenticated_groups"], 0)
        self.assertTrue(result["encrypted"])
        self.assertTrue(result["authenticated"])
        self.assertEqual(result["checksum_groups"], 0)
        self.assertFalse(result["decoding_stopped"])
        self.assertEqual(result["failed_cycles"], 0)
        self.assertGreater(result["coding_cycles"], 1)
        self.assertGreaterEqual(result["verified_bytes"], len(SOURCE_BYTES))
        self.assertNotIn("text_preview", result)
        self.assertGreater(result["intervals"], 0)

    def test_public_zero_mode_rejects_files_and_file_saves(self):
        self.assertFalse(self.plain_tx["encrypted"])
        wave = self.directory / "unprotected-file.wav"
        self.run_pump("fast-tx", "--input", self.source, "--output", wave, *PROFILE, ok=False)
        self.assertFalse(wave.exists())
        destination = self.directory / "public-text-save.txt"
        self.run_pump("fast-rx", "--input", self.plain_wave, "--save", destination,
                      *PROFILE, ok=False)
        self.assertFalse(destination.exists())

    def test_received_attachment_name_uses_restricted_ascii(self):
        source = self.directory / "payload;(x)&caf\u00e9.bin"
        source.write_bytes(SOURCE_BYTES)
        wave = self.directory / "restricted-name.wav"
        destination = self.directory / "restricted-name-saved.bin"
        self.run_pump("fast-tx", "--input", source, "--output", wave, *self.key_options, *PROFILE)
        result = json.loads(self.run_pump("fast-rx", "--input", wave, "--save", destination,
                                        *self.key_options, *PROFILE, "--json").stdout)
        self.assertTrue(result["complete"])
        self.assertEqual(result["filename"], "received.bin")
        self.assertEqual(destination.read_bytes(), SOURCE_BYTES)

    def test_text_utf8_newlines_and_empty_text_in_both_modes(self):
        for encrypted in (False, True):
            options = (*self.key_options, "--encrypt") if encrypted else ()
            for index, text in enumerate(("Hello, pump!\nΚαλημέρα\t世界 🙂\n", "")):
                with self.subTest(encrypted=encrypted, text=text):
                    wave = self.directory / f"text-{encrypted}-{index}.wav"
                    destination = self.directory / f"text-{encrypted}-{index}.txt"
                    tx = json.loads(self.run_pump("fast-tx", "--text", text,
                        "--output", wave, *options, *PROFILE, "--json").stdout)
                    self.assertEqual(tx["source_bytes"], len(text.encode("utf-8")))
                    self.assertEqual(tx["encrypted"], encrypted)
                    result = json.loads(self.run_pump("fast-rx", "--input", wave,
                        *( ("--save", destination) if encrypted else () ),
                        *options, *PROFILE, "--json").stdout)
                    self.assertTrue(result["complete"])
                    self.assertEqual(result["authenticated"], encrypted)
                    self.assertEqual(result["encrypted"], encrypted)
                    self.assertNotIn("text_preview", result)
                    if encrypted:
                        self.assertEqual(destination.read_bytes(), text.encode("utf-8"))
                    else:
                        self.assertFalse(destination.exists())
                    self.assertFalse(result["is_attachment"])
                    self.assertEqual(result["filename"], "")
        plain_text = self.directory / "text-False-0.wav"
        human = self.run_pump("fast-rx", "--input", plain_text, *PROFILE).stdout.decode("utf-8")
        self.assertNotIn("Received text (escaped):", human)
        self.assertNotIn("Hello, pump!\\n", human)
        self.assertIn("confidentiality off", human)
        self.assertIn("checksum", human.lower())
        self.assertNotIn("; authenticated", human)

    def test_attachment_marker_only_at_byte_zero_and_empty_file(self):
        marker = "#ATTACHMENT### file.bin #ATTACHMENT### "
        for index, text in enumerate((marker + "payload", "prefix " + marker + "payload")):
            wave = self.directory / f"attachment-marker-{index}.wav"
            destination = self.directory / f"attachment-marker-{index}.bin"
            self.run_pump("fast-tx", "--text", text, "--output", wave,
                          *self.key_options, *PROFILE)
            result = json.loads(self.run_pump("fast-rx", "--input", wave, "--save", destination,
                                             *self.key_options, *PROFILE, "--json").stdout)
            self.assertEqual(result["is_attachment"], index == 0)
            self.assertEqual(result["filename"], "file.bin" if index == 0 else "")
            self.assertEqual(destination.read_bytes(), b"payload" if index == 0 else text.encode("utf-8"))
        for name in ("../bad", "café.bin", "NUL.txt"):
            text = f"#ATTACHMENT### {name} #ATTACHMENT### payload"
            wave = self.directory / "unsafe-attachment-marker.wav"
            self.run_pump("fast-tx", "--text", text, "--output", wave, *self.key_options, *PROFILE, ok=False)
            self.assertFalse(wave.exists())
        source = self.directory / "empty-attachment.bin"
        source.write_bytes(b"")
        wave = self.directory / "empty-attachment.wav"
        destination = self.directory / "empty-attachment-out.bin"
        tx = json.loads(self.run_pump("fast-tx", "--input", source, "--output", wave, *self.key_options, *PROFILE, "--json").stdout)
        result = json.loads(self.run_pump("fast-rx", "--input", wave, "--save", destination,
                                         *self.key_options, *PROFILE, "--json").stdout)
        self.assertEqual(tx["source_bytes"], 0)
        self.assertEqual(result["source_bytes"], 0)
        self.assertTrue(result["is_attachment"])
        self.assertEqual(result["filename"], source.name)
        self.assertEqual(destination.read_bytes(), b"")

    def test_explicit_plaintext_tx_without_preview(self):
        text = "x" * 4095 + "🙂 trailing text\n"
        wave = self.directory / "long-text.wav"
        destination = self.directory / "long-public-text.txt"
        tx = json.loads(self.run_pump("fast-tx", "--text", text, "--output", wave,
            "--amateur-zeros", *PROFILE, "--json").stdout)
        self.assertFalse(tx["encrypted"])
        self.assertEqual(tx["source_bytes"], len(text.encode("utf-8")))
        result = json.loads(self.run_pump("fast-rx", "--input", wave, *PROFILE, "--json").stdout)
        self.assertTrue(result["complete"])
        self.assertFalse(result["authenticated"])
        self.assertEqual(result["source_bytes"], len(text.encode("utf-8")))
        self.assertNotIn("text_preview", result)
        self.assertNotIn("preview_truncated", result)
        self.run_pump("fast-rx", "--input", wave, "--save", destination,
                      *PROFILE, ok=False)
        self.assertFalse(destination.exists())

    def test_encryption_mismatch_never_falls_back(self):
        for wave, options, name in (
            (self.wave, (), "encrypted-as-plain"),
            (self.plain_wave, self.key_options, "plain-as-encrypted"),
        ):
            destination = self.directory / (name + ".bin")
            result = json.loads(self.run_pump("fast-rx", "--input", wave, "--save", destination,
                *options, *PROFILE, "--json", ok=False).stdout)
            self.assertFalse(result["complete"])
            self.assertFalse(result["authenticated"])
            self.assertNotIn("text_preview", result)
            self.assertFalse(destination.exists())

    def test_wrong_key_never_saves(self):
        destination = self.directory / "wrong-key.bin"
        result = json.loads(self.run_pump("fast-rx", "--input", self.wave,
            "--keyfile", self.key, "--key-name", "Other", "--save", destination,
            *PROFILE, "--json", ok=False).stdout)
        self.assertFalse(result["complete"])
        self.assertFalse(result["authenticated"])
        self.assertFalse(result["physical_complete"])
        self.assertEqual(result["intervals"], 0)
        self.assertEqual(result["coding_cycles"], 0)
        self.assertEqual(result["verified_bytes"], 0)
        self.assertEqual(result["source_bytes"], 0)
        self.assertFalse(destination.exists())

    def test_valid_container_eof_does_not_complete(self):
        info = json.loads(self.run_pump("fast-info", *PROFILE, "--json").stdout)
        for encrypted in (False, True):
            path = self.directory / f"before-terminal-{encrypted}.wav"
            shutil.copyfile(self.wave if encrypted else self.plain_wave, path)
            tx = self.tx if encrypted else self.plain_tx
            with path.open("r+b") as file:
                header = file.read(FAST_WAV_HEADER_SIZE)
                self.assertEqual(header[:4], b"RIFF")
                self.assertEqual(struct.unpack_from("<4s", header, FAST_WAV_DATA_SIZE_OFFSET - 4), (b"data",))
                rate = struct.unpack_from("<I", header, 24)[0]
                self.assertEqual(rate, info["sample_rate"])
                source_size = struct.unpack_from("<I", header, FAST_WAV_DATA_SIZE_OFFSET)[0]
                # RRC support overlaps DATA and the terminal. Keep the full
                # DATA pulse support and cut before a full terminal observation.
                retained = 2 * expected_single_carrier_samples(info, tx["intervals"], .20, 0,
                                                               terminal_symbols=0)
                self.assertGreater(retained, 0)
                self.assertLess(retained, source_size)
                file.truncate(FAST_WAV_HEADER_SIZE + retained)
                file.seek(4)
                file.write(struct.pack("<I", FAST_WAV_HEADER_SIZE - 8 + retained))
                file.seek(FAST_WAV_DATA_SIZE_OFFSET)
                file.write(struct.pack("<I", retained))
            destination = self.directory / f"incomplete-{encrypted}.bin"
            options = self.key_options if encrypted else ()
            result = json.loads(self.run_pump("fast-rx", "--input", path, "--save", destination,
                *options, *PROFILE, "--json", ok=False).stdout)
            self.assertFalse(result["physical_complete"])
            self.assertFalse(result["complete"])
            self.assertGreater(result["intervals"], 0)
            self.assertFalse(result["authenticated"])
            self.assertEqual(result["source_bytes"], 0)
            self.assertNotIn("text_preview", result)
            self.assertFalse(destination.exists())

    def test_never_overwrite_outputs(self):
        destination = self.directory / "keep.bin"
        destination.write_bytes(b"keep existing file")
        for wave, options in ((self.wave, self.key_options),):
            self.run_pump("fast-rx", "--input", wave, "--save", destination,
                *options, *PROFILE, ok=False)
            self.assertEqual(destination.read_bytes(), b"keep existing file")
            contents = wave.read_bytes()
            self.run_pump("fast-tx", "--input", self.source, "--output", wave,
                *options, *PROFILE, ok=False)
            self.assertEqual(wave.read_bytes(), contents)
            self.run_pump("fast-tx", "--text", "do not overwrite", "--output", wave,
                *options, *PROFILE, ok=False)
            self.assertEqual(wave.read_bytes(), contents)


if __name__ == "__main__":
    unittest.main()
