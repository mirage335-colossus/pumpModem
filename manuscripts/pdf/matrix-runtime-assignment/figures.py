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


def architecture():
    """Show projection selection and scoring rebalancing as distinct loops."""
    drawing = Drawing(480, 205)

    _text(drawing, 0, 197, "PROJECTION ROUTE SELECTION", 8.5, MUTED, anchor="start", bold=True)
    _box(drawing, 0, 145, 76, 42, "Input", ["received I/Q"])
    _box(drawing, 95, 141, 175, 50, "Projection chooser", [
        "CPU FFT / reuse; Vulkan or CUDA FFT",
        "eligible bounded CUDA DFT",
    ])
    _box(drawing, 290, 145, 100, 42, "Route measurement", ["shape-specific cost"])
    _box(drawing, 420, 145, 60, 42, "Fourier", ["rows"])
    _arrow(drawing, 76, 166, 95, 166)
    _arrow(drawing, 270, 166, 290, 166)
    _arrow(drawing, 390, 166, 420, 166)

    # Shape-specific measurements feed the projection chooser for later work.
    _arrow(drawing, 340, 145, 340, 130, ORANGE)
    drawing.add(Line(340, 130, 180, 130, strokeColor=ORANGE, strokeWidth=0.9))
    _arrow(drawing, 180, 130, 180, 141, ORANGE)
    _text(drawing, 260, 117, "Measured shape cost includes setup, staging and join", 8.5, MUTED)

    _text(drawing, 0, 101, "ORDERED COARSE SCORING AND DECISIONS", 8.5, MUTED, anchor="start", bold=True)
    _box(drawing, 394, 39, 86, 49, "Ready hypotheses", ["energy and coherent", "units"])
    _box(drawing, 290, 36, 90, 55, "Concurrent claims", ["host lanes + GPU", "disjoint unstarted work"])
    _box(drawing, 162, 39, 108, 49, "Confirmed scores", ["host checks", "and round cost"])
    _box(drawing, 0, 39, 132, 49, "Ordered output", ["DATA / scored quiet"])

    # Projected rows feed the next ready public hypotheses.
    _arrow(drawing, 450, 145, 450, 88)
    _arrow(drawing, 394, 63, 380, 63)
    _arrow(drawing, 290, 63, 270, 63)
    _arrow(drawing, 162, 63, 132, 63)

    # Rebalanced parameters return to the ready queue for subsequent claims.
    _arrow(drawing, 216, 39, 216, 24, ORANGE)
    drawing.add(Line(216, 24, 450, 24, strokeColor=ORANGE, strokeWidth=0.9))
    _arrow(drawing, 450, 24, 450, 39, ORANGE)
    _text(drawing, 333, 7, "Measured round cost adjusts tile size and sharing", 8.5, MUTED)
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
