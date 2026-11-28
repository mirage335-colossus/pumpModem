"""Render a native HF spectrum and schedule as one annotated scrolling GIF."""

import argparse
import csv
import subprocess
import tempfile
from collections import Counter
from dataclasses import dataclass
from html import escape
from pathlib import Path


BINS = 352
BLOCK_ROWS = 64
QUIET_ROWS = 8
ROWS = 2 * (BLOCK_ROWS + QUIET_ROWS)
VIEW_ROWS = 28
ROW_SECONDS = 0.160
FREQUENCY_ORIGIN = 450
BIN_HZ = 6.25
X_SCALE, Y_SCALE = 2, 6
WIDTH, HEIGHT = 780, 470
LEFT, TOP = 58, 56
PLOT_WIDTH, PLOT_HEIGHT = BINS * X_SCALE, VIEW_ROWS * Y_SCALE
TIMELINE_TOP, TIMELINE_HEIGHT = 407, 27
INK = "#dfe9f2"
FOCUS = "#f0875c"

# Each stop starts at the given dB relative to the expected noise-bin mean.
# Pure black is reserved for the portion of the pane that has no samples yet.
PALETTE = (
    (-12, "#0c1a34"),
    (-6, "#112848"),
    (-3, "#173860"),
    (0, "#204a7a"),
    (3, "#2b5e91"),
    (6, "#3677a6"),
    (9, "#4894b5"),
    (12, "#69aab6"),
    (15, "#aabe85"),
    (17, "#dbb94e"),
    (19, "#f3cf4b"),
    (22, "#ffeb8b"),
    (25, "#fff4ba"),
)


@dataclass(frozen=True)
class Guide:
    title: str
    lines: tuple[str, str]
    tones: tuple[int, ...] = ()


def read_spectrum(path):
    with path.open("rb") as stream:
        if stream.readline().strip() != b"P5":
            raise ValueError("Expected a binary P5 spectrum")
        fields = []
        while len(fields) < 3:
            line = stream.readline()
            if not line:
                raise ValueError("Incomplete PGM header")
            fields.extend(line.split(b"#", 1)[0].split())
        if [int(field) for field in fields] != [BINS, ROWS, 255]:
            raise ValueError(f"Expected {BINS} frequency bins, {ROWS} time rows and 8-bit power")
        samples = stream.read()
    if len(samples) != BINS * ROWS:
        raise ValueError("Incorrect number of power values")
    ramp = [
        bytes.fromhex(next(color[1:] for db, color in reversed(PALETTE) if -12 + 40 * value / 255 >= db))
        * X_SCALE
        for value in range(256)
    ]
    return [b"".join(ramp[value] for value in samples[start:start + BINS])
            for start in range(0, len(samples), BINS)]


def read_schedule(path):
    fields = ("tone", "symbol", "position", "phase_deg")
    with path.open(newline="") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != list(fields):
            raise ValueError(f"Expected the native CSV columns {', '.join(fields)}")
        rows = [tuple(int(row[field]) for field in fields) for row in reader]
    if len(rows) != BLOCK_ROWS or any(
        tone != i or not 0 <= position < BINS or phase not in (0, 90, 180, 270)
        for i, (tone, _, position, phase) in enumerate(rows)
    ):
        raise ValueError("Expected 64 ordered HF tone slots with valid frequencies and phases")
    if Counter(symbol for _, symbol, _, _ in rows) != dict.fromkeys(range(32), 2):
        raise ValueError("Expected two copies of each coded symbol")
    if rows[0][1] != rows[23][1]:
        raise ValueError("The annotated fixture needs two copies of the same symbol in slots 0 and 23")
    return rows


def story(schedule):
    _, symbol, first_position, first_phase = schedule[0]
    _, _, copy_position, copy_phase = schedule[23]
    first_hz = FREQUENCY_ORIGIN + first_position * BIN_HZ
    copy_hz = FREQUENCY_ORIGIN + copy_position * BIN_HZ
    scoring_slots = (23, 24, 25, 26)
    phases = ", ".join(f"{schedule[slot][3]}°" for slot in scoring_slots)
    return {
        0: Guide("Waiting for samples",
                 ("Newest FFT rows enter at the bottom and move upward.",
                  "Black is unwritten display history.")),
        1: Guide("Quiet before the first word",
                 ("Blue rows show FFT power from simulated receiver noise.",
                  "The shaded timeline marks the two scheduled blocks.")),
        8: Guide("One row = one 512-sample FFT",
                 ("At 3,200 complex samples/s that aperture lasts 160 ms.",
                  "It matches one cell of this aligned HF profile.")),
        9: Guide("One tone, one frequency",
                 (f"Slot 0 puts the tone at {first_hz:g} Hz. The centre spacing is 6.25 Hz.",
                  "The 352 displayed FFT bins cover the configured HF audio grid."), (0,)),
        10: Guide("Keyed phase comes from the schedule",
                  (f"Slot 0 uses {first_phase}°. Colours show power. Complex FFT values retain phase.",
                   f"Adjacent offsets may coincide. Slots 25 and 26 use {schedule[25][3]}° and {schedule[26][3]}°."),
                  (0,)),
        13: Guide("The first block fills the view",
                  ("The placement map selects a frequency from the coded byte and slot.",
                   "Older cells leave the top when the history reaches 28 rows.")),
        32: Guide(f"Interleaving · two copies of symbol {symbol}",
                  (f"Slot 0 at {first_hz:g} Hz / {first_phase}° and slot 23 at {copy_hz:g} Hz / {copy_phase}°.",
                   f"The copies start {23 * ROW_SECONDS:.2f} s apart, with other coded symbols between them."),
                  (0, 23)),
        35: Guide("Per-tone scoring · candidate slots 23–26",
                  ("For this word candidate, predict one frequency per row.",
                   "Add the bin-power evidence, with no need to align the tone phases."),
                  scoring_slots),
        36: Guide("Coherent scoring · the same candidate bins",
                  (f"Undo the keyed phases ({phases}) and apply timing and frequency correction.",
                   "Add the complex values first, then take the squared magnitude of the sum."),
                  scoring_slots),
        42: Guide("One block encodes one word",
                  ("10 encrypted bits produce 32 coded bytes. Two copies of each byte make 64 tones.",
                   "The capture timeline follows the whole block as the waterfall scrolls.")),
        72: Guide("Block 0 · 64 tone rows · 10.24 s",
                  ("All coded positions in the block contribute to the word decision.",
                   "The next ordinal follows immediately in this no-hopping example.")),
        77: Guide("Block 1 continues in the same pane",
                  ("The new ordinal uses a fresh keyed schedule, even with the same input word.",
                   "The two blocks are contiguous at 11.52 s on the capture timeline.")),
        137: Guide("Trailing quiet",
                   ("Both 64-tone blocks have passed through the view.",
                    "The last 1.28 s are noise-only input.")),
    }


def figure_background(guide):
    bottom = TOP + PLOT_HEIGHT
    svg = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}">',
        '<g font-family="DejaVu Sans, sans-serif">',
    ]

    def rect(x, y, width, height, color):
        svg.append(f'<rect x="{x}" y="{y}" width="{width}" height="{height}" fill="{color}"/>')

    def label(x, y, value, size=14, *, anchor="start", bold=False, fill=INK):
        weight = 700 if bold else 400
        svg.append(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{weight}" '
                   f'text-anchor="{anchor}" fill="{fill}">{escape(str(value))}</text>')

    rect(0, 0, WIDTH, HEIGHT, "#141e29")
    label(LEFT, 29, "HF FSK · format and receiver", 21, bold=True)
    label(LEFT + PLOT_WIDTH, 29, "512 samples / 160 ms per row · guide pauses", anchor="end")
    label(LEFT - 7, TOP - 12, "Age (s)", 12, anchor="end")
    rect(LEFT - 1, TOP - 1, PLOT_WIDTH + 2, PLOT_HEIGHT + 2, "#557083")
    rect(LEFT, TOP, PLOT_WIDTH, PLOT_HEIGHT, "#000000")
    for age_rows in range(VIEW_ROWS, -1, -7):
        y = bottom - age_rows * Y_SCALE
        rect(LEFT - 5, y, 4, 1, "#92a9b8")
        label(LEFT - 8, y + 5, f"{age_rows * ROW_SECONDS:g}", 12, anchor="end")
    for hz in (450, 1000, 1500, 2000, 2650):
        x = LEFT + (hz - FREQUENCY_ORIGIN) * X_SCALE / BIN_HZ
        rect(x, bottom + 1, 1, 5, "#92a9b8")
        label(x, bottom + 23, str(hz), anchor="middle")
    label(LEFT, 274, "Audio frequency (Hz)", 15)
    label(LEFT + 258, 274, "Relative power (dB)")

    ramp_left, ramp_width = LEFT + 422, 250
    ends = [db for db, _ in PALETTE[1:]] + [28]
    for (start, color), end in zip(PALETTE, ends):
        rect(ramp_left + (start + 12) * ramp_width / 40, 263,
             (end - start) * ramp_width / 40, 12, color)
    for db in (-12, 0, 12, 28):
        label(ramp_left + (db + 12) * ramp_width / 40, 290, db, 12, anchor="middle")

    rect(LEFT, 303, PLOT_WIDTH, 76, "#1c2d3a")
    label(LEFT + 13, 327, guide.title, 18, bold=True, fill=FOCUS)
    for y, line in zip((347, 367), guide.lines):
        label(LEFT + 13, y, line, 14)

    label(LEFT, 398, "Capture time (s)", 13)
    label(LEFT + PLOT_WIDTH, 398, "Orange marker follows the newest row", 13, anchor="end")
    boundaries = (0, QUIET_ROWS, QUIET_ROWS + BLOCK_ROWS, ROWS - QUIET_ROWS, ROWS)
    for i, (start, end) in enumerate(zip(boundaries, boundaries[1:])):
        x = LEFT + PLOT_WIDTH * start / ROWS
        width = PLOT_WIDTH * (end - start) / ROWS
        quiet = i in (0, 3)
        rect(x, TIMELINE_TOP, width - 1, TIMELINE_HEIGHT,
             "#294052" if quiet else "#254553" if i == 1 else "#315869")
        label(x + width / 2, TIMELINE_TOP + 19, "Quiet" if quiet else f"Block {i - 1}",
              12 if quiet else 14, anchor="middle", bold=True)
    for boundary in boundaries:
        x = LEFT + PLOT_WIDTH * boundary / ROWS
        label(x, 455, f"{boundary * ROW_SECONDS:.2f}", 12, anchor="middle")

    svg.extend(("</g>", "</svg>"))
    result = subprocess.run(
        ["magick", "svg:-", "-alpha", "off", "-depth", "8", "rgb:-"],
        input="\n".join(svg).encode("utf-8"), stdout=subprocess.PIPE, check=True,
    )
    if len(result.stdout) != WIDTH * HEIGHT * 3:
        raise ValueError("Unexpected size of the rendered waterfall frame")
    return result.stdout


def frame_pacing(guides):
    """Yield each arriving row, a caption, and a GIF delay in centiseconds."""
    delays = [9 if count < QUIET_ROWS else 5 for count in range(ROWS + 1)]
    starts = sorted(guides)
    for start, end in zip(starts, starts[1:] + [ROWS + 1]):
        minimum = 65 if start == 0 else 350
        delays[start] += max(0, minimum - sum(delays[start:end]))
        for count in range(start, end):
            yield count, guides[start], delays[count]


def fill(pixels, x, y, width, height, color):
    stripe = color * width
    for row in range(y, y + height):
        start = (row * WIDTH + x) * 3
        pixels[start:start + len(stripe)] = stripe


def frame(background, rows, count, guide, schedule):
    pixels = bytearray(background)
    oldest = max(0, count - VIEW_ROWS)
    history = rows[oldest:count]
    first_y = TOP + (VIEW_ROWS - len(history)) * Y_SCALE
    for row, powers in enumerate(history):
        y = first_y + row * Y_SCALE
        for offset in range(Y_SCALE):
            start = ((y + offset) * WIDTH + LEFT) * 3
            pixels[start:start + PLOT_WIDTH * 3] = powers

    orange = bytes.fromhex(FOCUS[1:])
    for tone in guide.tones:
        absolute_row = QUIET_ROWS + tone
        if oldest <= absolute_row < count:
            y = first_y + (absolute_row - oldest) * Y_SCALE
            center = LEFT + schedule[tone][2] * X_SCALE + X_SCALE // 2
            x0, x1 = max(LEFT, center - 5), min(LEFT + PLOT_WIDTH - 1, center + 5)
            fill(pixels, x0, y, 1, Y_SCALE, orange)
            fill(pixels, x1, y, 1, Y_SCALE, orange)
            for x in (x0, x1 - 2):
                fill(pixels, x, y, 3, 1, orange)
                fill(pixels, x, y + Y_SCALE - 1, 3, 1, orange)
    if count == QUIET_ROWS:
        y = TOP + PLOT_HEIGHT - Y_SCALE
        fill(pixels, LEFT - 5, y, 1, Y_SCALE, orange)
        fill(pixels, LEFT - 5, y, 4, 1, orange)
        fill(pixels, LEFT - 5, y + Y_SCALE - 1, 4, 1, orange)

    cursor = LEFT + round(PLOT_WIDTH * count / ROWS)
    fill(pixels, cursor - 1, TIMELINE_TOP - 4, 3, TIMELINE_HEIGHT + 8, orange)
    return f"P6\n{WIDTH} {HEIGHT}\n255\n".encode("ascii") + pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("spectrum", type=Path, help="Native 8-bit PGM spectrum")
    parser.add_argument("schedule", type=Path, help="Native --format-example CSV")
    parser.add_argument("output", type=Path, help="Path for the looping GIF")
    args = parser.parse_args()
    if args.output.suffix.lower() != ".gif":
        parser.error("output needs a .gif extension")
    rows = read_spectrum(args.spectrum)
    schedule = read_schedule(args.schedule)
    guides = story(schedule)
    with tempfile.TemporaryDirectory(prefix="matrix-waterfall-") as directory:
        work = Path(directory)
        images, backgrounds = [], {}
        for count, guide, delay in frame_pacing(guides):
            if guide not in backgrounds:
                backgrounds[guide] = figure_background(guide)
            picture = work / f"{count:03}.ppm"
            picture.write_bytes(frame(backgrounds[guide], rows, count, guide, schedule))
            images.extend(("-delay", str(delay), str(picture)))

        # The first frame includes the complete spectrum palette and annotation color.
        palette = work / "palette.png"
        subprocess.run(
            ["magick", str(work / "000.ppm"), "+dither", "-colors", "256",
             "-unique-colors", str(palette)],
            check=True,
        )
        # Full frames preserve exact palette indices when scrolling noise fills the pane.
        subprocess.run(
            ["magick", *images, "+dither", "-remap", str(palette), "-loop", "0",
             "-strip", str(args.output)],
            check=True,
        )


if __name__ == "__main__":
    main()
