"""Animate the HF fixture SVG and native --format-stream-example CSV on stdin."""

import argparse
import csv
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree as ET

from plot_format_waterfall import BINS, BIN_HZ, CELL_SECONDS, FIRST_HZ, INK, POWER, SLOTS

SVG = "http://www.w3.org/2000/svg"
FOCUS = "#f28d49"
PANEL = "#122635"
TONE_COLORS = {"#fff3a8", "#69f3ce"}
REPEAT = "#69f3ce"

ET.register_namespace("", SVG)


def tag(name):
    return f"{{{SVG}}}{name}"


def bounds(rect):
    return tuple(float(rect.get(field)) for field in ("x", "y", "width", "height"))


def rectangle(group, x, y, width, height, fill):
    return ET.SubElement(group, tag("rect"), {
        "x": f"{x:.3f}", "y": f"{y:.3f}", "width": f"{width:.3f}", "height": f"{height:.3f}",
        "fill": fill,
    })


def outline(group, x, y, width, height):
    thickness = 2.4
    for left, top, w, h in (
        (x, y, width, thickness),
        (x, y + height - thickness, width, thickness),
        (x, y, thickness, height),
        (x + width - thickness, y, thickness, height),
    ):
        rectangle(group, left, top, w, h, FOCUS)


def label(group, x, y, text, size=21, *, anchor="start", fill=INK, bold=False):
    ET.SubElement(group, tag("text"), {
        "x": f"{x:.3f}", "y": f"{y:.3f}", "font-size": str(size), "font-weight": "700" if bold else "400",
        "text-anchor": anchor, "fill": fill,
    }).text = text


def relative_bin(width, position):
    center = position * width / BINS
    half = width / (2 * BINS)
    return max(0, center - half), center + half


def expand(box, x_margin, y_margin):
    x, y, width, height = box
    return x - x_margin, y - y_margin, width + 2 * x_margin, height + 2 * y_margin


def parts(group):
    rects = group.findall(tag("rect"))
    overview, detail = [
        bounds(rect) for rect in rects if rect.get("fill") == PANEL
    ]
    marks = [rect for rect in rects if rect.get("fill") in TONE_COLORS and bounds(rect)[2] < 2]
    overview_marks = [mark for mark in marks if bounds(mark)[0] < detail[0]]
    detail_marks = [mark for mark in marks if bounds(mark)[0] >= detail[0]]
    copy_labels = [bounds(rect) for rect in rects if rect.get("fill") == "#d7f7ee"]
    if (len(overview_marks), len(detail_marks), len(copy_labels)) != (64, 6, 2):
        raise ValueError("Expected the native 64-tone HF example with six selected slots and two copy labels")
    return overview, detail, overview_marks, detail_marks, copy_labels


def walkthrough(source):
    """Yield an SVG and a GIF delay in centiseconds for each rendered frame."""
    for count in (1, 8, 16, 24, 32, 40, 48, 56, 64):
        root = ET.fromstring(source)
        group = root.find(tag("g"))
        _, _, overview_marks, _, _ = parts(group)
        title, subtitle = group.findall(tag("text"))[:2]
        title.text = "An HF block fills one tone at a time"
        subtitle.text = "Time runs down. Frequency runs across. The reveal is accelerated."
        for mark in overview_marks[count:]:
            group.remove(mark)
        if count < len(overview_marks):
            boundary = bounds(overview_marks[count])[1]
            for circle in group.findall(tag("circle")):
                if circle.get("stroke") == REPEAT and float(circle.get("cy")) >= boundary:
                    group.remove(circle)
        yield ET.tostring(root, encoding="utf-8"), 22 if count < 64 else 115

    stages = (
        ("Row", "One row in this example is one 160 ms cell.", 230),
        ("Tone", "The bright mark is one frequency held for that cell.", 230),
        ("Copies", "The two marked tones carry the same coded byte, symbol 15.", 230),
        ("Interleaving", "Other symbols go between copies. These start 3.68 s apart on different frequencies.", 250),
        ("Block", "All 64 tone slots cover 10.24 s and encode one word.", 250),
    )
    for heading, caption, duration in stages:
        root = ET.fromstring(source)
        group = root.find(tag("g"))
        overview, detail, overview_marks, detail_marks, copy_labels = parts(group)
        first_tone = bounds(detail_marks[0])
        title, subtitle = group.findall(tag("text"))[:2]
        title.text, subtitle.text = heading, caption

        if heading == "Row":
            outline(group, *expand((detail[0], first_tone[1], detail[2], first_tone[3]), 3, 3))
        elif heading == "Tone":
            outline(group, *expand(first_tone, 10, 3))
        elif heading == "Copies":
            for tone in detail_marks[:2]:
                outline(group, *expand(bounds(tone), 8, 3))
            for label in copy_labels:
                outline(group, *expand(label, 3, 3))
        elif heading == "Interleaving":
            second_copy = bounds(next(mark for mark in overview_marks[1:]
                                      if mark.get("fill") == REPEAT))
            start = overview[1]
            stop = second_copy[1] + second_copy[3]
            outline(group, *expand((overview[0], start, overview[2], stop - start), 3, 3))
        else:
            outline(group, *expand(overview, 3, 3))
        yield ET.tostring(root, encoding="utf-8"), duration

    yield source, 300


def native_positions(stream, source):
    """Require two adjacent blocks and the same first block as the static SVG."""
    reader = csv.DictReader(stream)
    fields = ("tone", "symbol", "position", "phase_deg")
    if reader.fieldnames != list(fields):
        raise ValueError(f"Expected native CSV columns {', '.join(fields)}")
    rows = [tuple(int(row[field]) for field in fields) for row in reader]
    if len(rows) != 2 * SLOTS or any(
        tone != i or not 0 <= position < BINS or phase not in (0, 90, 180, 270)
        for i, (tone, _, position, phase) in enumerate(rows)
    ):
        raise ValueError("Expected 128 ordered HF tone slots with valid positions and phases")
    for base in (0, SLOTS):
        if Counter(row[1] for row in rows[base:base + SLOTS]) != dict.fromkeys(range(32), 2):
            raise ValueError("Expected two copies of each coded symbol in each block")
    positions = [row[2] for row in rows]
    overview, _, marks, _, _ = parts(ET.fromstring(source).find(tag("g")))
    for position, mark in zip(positions[:SLOTS], marks):
        expected_left, _ = relative_bin(overview[2], position)
        if abs(bounds(mark)[0] - overview[0] - expected_left) > 0.001:
            raise ValueError("The native CSV and static SVG disagree on the first block")
    return positions


def waterfall(group, box, positions, first_slot, *, ticks):
    x, y, width, height = box
    row_height = height / len(positions)
    rectangle(group, x, y, width, height, PANEL)
    for hz in (FIRST_HZ, 1000, 1500, 2000, FIRST_HZ + BINS * BIN_HZ):
        tick_x = x + (hz - FIRST_HZ) * width / (BINS * BIN_HZ)
        rectangle(group, tick_x, y, 1, height + 5, "#49606b")
        label(group, tick_x, y + height + 27, str(int(hz)), 18, anchor="middle")
    label(group, x + width / 2, y + height + 54, "Audio frequency (Hz)", anchor="middle")
    for seconds in ticks:
        tick_y = y + (seconds / CELL_SECONDS - first_slot) * row_height
        rectangle(group, x, tick_y, width, 1, "#49606b")
        label(group, x - 11, tick_y + 6, f"{seconds:g}", 18, anchor="end")
    for i, position in enumerate(positions):
        left, right = relative_bin(width, position)
        rectangle(group, x + left, y + i * row_height, right - left, row_height, POWER)
    return row_height


def scroll_frames(source, positions):
    """Move a 64-row window through both blocks in two-cell display steps."""
    for first_slot in range(0, SLOTS + 1, 2):
        root = ET.fromstring(source)
        group = root.find(tag("g"))
        overview, detail, _, _, _ = parts(group)
        group.clear()
        group.set("font-family", "DejaVu Sans, sans-serif")
        left_x, y, width, height = overview
        right_x = detail[0]
        view_start = first_slot * CELL_SECONDS
        view_end = (first_slot + SLOTS) * CELL_SECONDS
        boundary = SLOTS * CELL_SECONDS
        if first_slot == SLOTS:
            label(group, 27, 39, "Two HF blocks sent", 31, bold=True)
            label(group, 27, 70, "128 tone slots in 20.48 s, with the block boundary at 10.24 s.")
        else:
            label(group, 27, 39, "The waterfall scrolls into block 1", 31, bold=True)
            label(group, 27, 70, "New rows enter below and older rows leave above. Playback is accelerated.")
        label(group, left_x, 109, "Latest 64 tone slots", 24, bold=True)
        label(group, right_x, 109, "Both blocks · fixed overview", 24, bold=True)
        label(group, left_x - 11, 138, "Time (s)", 18, anchor="end")
        label(group, right_x - 11, 138, "Time (s)", 18, anchor="end")
        ticks = [t for t in range(0, 21, 2) if view_start <= t <= view_end]
        row_height = waterfall(
            group, overview, positions[first_slot:first_slot + SLOTS], first_slot, ticks=ticks
        )
        row_height_fixed = waterfall(
            group, detail, positions, 0, ticks=(0, boundary, boundary * 2)
        )
        if 0 < first_slot < SLOTS:
            boundary_y = y + (SLOTS - first_slot) * row_height
            rectangle(group, left_x, boundary_y, width, 1.8, FOCUS)
            label(group, left_x + width + 8, boundary_y + 6, "10.24 s", 18)
        fixed_boundary = y + height / 2
        rectangle(group, right_x, fixed_boundary, width, 1.8, FOCUS)
        outline(group, *expand((right_x, y + first_slot * row_height_fixed,
                                width, SLOTS * row_height_fixed), 2, 1))
        for ordinal in (0, 1):
            name_y = y + height * (0.25 + 0.5 * ordinal)
            label(group, right_x + width + 20, name_y, f"Block ordinal {ordinal}", bold=True)
            label(group, right_x + width + 20, name_y + 28,
                  f"{ordinal * boundary:.2f}–{(ordinal + 1) * boundary:.2f} s", 19)
        label(group, left_x, 547, f"View {view_start:.2f}–{view_end:.2f} s", bold=True)
        label(group, left_x, 576, "One 160 ms cell per row", 19)
        label(group, right_x, 547, "Orange outline follows the moving view", bold=True)
        label(group, right_x, 576, "Line at 10.24 s separates the two ordinals", 19)
        delay = 300 if first_slot == SLOTS else 11
        yield ET.tostring(root, encoding="utf-8"), delay


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Path to format-waterfall.svg")
    parser.add_argument("output", type=Path, help="Path for the looping GIF")
    args = parser.parse_args()
    source = args.source.read_bytes()
    if args.output.suffix.lower() != ".gif":
        parser.error("output needs a .gif extension")
    positions = native_positions(sys.stdin, source)

    with tempfile.TemporaryDirectory(prefix="matrix-waterfall-") as directory:
        work = Path(directory)
        images = []
        tutorial = tuple(walkthrough(source))
        frames = (*tutorial, *scroll_frames(source, positions))
        for index, (frame, delay) in enumerate(frames):
            svg_file = work / f"{index:02}.svg"
            png_file = work / f"{index:02}.png"
            svg_file.write_bytes(frame)
            subprocess.run(
                ["magick", "-background", "white", str(svg_file), "-resize", "960x",
                 "-alpha", "off", "-strip", f"PNG24:{png_file}"],
                check=True,
            )
            images.extend(("-delay", str(delay), str(png_file)))
        # Map the whole loop to one palette so untouched portions of the diagram
        # retain the same pixel values across frames.
        palette = work / "palette.png"
        subprocess.run(
            ["magick", str(work / f"{len(tutorial) - 2:02}.png"), str(work / f"{index:02}.png"),
             "+append", "+dither", "-colors", "128", "-unique-colors", str(palette)],
            check=True,
        )
        subprocess.run(
            ["magick", *images, "-loop", "0", "+dither", "-remap", str(palette),
             "-layers", "Optimize", "-strip", str(args.output)],
            check=True,
        )


if __name__ == "__main__":
    main()
