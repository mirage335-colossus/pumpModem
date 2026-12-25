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
worker_tmp = tempfile.TemporaryDirectory(prefix="datapump-worker-private-")
worker_env = os.environ.copy()
worker_env["TMPDIR"] = worker_tmp.name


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
    return subprocess.Popen([worker, "--simulation"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, bufsize=0, env=worker_env)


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
    assert not list(Path(worker_tmp.name).iterdir()), \
        "idle worker created filesystem storage before an explicit file service"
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
# opaque source data through Fast.
def string(value):
    data = value.encode("utf-8")
    return struct.pack("<I", len(data)) + data


def wait_for_simulation_state(process, predicate):
    end = time.monotonic() + 15
    state = None
    while time.monotonic() < end:
        try:
            kind, payload = read_frame(process, end - time.monotonic())
        except AssertionError as error:
            if state is None:
                raise
            details = [(item["label"], item.get("text", ""), item.get("records", []))
                       for item in state["controls"]
                       if item.get("records") or item["label"] in ("Signals", "Status", "Operation")]
            raise AssertionError(f"{error}; last simulation state: {details!r}") from error
        assert kind == 101, f"Simulation-only worker emitted frame {kind}: {payload[:80]!r}"
        state = json.loads(payload)
        if predicate(state):
            return state
    raise AssertionError("simulation worker deadline")


def simulation_ready(state):
    return state["simulationStartup"]["state"] == "ready"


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
        return next(item for item in state["controls"] if item["selected"] in ("fast", "matrix")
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
    assert catalog()["selected"] == "matrix" and catalog()["enabled"]
    assert modes["fast"] and modes["matrix"] and not modes["legacy"], modes
    state = rejected_simulation_event(process, state, 2, catalog()["id"], "Unknown or disabled option", "legacy")
    assert catalog()["selected"] == "matrix"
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
        assert "RF shift (Hz)" in labels and "Shift frequency (Hz)" not in labels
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
    assert control("Search margin (x)")["enabled"] and control("RF shift (Hz)")["enabled"]
    assert control("Mark tape")["enabled"]
    event(3, control("Mark tape")["id"], checked=True)
    assert control("Mark tape")["checked"]
    event(3, control("Developer mode")["id"], checked=False)
    assert not control("Mark tape")["enabled"] and not control("Mark tape")["checked"]
    event(3, control("Developer mode")["id"], checked=True)
    event(2, control("Channel profile")["id"], "wire")
    assert control("RF shift (Hz)")["enabled"]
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
                         ("Baseband osc.", "off"), ("Shift osc.", "off")):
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
        return any(any("SIMULATED" in cell["text"] and "checksum verified" in cell["text"]
                       and cell["text"].endswith("3 bytes") for cell in record["cells"])
                   and any(cell["text"] == "Received text: Lab" for cell in record["cells"])
                   for record in signals["records"])

    if not complete(state):
        state = wait_for_simulation_state(process, complete)
    signals = control("Signals")
    preview = next(record for record in signals["records"]
                   if any(cell["text"] == "Received text: Lab" for cell in record["cells"]))
    assert all(cell["wrap"] for cell in preview["cells"]) and sum(cell["h"] for cell in preview["cells"]) >= 68, \
        "Fast Signals dropped wrapping or row height during projection"
    event(2, catalog()["id"], "matrix")
    assert catalog()["selected"] == "matrix"
    if not simulation_ready(state):
        state = wait_for_simulation_state(process, simulation_ready)
    return state


# The old GPU requirement was tied to a retired modem. The compatibility
# preference remains accepted without selecting a modem or forcing a route.
rejected = subprocess.run([worker, "--require-gpu"], stdin=subprocess.DEVNULL,
                          capture_output=True, timeout=10)
assert rejected.returncode != 0 and b"unknown worker argument" in rejected.stderr
for flag in (None, "--prefer-gpu"):
    arguments = [worker, "--simulation-only"]
    if flag:
        arguments.append(flag)
    process = subprocess.Popen(arguments, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, bufsize=0)
    try:
        startup = wait_for_simulation_state(process, simulation_ready)
        catalog = next(item for item in startup["controls"]
                       if any(option["id"] == "matrix" for option in item["options"]))
        assert catalog["selected"] == "matrix", catalog
        source = next(item for item in startup["controls"] if item["label"] == "Operation")
        assert source["selected"] == "simulation", source
        startup = rejected_simulation_event(process, startup, 2, source["id"],
                                            "Unknown or disabled option", "live")
        if flag is None:
            startup = check_fast_simulation(process, startup)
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
                               pass_fds=(file_read,), bufsize=0, env=worker_env)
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
            return next((item for item in snapshot["controls"]
                         if item["label"] == label or item["label"] == label + " →"
                         or item["label"].startswith(label + " · ")), None)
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
        wait_for(lambda: any(item.get("text") == "Matrix simulation ready"
                             for item in snapshot["controls"]))
        assert control("Operation")["selected"] == "simulation"
        message = control("Message text")
        bits = control("Transmit bits")
        assert message and bits and message["byteLimit"] == 4 * 1024 * 1024
        event(1, bits["id"], "0101101011")
        assert control("Transmit bits")["text"] == "0101101011"
        escaped = "\\x00" * (512 * 1024)
        event(1, message["id"], escaped)
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "pipe transport truncated escaped Matrix text"
        assert not control("Cancel")["enabled"], "editing text started a transmission"
        reject_event(1, message["id"], "<" * (2 * 1024 * 1024), "JSON presentation limit")
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "invalid expanded draft replaced accepted payload"
        carrier = control("Carrier frequency")
        reject_event(1, carrier["id"], "x" * (1024 * 1024 + 1), "this control's input limit")
        assert control("Carrier frequency")["text"] == carrier["text"], "extended allowance changed another field"
        reject_event(1, message["id"], escaped + "x" * (3 * 1024 * 1024), "host text exceeds its bound")
        current_message = next(item for item in snapshot["controls"] if item["id"] == message["id"])
        assert current_message["text"] == escaped, "over-limit edit replaced accepted payload"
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
        assert not list(Path(worker_tmp.name).iterdir()), \
            "a host-picked local file unnecessarily created staging storage"
        assert not control("Cancel")["enabled"], "file import started a transmission"
        assert not control("Files in memory")["records"], "file import manufactured received content"
        event(4, control("Use text")["id"])

        # Staging is only needed when the host transfers file bytes over its
        # separate file channel. The private workspace belongs to this worker.
        event(4, control("Attach file…")["id"])
        wait_for(lambda: (snapshot.get("service") or {}).get("kind") == "open_file")
        target = int(snapshot["service"]["id"])
        payload = (struct.pack("<IQQQIII", 1, int(snapshot["generation"]), int(snapshot["ack"]) + 1,
                               target, 13, 0, 0) + string("staged.bin") + string("") +
                   struct.pack("<Q", len(fixture)))
        packet = (frame(10, payload) + frame(11, struct.pack("<QQI", target, 0, len(fixture)) + fixture)
                  + frame(12, struct.pack("<Q", target)))
        assert os.write(file_write, packet) == len(packet)
        wait_for(lambda: control("Source file") is not None and control("Source file")["text"].endswith("staged.bin"))
        staged, = Path(worker_tmp.name).glob("datapump-worker-*/object-*/staged.bin")
        assert staged.read_bytes() == fixture
        assert not control("Cancel")["enabled"]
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
        assert not list(Path(worker_tmp.name).iterdir()), "worker left private staging files after shutdown"
        assert source.read_bytes() == fixture, "worker changed the direct host-selected source"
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
