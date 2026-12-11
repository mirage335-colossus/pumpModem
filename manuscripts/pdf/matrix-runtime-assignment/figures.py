"""Vector illustrations for the Matrix runtime assignment manuscript."""

import math

from reportlab.graphics.shapes import Drawing, Line, Polygon, Rect, String
from reportlab.lib import colors


INK = colors.HexColor("#19252e")
TEAL = colors.HexColor("#16616b")
ORANGE = colors.HexColor("#aa5128")
MUTED = colors.HexColor("#58666e")
GRID = colors.HexColor("#dce3e5")
PALE = colors.HexColor("#f3f7f7")


def _text(drawing, x, y, value, size=8.5, color=INK, anchor="middle", bold=False):
    drawing.add(String(
        x, y, value,
        fontName="Helvetica-Bold" if bold else "Helvetica",
        fontSize=size,
        fillColor=color,
        textAnchor=anchor,
    ))


def _box(drawing, x, y, width, height, title, lines, accent=TEAL, fill=PALE):
    drawing.add(Rect(
        x, y, width, height, rx=3, ry=3,
        fillColor=fill, strokeColor=accent, strokeWidth=0.9,
    ))
    _text(drawing, x + width / 2, y + height - 13, title, 9, accent, bold=True)
    for index, line in enumerate(lines):
        _text(drawing, x + width / 2, y + height - 27 - 11 * index, line, 8.5)


def _arrow(drawing, x1, y1, x2, y2, color=MUTED):
    drawing.add(Line(x1, y1, x2, y2, strokeColor=color, strokeWidth=1))
    angle = math.atan2(y2 - y1, x2 - x1)
    back_x = x2 - 5 * math.cos(angle)
    back_y = y2 - 5 * math.sin(angle)
    drawing.add(Polygon(
        [x2, y2,
         back_x + 2.5 * math.sin(angle), back_y - 2.5 * math.cos(angle),
         back_x - 2.5 * math.sin(angle), back_y + 2.5 * math.cos(angle)],
        fillColor=color, strokeColor=color,
    ))


def _dashed_outline(drawing, x, y, width, height, color=ORANGE, dash=5, gap=3):
    """Draw a compact dashed rectangle for a proposed, not yet general route."""
    for x1, y1, x2, y2 in (
        (x, y + height, x + width, y + height),
        (x + width, y + height, x + width, y),
        (x + width, y, x, y),
        (x, y, x, y + height),
    ):
        length = math.hypot(x2 - x1, y2 - y1)
        dx, dy = (x2 - x1) / length, (y2 - y1) / length
        offset = 0
        while offset < length:
            stop = min(offset + dash, length)
            drawing.add(Line(x1 + dx * offset, y1 + dy * offset,
                             x1 + dx * stop, y1 + dy * stop,
                             strokeColor=color, strokeWidth=0.9))
            offset += dash + gap


def architecture():
    """Render the FSK pipeline and identify proposed scoring routes."""
    drawing = Drawing(480, 410)

    _text(drawing, 0, 398, "READY SAMPLES  /  BATCH OF ALIGNED APERTURES",
          8.5, MUTED, anchor="start", bold=True)
    _box(drawing, 162, 350, 156, 37, "Ready sample apertures", ["aligned batch"])
    route_y, route_h, route_w = 282, 43, 144
    route_x = [0, 168, 336]
    for x, title, lines in (
        (route_x[0], "CPU FFT", ["regular transform grid"]),
        (route_x[1], "GPU FFT", ["Vulkan or CUDA route"]),
        (route_x[2], "GPU matrix DFT", ["Tensor Cores when eligible"]),
    ):
        _box(drawing, x, route_y, route_w, route_h, title, lines)
    drawing.add(Line(240, 350, 240, 342, strokeColor=MUTED, strokeWidth=0.9))
    drawing.add(Line(72, 342, 408, 342, strokeColor=MUTED, strokeWidth=0.9))
    for center in (72, 240, 408):
        _arrow(drawing, center, 342, center, 326)

    _box(drawing, 162, 224, 156, 37, "Reusable complex bins", ["shared by matching hypotheses"])
    for center in (72, 240, 408):
        drawing.add(Line(center, route_y, center, 271, strokeColor=MUTED, strokeWidth=0.9))
    drawing.add(Line(72, 271, 408, 271, strokeColor=MUTED, strokeWidth=0.9))
    _arrow(drawing, 240, 271, 240, 261)
    _box(drawing, 0, 160, 226, 39, "Energy evidence", ["per-tone tables by timing and spread hypothesis"])
    _box(drawing, 254, 160, 226, 39, "Coherent search", ["gather tone sums for a tile of words"])
    _arrow(drawing, 187, 224, 113, 199)
    _arrow(drawing, 293, 224, 367, 199)

    _box(drawing, 0, 98, 226, 49, "Table lookup", ["CPU or GPU route", "Walsh-Hadamard where qualified *"])
    _box(drawing, 244, 98, 108, 49, "Small bank", ["offset and drift", "direct scoring"])
    drawing.add(Rect(365, 98, 115, 49, fillColor=PALE, strokeColor=None))
    _dashed_outline(drawing, 365, 98, 115, 49)
    _text(drawing, 422.5, 137, "Broad offset/drift", 9, ORANGE, bold=True)
    _text(drawing, 422.5, 125, "dechirp, then CPU/GPU FFT", 8.5)
    _text(drawing, 422.5, 113, "or GPU matrix DFT", 8.5)
    _text(drawing, 422.5, 102, "Tensor Cores", 8.5)
    _arrow(drawing, 113, 160, 113, 147)
    _arrow(drawing, 330, 160, 298, 147)
    _arrow(drawing, 405, 160, 422, 147)

    _box(drawing, 144, 35, 192, 43, "Finish both searched maxima", ["apply cutoffs; commit in order"])
    for source_x, target_x in ((113, 180), (298, 240), (422, 300)):
        _arrow(drawing, source_x, 98, target_x, 78)

    _text(drawing, 0, 13, "* Walsh-Hadamard and dashed broad-bank transform routes are specification candidates.",
          8.5, MUTED, anchor="start")
    _text(drawing, 0, 2, "Each projection and scoring route requires its own complete-work qualification.",
          8.5, MUTED, anchor="start")
    return drawing


def rebalancing():
    """Show the full-stream policy with an explicit assignment-change loop."""
    drawing = Drawing(480, 420)

    def node(x, y, width, height, title, lines=(), accent=TEAL):
        drawing.add(Rect(x, y, width, height, rx=4, ry=4,
                         fillColor=PALE, strokeColor=accent, strokeWidth=1.1))
        _text(drawing, x + width / 2, y + height - 16, title, 11, accent, bold=True)
        for i, line in enumerate(lines):
            _text(drawing, x + width / 2, y + height - 31 - i * 13,
                  line, 10)

    node(110, 372, 260, 44, "Oldest ready portions",
         ["Inputs and workspace available"])
    node(110, 302, 260, 48, "Assign CPU and GPU work",
         ["Use measured cost and input location"])
    node(100, 232, 280, 48, "Finish portion and release dependent work",
         ["Measure elapsed cost and backlog"])
    _arrow(drawing, 240, 372, 240, 350)
    _arrow(drawing, 240, 302, 240, 280)
    _arrow(drawing, 240, 232, 240, 195)

    # Conditional full-stream assessment, as in the specification's flowchart.
    drawing.add(Polygon([240, 195, 345, 158, 240, 121, 135, 158],
                        fillColor=PALE, strokeColor=TEAL, strokeWidth=1.1))
    _text(drawing, 240, 161, "How is the full stream", 10.5, TEAL, bold=True)
    _text(drawing, 240, 147, "keeping up?", 10.5, TEAL, bold=True)

    # Expected service keeps the current assignment; this is the inner loop.
    drawing.add(Line(135, 158, 52, 158, strokeColor=MUTED, strokeWidth=1.1))
    drawing.add(Line(52, 158, 52, 394, strokeColor=MUTED, strokeWidth=1.1))
    _arrow(drawing, 52, 394, 110, 394)
    _text(drawing, 93, 170, "As predicted", 9.5, MUTED)

    # A persistent mismatch triggers a qualified comparison and revised work.
    _text(drawing, 240, 104, "Persistent timing mismatch", 9.5, ORANGE, bold=True)
    _arrow(drawing, 240, 121, 240, 113, ORANGE)
    _arrow(drawing, 240, 99, 240, 90, ORANGE)
    node(100, 32, 270, 58, "Compare qualified assignments",
         ["as slack permits", "Keep the one that clears backlog faster"], ORANGE)
    drawing.add(Line(100, 61, 20, 61, strokeColor=ORANGE, strokeWidth=1.8))
    drawing.add(Line(20, 61, 20, 405, strokeColor=ORANGE, strokeWidth=1.8))
    _arrow(drawing, 20, 405, 110, 405, ORANGE)
    _text(drawing, 59, 113, "REBALANCE", 10, ORANGE, bold=True)
    _text(drawing, 59, 99, "Apply revised", 9, ORANGE)
    _text(drawing, 59, 87, "CPU/GPU", 9, ORANGE)
    _text(drawing, 59, 75, "allocation", 9, ORANGE)

    # Overload is terminal here: a slower partial search cannot satisfy the policy.
    drawing.add(Line(345, 158, 433, 158, strokeColor=MUTED, strokeWidth=1.1))
    _arrow(drawing, 433, 158, 433, 82)
    _text(drawing, 423, 183, "Fastest full search", 9.5, MUTED)
    _text(drawing, 423, 170, "falls behind", 9.5, MUTED)
    drawing.add(Rect(385, 47, 95, 35, rx=4, ry=4, fillColor=PALE,
                     strokeColor=MUTED, strokeWidth=1.1))
    _text(drawing, 432.5, 61, "Report overload", 10, INK, bold=True)
    return drawing


def crossover():
    """Plot the three measured batch/contention conditions as discrete pairs."""
    drawing = Drawing(480, 200)
    left, right, bottom, top = 64, 466, 51, 174
    _text(drawing, 64, 190, "GPU transform-stage time (ms, logarithmic axis)", 9, INK, anchor="start", bold=True)

    for value, y in [(0.01, bottom), (0.1, 92), (1.0, 133), (10.0, top)]:
        drawing.add(Line(left, y, right, y, strokeColor=GRID, strokeWidth=0.7))
        _text(drawing, left - 8, y - 3, f"{value:g}", 8.5, MUTED, anchor="end")

    xs = [139, 265, 391]
    conditions = [
        ("4,096 apertures", "solo", 0.02042, 0.04240),
        ("32,768 apertures", "solo", 0.42153, 0.34797),
        ("32,768 apertures", "concurrent search", 4.522, 4.414),
    ]

    def y_for(value):
        return bottom + (top - bottom) * (value + 2) / 3

    for x, (batch, context, fft, dft) in zip(xs, conditions):
        y_fft, y_dft = y_for(math.log10(fft)), y_for(math.log10(dft))
        x_fft, x_dft = x - 7, x + 7
        drawing.add(Line(x, bottom, x, top, strokeColor=GRID, strokeWidth=0.5))
        drawing.add(Line(x_fft, y_fft, x_dft, y_dft, strokeColor=MUTED, strokeWidth=1.1))
        drawing.add(Rect(x_fft - 4, y_fft - 4, 8, 8, fillColor=TEAL, strokeColor=TEAL))
        drawing.add(Polygon(
            [x_dft, y_dft + 5, x_dft - 5, y_dft - 4, x_dft + 5, y_dft - 4],
            fillColor=ORANGE, strokeColor=ORANGE,
        ))
        _text(drawing, x, bottom - 14, batch, 8.5)
        _text(drawing, x, bottom - 25, context, 8.5, MUTED)
        _text(drawing, x_fft - 8, y_fft - 3, f"{fft:g}", 8.5, TEAL, anchor="end", bold=True)
        _text(drawing, x_dft + 8, y_dft - 3, f"{dft:g}", 8.5, ORANGE, anchor="start", bold=True)

    drawing.add(Rect(78, 13, 7, 7, fillColor=TEAL, strokeColor=TEAL))
    _text(drawing, 91, 13, "GPU FP32 FFT", 8.5, INK, anchor="start")
    drawing.add(Polygon([210, 20, 205, 11, 215, 11], fillColor=ORANGE, strokeColor=ORANGE))
    _text(drawing, 221, 13, "GPU FP16 matrix DFT", 8.5, INK, anchor="start")
    return drawing
