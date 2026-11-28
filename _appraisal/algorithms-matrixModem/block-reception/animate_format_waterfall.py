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
X_SCALE, Y_SCALE = 2, 12
WIDTH, HEIGHT = 848, 889
LEFT, TOP = 58, 56
PLOT_WIDTH, PLOT_HEIGHT = BINS * X_SCALE, VIEW_ROWS * Y_SCALE
PHASE_LEFT, PHASE_WIDTH = LEFT + PLOT_WIDTH + 6, 72
PANE_WIDTH = PHASE_LEFT + PHASE_WIDTH - LEFT
TIMELINE_TOP, TIMELINE_HEIGHT = 483, 25
GUIDE_TOP = 531
GUIDE_ROW_HEIGHTS = (141, 62, 62, 65)
GUIDE_GAP = 7
CARD_WIDTH = (PANE_WIDTH - GUIDE_GAP) // 2
INK = "#dfe9f2"
FOCUS = "#f0875c"
PHASE_BG = "#1b2b39"
SPACING_PAIR = (0, 5)
PHASES = (0, 90, 180, 270)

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
    highlight_phase: bool = False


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
    if len(rows) != 2 * BLOCK_ROWS or any(
        tone != i or not 0 <= position < BINS or phase not in PHASES
        for i, (tone, _, position, phase) in enumerate(rows)
    ):
        raise ValueError("Expected 128 ordered HF tone slots with valid frequencies and phases")
    for start in (0, BLOCK_ROWS):
        if Counter(row[1] for row in rows[start:start + BLOCK_ROWS]) != dict.fromkeys(range(32), 2):
            raise ValueError("Expected two copies of each coded symbol per block")
    if rows[0][1] != rows[23][1]:
        raise ValueError("The annotated fixture needs two copies of the same symbol in slots 0 and 23")
    first, second = SPACING_PAIR
    if abs(rows[first][2] - rows[second][2]) != 1:
        raise ValueError("The annotated fixture needs adjacent frequency positions in slots 0 and 5")
    return rows


def guide_cards(schedule):
    _, symbol, first_position, first_phase = schedule[0]
    _, _, copy_position, _ = schedule[23]
    first_hz = FREQUENCY_ORIGIN + first_position * BIN_HZ
    copy_hz = FREQUENCY_ORIGIN + copy_position * BIN_HZ
    return (
        ("One FFT row and the FSK rate",
         "The orange brackets span the same tone and FFT row.",
         "512 complex samples at 3,200/s give 160 ms.",
         "One tone holds one chosen frequency for C rows.",
         "C = 1 gives 160 ms per tone and 6.25 tones/s.",
         "C = 2 gives 320 ms and 3.125 tones/s on the same grid."),
        ("FSK spacing · two tones one grid step apart",),
        ("Keyed phase",
         "The lane shows scheduled phase offsets. Colour is power.",
         f"Slot 0 uses {first_phase}°. Adjacent slots 2 and 3 use {schedule[2][3]}° and {schedule[3][3]}°."),
        (f"Interleaving · two copies of symbol {symbol}",
         f"Slot 0 uses {first_hz:g} Hz. Slot 23 uses {copy_hz:g} Hz.",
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
        14: Cue(1, SPACING_PAIR),
        15: Cue(2, (0, 2, 3), highlight_phase=True),
        32: Cue(3, (0, 23)),
        35: Cue(4, (23, 24, 25, 26)),
        36: Cue(5, (23, 24, 25, 26), highlight_phase=True),
        42: Cue(6),
        137: Cue(7),
    }


def card_rect(index):
    row, column = divmod(index, 2)
    return (LEFT + column * (CARD_WIDTH + GUIDE_GAP),
            GUIDE_TOP + sum(GUIDE_ROW_HEIGHTS[:row]) + row * GUIDE_GAP,
            CARD_WIDTH, GUIDE_ROW_HEIGHTS[row])


def raster_svg(svg, width, height):
    result = subprocess.run(
        ["magick", "svg:-", "-alpha", "off", "-depth", "8", "rgb:-"],
        input="\n".join(svg).encode("utf-8"), stdout=subprocess.PIPE, check=True,
    )
    if len(result.stdout) != width * height * 3:
        raise ValueError("Unexpected size of the annotated waterfall raster")
    return result.stdout


def phase_stripes():
    """Rasterize four phase badges once, using the size of one native row."""
    height = len(PHASES) * Y_SCALE
    svg = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{PHASE_WIDTH}" height="{height}">',
        f'<rect width="{PHASE_WIDTH}" height="{height}" fill="{PHASE_BG}"/>',
        '<g font-family="DejaVu Sans, sans-serif" font-size="10.7" text-anchor="middle">',
    ]
    for index, phase in enumerate(PHASES):
        bottom = (index + 1) * Y_SCALE
        svg.append(f'<rect y="{bottom - 1}" width="{PHASE_WIDTH}" height="1" fill="#304454"/>')
        svg.append(f'<text x="{PHASE_WIDTH / 2}" y="{bottom - 2}" fill="{INK}">{phase}°</text>')
    svg.extend(("</g>", "</svg>"))
    pixels = raster_svg(svg, PHASE_WIDTH, height)
    stride = PHASE_WIDTH * 3
    return {phase: tuple(pixels[start:start + stride] for start in
                         range(index * stride * Y_SCALE, (index + 1) * stride * Y_SCALE, stride))
            for index, phase in enumerate(PHASES)}


def tone_x(position):
    return LEFT + position * X_SCALE + X_SCALE // 2


def figure_background(schedule, rows, *, show_row_label=False, show_spacing_bracket=False):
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
    label(LEFT + PANE_WIDTH, 29, "Aligned HF · 352 bins · guide pauses", anchor="end")
    label(LEFT - 7, TOP - 12, "Age (s)", 12, anchor="end")
    rect(LEFT - 1, TOP - 1, PLOT_WIDTH + 2, PLOT_HEIGHT + 2, "#557083")
    rect(LEFT, TOP, PLOT_WIDTH, PLOT_HEIGHT, "#000000")
    label(PHASE_LEFT + PHASE_WIDTH / 2, TOP - 12, "Keyed phase", 11, anchor="middle", bold=True)
    rect(PHASE_LEFT, TOP, PHASE_WIDTH, PLOT_HEIGHT, PHASE_BG)
    for age_rows in range(VIEW_ROWS, -1, -7):
        y = bottom - age_rows * Y_SCALE
        rect(LEFT - 5, y, 4, 1, "#92a9b8")
        label(LEFT - 8, y + 5, f"{age_rows * ROW_SECONDS:g}", 12, anchor="end")
    if show_row_label:
        label(LEFT - 9, bottom - Y_SCALE - 8, "160 ms", 11, anchor="end", fill=FOCUS)
    for hz in (450, 1000, 1500, 2000, 2650):
        x = LEFT + (hz - FREQUENCY_ORIGIN) * X_SCALE / BIN_HZ
        rect(x, bottom + 1, 1, 5, "#92a9b8")
        label(x, bottom + 23, str(hz), anchor="middle")
    if show_spacing_bracket:
        center = sum(tone_x(schedule[tone][2]) for tone in SPACING_PAIR) / 2
        label(center, bottom + 29, f"{BIN_HZ:g} Hz", 13, anchor="middle", fill=FOCUS)
    label(LEFT, bottom + 50, "Audio frequency (Hz)", 15)
    label(LEFT + 258, bottom + 50, "Relative power (dB)")

    ramp_left, ramp_width = LEFT + 422, 250
    ends = [db for db, _ in PALETTE[1:]] + [28]
    for (start, color), end in zip(PALETTE, ends):
        rect(ramp_left + (start + 12) * ramp_width / 40, bottom + 39,
             (end - start) * ramp_width / 40, 12, color)
    for db in (-12, 0, 12, 28):
        label(ramp_left + (db + 12) * ramp_width / 40, bottom + 66, db, 12, anchor="middle")

    label(LEFT, TIMELINE_TOP - 8, "Capture time (s)", 13)
    label(LEFT + PANE_WIDTH, TIMELINE_TOP - 8,
          "Black is empty history. Blue shows receiver noise.", 13, anchor="end")
    boundaries = (0, QUIET_ROWS, QUIET_ROWS + BLOCK_ROWS, ROWS - QUIET_ROWS, ROWS)
    for i, (start, end) in enumerate(zip(boundaries, boundaries[1:])):
        x = LEFT + PANE_WIDTH * start / ROWS
        width = PANE_WIDTH * (end - start) / ROWS
        quiet = i in (0, 3)
        rect(x, TIMELINE_TOP, width - 1, TIMELINE_HEIGHT,
             "#294052" if quiet else "#254553" if i == 1 else "#315869")
        label(x + width / 2, TIMELINE_TOP + 18, "Quiet" if quiet else f"Block {i - 1}",
              12 if quiet else 14, anchor="middle", bold=True)
    for boundary in boundaries:
        x = LEFT + PANE_WIDTH * boundary / ROWS
        anchor = "end" if boundary >= ROWS - QUIET_ROWS else "middle"
        label(x, TIMELINE_TOP + 39, f"{boundary * ROW_SECONDS:.2f}", 12, anchor=anchor)

    for i, (heading, *lines) in enumerate(guide_cards(schedule)):
        x, y, width, height = card_rect(i)
        rect(x, y, width, height, "#1c2d3a")
        label(x + 10, y + 20, heading, 15, bold=True)
        for line_number, line in enumerate(lines):
            label(x + 10, y + 37 + line_number * 15, line, 12.5)

    x, y, _, _ = card_rect(1)
    inset_x, inset_y, bin_width = x + 54, y + 45, 72
    first_tone, second_tone = SPACING_PAIR
    positions = sorted(schedule[tone][2] for tone in SPACING_PAIR)
    for row, tone in enumerate(range(first_tone, second_tone + 1)):
        powers = rows[QUIET_ROWS + tone]
        for column, position in enumerate(positions):
            left = inset_x + column * bin_width
            top = inset_y + row * Y_SCALE
            start = position * X_SCALE * 3
            color = "#" + powers[start:start + 3].hex()
            rect(left, top, bin_width, Y_SCALE - 1, color)
            if tone in SPACING_PAIR and position == schedule[tone][2]:
                rect(left, top, bin_width, 1, FOCUS)
                rect(left, top + Y_SCALE - 1, bin_width, 1, FOCUS)
                rect(left, top, 1, Y_SCALE, FOCUS)
                rect(left + bin_width - 1, top, 1, Y_SCALE, FOCUS)
    label(x + 9, inset_y + 10, f"Slot {first_tone}", 11)
    label(x + 9, inset_y + (second_tone - first_tone) * Y_SCALE + 10, f"Slot {second_tone}", 11)
    left, right = inset_x + bin_width / 2, inset_x + 3 * bin_width / 2
    rect(left, inset_y - 5, right - left + 1, 1, FOCUS)
    for center_x, position in zip((left, right), positions):
        rect(center_x, inset_y - 5, 1, 5, FOCUS)
        hz = FREQUENCY_ORIGIN + position * BIN_HZ
        label(center_x, y + 132, f"{hz:g} Hz", 12, anchor="middle")
    label((left + right) / 2, inset_y - 8, "6.25 Hz", 12, anchor="middle")
    for baseline, line in enumerate(("Six real FFT rows", "Same row height", "Frequency zoom",
                                      "Tone jumps can span", "many grid steps.")):
        label(x + 215, y + 57 + 16 * baseline, line, 12)

    svg.extend(("</g>", "</svg>"))
    return raster_svg(svg, WIDTH, HEIGHT)


def frame_pacing():
    """Yield each arriving row, its active cue and its delay in centiseconds."""
    cues = cue_points()
    delays = [9 if count < QUIET_ROWS else 5 for count in range(ROWS + 1)]
    delays[0] = 65
    delays[QUIET_ROWS + 1] = 160
    delays[ROWS - QUIET_ROWS] = 500
    delays[ROWS] = 500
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


def outline(pixels, x, y, width, height, color, thickness):
    fill(pixels, x, y, width, thickness, color)
    fill(pixels, x, y + height - thickness, width, thickness, color)
    fill(pixels, x, y, thickness, height, color)
    fill(pixels, x + width - thickness, y, thickness, height, color)


def timeline_x(count):
    return LEFT + round(PANE_WIDTH * count / ROWS)


def frame(background, rows, count, cue, schedule, stripes):
    pixels = bytearray(background)
    oldest = max(0, count - VIEW_ROWS)
    history = rows[oldest:count]
    first_y = TOP + (VIEW_ROWS - len(history)) * Y_SCALE
    for row, powers in enumerate(history):
        y = first_y + row * Y_SCALE
        for offset in range(Y_SCALE):
            start = ((y + offset) * WIDTH + LEFT) * 3
            pixels[start:start + PLOT_WIDTH * 3] = powers
        tone = oldest + row - QUIET_ROWS
        if 0 <= tone < len(schedule):
            for offset, stripe in enumerate(stripes[schedule[tone][3]]):
                start = ((y + offset) * WIDTH + PHASE_LEFT) * 3
                pixels[start:start + len(stripe)] = stripe

    orange = bytes.fromhex(FOCUS[1:])
    active_tones = cue.tones
    if cue.card == 0 and count > QUIET_ROWS:
        active_tones = (count - QUIET_ROWS - 1,)
    for tone in active_tones:
        absolute_row = QUIET_ROWS + tone
        if oldest <= absolute_row < count:
            y = first_y + (absolute_row - oldest) * Y_SCALE
            center = tone_x(schedule[tone][2])
            x0, x1 = max(LEFT, center - 7), min(LEFT + PLOT_WIDTH - 1, center + 7)
            # The tone's measured centre stays visible through its entire FFT row.
            for edge, cap in ((x0, x0), (x1, x1 - 2)):
                if abs(edge - center) > 2:
                    fill(pixels, edge, y, 1, Y_SCALE, orange)
                    fill(pixels, cap, y, 3, 1, orange)
                    fill(pixels, cap, y + Y_SCALE - 1, 3, 1, orange)
            if cue.highlight_phase:
                outline(pixels, PHASE_LEFT, y, PHASE_WIDTH, Y_SCALE, orange, 1)
    if cue.card == 0 and active_tones:
        # The plot brackets and tone box cap the same first and last pixel rows.
        y = TOP + PLOT_HEIGHT - Y_SCALE
        plot_right = LEFT + PLOT_WIDTH
        for cap, width, edge in ((LEFT - 8, 8, LEFT - 8),
                                 (plot_right, PHASE_LEFT - plot_right, PHASE_LEFT - 1)):
            fill(pixels, edge, y, 1, Y_SCALE, orange)
            fill(pixels, cap, y, width, 1, orange)
            fill(pixels, cap, y + Y_SCALE - 1, width, 1, orange)
        fill(pixels, LEFT - 10, y - 6, 1, 7, orange)
        fill(pixels, LEFT - 10, y, 3, 1, orange)
    if cue.card == 1:
        first, second = sorted(tone_x(schedule[tone][2]) for tone in SPACING_PAIR)
        bottom = TOP + PLOT_HEIGHT
        for edge in (first, second):
            fill(pixels, edge, bottom + 1, 1, 7, orange)
        fill(pixels, first, bottom + 7, second - first + 1, 1, orange)
        fill(pixels, (first + second) // 2, bottom + 8, 1, 6, orange)

    x, y, width, height = card_rect(cue.card)
    outline(pixels, x, y, width, height, orange, 2)

    if cue.card == 6:
        start = QUIET_ROWS if count <= QUIET_ROWS + BLOCK_ROWS else QUIET_ROWS + BLOCK_ROWS
        left, right = timeline_x(start), timeline_x(start + BLOCK_ROWS)
        outline(pixels, left, TIMELINE_TOP, right - left, TIMELINE_HEIGHT, orange, 1)
    if cue.card == 7:
        left, right = timeline_x(ROWS - QUIET_ROWS), timeline_x(ROWS)
        outline(pixels, left, TIMELINE_TOP, right - left, TIMELINE_HEIGHT, orange, 1)
        height = (count - (ROWS - QUIET_ROWS)) * Y_SCALE
        top = TOP + PLOT_HEIGHT - height
        edge = LEFT + PLOT_WIDTH
        fill(pixels, edge + 4, top, 1, height, orange)
        fill(pixels, edge, top, 5, 1, orange)
        fill(pixels, edge, TOP + PLOT_HEIGHT - 1, 5, 1, orange)

    cursor = timeline_x(count)
    fill(pixels, cursor - 1, TIMELINE_TOP - 4, 3, TIMELINE_HEIGHT + 8, orange)
    return f"P6\n{WIDTH} {HEIGHT}\n255\n".encode("ascii") + pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("spectrum", type=Path, help="Native 8-bit PGM spectrum")
    parser.add_argument("schedule", type=Path, help="Native --format-waterfall-schedule CSV")
    parser.add_argument("output", type=Path, help="Path for the looping GIF")
    args = parser.parse_args()
    if args.output.suffix.lower() != ".gif":
        parser.error("output needs a .gif extension")
    rows = read_spectrum(args.spectrum)
    schedule = read_schedule(args.schedule)
    background = figure_background(schedule, rows)
    labelled_background = figure_background(schedule, rows, show_row_label=True)
    spacing_background = figure_background(schedule, rows, show_spacing_bracket=True)
    stripes = phase_stripes()
    with tempfile.TemporaryDirectory(prefix="matrix-waterfall-") as directory:
        work = Path(directory)
        images = []
        for count, cue, delay in frame_pacing():
            picture = work / f"{count:03}.ppm"
            panel = background
            if cue.card == 0 and count > QUIET_ROWS:
                panel = labelled_background
            if cue.card == 1:
                panel = spacing_background
            picture.write_bytes(frame(panel, rows, count, cue, schedule, stripes))
            images.extend(("-delay", str(delay), str(picture)))

        # The first frame includes the power scale. The last includes phase badges.
        palette = work / "palette.png"
        subprocess.run(
            ["magick", str(work / "000.ppm"), str(work / f"{ROWS:03}.ppm"),
             "+append", "+dither", "-colors", "256",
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
