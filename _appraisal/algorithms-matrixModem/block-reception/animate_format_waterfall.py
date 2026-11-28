"""Animate the generated HF fixture SVG with Python 3 and ImageMagick 7."""

import argparse
import subprocess
import tempfile
from pathlib import Path
from xml.etree import ElementTree as ET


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


def outline(group, x, y, width, height):
    thickness = 2.4
    for left, top, w, h in (
        (x, y, width, thickness),
        (x, y + height - thickness, width, thickness),
        (x, y, thickness, height),
        (x + width - thickness, y, thickness, height),
    ):
        ET.SubElement(group, tag("rect"), {
            "x": str(left), "y": str(top), "width": str(w), "height": str(h), "fill": FOCUS,
        })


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Path to format-waterfall.svg")
    parser.add_argument("output", type=Path, help="Path for the looping GIF")
    args = parser.parse_args()
    source = args.source.read_bytes()
    if args.output.suffix.lower() != ".gif":
        parser.error("output needs a .gif extension")

    with tempfile.TemporaryDirectory(prefix="matrix-waterfall-") as directory:
        work = Path(directory)
        images = []
        for index, (frame, delay) in enumerate(walkthrough(source)):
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
            ["magick", str(work / f"{index - 1:02}.png"), str(work / f"{index:02}.png"),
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
