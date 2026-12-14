#!/usr/bin/env python3
"""Real inherited-pipe worker checks; never start a web server or socket."""
import fcntl
import json
import os
import select
import struct
import subprocess
import sys
import time
import tempfile
from pathlib import Path

worker = sys.argv[1]


def frame(kind, payload=b""):
    return b"DPW1" + struct.pack("<II", kind, len(payload)) + payload


def read_frame(process, deadline=8):
    end = time.monotonic() + deadline

    def exact(size):
        result = bytearray()
        while len(result) < size:
            remaining = end - time.monotonic()
            assert remaining > 0, "worker output deadline"
            assert select.select([process.stdout], [], [], remaining)[0], "worker output stalled"
            part = os.read(process.stdout.fileno(), size - len(result))
            assert part, "worker ended before expected output"
            result.extend(part)
        return bytes(result)

    header = exact(12)
    assert header[:4] == b"DPW1"
    kind, size = struct.unpack("<II", header[4:])
    assert size <= 8 * 1024 * 1024
    return kind, exact(size)


def launch():
    return subprocess.Popen([worker, "--simulation"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)


checked = subprocess.run([worker, "--self-check"], stdin=subprocess.DEVNULL, capture_output=True, timeout=10)
assert checked.returncode == 0, checked.stderr
assert b"No-socket worker boundary active" in checked.stdout

# Redirected files are rejected: the worker cannot become an implicit request
# server or use socket-backed CGI/FastCGI streams by accepting generic fd 0/1.
with open(os.devnull, "wb") as sink:
    rejected = subprocess.run([worker], stdin=subprocess.DEVNULL, stdout=sink, stderr=subprocess.PIPE, timeout=10)
assert rejected.returncode != 0 and b"anonymous pipes" in rejected.stderr

# A genuinely blocked reader must still terminate the worker. Prefill the
# anonymous pipe so this does not depend on the initial snapshot's size.
output_reader, output_writer = os.pipe()
try:
    capacity = fcntl.fcntl(output_writer, fcntl.F_GETPIPE_SZ)
    assert os.write(output_writer, bytes(capacity)) == capacity
    with subprocess.Popen([worker, "--simulation-only"], stdin=subprocess.PIPE,
                          stdout=output_writer, stderr=subprocess.PIPE) as stalled:
        try:
            assert stalled.wait(timeout=10) == 71
            assert b"host output pipe stalled" in stalled.stderr.read()
        finally:
            if stalled.poll() is None:
                stalled.kill()
finally:
    os.close(output_writer)
    os.close(output_reader)

process = launch()
try:
    kind, value = read_frame(process)
    assert kind == 101
    snapshot = json.loads(value)
    assert isinstance(snapshot, dict)
    process.stdin.write(frame(3, struct.pack("<QI", 1, 48000)))
    # Both dated and undated PCM accept the original local frame type.
    capture = struct.pack("<QQQIf", 1, 1, 432000, 1, .25)
    for suffix, reason in [(b"", b"invalid capture stream"),
                           (struct.pack("<d", 1_700_000_000), b"invalid capture stream"),
                           (b"\0" * 7, b"truncated local host frame"),
                           (b"\0" * 9, b"unexpected local host frame fields"),
                           (struct.pack("<d", float("nan")), b"invalid host capture UTC"),
                           (struct.pack("<d", -1), b"invalid host capture UTC"),
                           (struct.pack("<d", 1e10), b"invalid host capture UTC")]:
        process.stdin.write(frame(4, capture + suffix))
        while True:
            kind, value = read_frame(process)
            if kind == 103:
                assert value[4:] == reason, value
                break
    # Fragments are accepted without losing the framing boundary.
    ping = frame(15, struct.pack("<Qd", 7, 123.5))
    for part in [ping[:1], ping[1:7], ping[7:13], ping[13:]]:
        process.stdin.write(part)
    while True:
        kind, value = read_frame(process)
        if kind == 108:
            nonce, client, received, sent = struct.unpack("<Qddd", value)
            assert nonce == 7 and client == 123.5 and sent >= received > 0
            break
    # File-service authority is not a flag that ordinary browser events gain.
    process.stdin.write(frame(13))
    while True:
        kind, value = read_frame(process)
        if kind == 103:
            size = struct.unpack("<I", value[:4])[0]
            assert value[4:4+size] == b"file export requires the host file channel"
            break
    process.stdin.close()
    while process.poll() is None:
        try:
            read_frame(process)
        except AssertionError:
            break
    assert process.wait(timeout=10) == 0, process.stderr.read()
finally:
    if process.poll() is None:
        process.kill()
        process.wait()

# Host file paths cross only the separate inherited capability pipe. Import
# opaque source data through Fast; the native Robust text profile
# deliberately does not accept attachments.
def string(value):
    data = value.encode("utf-8")
    return struct.pack("<I", len(data)) + data


def wait_for_simulation_state(process, predicate):
    end = time.monotonic() + 15
    while time.monotonic() < end:
        kind, payload = read_frame(process, end - time.monotonic())
        assert kind == 101, f"Simulation-only worker emitted frame {kind}: {payload[:80]!r}"
        state = json.loads(payload)
        if predicate(state):
            return state
    raise AssertionError("simulation worker deadline")


def label_text(state):
    return [item.get("text", "") for item in state["controls"] if item.get("kind") == "label"]


def simulation_ready(state):
    return state["simulationStartup"]["state"] == "ready"


def gpu_unavailable(state):
    return next((text for text in label_text(state) if "GPU reception unavailable" in text), "")


def gpu_toggle(state):
    toggle = next(item for item in state["controls"] if item["label"] == "GPU")
    assert toggle["kind"] == "toggle"
    return toggle


def send_simulation_event(process, state, kind, target, value="", checked=False):
    sequence = int(state["ack"]) + 1
    event = (struct.pack("<IQQQIII", 1, int(state["generation"]), sequence,
                         int(target), kind, int(checked), 0)
             + string(value) + string(""))
    process.stdin.write(frame(2, event))
    return sequence


def update_simulation_state(process, state, kind, target, value=""):
    sequence = send_simulation_event(process, state, kind, target, value)
    return wait_for_simulation_state(process, lambda updated: int(updated["ack"]) >= sequence)


def rejected_simulation_event(process, state, kind, target, reason, value="", checked=False):
    sequence = send_simulation_event(process, state, kind, target, value, checked)
    deadline = time.monotonic() + 15
    while True:
        frame_kind, payload = read_frame(process, deadline - time.monotonic())
        if frame_kind == 103:
            assert payload == string(reason), payload
            break
        assert frame_kind == 101, f"Unexpected simulation worker frame {frame_kind}"
    return wait_for_simulation_state(process, lambda updated: int(updated["ack"]) >= sequence)


def check_fast_simulation(process, state):
    def catalog():
        return next(item for item in state["controls"] if item["selected"] in ("fast", "robust")
                    and any(option["id"] == "fast" for option in item["options"]))

    def control(label):
        return next(item for item in state["controls"] if item["label"] == label)

    def event(kind, target, value="", checked=False):
        nonlocal state
        sequence = send_simulation_event(process, state, kind, target, value, checked)
        state = wait_for_simulation_state(process, lambda updated: int(updated["ack"]) >= sequence)

    def open_tab(label):
        event(11, next(tab["id"] for tab in state["tabs"] if tab["label"] == label))

    modes = {option["id"]: option["enabled"] for option in catalog()["options"]}
    assert catalog()["selected"] == "robust" and catalog()["enabled"]
    assert modes["fast"] and modes["robust"] and not modes["legacy"], modes
    state = rejected_simulation_event(process, state, 2, catalog()["id"], "Unknown or disabled option", "legacy")
    assert catalog()["selected"] == "robust"
    event(2, catalog()["id"], "fast")
    assert catalog()["selected"] == "fast" and simulation_ready(state)
    assert control("Channel profile")["selected"] == "acoustic-short"
    assert control("Doppler / delay")["selected"] == "acoustic-worst"
    assert control("Expected")["selected"] == "generous:10"
    for channel, spread, expected in (
        ("wire", None, "generous:50"),
        ("ssb", "hf-best", "generous:30"),
        ("fm", "hf-best", "generous:30"),
        ("acoustic", "acoustic-worst", "generous:10"),
        ("acoustic-short", "acoustic-worst", "generous:10"),
    ):
        event(2, control("Channel profile")["id"], channel)
        labels = {item["label"] for item in state["controls"]}
        assert "Search margin (x)" not in labels
        assert ("Shift frequency (Hz)" in labels) == (channel in ("ssb", "fm"))
        assert ("Doppler / delay" in labels) == (spread is not None)
        if spread is not None:
            assert control("Doppler / delay")["selected"] == spread
        snr = control("Expected")
        assert snr["selected"] == expected and any(
            option["id"] == expected and option["enabled"] for option in snr["options"]), snr
        mark = control("Mark tape")
        assert not mark["enabled"] and not mark["checked"]
    developer = control("Developer mode")
    assert not developer["checked"]
    event(3, developer["id"], checked=True)
    assert control("Search margin (x)")["enabled"] and control("Shift frequency (Hz)")["enabled"]
    assert control("Mark tape")["enabled"]
    event(3, control("Mark tape")["id"], checked=True)
    assert control("Mark tape")["checked"]
    event(3, control("Developer mode")["id"], checked=False)
    assert not control("Mark tape")["enabled"] and not control("Mark tape")["checked"]
    event(3, control("Developer mode")["id"], checked=True)
    event(2, control("Channel profile")["id"], "wire")
    assert control("Shift frequency (Hz)")["enabled"]
    assert all(item["label"] != "Doppler / delay" for item in state["controls"])
    event(2, control("Channel profile")["id"], "acoustic-short")
    open_tab("Sim / live")
    route = control("Mode")
    assert route["selected"] == "simulation" and not route["enabled"], route
    for unavailable in ("live", "loopback"):
        state = rejected_simulation_event(process, state, 2, control("Mode")["id"],
                                          "Web control is unavailable", unavailable)
        assert control("Mode")["selected"] == "simulation"
    event(1, control("Noise (dBm/Hz or off)")["id"], "off")
    open_tab("Console")
    for label, value in (("Doppler / delay", "none"), ("Selective AM", "off"),
                         ("Baseband oscillator", "off"), ("Shift oscillator", "off")):
        event(2, control(label)["id"], value)
    event(2, control("Expected")["id"], "22")
    snr = control("Expected")
    assert [(option["id"], option["label"]) for option in snr["options"]] == [
        ("manual", "Manual"),
        ("22", "Auto: Tested 22dB SNR 17.5kHz bw"),
        ("generous-baseline", "Auto: Baseline Generous 22dB SNR 17.5kHz bw"),
        ("generous:20", "Auto: Generous -00%bw 20dB SNR 17.5kHz bw"),
        ("generous:10", "Auto: Generous -20%bw 10dB SNR 17.5kHz bw"),
        ("generous:0", "Auto: Generous -40%bw 0dB SNR 17.5kHz bw"),
        ("generous:-10", "Auto: Generous -40%bw -10dB SNR 17.5kHz bw"),
        ("generous:-20", "Auto: Generous -40%bw -20dB SNR 17.5kHz bw"),
        ("generous:-30", "Auto: Generous -40%bw -30dB SNR 17.5kHz bw"),
    ], snr
    assert snr["selected"] == "22" and snr["options"][0]["enabled"] and snr["options"][1]["enabled"], snr
    state = rejected_simulation_event(process, state, 2, snr["id"], "Unknown or disabled option", "13")
    assert control("Expected")["selected"] == "22"
    event(2, snr["id"], "manual")
    assert control("Expected")["selected"] == "manual"
    event(2, snr["id"], "22")
    assert control("Expected")["selected"] == "22"
    event(1, control("Message")["id"], "Lab")
    assert control("Simulate text")["enabled"]
    event(4, control("Simulate text")["id"])

    def complete(snapshot):
        signals = next(item for item in snapshot["controls"] if item["label"] == "Signals")
        return any("SIMULATED" in cell["text"] and "checksum verified" in cell["text"]
                   and cell["text"].endswith("3 bytes · Lab")
                   for record in signals["records"] for cell in record["cells"])

    if not complete(state):
        state = wait_for_simulation_state(process, complete)
    signals = control("Signals")
    preview = next(cell for record in signals["records"] for cell in record["cells"]
                   if cell["text"].endswith("3 bytes · Lab"))
    assert preview["wrap"] and preview["h"] >= 68, "Fast Signals dropped wrapping or row height during projection"
    event(2, catalog()["id"], "robust")
    assert catalog()["selected"] == "robust"
    if not simulation_ready(state):
        state = wait_for_simulation_state(process, simulation_ready)
    return state


def document_nodes(node):
    yield node
    for child in node["children"]:
        yield from document_nodes(child)


# A broken loader at the search path's first entry exercises a loader
# failure even on a host with a working Vulkan driver and GPU.
with tempfile.TemporaryDirectory(prefix="datapump-vulkan-unavailable-") as directory:
    (Path(directory) / "libvulkan.so.1").touch()
    environment = os.environ.copy()
    previous = environment.get("LD_LIBRARY_PATH")
    environment["LD_LIBRARY_PATH"] = f"{directory}:{previous}" if previous else directory
    environment["CUDA_VISIBLE_DEVICES"] = ""
    no_compiled_gpu = "this build has no native CUDA or Vulkan receiver backend"
    gpu_compiled = None
    for flag in (None, "--prefer-gpu", "--require-gpu"):
        arguments = [worker, "--simulation-only"]
        if flag is not None:
            arguments.append(flag)
        process = subprocess.Popen(arguments,
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   stderr=subprocess.PIPE, bufsize=0, env=environment)
        try:
            if flag == "--require-gpu" and not gpu_compiled:
                output, error = process.communicate(timeout=10)
                assert process.returncode != 0 and not output, (output, error)
                assert b"GPU reception is unavailable in this build" in error, error
                continue

            startup = wait_for_simulation_state(process, gpu_unavailable)
            diagnostic = gpu_unavailable(startup)
            if flag == "--require-gpu":
                assert diagnostic.startswith("GPU reception unavailable:"), diagnostic
                assert startup["simulationStartup"] == {"state": "failed", "reason": diagnostic}
                assert not gpu_toggle(startup)["enabled"] and gpu_toggle(startup)["checked"]
            else:
                assert "using CPU" in diagnostic and not diagnostic.startswith("GPU reception unavailable"), diagnostic
                gpu_compiled = no_compiled_gpu not in diagnostic
                if not simulation_ready(startup):
                    startup = wait_for_simulation_state(process, simulation_ready)
                assert not gpu_toggle(startup)["enabled"] and not gpu_toggle(startup)["checked"]

            if flag is None:
                startup = check_fast_simulation(process, startup)
                # The saved setting goes through the same planner load action
                # as an ordinary browser session.
                planner = next(tab for tab in startup["tabs"] if tab["label"] == "Link planner")
                state = update_simulation_state(process, startup, 11, planner["id"])
                nodes = list(document_nodes(state["document"]))
                legend_inks = []
                for name in ("Time/bit", "CPU", "RX DATA model", "Workspace", "RX sample"):
                    label = next(node for node in nodes if node["text"].startswith(name + " · "))
                    legend_inks.append(label["foreground"])
                assert len(set(legend_inks)) == 5, "planner series lost their distinct legend colors"
                command = next(node["control"] for node in nodes
                               if (node.get("control") or {}).get("label") == "Launch command")
                state = update_simulation_state(process, state, 1, command["id"], "--gpu yes")
                load = next(node for node in document_nodes(state["document"])
                            if node["kind"] == "action" and node["text"] == "Load")
                state = update_simulation_state(process, state, 4, load["id"])
                command = next(node["control"] for node in document_nodes(state["document"])
                               if (node.get("control") or {}).get("label") == "Launch command")
                assert "--gpu no" in command["text"], command["text"]
                console = next(tab for tab in state["tabs"] if tab["label"] == "Console")
                state = update_simulation_state(process, state, 11, console["id"])
                assert not gpu_toggle(state)["enabled"] and not gpu_toggle(state)["checked"]
                assert "using CPU" in gpu_unavailable(state), label_text(state)

                # A disabled GPU target rejects the event at the protocol
                # boundary. A draft can still be transmitted on the CPU route.
                state = rejected_simulation_event(process, state, 3, gpu_toggle(state)["id"],
                                                  "Web control is unavailable", checked=True)
                message = next(item for item in state["controls"] if item["kind"] == "text"
                               and item.get("byteLimit") == 4 * 1024 * 1024)
                state = update_simulation_state(process, state, 1, message["id"], "CPU draft")
                def can_transmit(updated):
                    return any(item["label"] == "Transmit" and item["enabled"]
                               for item in updated["controls"])
                if not can_transmit(state):
                    state = wait_for_simulation_state(process, can_transmit)
                assert not gpu_toggle(state)["enabled"] and not gpu_toggle(state)["checked"]

            process.stdin.close()
            while process.poll() is None:
                try:
                    read_frame(process)
                except AssertionError:
                    break
            assert process.wait(timeout=10) == 0, process.stderr.read()
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()

with tempfile.TemporaryDirectory(prefix="datapump-file-contract-") as directory:
    fixture = bytes([0, 1, 2, 3, 255, 192, 128, 68, 97, 116, 97, 80, 117, 109, 112, 10])
    source = Path(directory) / "a.bin"
    source.write_bytes(fixture)
    file_read, file_write = os.pipe()
    process = subprocess.Popen([worker, "--simulation", "--file-events-fd", str(file_read)],
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               pass_fds=(file_read,), bufsize=0)
    os.close(file_read)
    try:
        snapshot = None
        def update():
            global snapshot
            kind, value = read_frame(process, 15)
            if kind == 101:
                snapshot = json.loads(value)
            elif kind == 103:
                raise AssertionError("C++ worker rejected fixture: " + value[4:].decode())
        def wait_for(predicate, seconds=15):
            deadline = time.monotonic() + seconds
            while not predicate():
                assert time.monotonic() < deadline, "file import progress deadline"
                update()
        def control(label):
            return next((item for item in snapshot["controls"] if item["label"] == label), None)
        def event(kind, target, value="", trusted=False):
            sequence = int(snapshot["ack"]) + 1
            payload = (struct.pack("<IQQQIII", 1, int(snapshot["generation"]), sequence,
                                   int(target), kind, 0, 0) + string(value) + string(""))
            packet = frame(2, payload)
            if trusted:
                assert os.write(file_write, packet) == len(packet)
            else:
                process.stdin.write(packet)
            wait_for(lambda: int(snapshot["ack"]) >= sequence)
        def reject_event(kind, target, value, expected):
            global snapshot
            sequence = int(snapshot["ack"]) + 1
            payload = (struct.pack("<IQQQIII", 1, int(snapshot["generation"]), sequence,
                                   int(target), kind, 0, 0) + string(value) + string(""))
            process.stdin.write(frame(2, payload))
            rejected = False
            deadline = time.monotonic() + 15
            while True:
                assert time.monotonic() < deadline, "rejected edit did not publish bounded completion"
                output_kind, output = read_frame(process, 15)
                if output_kind == 103:
                    assert expected in output[4:].decode(), output[4:].decode()
                    rejected = True
                elif output_kind == 101:
                    snapshot = json.loads(output)
                    if rejected:
                        return
        wait_for(lambda: snapshot is not None)
        wait_for(lambda: any(item.get("text") == "Robust simulation ready"
                             for item in snapshot["controls"]))
        assert not control("Attach file")["enabled"], "Robust text profile accepted attachments"
        assert not control("Transmit")["enabled"], "empty Robust draft enabled transmission"
        assert control("Rate")["text"] == "10 Hz"
        assert control("Added Symbols")["selected"] == "interleave"
        assert control("Spreading")["selected"] == "10"
        setup = next(tab for tab in snapshot["tabs"] if tab["label"] == "Robust setup")
        event(11, setup["id"])
        assert control("Audio sample rate · 6 kHz")["text"] == "auto"
        spacing = control("Minimum carrier spacing")
        assert spacing["selected"] == "31.25"
        assert [(option["id"], option["label"]) for option in spacing["options"]] == [
            ("0", "0 Hz"), ("3.5", "3.5 Hz"), ("6.25", "6.25 Hz"), ("18.75", "18.75 Hz"),
            ("31.25", "31.25 Hz"), ("62.5", "62.50 Hz"), ("125", "125 Hz"), ("265", "265 Hz"),
        ]
        console = next(tab for tab in snapshot["tabs"] if tab["label"] == "Console")
        event(11, console["id"])
        event(2, control("Added Symbols")["id"], "off")
        event(1, control("Rate")["id"], "3.6 kHz")
        event(11, setup["id"])
        assert control("Audio sample rate · 8 kHz")["text"] == "auto"
        event(1, control("Audio sample rate · 8 kHz")["id"], "6000")
        # The carrier checks below exercise the rate-derived narrow span.
        event(2, control("Minimum carrier spacing")["id"], "0")
        event(11, console["id"])
        message = next(item for item in snapshot["controls"]
                       if item["kind"] == "text" and item.get("byteLimit") == 4 * 1024 * 1024)
        event(1, message["id"], "Carrier check")
        carrier = control("Carrier")
        assert carrier["kind"] == "text" and carrier["geometry"]["hasSuggestions"]

        def carrier_presets():
            return [option["id"] for option in control("Carrier")["options"] if option["enabled"]]

        assert carrier["text"] == "1.725 kHz"
        assert carrier_presets() == ["1.8 kHz", "1.725 kHz"]
        event(5, carrier["id"], "1.8 kHz")
        assert control("Carrier")["text"] == "1.8 kHz"
        wait_for(lambda: control("Transmit")["enabled"])
        event(1, carrier["id"], "1840 Hz")
        assert control("Carrier")["text"] == "1840 Hz"
        wait_for(lambda: control("Transmit")["enabled"])
        event(1, control("Shift")["id"], "100 kHz")
        assert control("Carrier")["text"] == "101.84 kHz"
        assert carrier_presets() == ["101.8 kHz", "101.725 kHz"]
        wait_for(lambda: control("Transmit")["enabled"])
        event(1, control("Shift")["id"], "0 Hz")
        assert control("Carrier")["text"] == "1.84 kHz"
        event(1, control("Rate")["id"], "1 Hz")
        assert carrier_presets() == ["0.5 Hz", "1.725 kHz"]
        assert control("Carrier")["text"] == "1.84 kHz"
        event(5, carrier["id"], "0.5 Hz")
        assert control("Carrier")["text"] == "0.5 Hz"
        event(1, control("Doppler")["id"], "0.5c")
        assert carrier_presets() == ["1.725 kHz"]
        assert control("Carrier")["text"] == "1.725 kHz"
        event(1, control("Doppler")["id"], "0c")
        event(5, carrier["id"], "0.5 Hz")
        event(1, control("Shift")["id"], "100 kHz")
        assert carrier_presets() == ["101.725 kHz"], "oscillator guard admitted a sub-Hz carrier"
        assert control("Carrier")["text"] == "101.725 kHz"
        event(1, control("Shift")["id"], "0 Hz")
        event(1, control("Rate")["id"], "100 Hz")
        event(1, carrier["id"], "1100 Hz")
        assert control("Carrier")["text"] == "1100 Hz"
        event(1, control("Helper Carrier Power")["id"], "1 W")
        assert carrier_presets() == ["50 Hz", "1.725 kHz", "1.525 kHz", "1.575 kHz", "1.775 kHz"]
        assert control("Carrier")["text"] == "1.725 kHz", "preserved a carrier overlapping Helper tones"
        event(1, control("Transmit power")["id"], "1 mW")
        assert carrier_presets() == ["1.725 kHz", "1.525 kHz", "1.575 kHz", "1.775 kHz"], \
            "ignored the increased Helper/DATA ratio at lower DATA power"
        event(1, control("Transmit power")["id"], "100 mW")
        event(1, control("Rate")["id"], "1.2 kHz")
        assert carrier_presets() == ["1.78 kHz"], "did not round the guarded Helper edge upward"
        assert control("Carrier")["text"] == "1.78 kHz"
        event(1, control("Helper Carrier Power")["id"], "0")
        assert carrier_presets() == ["600 Hz", "1.725 kHz"]
        assert control("Carrier")["text"] == "1.78 kHz", "discarded a valid custom-equivalent carrier"
        event(2, control("Added Symbols")["id"], "interleave")
        assert carrier_presets() == ["1.725 kHz"], "suggested a half-rate carrier whose spread band crosses DC"
        event(2, control("Added Symbols")["id"], "off")
        assert carrier_presets() == ["180 Hz", "1.725 kHz"]
        event(1, control("Rate")["id"], "3.6 kHz")
        event(5, carrier["id"], "1.725 kHz")
        wait_for(lambda: any(item.get("text") == "Robust simulation ready" for item in snapshot["controls"]))
        binary = next(item for item in snapshot["controls"]
                      if item["kind"] == "text" and item.get("help", "").startswith("Edit the first 16 message bytes"))
        event(1, binary["id"], "00000000")
        escaped = "\\x00" * (1024 * 1024)
        event(1, message["id"], escaped)
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "pipe transport truncated escaped Robust text"
        assert any(item.get("text", "").startswith("Long text · 1048576 bytes · FEC Off")
                   for item in snapshot["controls"]), "pipe transport bypassed native long-text preparation"
        assert not control("Cancel TX")["enabled"], "editing long text started a transmission"
        reject_event(1, message["id"], "<" * (2 * 1024 * 1024), "JSON presentation limit")
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "invalid expanded draft replaced accepted payload"
        carrier = control("Carrier")
        reject_event(1, carrier["id"], "x" * (1024 * 1024 + 1), "this control's input limit")
        assert control("Carrier")["text"] == carrier["text"], "extended edit allowance changed another field"
        reject_event(1, message["id"], escaped + "x", "host text exceeds its bound")
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "over-limit edit replaced the accepted payload"
        reject_event(2, message["id"], "x" * (1024 * 1024 + 1), "host text exceeds its bound")
        event(1, message["id"], "")
        modem = next(item for item in snapshot["controls"]
                     if any(option["label"] == "Fast Modem" for option in item.get("options", [])))
        fast = next(option for option in modem["options"] if option["label"] == "Fast Modem")
        event(2, modem["id"], fast["id"])
        event(4, control("Attach file…")["id"])
        wait_for(lambda: snapshot.get("service", {}).get("kind") == "open_file" if snapshot.get("service") else False)
        event(13, snapshot["service"]["id"], str(source), trusted=True)
        wait_for(lambda: control("Source file") is not None and control("Source file")["text"].endswith("a.bin"))
        assert not control("Cancel")["enabled"], "file import started a transmission"
        assert not control("Files in memory")["records"], "file import manufactured received content"
        event(4, control("Use text")["id"])

        event(2, control("Security")["id"], "amateur_auth")
        event(4, control("Generate keyfile…")["id"])
        wait_for(lambda: (snapshot.get("service") or {}).get("kind") == "save_file")
        target = int(snapshot["service"]["id"])
        payload = (struct.pack("<IQQQIII", 1, int(snapshot["generation"]), int(snapshot["ack"]) + 1,
                               target, 13, 0, 0) + string("sender.key") + string(""))
        packet = frame(13, payload)
        assert os.write(file_write, packet) == len(packet)
        names, contents, sizes = [], [], []
        deadline = time.monotonic() + 20
        while True:
            kind, payload = read_frame(process, deadline - time.monotonic())
            if kind == 103:
                raise AssertionError(payload[4:].decode())
            if kind == 105:
                item, name_size = struct.unpack_from("<QI", payload)
                assert item == target and len(names) < 2
                assert not contents or len(contents[-1]) == sizes[-1]
                names.append(payload[12:12+name_size].decode())
                sizes.append(struct.unpack_from("<Q", payload, 12+name_size)[0])
                contents.append(bytearray())
            elif kind == 106:
                item, offset, count = struct.unpack_from("<QQI", payload)
                assert item == target and contents and offset == len(contents[-1])
                assert count == len(payload) - 20 and offset + count <= sizes[-1]
                contents[-1].extend(payload[20:])
            elif kind == 107:
                assert payload == struct.pack("<QI", target, 0), payload
                break
        assert names == ["sender.key", "sender.key.pub"]
        assert list(map(len, contents)) == sizes
        assert contents[0].startswith(b"DPAMKEY2\x01") and contents[1].startswith(b"DPAMKEY2\x02")

        process.stdin.close()
        os.close(file_write)
        file_write = None
        while process.poll() is None:
            try:
                read_frame(process)
            except AssertionError:
                break
        assert process.wait(timeout=10) == 0, process.stderr.read()
    finally:
        if file_write is not None:
            os.close(file_write)
        if process.poll() is None:
            process.kill()
            process.wait()

# Oversized and truncated framing are terminal, never successful EOF.
for bad in [b"DPW1" + struct.pack("<II", 1, 8*1024*1024+1), frame(1, b"12345678")[:-1]]:
    process = launch()
    output, error = process.communicate(bad, timeout=15)
    assert process.returncode != 0, (output[-200:], error)
    assert b"exceeds its bound" in error or b"truncated" in error, error

print("Pipe worker framing, bounds, capability separation, bounded server-file import, clock and shutdown passed")
