"""Render the terminology study and its figures from the editable manuscript."""

from pathlib import Path
from difflib import SequenceMatcher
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
REMOVED_COLOR = '#8f3f29'
INSERTED_COLOR = '#00695d'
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


def edit_decision():
    drawing = Drawing(504, 186)
    label(drawing, 0, 173, "Evaluate the proposed change against the customer's request",
          size=9.3, font='Sans-Bold')
    label(drawing, 76, 153, 'PROPOSED CHANGE', size=7.5, color=GRAY, anchor='middle')
    label(drawing, 260, 153, 'REFERENCE SUPPORT AND TASK NEED',
          size=7.5, color=GRAY, anchor='middle')
    label(drawing, 440, 153, 'MINIMUM ADEQUATE ACTION',
          size=7.5, color=GRAY, anchor='middle')
    box(drawing, 0, 91, 152, 51, ['"Tone bandwidth"', 'to "FSK spacing"'])
    box(drawing, 177, 91, 166, 51,
        ['Names the configured quantity', 'Resolves an actual ambiguity'])
    box(drawing, 368, 91, 136, 51, ['Apply the', 'label correction'])
    arrow(drawing, 152, 116, 177, 116)
    arrow(drawing, 343, 116, 368, 116)
    box(drawing, 0, 27, 152, 51, ['"Shift"', 'to "Nominal shift"'])
    box(drawing, 177, 27, 166, 51,
        ['Reference supports the detail', 'Original control label is adequate'])
    box(drawing, 368, 27, 136, 51, ['Preserve', '"Shift"'],
        accent=GOLD, fill=colors.HexColor('#faf6ef'))
    arrow(drawing, 152, 52, 177, 52)
    arrow(drawing, 343, 52, 368, 52, color=GOLD)
    label(drawing, 0, 7,
          'Reference support establishes accuracy. The editing request establishes whether a change is needed.',
          size=8.1, color=GRAY)
    return drawing


def customer_fit():
    drawing = Drawing(504, 186)
    box(drawing, 114, 144, 276, 36,
        ['Same candidate additions', 'Definitions, examples and extra specification detail'])
    arrow(drawing, 183, 144, 122, 123)
    arrow(drawing, 321, 144, 382, 123)
    box(drawing, 0, 69, 244, 54,
        ['Narrow correction request', "Preserve the customer's adequate wording",
         'Unnecessary changes carry a high cost'])
    box(drawing, 260, 69, 244, 54,
        ['Broad redesign request', 'Develop and explain the design',
         'Useful enrichment carries more benefit'])
    arrow(drawing, 122, 69, 122, 53)
    arrow(drawing, 382, 69, 382, 53)
    box(drawing, 0, 22, 244, 31,
        ['Correct the specific mismatch'], accent=GOLD,
        fill=colors.HexColor('#faf6ef'))
    box(drawing, 260, 22, 244, 31,
        ['Consider broader supported additions'], accent=GOLD,
        fill=colors.HexColor('#faf6ef'))
    label(drawing, 0, 6, 'Conceptual prediction for different task contracts; no measured benefit or cost scale.',
          size=8.1, color=GRAY)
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
                                borderPadding=8, spaceBefore=14, spaceAfter=12,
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
    canvas.drawString(MARGIN, PAGE_HEIGHT - 26, 'Prompt alignment in minimal technical editing')
    canvas.drawString(MARGIN, 28, f'Exploratory case study | {document.study_date}')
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


def marked_excerpts(original, revised):
    """Return exact excerpt text with only changed word/punctuation spans marked."""
    token_pattern = r"\s+|\w+(?:[-'’]\w+)*|[^\w\s]"
    original_tokens = re.findall(token_pattern, original)
    revised_tokens = re.findall(token_pattern, revised)
    outputs = {'pdf_original': [], 'pdf_revised': [],
               'html_original': [], 'html_revised': []}
    matcher = SequenceMatcher(None, original_tokens, revised_tokens, autojunk=False)
    for operation, original_start, original_end, revised_start, revised_end in matcher.get_opcodes():
        left = html.escape(''.join(original_tokens[original_start:original_end]))
        right = html.escape(''.join(revised_tokens[revised_start:revised_end]))
        if operation in ('delete', 'replace'):
            outputs['pdf_original'].append(
                f'<font color="{REMOVED_COLOR}"><strike>{left}</strike></font>')
            outputs['html_original'].append(f'<del>{left}</del>')
        else:
            outputs['pdf_original'].append(left)
            outputs['html_original'].append(left)
        if operation in ('insert', 'replace'):
            outputs['pdf_revised'].append(
                f'<font color="{INSERTED_COLOR}"><u>{right}</u></font>')
            outputs['html_revised'].append(f'<ins>{right}</ins>')
        else:
            outputs['pdf_revised'].append(right)
            outputs['html_revised'].append(right)
    result = {key: ''.join(parts) for key, parts in outputs.items()}
    for key, marked in result.items():
        recovered = html.unescape(re.sub(r'<[^>]+>', '', marked))
        expected = original if key.endswith('original') else revised
        if recovered != expected:
            raise ValueError(f'Highlighting changed the source excerpt in {key}')
    return result


def comparison_block(block, styles):
    font_size = block.get('font_size', 9.3)
    excerpt_style = ParagraphStyle(
        'comparison_excerpt', parent=styles['cell'], fontName='Serif',
        fontSize=font_size, leading=font_size + 3, spaceAfter=0)
    label_style = ParagraphStyle(
        'comparison_label', parent=styles['header'], fontSize=8.5, leading=11)
    note_style = ParagraphStyle(
        'comparison_note', parent=styles['cell'], fontSize=7.8, leading=10,
        textColor=GRAY, spaceBefore=5)
    headers = ['Model', 'Original excerpt', 'Model revision']
    rows = [[Paragraph(text, styles['header']) for text in headers]]
    html_rows = []
    has_omission = False
    for row in block['rows']:
        marked = marked_excerpts(row['original'], row['revised'])
        for side in ('original', 'revised'):
            prefix_omitted = row.get(f'{side}_prefix_omitted', row.get('prefix_omitted', False))
            suffix_omitted = row.get(f'{side}_suffix_omitted', row.get('suffix_omitted', False))
            prefix = '… ' if prefix_omitted else ''
            suffix = ' …' if suffix_omitted else ''
            has_omission = has_omission or bool(prefix or suffix)
            marked[f'pdf_{side}'] = (
                f'<font color="#5c6970">{prefix}</font>'
                + marked[f'pdf_{side}'].replace('\n', '<br/>')
                + f'<font color="#5c6970">{suffix}</font>')
            marked[f'html_{side}'] = (
                f'<span class="omitted">{prefix}</span>'
                + marked[f'html_{side}']
                + f'<span class="omitted">{suffix}</span>')
        label_content = [Paragraph(html.escape(row['label']), label_style)]
        note = row.get('note', '')
        if note:
            label_content.append(Paragraph(html.escape(note), note_style))
        rows.append([
            label_content,
            Paragraph(marked['pdf_original'], excerpt_style),
            Paragraph(marked['pdf_revised'], excerpt_style),
        ])
        html_note = f'<span class="comparison-note">{html.escape(note)}</span>' if note else ''
        html_rows.append(
            f'<tr><th scope="row">{html.escape(row["label"])}{html_note}</th>'
            f'<td class="comparison-text">{marked["html_original"]}</td>'
            f'<td class="comparison-text">{marked["html_revised"]}</td></tr>')
    legend_pdf = (f'<font color="{REMOVED_COLOR}"><strike>Removed from original</strike></font>'
                  f' &nbsp;&nbsp; <font color="{INSERTED_COLOR}"><u>Added in revision</u></font>'
                  ' &nbsp;&nbsp; Unchanged wording stays plain.')
    legend_html = ('<del>Removed from original</del> &nbsp; <ins>Added in revision</ins>'
                   ' &nbsp; Unchanged wording stays plain.')
    if has_omission:
        legend_pdf += ' … marks omitted context.'
        legend_html += ' … marks omitted context.'
    table = Table(rows, colWidths=[CONTENT_WIDTH * fraction for fraction in (0.16, 0.42, 0.42)],
                  repeatRows=1, hAlign='LEFT')
    table.setStyle(TableStyle([
        ('BACKGROUND', (0, 0), (-1, 0), PALE),
        ('LINEABOVE', (0, 0), (-1, 0), 0.9, BLUE),
        ('LINEBELOW', (0, 0), (-1, 0), 0.7, BLUE),
        ('LINEBELOW', (0, -1), (-1, -1), 0.7, BLUE),
        ('LINEBELOW', (0, 1), (-1, -2), 0.4, LIGHT),
        ('LINEBEFORE', (2, 0), (2, -1), 0.4, LIGHT),
        ('VALIGN', (0, 0), (-1, -1), 'TOP'),
        ('LEFTPADDING', (0, 0), (-1, -1), 7),
        ('RIGHTPADDING', (0, 0), (-1, -1), 7),
        ('TOPPADDING', (0, 0), (-1, -1), 6),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 6),
    ]))
    caption = Paragraph(block['caption'], styles['caption'])
    caption.keepWithNext = True
    legend = Paragraph(legend_pdf, styles['caption'])
    legend.keepWithNext = True
    headings = ''.join(f'<th scope="col">{heading}</th>' for heading in headers)
    html_table = (
        f'<div class="comparison"><p class="comparison-caption">{html_inline(block["caption"])}</p>'
        f'<p class="comparison-legend">{legend_html}</p><table>'
        '<colgroup><col style="width:16%"><col style="width:42%"><col style="width:42%"></colgroup>'
        f'<thead><tr>{headings}</tr></thead><tbody>{"".join(html_rows)}</tbody></table></div>')
    # Paired tables share a key on paper. Keep it beside each scrolling HTML table.
    heading = [caption, legend] if block.get('legend', True) else [caption]
    return [*heading, table, Spacer(1, 10)], html_table


def render(manuscript):
    register_fonts()
    styles = make_styles()
    figure_directory = HERE / 'figures'
    figure_directory.mkdir(parents=True, exist_ok=True)
    figure_builders = {'edit_decision': edit_decision, 'customer_fit': customer_fit}
    referenced = {block['name'] for block in manuscript.BLOCKS if block['kind'] == 'figure'}
    drawings = {name: figure_builders[name]() for name in sorted(referenced)}
    for name, drawing in drawings.items():
        renderPDF.drawToFile(drawing, str(figure_directory / f'{name}.pdf'))
        svg_path = figure_directory / f'{name}.svg'
        renderSVG.drawToFile(drawing, str(svg_path))
        svg = svg_path.read_text()
        svg = svg.replace('font-family: Sans-Bold;',
                          'font-family: Liberation Sans, Arial, sans-serif; font-weight: bold;')
        svg = svg.replace('font-family: Sans;',
                          'font-family: Liberation Sans, Arial, sans-serif;')
        description = {'edit_decision': 'Reference support and necessity under a minimal editing request',
                       'customer_fit': 'Different task contracts change the value of the same additions'}[name]
        svg = svg.replace('<title>...</title>', f'<title>{description}</title>')
        svg = svg.replace('<desc>...</desc>', f'<desc>{description}</desc>')
        svg_path.write_text(svg)

    document = SimpleDocTemplate(
        str(HERE / 'terminology-reconciliation-study.pdf'), pagesize=A4,
        leftMargin=MARGIN, rightMargin=MARGIN, topMargin=48, bottomMargin=48,
        title=manuscript.TITLE, author='pumpModem research manuscript',
        subject=manuscript.SUBTITLE)
    document.study_date = manuscript.STUDY_DATE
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
        elif kind == 'comparison':
            comparison_flowables, comparison_html = comparison_block(block, styles)
            story.extend(comparison_flowables)
            html_parts.append(comparison_html)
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
.comparison table {table-layout: fixed; margin-top: .6rem;}
.comparison tbody th {background: none; border-top: 0; border-bottom: 1px solid #e1e7eb;}
.comparison td {font-family: Georgia, "Liberation Serif", serif; font-size: .98rem; line-height: 1.45;}
.comparison td:last-child {border-left: 1px solid #e1e7eb;}
.comparison-text {white-space: pre-wrap; overflow-wrap: anywhere;}
.comparison-caption, .comparison-legend {font-family: Arial, "Liberation Sans", sans-serif; font-size: .86rem; line-height: 1.4;}
.comparison-note {display: block; margin-top: .5rem; color: #5c6970; font-size: .78rem; font-weight: normal;}
.comparison del {color: #8f3f29; background: #fdf2ed; text-decoration: line-through;}
.comparison ins {color: #00695d; background: #edf8f5; text-decoration: underline; text-underline-offset: .14em;}
.comparison .omitted {color: #5c6970;}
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
