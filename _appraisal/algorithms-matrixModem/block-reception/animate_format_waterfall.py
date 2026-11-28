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
WIDTH, HEIGHT = 780, 670
LEFT, TOP = 58, 56
PLOT_WIDTH, PLOT_HEIGHT = BINS * X_SCALE, VIEW_ROWS * Y_SCALE
TIMELINE_TOP, TIMELINE_HEIGHT = 315, 25
GUIDE_TOP = 363
GUIDE_ROW_HEIGHTS = (92, 62, 62, 65)
GUIDE_GAP = 7
CARD_WIDTH = (PLOT_WIDTH - GUIDE_GAP) // 2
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
class Cue:
    card: int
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


def guide_cards(schedule):
    _, symbol, first_position, first_phase = schedule[0]
    _, _, copy_position, copy_phase = schedule[23]
    first_hz = FREQUENCY_ORIGIN + first_position * BIN_HZ
    copy_hz = FREQUENCY_ORIGIN + copy_position * BIN_HZ
    return (
        ("One FFT row and the FSK rate",
         "512 complex samples at 3,200/s give 160 ms per row.",
         "One tone holds one chosen frequency for C rows.",
         "C = 1 gives 160 ms per tone and 6.25 tones/s.",
         "C = 2 gives 320 ms and 3.125 tones/s on the same grid."),
        ("FSK spacing · adjacent allowed centres",),
        ("Keyed phase",
         f"Slot 0 uses {first_phase}°. Slots 25–26 use {schedule[25][3]}° and {schedule[26][3]}°.",
         "Colours show power. Complex bins retain phase."),
        (f"Interleaving · two copies of symbol {symbol}",
         f"Slot 0 is {first_hz:g} Hz / {first_phase}°. Slot 23 is {copy_hz:g} Hz / {copy_phase}°.",
         "Other coded symbols fall between them over 3.68 s."),
        ("Per-tone score",
         "Predict one frequency per row for a word candidate.",
         "Add the bin powers at those positions."),
        ("Coherent score · same predicted bins",
         "Align timing and frequency. Undo the keyed phases.",
         "Add complex bins, then take the squared magnitude."),
        ("One word per block · 10-bit minimum",
         "10 bits → 32 coded bytes → two copies of each.",
         "64 tone rows fill 10.24 s in this example."),
        ("Only scored quiet ends the message",
         "Two whole consecutive scored quiet blocks close.",
         "Each spans 10.24 s here. The 1.28 s tail is an excerpt."),
    )


def cue_points():
    return {
        0: Cue(0),
        10: Cue(1, (0,)),
        11: Cue(2, (0,)),
        32: Cue(3, (0, 23)),
        35: Cue(4, (23, 24, 25, 26)),
        36: Cue(5, (23, 24, 25, 26)),
        42: Cue(6),
        137: Cue(7),
    }


def card_rect(index):
    row, column = divmod(index, 2)
    return (LEFT + column * (CARD_WIDTH + GUIDE_GAP),
            GUIDE_TOP + sum(GUIDE_ROW_HEIGHTS[:row]) + row * GUIDE_GAP,
            CARD_WIDTH, GUIDE_ROW_HEIGHTS[row])


def figure_background(schedule):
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
    label(LEFT + PLOT_WIDTH, 29, "Aligned HF · 352 bins · guide pauses", anchor="end")
    label(LEFT - 7, TOP - 12, "Age (s)", 12, anchor="end")
    rect(LEFT - 1, TOP - 1, PLOT_WIDTH + 2, PLOT_HEIGHT + 2, "#557083")
    rect(LEFT, TOP, PLOT_WIDTH, PLOT_HEIGHT, "#000000")
    for age_rows in range(VIEW_ROWS, -1, -7):
        y = bottom - age_rows * Y_SCALE
        rect(LEFT - 5, y, 4, 1, "#92a9b8")
        label(LEFT - 8, y + 5, f"{age_rows * ROW_SECONDS:g}", 12, anchor="end")
    label(LEFT - 9, bottom - 11, "160 ms", 11, anchor="end", fill=FOCUS)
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

    label(LEFT, 307, "Capture time (s)", 13)
    label(LEFT + PLOT_WIDTH, 307, "Black is empty history. Blue shows receiver noise.", 13, anchor="end")
    boundaries = (0, QUIET_ROWS, QUIET_ROWS + BLOCK_ROWS, ROWS - QUIET_ROWS, ROWS)
    for i, (start, end) in enumerate(zip(boundaries, boundaries[1:])):
        x = LEFT + PLOT_WIDTH * start / ROWS
        width = PLOT_WIDTH * (end - start) / ROWS
        quiet = i in (0, 3)
        rect(x, TIMELINE_TOP, width - 1, TIMELINE_HEIGHT,
             "#294052" if quiet else "#254553" if i == 1 else "#315869")
        label(x + width / 2, TIMELINE_TOP + 18, "Quiet" if quiet else f"Block {i - 1}",
              12 if quiet else 14, anchor="middle", bold=True)
    for boundary in boundaries:
        x = LEFT + PLOT_WIDTH * boundary / ROWS
        label(x, 354, f"{boundary * ROW_SECONDS:.2f}", 12, anchor="middle")

    for i, (heading, *lines) in enumerate(guide_cards(schedule)):
        x, y, width, height = card_rect(i)
        rect(x, y, width, height, "#1c2d3a")
        label(x + 10, y + 20, heading, 15, bold=True)
        for line_number, line in enumerate(lines):
            label(x + 10, y + 37 + line_number * 15, line, 12.5)

    x, y, _, _ = card_rect(1)
    ruler_x = (x + 44, x + 140, x + 236)
    center = max(1, min(BINS - 2, schedule[0][2]))
    for index, tick_x in enumerate(ruler_x):
        hz = FREQUENCY_ORIGIN + (center + index - 1) * BIN_HZ
        rect(tick_x - 1, y + 53, 2, 9, FOCUS if index == 1 else "#92a9b8")
        label(tick_x, y + 74, f"{hz:g} Hz", 12, anchor="middle")
    rect(ruler_x[0] - 12, y + 57, ruler_x[-1] - ruler_x[0] + 24, 1, "#92a9b8")
    left, right = ruler_x[:2]
    rect(left, y + 43, right - left + 1, 1, FOCUS)
    rect(left, y + 43, 1, 5, FOCUS)
    rect(right, y + 43, 1, 5, FOCUS)
    label((left + right) / 2, y + 38, "6.25 Hz", 12, anchor="middle")
    label(x + 10, y + 88, "Zoomed grid. Successive tones may jump many steps.", 12)

    svg.extend(("</g>", "</svg>"))
    result = subprocess.run(
        ["magick", "svg:-", "-alpha", "off", "-depth", "8", "rgb:-"],
        input="\n".join(svg).encode("utf-8"), stdout=subprocess.PIPE, check=True,
    )
    if len(result.stdout) != WIDTH * HEIGHT * 3:
        raise ValueError("Unexpected size of the rendered waterfall frame")
    return result.stdout


def frame_pacing():
    """Yield each arriving row, its active cue and its delay in centiseconds."""
    cues = cue_points()
    delays = [9 if count < QUIET_ROWS else 5 for count in range(ROWS + 1)]
    delays[0] = 65
    delays[QUIET_ROWS + 1] = 160
    starts = sorted(cues)
    hold_at = {0: QUIET_ROWS + 1, starts[-1]: ROWS}
    for start, end in zip(starts, starts[1:] + [ROWS + 1]):
        delays[hold_at.get(start, start)] += max(0, 350 - sum(delays[start:end]))
        for count in range(start, end):
            yield count, cues[start], delays[count]


def fill(pixels, x, y, width, height, color):
    stripe = color * width
    for row in range(y, y + height):
        start = (row * WIDTH + x) * 3
        pixels[start:start + len(stripe)] = stripe


def frame(background, rows, count, cue, schedule):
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
    for tone in cue.tones:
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
    if cue.card == 0 and count:
        # Cap both edges at the exact interval of the latest FFT row.
        y = TOP + PLOT_HEIGHT - Y_SCALE
        for x, cap in ((LEFT - 8, LEFT - 8), (LEFT + PLOT_WIDTH + 7, LEFT + PLOT_WIDTH)):
            fill(pixels, x, y, 1, Y_SCALE + 1, orange)
            fill(pixels, cap, y, 8, 1, orange)
            fill(pixels, cap, y + Y_SCALE, 8, 1, orange)
        fill(pixels, LEFT - 10, y - 3, 1, 4, orange)
        fill(pixels, LEFT - 10, y, 3, 1, orange)

    x, y, width, height = card_rect(cue.card)
    fill(pixels, x, y, width, 2, orange)
    fill(pixels, x, y + height - 2, width, 2, orange)
    fill(pixels, x, y, 2, height, orange)
    fill(pixels, x + width - 2, y, 2, height, orange)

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
    background = figure_background(schedule)
    with tempfile.TemporaryDirectory(prefix="matrix-waterfall-") as directory:
        work = Path(directory)
        images = []
        for count, cue, delay in frame_pacing():
            picture = work / f"{count:03}.ppm"
            picture.write_bytes(frame(background, rows, count, cue, schedule))
            images.extend(("-delay", str(delay), str(picture)))

        # The first frame includes the complete spectrum palette and annotation color.
        palette = work / "palette.png"
        subprocess.run(
            ["magick", str(work / "000.ppm"), "+dither", "-colors", "256",
             "-unique-colors", str(palette)],
            check=True,
        )
        # Encode the exact palette first. Then crop with OptimizeFrame to preserve
        # the decoded colours.
        full_frames = work / "full.gif"
        subprocess.run(
            ["magick", *images, "+dither", "-remap", str(palette), "-loop", "0",
             "-strip", str(full_frames)],
            check=True,
        )
        subprocess.run(
            ["magick", str(full_frames), "-layers", "OptimizeFrame", "-loop", "0",
             "-strip", str(args.output)],
            check=True,
        )


if __name__ == "__main__":
    main()
