"""Build the Matrix Modem PDF from the editable text and vector artwork."""

from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from reportlab.graphics import renderPDF
from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER, TA_RIGHT
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (
    BaseDocTemplate, Frame, KeepTogether, PageBreak, PageTemplate, Paragraph,
    Spacer, Table, TableStyle,
)

from figures import architecture, crossover, rebalancing
from manuscript import PAGES, REFERENCES, REPOSITORY, SUBTITLE, TITLE


HERE = Path(__file__).resolve().parent
FONT_DIRECTORY = Path("/usr/share/fonts/truetype/liberation")
OUTPUT = HERE / "matrix-runtime-assignment.pdf"
PAGE_WIDTH, PAGE_HEIGHT = A4
TEXT_WIDTH = 480
LEFT = (PAGE_WIDTH - TEXT_WIDTH) / 2
INK = colors.HexColor("#19252e")
TEAL = colors.HexColor("#16616b")
GRAY = colors.HexColor("#52616b")
RULE = colors.HexColor("#bdc8cd")
PALE = colors.HexColor("#f0f4f5")
FIGURES = {"architecture": architecture, "crossover": crossover, "rebalancing": rebalancing}
CITATION = re.compile(r"\[(\d+(?:[-, ]+\d+)*)\]")


def register_fonts():
    for family, prefix in (("Serif", "LiberationSerif"), ("Sans", "LiberationSans")):
        for suffix, face in (("", "Regular"), ("-Bold", "Bold"), ("-Italic", "Italic"),
                             ("-BoldItalic", "BoldItalic")):
            pdfmetrics.registerFont(TTFont(family + suffix, str(FONT_DIRECTORY / f"{prefix}-{face}.ttf")))
        pdfmetrics.registerFontFamily(family, normal=family, bold=family + "-Bold",
                                      italic=family + "-Italic", boldItalic=family + "-BoldItalic")


def make_styles():
    body = ParagraphStyle("p", fontName="Serif", fontSize=11.4, leading=15.0,
                          textColor=INK, spaceAfter=9, allowWidows=0, allowOrphans=0)
    return {
        "p": body,
        "title": ParagraphStyle("title", parent=body, fontName="Sans-Bold", fontSize=25,
                                leading=29, spaceAfter=7),
        "subtitle": ParagraphStyle("subtitle", parent=body, fontName="Serif-Italic", fontSize=15,
                                   leading=19, spaceAfter=12),
        "date": ParagraphStyle("date", parent=body, fontName="Sans", fontSize=9, leading=12,
                               textColor=GRAY, spaceAfter=22),
        "abstract": ParagraphStyle("abstract", parent=body, fontSize=11.1, leading=14.7,
                                   leftIndent=17, rightIndent=17, spaceAfter=10),
        "abstract_head": ParagraphStyle("abstract_head", parent=body, fontName="Sans-Bold",
                                        fontSize=10.5, leading=13, leftIndent=17, spaceAfter=4),
        "keywords": ParagraphStyle("keywords", parent=body, fontName="Sans", fontSize=8.8,
                                   leading=12, textColor=GRAY, leftIndent=17, spaceAfter=14),
        "h1": ParagraphStyle("h1", parent=body, fontName="Sans-Bold", textColor=TEAL,
                             fontSize=15, leading=19, spaceBefore=9, spaceAfter=6, keepWithNext=True),
        "h2": ParagraphStyle("h2", parent=body, fontName="Sans-Bold", fontSize=11, leading=14,
                             spaceBefore=7, spaceAfter=5, keepWithNext=True),
        "eq": ParagraphStyle("eq", parent=body, alignment=TA_CENTER, fontSize=12.5, leading=17,
                             spaceBefore=2, spaceAfter=10),
        "caption": ParagraphStyle("caption", parent=body, fontName="Sans", fontSize=9.0,
                                  leading=12, textColor=GRAY, spaceBefore=5, spaceAfter=10),
        "table_caption": ParagraphStyle("table_caption", parent=body, fontName="Sans", fontSize=9.0,
                                        leading=12, textColor=GRAY, spaceBefore=3, spaceAfter=5),
        "th": ParagraphStyle("th", parent=body, fontName="Sans-Bold", fontSize=8.65, leading=11,
                             spaceAfter=0),
        "td": ParagraphStyle("td", parent=body, fontName="Sans", fontSize=8.7, leading=11.15,
                             spaceAfter=0),
        "number": ParagraphStyle("number", parent=body, fontName="Sans", fontSize=8.7, leading=11.15,
                                 alignment=TA_RIGHT, spaceAfter=0),
        "ref": ParagraphStyle("ref", parent=body, fontSize=10.7, leading=14.8, leftIndent=24,
                              firstLineIndent=-24, spaceAfter=9),
    }


def cite(text):
    """Make a numeric citation navigate to its first reference in the PDF."""
    return CITATION.sub(lambda match: (
        f'<link href="#ref{re.match(r"\d+", match[1])[0]}" color="#16616b">{match[0]}</link>'
    ), text)


def reference_link(label, url):
    return f'<link href="{url}" color="#16616b">{label}</link>'


def bibliography(styles):
    for index, (body, locator) in enumerate(REFERENCES, 1):
        if isinstance(locator, str):
            links = reference_link(locator, f"https://doi.org/{locator}")
        else:
            links = " · ".join(reference_link(label, REPOSITORY + path) for label, path in locator)
        yield Paragraph(f'<a name="ref{index}"/>[{index}] {body} {links}', styles["ref"])


def render_table(caption, widths, headings, rows, styles):
    numeric = caption.startswith(("Table 2.", "Table 3.", "Table 4."))
    data = [[Paragraph(heading, styles["th"]) for heading in headings]]
    for row in rows:
        data.append([Paragraph(value, styles["number" if numeric and index else "td"])
                     for index, value in enumerate(row)])
    table = Table(data, colWidths=widths, repeatRows=1, hAlign="LEFT")
    table.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), PALE),
        ("LINEABOVE", (0, 0), (-1, 0), 0.8, TEAL),
        ("LINEBELOW", (0, 0), (-1, -1), 0.35, RULE),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("TOPPADDING", (0, 0), (-1, -1), 5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LEFTPADDING", (0, 0), (-1, -1), 8),
        ("RIGHTPADDING", (0, 0), (-1, -1), 8),
    ]))
    return KeepTogether([Paragraph(cite(caption), styles["table_caption"]), table, Spacer(1, 8)])


def running_page(canvas, document):
    canvas.saveState()
    canvas.setTitle(TITLE)
    canvas.setSubject(SUBTITLE)
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.45)
    canvas.line(LEFT, 37, PAGE_WIDTH - LEFT, 37)
    canvas.setFillColor(GRAY)
    canvas.setFont("Sans", 8.0)
    canvas.drawString(LEFT, 25, "Matrix Modem  /  Runtime rebalancing")
    canvas.drawRightString(PAGE_WIDTH - LEFT, 25, str(document.page))
    canvas.restoreState()


def render():
    register_fonts()
    styles = make_styles()
    document = BaseDocTemplate(str(OUTPUT), pagesize=A4)
    frame = Frame(LEFT, 53, TEXT_WIDTH, PAGE_HEIGHT - 104, leftPadding=0,
                  rightPadding=0, topPadding=0, bottomPadding=0)
    document.addPageTemplates(PageTemplate(id="article", frames=[frame], onPage=running_page))
    title = TITLE.replace(" in Matrix Modem", "<br/>in Matrix Modem")
    flow = [Paragraph(title, styles["title"]), Paragraph(SUBTITLE, styles["subtitle"]),
            Paragraph("December 2026", styles["date"])]
    for page_number, blocks in enumerate(PAGES):
        if page_number:
            flow.append(PageBreak())
        for kind, *content in blocks:
            if kind == "table":
                flow.append(render_table(*content, styles))
            elif kind == "figure":
                name, caption = content
                flow.append(KeepTogether([FIGURES[name](), Paragraph(cite(caption), styles["caption"])]))
            elif kind == "references":
                flow.extend(bibliography(styles))
            else:
                if kind == "abstract":
                    flow.append(Paragraph("Abstract", styles["abstract_head"]))
                flow.append(Paragraph(cite(content[0]), styles[kind]))
    document.build(flow)
    # Keep the central diagram directly viewable outside the PDF reader.
    with TemporaryDirectory(prefix="matrix-rebalancing-") as temporary:
        figure_pdf = Path(temporary) / "rebalancing.pdf"
        renderPDF.drawToFile(rebalancing(), str(figure_pdf))
        subprocess.run([
            "pdftoppm", "-singlefile", "-r", "180", "-png",
            str(figure_pdf), str(HERE / "rebalancing"),
        ], check=True)


if __name__ == "__main__":
    render()
