"""Render the terminology study and its figures from the editable manuscript."""

from pathlib import Path
import html
import math
import re

from reportlab.graphics import renderPDF, renderSVG
from reportlab.graphics.shapes import Drawing, Line, Polygon, Rect, String
from reportlab.lib import colors
from reportlab.lib.enums import TA_JUSTIFY, TA_LEFT
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (
    KeepTogether, PageBreak, Paragraph, SimpleDocTemplate, Spacer, Table, TableStyle,
)


HERE = Path(__file__).resolve().parent
PAGE_WIDTH, PAGE_HEIGHT = A4
MARGIN = 52
CONTENT_WIDTH = PAGE_WIDTH - 2 * MARGIN
INK = colors.HexColor('#202b33')
BLUE = colors.HexColor('#245d70')
GOLD = colors.HexColor('#b77d39')
GRAY = colors.HexColor('#5c6970')
LIGHT = colors.HexColor('#e1e7eb')
PALE = colors.HexColor('#f2f6f7')
FONT_DIRECTORY = Path('/usr/share/fonts/truetype/liberation')


def register_fonts():
    for family, prefix in [('Serif', 'LiberationSerif'), ('Sans', 'LiberationSans')]:
        for suffix, face in [('', 'Regular'), ('-Bold', 'Bold'),
                             ('-Italic', 'Italic'), ('-BoldItalic', 'BoldItalic')]:
            pdfmetrics.registerFont(TTFont(
                family + suffix, str(FONT_DIRECTORY / f'{prefix}-{face}.ttf')))
        pdfmetrics.registerFontFamily(
            family, normal=family, bold=family + '-Bold',
            italic=family + '-Italic', boldItalic=family + '-BoldItalic')


def label(drawing, x, y, text, size=8.3, color=INK, anchor='start', font='Sans'):
    drawing.add(String(x, y, text, fontName=font, fontSize=size,
                       fillColor=color, textAnchor=anchor))


def arrow(drawing, x1, y1, x2, y2, color=GRAY):
    drawing.add(Line(x1, y1, x2, y2, strokeColor=color, strokeWidth=0.8))
    angle = math.atan2(y2 - y1, x2 - x1)
    back_x = x2 - 5 * math.cos(angle)
    back_y = y2 - 5 * math.sin(angle)
    drawing.add(Polygon([
        x2, y2,
        back_x + 2 * math.sin(angle), back_y - 2 * math.cos(angle),
        back_x - 2 * math.sin(angle), back_y + 2 * math.cos(angle),
    ], fillColor=color, strokeColor=None))


def box(drawing, x, y, width, height, lines, accent=BLUE, fill=PALE):
    drawing.add(Rect(x, y, width, height, rx=3, ry=3,
                     fillColor=fill, strokeColor=accent, strokeWidth=0.8))
    first_y = y + height / 2 + (len(lines) - 1) * 5.2 - 2.7
    for index, text in enumerate(lines):
        label(drawing, x + width / 2, first_y - 10.4 * index,
              text, anchor='middle')


def study_design():
    drawing = Drawing(504, 264)
    box(drawing, 0, 216, 244, 42,
        ['Human-origin design brief', 'Pinned revision 31981c22'])
    box(drawing, 260, 216, 244, 42,
        ['FSK reference specification', 'Same pinned revision'])
    arrow(drawing, 122, 216, 180, 194)
    arrow(drawing, 382, 216, 324, 194)
    box(drawing, 70, 151, 364, 43,
        ['Common reconciliation request and replay instructions',
         'Minimal editing; original human-readable style'])
    label(drawing, 252, 134, 'Fresh contexts; earlier conversation omitted',
          size=8, color=GRAY, anchor='middle')
    drawing.add(Line(44, 121, 460, 121, strokeColor=GRAY, strokeWidth=0.8))
    drawing.add(Line(252, 151, 252, 141, strokeColor=GRAY, strokeWidth=0.8))
    drawing.add(Line(252, 130, 252, 121, strokeColor=GRAY, strokeWidth=0.8))
    names = ['Astra-6', 'Astra-6.2', 'Sol-6.2', 'Sol-6.1', 'Terra-6.1']
    for index, name in enumerate(names):
        x = index * 104
        arrow(drawing, x + 44, 121, x + 44, 108)
        box(drawing, x, 69, 88, 39, [name, 'One run; high effort'])
        arrow(drawing, x + 44, 69, x + 44, 50)
    drawing.add(Line(44, 50, 460, 50, strokeColor=GRAY, strokeWidth=0.8))
    arrow(drawing, 252, 50, 252, 36)
    box(drawing, 20, 0, 464, 36,
        ['Five preserved revisions', 'Retrospective measurements and semantic analysis'],
        accent=GOLD, fill=colors.HexColor('#faf6ef'))
    return drawing


def tone_geometry():
    drawing = Drawing(504, 220)
    label(drawing, 0, 209, 'A. Adjacent allowed frequency positions',
          size=9.3, font='Sans-Bold')
    arrow(drawing, 20, 183, 484, 183)
    positions = [108, 252, 396]
    for x, text in zip(positions, ['f0', 'f0 + 6.25 Hz', 'f0 + 12.50 Hz']):
        drawing.add(Line(x, 178, x, 192, strokeColor=BLUE, strokeWidth=1.5))
        label(drawing, x, 166, text, anchor='middle')
    drawing.add(Line(108, 198, 252, 198, strokeColor=GOLD, strokeWidth=1))
    for x in [108, 252]:
        drawing.add(Line(x, 195, x, 201, strokeColor=GOLD, strokeWidth=1))
    label(drawing, 180, 202, 'Spacing = 6.25 Hz', size=8, anchor='middle', color=GOLD)

    label(drawing, 0, 145, 'B. Whole-cell tone duration at the same spacing',
          size=9.3, font='Sans-Bold')
    left, cell_width = 184, 69
    lanes = [(105, 1, 'C = 1', '6.25 tones/s'),
             (65, 2, 'C = 2', '3.125 tones/s')]
    for y, cells_per_tone, title, rate in lanes:
        label(drawing, 0, y + 14, title, size=9, font='Sans-Bold')
        label(drawing, 0, y, rate, size=8.7)
        for start in range(0, 4, cells_per_tone):
            x = left + start * cell_width
            drawing.add(Rect(x, y - 1, cell_width * cells_per_tone, 27,
                             fillColor=PALE, strokeColor=BLUE, strokeWidth=0.8))
            label(drawing, x + cell_width * cells_per_tone / 2, y + 8,
                  'One tone', size=8, anchor='middle')
            drawing.add(Polygon([x, y + 34, x - 3, y + 29, x + 3, y + 29],
                                fillColor=GOLD, strokeColor=None))
        for boundary in range(1, 4):
            x = left + boundary * cell_width
            for bottom, top in [(y - 1, y + 5), (y + 19, y + 26)]:
                drawing.add(Line(x, bottom, x, top, strokeColor=GRAY,
                                 strokeWidth=0.5, strokeDashArray=[2, 2]))
    for index, time in enumerate(['0', '160', '320', '480', '640 ms']):
        label(drawing, left + index * cell_width, 48, time, size=7.7, anchor='middle')
    label(drawing, 0, 32, 'Triangle = keyed phase assignment at a tone start',
          size=8, color=GRAY)
    label(drawing, 0, 18, 'The interior cell boundary of a held tone adds no phase assignment.',
          size=8, color=GRAY)
    label(drawing, 0, 3, 'T = 1 / spacing       D = C x T       tone rate = spacing / C       C = 1, 2, ...',
          size=9, font='Sans-Bold')
    return drawing


def make_styles():
    body = ParagraphStyle('body', fontName='Serif', fontSize=10.7,
                          leading=14.2, textColor=INK, alignment=TA_JUSTIFY,
                          spaceAfter=8, allowWidows=0, allowOrphans=0)
    return {
        'p': body,
        'left': ParagraphStyle('left', parent=body, alignment=TA_LEFT),
        'h1': ParagraphStyle('h1', parent=body, fontName='Sans-Bold',
                             fontSize=14.5, leading=18, textColor=BLUE,
                             spaceBefore=13, spaceAfter=8, keepWithNext=True,
                             alignment=TA_LEFT),
        'h2': ParagraphStyle('h2', parent=body, fontName='Sans-Bold',
                             fontSize=10.7, leading=14, spaceBefore=9,
                             spaceAfter=5, keepWithNext=True, alignment=TA_LEFT),
        'quote': ParagraphStyle('quote', parent=body, fontName='Serif-Italic',
                                leftIndent=14, rightIndent=14,
                                borderColor=LIGHT, borderWidth=0.5,
                                borderPadding=8, spaceBefore=6, spaceAfter=12,
                                alignment=TA_LEFT),
        'caption': ParagraphStyle('caption', parent=body, fontName='Sans',
                                  fontSize=8.7, leading=11.4,
                                  alignment=TA_LEFT, spaceAfter=9),
        'cell': ParagraphStyle('cell', parent=body, fontName='Sans',
                               fontSize=8.4, leading=10.8, spaceAfter=0,
                               alignment=TA_LEFT),
        'header': ParagraphStyle('header', parent=body, fontName='Sans-Bold',
                                 fontSize=8.4, leading=10.8,
                                 textColor=BLUE, spaceAfter=0, alignment=TA_LEFT),
        'title': ParagraphStyle('title', parent=body, fontName='Serif-Bold',
                                fontSize=25, leading=29, alignment=TA_LEFT,
                                spaceAfter=12),
        'subtitle': ParagraphStyle('subtitle', parent=body, fontName='Sans',
                                   fontSize=11.2, leading=15, textColor=BLUE,
                                   alignment=TA_LEFT, spaceAfter=10),
        'date': ParagraphStyle('date', parent=body, fontName='Sans',
                               fontSize=8.5, leading=11, textColor=GRAY,
                               alignment=TA_LEFT, spaceAfter=16),
    }


def page_furniture(canvas, document):
    canvas.saveState()
    canvas.setStrokeColor(LIGHT)
    canvas.setLineWidth(0.6)
    canvas.line(MARGIN, PAGE_HEIGHT - 34, PAGE_WIDTH - MARGIN, PAGE_HEIGHT - 34)
    canvas.setFont('Sans', 8)
    canvas.setFillColor(GRAY)
    canvas.drawString(MARGIN, PAGE_HEIGHT - 26, 'Terminology reconciliation in a technical design brief')
    canvas.drawString(MARGIN, 28, 'Exploratory case study | 28 November 2026')
    canvas.drawRightString(PAGE_WIDTH - MARGIN, 28, str(document.page))
    canvas.restoreState()


def html_inline(text):
    return text.replace('<super>', '<sup>').replace('</super>', '</sup>')


def build_table(block, styles):
    rows = [[Paragraph(str(cell).replace('\n', '<br/>'), styles['header']) for cell in block['headers']]]
    rows.extend([[Paragraph(str(cell).replace('\n', '<br/>'), styles['cell']) for cell in row]
                 for row in block['rows']])
    proportions = block.get('widths', [1] * len(block['headers']))
    widths = [CONTENT_WIDTH * value / sum(proportions) for value in proportions]
    table = Table(rows, colWidths=widths, repeatRows=1, hAlign='LEFT')
    table.setStyle(TableStyle([
        ('BACKGROUND', (0, 0), (-1, 0), PALE),
        ('LINEABOVE', (0, 0), (-1, 0), 0.9, BLUE),
        ('LINEBELOW', (0, 0), (-1, 0), 0.7, BLUE),
        ('LINEBELOW', (0, -1), (-1, -1), 0.7, BLUE),
        ('LINEBELOW', (0, 1), (-1, -2), 0.35, LIGHT),
        ('VALIGN', (0, 0), (-1, -1), 'TOP'),
        ('LEFTPADDING', (0, 0), (-1, -1), 6),
        ('RIGHTPADDING', (0, 0), (-1, -1), 6),
        ('TOPPADDING', (0, 0), (-1, -1), 7),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 7),
    ]))
    return table


def render(manuscript):
    register_fonts()
    styles = make_styles()
    figure_directory = HERE / 'figures'
    figure_directory.mkdir(parents=True, exist_ok=True)
    drawings = {'study_design': study_design(), 'tone_geometry': tone_geometry()}
    for name, drawing in drawings.items():
        renderPDF.drawToFile(drawing, str(figure_directory / f'{name}.pdf'))
        svg_path = figure_directory / f'{name}.svg'
        renderSVG.drawToFile(drawing, str(svg_path))
        svg = svg_path.read_text()
        svg = svg.replace('font-family: Sans-Bold;',
                          'font-family: Liberation Sans, Arial, sans-serif; font-weight: bold;')
        svg = svg.replace('font-family: Sans;',
                          'font-family: Liberation Sans, Arial, sans-serif;')
        description = {'study_design': 'Common inputs and five independent model revisions',
                       'tone_geometry': 'FSK spacing, cell duration and held-tone timing'}[name]
        svg = svg.replace('<title>...</title>', f'<title>{description}</title>')
        svg = svg.replace('<desc>...</desc>', f'<desc>{description}</desc>')
        svg_path.write_text(svg)

    document = SimpleDocTemplate(
        str(HERE / 'terminology-reconciliation-study.pdf'), pagesize=A4,
        leftMargin=MARGIN, rightMargin=MARGIN, topMargin=48, bottomMargin=48,
        title=manuscript.TITLE, author='pumpModem research manuscript',
        subject='Exploratory study of five language-model document revisions')
    story = [Paragraph(manuscript.TITLE, styles['title']),
             Paragraph(manuscript.SUBTITLE, styles['subtitle']),
             Paragraph(manuscript.DATE, styles['date'])]
    html_parts = [f'<h1 class="title">{html_inline(manuscript.TITLE)}</h1>',
                  f'<p class="subtitle">{html_inline(manuscript.SUBTITLE)}</p>',
                  f'<p class="date">{html_inline(manuscript.DATE)}</p>']
    for block in manuscript.BLOCKS:
        kind = block['kind']
        if kind in ('p', 'h1', 'h2', 'quote'):
            style = styles[kind]
            if kind == 'p' and (re.match(r'^\[\d+\]', block['text'])
                                or block['text'].startswith('<b>Source provenance.')):
                style = styles['left']
            story.append(Paragraph(block['text'], style))
            tag = {'h1': 'h2', 'h2': 'h3', 'quote': 'blockquote'}.get(kind, 'p')
            html_parts.append(f'<{tag}>{html_inline(block["text"])}</{tag}>')
        elif kind == 'pagebreak':
            story.append(PageBreak())
            html_parts.append('<hr class="pagebreak">')
        elif kind == 'table':
            caption = Paragraph(block['caption'], styles['caption'])
            caption.keepWithNext = True
            story.extend([caption, build_table(block, styles), Spacer(1, 10)])
            head = ''.join(f'<th>{html_inline(str(cell)).replace(chr(10), "<br/>")}</th>' for cell in block['headers'])
            body = ''.join('<tr>' + ''.join(f'<td>{html_inline(str(cell)).replace(chr(10), "<br/>")}</td>' for cell in row) + '</tr>'
                           for row in block['rows'])
            html_parts.append(f'<table><caption>{html_inline(block["caption"])}</caption>'
                              f'<thead><tr>{head}</tr></thead><tbody>{body}</tbody></table>')
        elif kind == 'figure':
            name = block['name']
            drawing = drawings[name]
            scale = CONTENT_WIDTH / drawing.width
            drawing.scale(scale, scale)
            drawing.width *= scale
            drawing.height *= scale
            story.append(KeepTogether([drawing, Spacer(1, 5),
                                       Paragraph(block['caption'], styles['caption'])]))
            html_parts.append(f'<figure><img src="figures/{name}.svg" alt="{html.escape(re.sub("<[^>]+>", "", block["caption"]))}">'
                              f'<figcaption>{html_inline(block["caption"])}</figcaption></figure>')
        else:
            raise ValueError(f'Unknown manuscript block kind: {kind}')
    document.build(story, onFirstPage=page_furniture, onLaterPages=page_furniture)
    style = '''
body {max-width: 850px; margin: 3rem auto; padding: 0 2rem; color: #202b33;
      font-family: Georgia, "Liberation Serif", serif; font-size: 17px; line-height: 1.55;}
h1.title {font-size: 2.3rem; line-height: 1.16; margin-bottom: 1rem;}
h2, h3, .subtitle, .date, caption, figcaption, table {font-family: Arial, "Liberation Sans", sans-serif;}
h2 {font-size: 1.4rem; color: #245d70; margin-top: 2rem;}
h3 {font-size: 1.05rem; margin-bottom: .5rem;}
.subtitle {color: #245d70;} .date {font-size: .86rem; color: #5c6970;}
p {margin: .7rem 0;} a {color: #245d70; overflow-wrap: anywhere;}
blockquote {margin: 1rem; padding: .5rem 1rem; border-left: 3px solid #e1e7eb; font-style: italic;}
table {width: 100%; border-collapse: collapse; margin: 1.2rem 0; font-size: .86rem;}
caption, figcaption {text-align: left; font-size: .86rem; line-height: 1.4; margin: .5rem 0;}
th, td {padding: .6rem; text-align: left; vertical-align: top; border-bottom: 1px solid #e1e7eb;}
th {background: #f2f6f7; color: #245d70; border-top: 1px solid #245d70; border-bottom: 1px solid #245d70;}
figure {margin: 1.5rem 0;} figure img {width: 100%; height: auto;}
.pagebreak {border: 0; border-top: 1px solid #e1e7eb; margin: 2rem 0;}
@media print {body {margin: 0; max-width: none; font-size: 11pt;} .pagebreak {break-after: page; border: 0; margin: 0;}
figure, tr {break-inside: avoid;} h2, h3 {break-after: avoid;}}
'''
    title = html.escape(re.sub('<[^>]+>', '', manuscript.TITLE))
    page = ('<!doctype html>\n<html lang="en"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1">'
            f'<title>{title}</title><style>{style}</style></head><body>\n'
            + '\n'.join(html_parts) + '\n</body></html>\n')
    (HERE / 'article.html').write_text(page, encoding='utf-8')


if __name__ == '__main__':
    import manuscript
    render(manuscript)
