"""Exercise the native simulator's physical UTC and oscillator controls."""

import subprocess
import sys


def run(*arguments, workers=1, timeout=15):
    return subprocess.run(
        [sys.argv[1], "--compute", "cpu", "--workers", str(workers), "--no-detector", *arguments],
        capture_output=True, check=False, text=True, timeout=timeout,
    )


def assert_rejected(message, *arguments):
    result = run(*arguments)
    assert result.returncode != 0 and message in result.stderr + result.stdout, result


def fields_from(line):
    return dict(word.split("=", 1) for word in line.split() if "=" in word)


for selector in (("--data-address", "4"), ("--data-utc-ns", "2048000000")):
    result = run("--waveform", "62.5", "--copies", "1", "--en0", "60", "--quiet-slots", "1",
                 "--configured-start", "--channel", "flat", *selector)
    assert result.returncode == 0, result
    trial = next(line for line in result.stdout.splitlines() if line.startswith("trial="))
    fields = fields_from(trial)
    assert fields["data_utc_ns"] == "2048000000", trial
    assert fields["admitted_data_address"] == "4" and fields["completion_address"] == "5", trial
    assert fields["data_words"] == fields["completion_count"] == "1", trial
    assert fields["input_gaps"] == "0" and int(fields["scored_through"]) > 0, trial

assert_rejected("has no legal physical opening", "--waveform", "62.5", "--copies", "1", "--data-address", "1")
assert_rejected("has multiple legal openings", "--data-address", "1")
assert_rejected("exact time grid", "--data-utc-ns", "1")
assert_rejected("clock offset within 1000 ppm", "--quiet", "--data-address", "1", "--clock-ppm", "-1000000")
assert_rejected("Quiet listening needs --quiet", "--quiet-listen-seconds", "1")
assert_rejected("Quiet listening needs --quiet", "--quiet", "--quiet-listen-seconds", "1",
                "--quiet-window-seconds", "1")
assert_rejected("Quiet listening needs --quiet", "--quiet", "--quiet-listen-seconds", "1",
                "--configured-start")
assert_rejected("Quiet listening needs --quiet", "--quiet", "--quiet-listen-seconds", "604801")

quiet = run("--link-auto", "--tx-dbm", "0", "--path-loss-db", "100", "--noise-dbm-hz", "-174",
            "--extra-margin-db", "3", "--oscillator", "crystal", "--rf-oscillator", "gpsdo-xo",
            "--spread-preset", "hf-best", "--waveform", "auto", "--shift", "1.44e8",
            "--oscillator-environment", "verified-lock", "--energy-cutoff", "1e9", "--coherent-cutoff", "1e9",
            "--quiet", "--quiet-listen-seconds", "1")
assert quiet.returncode == 0, quiet
quiet_trial = fields_from(next(line for line in quiet.stdout.splitlines() if line.startswith("trial=")))
quiet_result = fields_from(next(line for line in quiet.stdout.splitlines() if line.startswith("quiet_trial=")))
assert "background_noise=fresh_cryptographic" in quiet.stdout, quiet.stdout
assert quiet_trial["quiet_input"] == "1", quiet_trial
assert float(quiet_result["quiet_capture_seconds"]) > 1, quiet_result
assert 0 < float(quiet_result["quiet_exposure_seconds"]) <= 1 and quiet_result["false_openings"] == "0", quiet_result
assert quiet_result["false_helper_openings"] == "0" and quiet_result["quiet_trial"] == "0", quiet_result

short_quiet = run("--waveform", "62.5", "--copies", "1", "--quiet", "--quiet-listen-seconds", "0.00001",
                  "--energy-cutoff", "1e9", "--coherent-cutoff", "1e9")
assert short_quiet.returncode != 0, short_quiet
short_result = fields_from(next(line for line in short_quiet.stdout.splitlines() if line.startswith("quiet_trial=")))
assert float(short_result["quiet_exposure_seconds"]) == 0, short_result

# A deliberately permissive comparison produces several tracked words in
# the same episode. Every additional DATA must not count as a fresh opening.
ongoing = run("--waveform", "62.5", "--copies", "1", "--quiet", "--quiet-listen-seconds", "2",
              "--energy-cutoff", "1e-6", "--coherent-cutoff", "1e-6", "--ordinals", "1")
assert ongoing.returncode == 1, ongoing
ongoing_trial = fields_from(next(line for line in ongoing.stdout.splitlines() if line.startswith("trial=")))
ongoing_result = fields_from(next(line for line in ongoing.stdout.splitlines() if line.startswith("quiet_trial=")))
assert int(ongoing_trial["data_words"]) > 1 and ongoing_trial["completion_count"] == "0", ongoing_trial
assert ongoing_result["false_openings"] == "1" and "first_false_opening_score" in ongoing_result, ongoing_result

period = 2_000_000_000  # Standard waveform opening period in nanoseconds.
last_opening = str((2**63 - 1) // period * period)
assert_rejected("quiet capture start lies outside", "--quiet", "--data-utc-ns", last_opening, "--utc-clock-offset", "60")
assert_rejected("quiet capture exceeds", "--quiet", "--data-utc-ns", last_opening)
assert_rejected("requires a declared oscillator and a blind DATA replay",
                "--radio-restart", "0.05:0.05:-1:1")
assert_rejected("Specify only one Matrix radio restart", "--link-auto",
                "--radio-restart", "0.05:0.05:0:0", "--radio-restart", "0.1:0.05:0:0")
assert_rejected("use zero fractions for a phase-only restart", "--link-auto", "--path-loss-db", "100",
                "--rf-oscillator", "baseband-clock", "--radio-restart", "0.05:0.05:-1:1")
assert_rejected("A DATA outage RF return requires a declared oscillator", "--data-outage", "11:10:0.95")
assert_rejected("Specify only one Matrix DATA outage", "--data-outage", "11:10",
                "--data-outage", "14:5")


def plan(*arguments):
    result = run("--link-auto", "--plan-only", "--path-loss-db", "100", *arguments)
    assert result.returncode == 0, result
    return fields_from(result.stdout.splitlines()[0])


automatic = plan()
assert automatic["fec_channel"] == "0" and float(automatic["rf_shift_hz"]) == 0, automatic
# The dial is the RF translation, including when Auto chooses the audio center.
# Fractional absolute carriers are already specified in the RF domain.
for shift, carrier, nominal in (("27432189", "auto", 27432189 + 1550),
                                ("43219876.125", "43.221726188MHz", 43221726.188)):
    point = plan("--shift", shift, "--carrier", carrier, "--rf-oscillator", "ic-7100")
    assert point["plan_fits"] == "1" and float(point["rf_shift_hz"]) == float(shift), point
    assert float(point["nominal_carrier_hz"]) == nominal, point
    assert float(point["planned_receive_audio_center_hz"]) == nominal - float(shift), point
for channel in (0, 1, 10, "01", "11", "10000", "99999", "a", "abcd", "abcde", "00001"):
    selected = plan("--fec-channel", str(channel), "--shift", "1.44e8",
                    "--rf-oscillator", "gpsdo-xo", "--oscillator-environment", "verified-lock")
    assert selected["fec_channel"] == str(channel), selected
    assert float(selected["rf_shift_hz"]) == 144000000, selected
for channel in ("-1", "1.5", "100000", "abc_def", "abcdef", "ab09cdef12", "dog25", "25dog", "1e0", "suggest", "A", "é"):
    assert_rejected("--fec-channel", "--fec-channel", channel)
assert_rejected("Unknown option --cdma-channel", "--cdma-channel", "field")
assert_rejected("Repeated option --fec-channel", "--fec-channel", "0", "--fec-channel", "1")
assert_rejected("Repeated option --shift", "--shift", "0", "--shift", "1")
assert_rejected("--shift", "--shift", "nan")

# Manual waveform controls use the same channel and nominal RF translation.
manual_channel = run("--waveform", "62.5", "--copies", "1", "--en0", "60", "--quiet-slots", "1",
                     "--configured-start", "--channel", "flat", "--data-address", "4",
                     "--fec-channel", "10", "--shift", "144000000")
assert manual_channel.returncode == 0, manual_channel
manual_summary = fields_from(next(line for line in manual_channel.stdout.splitlines() if line.startswith("trials=")))
assert manual_summary["fec_channel"] == "10" and float(manual_summary["rf_shift_hz"]) == 144000000, manual_summary
assert automatic["oscillator_environment"] == "auto", automatic
assert float(automatic["resolved_carrier_slew_hz_per_second"]) > 0, automatic
assert float(automatic["resolved_rf_slew_ppm_per_second"]) == 0, automatic
assert plan("--oscillator-environment", "auto") == automatic
hvac = plan("--oscillator-environment", "indoor-hvac")
assert hvac["resolved_carrier_slew_hz_per_second"] == automatic["resolved_carrier_slew_hz_per_second"], hvac
steady = plan("--oscillator-environment", "steady-room", "--oscillator-motion", "stationary")
rapid = plan("--oscillator-environment", "rapid-thermal")
assert steady["oscillator_environment"] == "steady-room" and rapid["oscillator_environment"] == "rapid-thermal"
assert (float(steady["resolved_clock_slew_ppm_per_second"])
        < float(hvac["resolved_clock_slew_ppm_per_second"])
        < float(rapid["resolved_clock_slew_ppm_per_second"]))
offset = plan("--oscillator-environment", "offset-only")
assert offset["oscillator_environment"] == "offset-only" and offset["resolved_carrier_slew_hz_per_second"] == "unknown"
assert plan("--carrier-slew-hz-per-second", "unknown") == offset
daily = plan("--experimental-daily-carrier")
assert daily["oscillator_environment"] == "experimental-daily", daily
assert plan("--oscillator-motion", "daily") == daily
custom = plan("--carrier-slew-hz-per-second", "1.25")
assert custom["oscillator_environment"] == "custom" and float(custom["resolved_carrier_slew_hz_per_second"]) == 1.25

ic7100 = plan("--tx-dbm", "0", "--path-loss-db", "175", "--noise-dbm-hz", "-174",
              "--extra-margin-db", "3", "--oscillator", "crystal", "--rf-oscillator", "ic-7100",
              "--spread-preset", "hf-midlatitude-moderate", "--waveform", "auto", "--shift", "3e7",
              "--oscillator-environment", "auto")
assert ic7100["plan_fits"] == "1" and float(ic7100["estimated_margin_db"]) >= 3, ic7100
assert ic7100["declared_clock_bound_ppm"] == "100" and ic7100["declared_rf_bound_ppm"] == "1", ic7100
assert 30 < float(ic7100["planned_carrier_radius_hz"]) < 31, ic7100

declaration = ("--oscillator", "crystal", "--rf-oscillator", "ic-7100", "--shift", "3e7")
reference_options = ("--baseband-oscillator-environment", "rapid-thermal", "--rf-oscillator-environment", "steady-room")
common_options = ("--oscillator-environment", "indoor-hvac")
separated = plan(*declaration, *reference_options, *common_options)
assert plan(*declaration, *common_options, *reference_options) == separated
assert (separated["baseband_oscillator_environment"], separated["rf_oscillator_environment"]) == ("rapid-thermal", "steady-room"), separated
assert abs(float(separated["resolved_clock_slew_ppm_per_second"]) - 20 / 300) < 1e-6, separated
assert float(separated["resolved_rf_slew_ppm_per_second"]) == .001, separated
shared = plan("--oscillator", "gpsdo-xo", "--shift", "3e7", *reference_options)
assert shared["rf_oscillator_environment"] == "rapid-thermal", shared
assert shared["resolved_clock_slew_ppm_per_second"] == shared["resolved_rf_slew_ppm_per_second"], shared

mixed = plan("--oscillator", "crystal", "--rf-oscillator", "gpsdo-tcxo", "--shift", "3e7")
assert (mixed["effective_baseband_oscillator_environment"],
        mixed["effective_rf_oscillator_environment"]) == ("auto", "verified-lock"), mixed
assert mixed["declared_clock_bound_ppm"] == "100" and mixed["declared_rf_bound_ppm"] == "0.0001", mixed
mixed_indoor = plan("--oscillator", "crystal", "--rf-oscillator", "gpsdo-tcxo", "--shift", "3e7",
                    "--rf-oscillator-environment", "indoor-hvac")
assert mixed_indoor["effective_rf_oscillator_environment"] == "indoor-hvac", mixed_indoor
assert mixed_indoor["declared_rf_bound_ppm"] == "0.2", mixed_indoor

assert_rejected("Unknown Matrix oscillator environment", "--link-auto", "--plan-only", "--oscillator-environment", "outdoors")
for declarations in (
    ("--oscillator-environment", "auto", "--carrier-slew-hz-per-second", "1.25"),
    ("--carrier-slew-hz-per-second", "unknown", "--oscillator-environment", "indoor-hvac"),
    ("--experimental-daily-carrier", "--oscillator-environment", "rapid-thermal"),
    ("--oscillator-environment", "offset-only", "--oscillator-motion", "daily"),
):
    assert_rejected("Select one Matrix carrier motion declaration", "--link-auto", "--plan-only", *declarations)
for declaration in (("--oscillator-environment", "offset-only"), ("--carrier-slew-hz-per-second", "1.25"),
                    ("--experimental-daily-carrier",)):
    assert_rejected("cannot be combined with offset-only, measured slew or experimental daily motion",
                    "--link-auto", "--plan-only", *reference_options, *declaration)
    gpsdo_override = plan("--oscillator", "gpsdo-xo", *declaration)
    assert gpsdo_override["declared_clock_bound_ppm"] == "0.5", gpsdo_override
assert_rejected("offset-only applies to the whole link", "--link-auto", "--plan-only",
                "--baseband-oscillator-environment", "offset-only")
assert_rejected("Repeated option --rf-oscillator-environment", "--link-auto", "--plan-only",
                "--rf-oscillator-environment", "auto", "--rf-oscillator-environment", "steady-room")

# A transmitter can lose RF while the sample stream and the DATA calendar
# keep running. Leave plenty of signal for this receiver/simulator smoke test.
restarted = run("--link-auto", "--path-loss-db", "157", "--rf-oscillator", "cb-ssb", "--shift", "3e7",
                "--seed", "12050", "--payload", "341", "--arrival", "2.23", "--arrival-window", "6.144",
                "--utc-clock-offset", "-5.75", "--data-utc-ns", "1800000000000000000", "--quiet-slots", "1",
                "--radio-restart", "70.804:55:-0.95:0.95")
assert restarted.returncode == 0, restarted
header, trial, *_ = restarted.stdout.splitlines()
planned = fields_from(header)
assert planned["planned_carrier_restart_bins"] != "none" and planned["hold"] == "96", header
fields = fields_from(trial)
assert fields["admitted_data_address"] == "878906250" and fields["completion_address"] == "878906346", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["wrong_data"] == "0", trial
assert fields["input_gaps"] == "0" and float(fields["radio_restart_duration_seconds"]) == 55., trial
assert fields["carrier_range_kind"] == "bound", trial
assert float(fields["radio_restart_rf_before_hz"]) < -1100 and float(fields["radio_restart_rf_after_hz"]) > 1100, trial

# Recover the five-width HF Auto plan under full carrier reversal,
# 10.24 s missing (16 symbols), diffuse fading and a non-grid arrival.
# Re-priced keyed adaptive transitions require one additional copy to keep
# the same 3 dB margin in this deliberately marginal, physically replayed case.
hf = run("--link-auto", "--tx-dbm", "3.01029995664", "--path-loss-db", "140", "--noise-dbm-hz", "-146",
         "--extra-margin-db", "3", "--oscillator", "crystal", "--rf-oscillator", "ic-7100", "--shift", "3e7",
         "--spread-preset", "hf-worst", "--seed", "15045", "--arrival", "3.17", "--arrival-window", "10.24",
         "--data-utc-ns", "1800000000000000000", "--quiet-slots", "1", "--radio-restart", "650.24:10.24:-1:1",
         workers=4, timeout=30)
assert hf.returncode == 0, hf
header, trial, *_ = hf.stdout.splitlines()
planned, fields = fields_from(header), fields_from(trial)
assert (planned["copies"], planned["hold"], planned["tone_positions"]) == ("55", "1", "32"), header
assert planned["coded_mfsk"] == "1" and planned["fsk_rate_hz"] == "1.5625", header
assert planned["word_seconds"] == "1126.4" and float(planned["estimated_margin_db"]) >= 3., header
assert float(fields["radio_restart_duration_seconds"]) == 10.24 and fields["carrier_range_kind"] == "bound", trial
assert float(fields["radio_restart_rf_before_hz"]) == -30 and float(fields["radio_restart_rf_after_hz"]) == 30, trial
assert fields["channel"] == "gaussian-rays" and fields["spread_hz"] == "30" and fields["delay_ms"] == "7", trial
assert fields["admitted_data_address"] == "878906250" and fields["completion_address"] == "878906800", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["wrong_data"] == fields["input_gaps"] == "0", trial

# Stable unshifted link. The coherent-symbol receiver combines the ten
# projections before squaring. Pricing keyed adaptive transitions requires
# ten copies to meet the same 3 dB reserve on this blind search.
stable = run("--link-auto", "--path-loss-db", "164", "--shift", "0", "--rf-oscillator", "ic-7100",
             "--spread-preset", "none", "--at-reserve", "--arrival", ".168", "--arrival-window", ".48",
             "--seed", "15891", "--quiet-slots", "1", "--utc-clock-offset", "-5.75",
             "--data-utc-ns", "1440000000000000000")
assert stable.returncode == 0, stable
header, trial, *_ = stable.stdout.splitlines()
planned, fields = fields_from(header), fields_from(trial)
assert planned["coded_mfsk"] == "1" and planned["fsk_rate_hz"] == "6.25", header
assert planned["copies"] == "10" and planned["word_seconds"] == "51.2", header
assert planned["at_reserve"] == "1" and float(planned["estimated_margin_db"]) >= 3., header
assert fields["admitted_data_address"] == "703125000" and fields["completion_address"] == "703125025", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["wrong_data"] == fields["input_gaps"] == "0", trial

# A shared GPSDO resolves to verified lock in Auto, with blind UTC acquisition
# and a phase reset inside the transmitted word. The five-width UTC
# search now tests in-progress groups on cold entry. Allow for the
# full cold sweep in this 2,630 s functional replay.
locked = run("--link-auto", "--tx-dbm", "0", "--path-loss-db", "178", "--noise-dbm-hz", "-174",
             "--extra-margin-db", "3", "--oscillator", "gpsdo-xo", "--rf-oscillator", "baseband-clock",
             "--shift", "30e6", "--spread-preset", "none", "--seed", "12050",
             "--payload", "341", "--arrival", "2.23", "--utc-clock-offset", "-5.75",
             "--data-utc-ns", "1800000000000000000", "--quiet-slots", "1", "--data-outage", "11:3:phase",
             workers=12, timeout=180)
assert locked.returncode == 0, locked
header, trial, summary, *_ = locked.stdout.splitlines()
planned = fields_from(header)
assert (planned["oscillator_environment"], planned["effective_baseband_oscillator_environment"],
        planned["effective_rf_oscillator_environment"]) == ("auto", "verified-lock", "verified-lock"), header
assert planned["declared_clock_bound_ppm"] == planned["declared_rf_bound_ppm"] == "0.0001", header
assert planned["coded_mfsk"] == "1" and planned["fsk_rate_hz"] == "0.390625" and planned["word_seconds"] == "1310.72", header
assert planned["copies"] == "16" and float(planned["estimated_margin_db"]) >= 3., header
fields = fields_from(trial)
assert fields["simulated_clock_bound_ppm"] == fields["simulated_rf_bound_ppm"] == "0.0001", trial
assert fields["admitted_data_address"] == "878906250" and fields["completion_address"] == "878906890", trial
assert fields["data_words"] == fields["completion_count"] == "1", trial
assert fields["wrong_data"] == fields["input_gaps"] == "0", trial
assert fields_from(summary)["data_outage_phase_only"] == "1", summary

# An independent RF GPSDO can return at the other edge of the locked
# envelope after an outage; the ordinary audio clock keeps its own bound.
# The full cold receiver now scores pre-capture openings at every width.
# Exercise the same UTC, clock and restart trials in parallel.
relock = run("--link-auto", "--path-loss-db", "165", "--rf-oscillator", "gpsdo-ocxo",
             "--shift", "30e6", "--spread-preset", "none", "--seed", "12050", "--payload", "341",
             "--arrival", "2.23", "--utc-clock-offset", "-5.75", "--data-utc-ns", "1800000000000000000",
             "--quiet-slots", "1", "--radio-restart", "14.08:3.84:-.95:.95", workers=8)
assert relock.returncode == 0, relock
header, trial, *_ = relock.stdout.splitlines()
planned = fields_from(header)
assert planned["declared_clock_bound_ppm"] == "100" and planned["declared_rf_bound_ppm"] == "0.0001", header
fields = fields_from(trial)
assert -.003 <= float(fields["radio_restart_rf_before_hz"]) < -.0025, trial
assert .0025 < float(fields["radio_restart_rf_after_hz"]) <= .003, trial
assert float(fields["radio_restart_duration_seconds"]) >= 3.84, trial
assert planned["coded_mfsk"] == "1" and planned["fsk_rate_hz"] == "6.25", header
assert planned["copies"] == "14" and planned["word_seconds"] == "71.68", header
assert float(planned["estimated_margin_db"]) >= 3., header
# Charging all seven interleaving widths requires fourteen copies.
# The restart supplies no quiet and leaves the 35 × 2.048 s stride intact.
assert fields["admitted_data_address"] == "878906250" and fields["completion_address"] == "878906285", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["wrong_data"] == fields["input_gaps"] == "0", trial

# The logged VHF miss had a deep, slowly varying fade across the DATA word.
# Compensation makes this a positive replay while leaving the sampled fade,
# RF restart and UTC calendar intact.
faded = run("--link-auto", "--tx-dbm", "46.0205999132796", "--path-loss-db", "199", "--noise-dbm-hz", "-174",
            "--extra-margin-db", "3", "--oscillator", "crystal", "--rf-oscillator", "cb-ssb", "--shift", "144e6",
            "--spread-preset", "sub9-best", "--seed", "16748855933552565483", "--payload", "341",
            "--quiet-slots", "1", "--data-utc-ns", "1797235470336000000",
            "--data-outage", "9:3:0.5465514574076675", "--path-gain", "0:34:15")
assert faded.returncode == 0, faded
trial = next(line for line in faded.stdout.splitlines() if line.startswith("trial="))
fields = fields_from(trial)
assert -15.1 < float(fields["channel_center_fading_db"]) < -14.8, trial
assert fields["admitted_data_address"] == "877556382" and fields["completion_address"] == "877556398", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["wrong_data"] == fields["input_gaps"] == "0", trial
assert int(fields["opening_verification_assignments"]) > 0, trial

# The same 20-second acquisition start window used by the Sub9 test suite
# must be valid at 2.56 IQ samples/s, with blind DATA and physical quiet.
sub9 = ("--link-auto", "--tx-dbm", "17", "--path-loss-db", "100", "--noise-dbm-hz", "-89",
        "--oscillator", "gpsdo-ocxo", "--rf-oscillator", "baseband-clock", "--shift", "0",
        "--spread-preset", "none", "--carrier", "8125", "--seed", "12050", "--payload", "341",
        "--data-utc-ns", "2048000000", "--quiet-slots", "1")
result = run(*sub9, "--arrival-window", "20")
assert result.returncode == 0, result
header, trial, *_ = result.stdout.splitlines()
planned = fields_from(header)
assert planned["waveform"] == "sub9" and planned["effective_baseband_oscillator_environment"] == "verified-lock", header
fields = fields_from(trial)
assert fields["admitted_data_address"] == "1" and fields["completion_address"] == "6251", trial
assert fields["data_words"] == fields["completion_count"] == "1" and fields["input_gaps"] == "0", trial
assert_rejected("Arrival search window must be between zero and 20 seconds", *sub9, "--arrival-window", "20.01")
