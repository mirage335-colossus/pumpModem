"""Render the native analyzer's intensity rasters and tables using Pycairo."""
import csv
import math
import sys
from pathlib import Path

import cairo

folder = Path(sys.argv[1])
W = 1640
bg, fg, muted, grid = '081323', 'f2f6ff', 'b2c5dc', '466078'
aqua, gold, pink = '66e5d7', 'ffcf77', 'ffa894'
ramp = [(0, '09132b'), (3, '102143'), (6, '173e71'), (9, '137b9b'),
        (12, '33c5bd'), (15, 'b1e893'), (18, 'ffce5b'), (21, 'ffefb1'), (24, 'ffffff')]


def paint(color, alpha=1):
    c.set_source_rgba(*(v / 255 for v in bytes.fromhex(color)), alpha)


def box(x, y, w, h, color, alpha=1):
    paint(color, alpha)
    c.rectangle(x, y, w, h)
    c.fill()


def line(x, y, x2, y2, color, width=1, alpha=1, dash=()):
    paint(color, alpha)
    c.set_line_width(width)
    c.set_dash(dash)
    c.move_to(x, y)
    c.line_to(x2, y2)
    c.stroke()
    c.set_dash([])


def dot(x, y, r, color):
    paint(color)
    c.arc(x, y, r, 0, 2 * math.pi)
    c.fill()


def label(x, y, text, size=21, color=muted, align=0, bold=False):
    c.select_font_face('Noto Sans', cairo.FONT_SLANT_NORMAL,
                       cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
    c.set_font_size(size)
    paint(color)
    t = str(text)
    e = c.text_extents(t)
    c.move_to(x - align * e.x_advance, y)
    c.show_text(t)


def color(v):
    index = min(7, int(v / 3))
    lo, hi = ramp[index], ramp[index + 1]
    r = (v - lo[0]) / 3
    return bytes([round((1 - r) * a + r * b) for a, b in
                  zip(bytes.fromhex(lo[1])[::-1], bytes.fromhex(hi[1])[::-1])] + [255])


palette = [color(i * 24 / 255) for i in range(256)]


def canvas(height, title, sub):
    global surface, c
    surface = cairo.ImageSurface(cairo.FORMAT_RGB24, W, height)
    c = cairo.Context(surface)
    box(0, 0, W, height, bg)
    label(66, 53, 'SO-131    /    NG5P  ·  ARKANSAS    /    29 DEC 2026', 21, aqua, bold=True)
    label(64, 113, title, 46, fg, bold=True)
    label(66, 158, sub, 23)
    x = 1180
    label(x, 53, 'Power above frame median  (dB)', 21, fg)
    for i in range(396):
        box(x+i, 77, 1, 18, color(i * 24 / 396)[:3][::-1].hex())
    for v in (0, 6, 12, 18, 24):
        label(x + v * 16.5, 126, v, 19, muted, .5)


def raster(name, x, y, w, h):
    pixels = (folder / (name + '.u8')).read_bytes()
    assert len(pixels) == w * h
    data = bytearray(b''.join(palette[v] for v in pixels))
    tile = cairo.ImageSurface.create_for_data(data, cairo.FORMAT_RGB24, w, h, w*4)
    c.set_source_surface(tile, x, y)
    c.paint()
    paint(grid)
    c.set_line_width(1.5)
    c.rectangle(x, y, w, h)
    c.stroke()


def yaxis(x, y, h, lo, hi, ticks, suffix=''):
    for tick in ticks:
        yi = y + h * (hi - tick) / (hi - lo)
        line(x-8, yi, x, yi, muted)
        label(x-16, yi+7, f'{tick:g}{suffix}', 20, muted, 1)


def xtick(x, y, text, accent=muted):
    line(x, y, x, y+8, accent)
    label(x, y+33, text, 20, accent, .5)


def overview():
    canvas(1870, 'The recorded FSK downlink',
           '436.888 MHz  ·  Time runs left to right from each aligned DATA opening.')
    x, w = 132, 1440
    y, h = 260, 290
    label(66, 218, 'C   /   Complete recording', 28, fg, bold=True)
    label(x+w, 218, 'USB audio  ·  kHz       /       64 ms Hann', 21, muted, 1)
    raster('raw', x, y, w, h)
    yaxis(x, y, h, 0, 4.8, [0, 1, 2, 3, 4, 4.8])

    def at(t):
        return x+w*(t+1)/26
    for t in range(0, 25, 2):
        xtick(at(t), y+h, str(t))
    for t in (7.452, 19.711):
        line(at(t), y, at(t), y+h, pink, 2, .9, (6, 6))
    for start, end, name, col in [(0, 20.48, 'DATA  ·  20.48 s', aqua),
                                   (20.68, 24.463, 'CW  ·  planned', gold)]:
        line(at(start), y-4, at(end), y-4, col, 5)
        label(at((start+end)/2), y-15, name, 19, col, .5, True)
    paint(aqua)
    c.set_line_width(2.5)
    c.rectangle(at(12.48), y+h*(1-1550/4800), at(16.64)-at(12.48), h*1500/4800)
    c.stroke()
    label(x, 617, 'Time (s)', 20, fg)
    line(x+200, 610, x+246, 610, pink, 2, 1, (6, 6))
    label(x+258, 617, 'Modeled SDR retune', 20, muted)
    label(x+w, 617, 'The outlined region is enlarged below.', 21, aqua, 1)
    y, h = 713, 380
    label(66, 678, 'C   /   Strongest FSK section', 28, fg, bold=True)
    label(x+w, 678, 'Frequency relative to corrected center  ·  Hz       /       48 ms Hann', 21, muted, 1)
    raster('late', x, y, w, h)
    yaxis(x, y, h, -625, 625, [-500, -250, 0, 250, 500])
    for j in range(78, 105):
        xi = x + w*(j-78)/26
        line(xi, y, xi, y+h, muted, 1, .22)
        if j % 2 == 0:
            xtick(xi, y+h, f'{j*.16:.2f}')
    for j in (81, 87, 100):
        xi = x + w*(j-78+.5)/26
        col = gold if j == 87 else aqua
        label(xi, y-9, f'#{j}', 19, col, .5, True)
        line(xi-w/52+2, y, xi+w/52-2, y, col, 5)
    y, h = 1205, 255
    label(66, 1179, 'C   /   Final 2.24 seconds of DATA', 27, fg, bold=True)
    label(x+w, 1179, 'USB audio  ·  kHz       /       40 ms Hann', 21, muted, 1)
    raster('ending', x, y, w, h)
    yaxis(x, y, h, 0, 3, [0, 1, 2, 3])
    for j in range(15):
        xi = x + w*j/14
        line(xi, y, xi, y+h, muted, 1, .22)
        if j % 2 == 0:
            xtick(xi, y+h, f'{18.24+j*.16:.2f}')
    with (folder / 'trace.tsv').open() as f:
        for row in csv.DictReader(f, delimiter='\t'):
            if row['trial'] != 'C' or int(row['hold']) < 114:
                continue
            xi = x + w*(float(row['time_s'])-18.24)/2.24
            yi = y + h*(1-float(row['expected_USB_Hz'])/3000)
            dot(xi, yi, 2.5, gold)
    retune = x+w*(19.711-18.24)/2.24
    line(retune, y, retune, y+h, pink, 2, 1, (6, 6))
    label(x, 1530, 'Gold dots show the expected FSK frequencies. The descending trace crosses several tone boundaries.', 21, gold)
    y, h = 1610, 208
    label(66, 1588, 'A   /   Earlier, interrupted attempt', 27, fg, bold=True)
    label(x+w, 1588, 'Separate opening  ·  corrected Hz       /       48 ms Hann', 21, muted, 1)
    c.save()
    c.translate(0, y)
    c.scale(1, h/248)
    raster('prefix', x, 0, w, 248)
    c.restore()
    yaxis(x, y, h, -625, 625, [-500, -250, 0, 250, 500])
    for j in range(17):
        xi = x + w*j/16
        line(xi, y, xi, y+h, muted, 1, .22)
        if j % 2 == 0:
            xtick(xi, y+h, f'{j*.16:.2f}')
    line(x+w*2.151/2.56, y, x+w*2.151/2.56, y+h, pink, 2, 1, (6, 6))
    surface.write_to_png(str(folder / 'waterfall.png'))


def detail():
    with (folder / 'fits.tsv').open() as f:
        data = {int(r['hold']): r for r in csv.DictReader(f, delimiter='\t')
                if r['trial'] == 'C' and r['selected'] == '1'}
    canvas(1052, 'Frequency motion inside a tone',
           'Trial C  ·  160 ms per tone  ·  Frequency relative to the expected tone (Hz)')
    for i, j in enumerate((81, 87, 100)):
        x, y, w, h = 116+514*i, 265, 424, 312
        row = data[j]
        gain = float(row['gain_dB'])
        sweep = float(row['sweep_Hz'])
        center = float(row['center_error_Hz'])
        accent = gold if j == 87 else aqua
        label(x, y-53, f'#{j}', 29, fg, bold=True)
        label(x+w, y-53, f'{sweep:+.0f} Hz', 29, accent, 1, True)
        label(x, y-18, f'{j*.16:.2f}–{(j+1)*.16:.2f} s', 20)
        label(x+w, y-18, f'Fit gain   {gain:.2f} dB', 20, muted, 1)
        raster('tone'+str(j), x, y, w, h)
        yaxis(x, y, h, -100, 100, [-100, -50, 0, 50, 100])
        for t in (0, 32, 80, 128, 160):
            xi = x+w*t/160
            xtick(xi, y+h, t)
            if t in (32, 128):
                line(xi, y, xi, y+h, fg, 1.5, .68, (4, 5))
        line(x, y+h/2, x+w, y+h/2, fg, 1, .4, (3, 6))
        x1, x2 = x+w*.2, x+w*.8
        y1, y2 = (y+h*(.5-v/200) for v in (center-sweep/2, center+sweep/2))
        line(x1, y1, x2, y2, bg, 5, .83)
        line(x1, y1, x2, y2, fg, 2.5)
        for xp, yp in ((x1, y1), (x2, y2)):
            dot(xp, yp, 6, bg)
            dot(xp, yp, 3.5, fg)
    label(116, 651, 'Time within tone (ms)', 21, fg)
    label(1568, 651, 'White line shows the fitted sweep from 32 to 128 ms. Color shows the recorded spectrum.', 21, muted, 1)
    line(66, 679, 1574, 679, grid, 1.5)
    label(66, 727, 'Measured sweep over 96 ms', 28, fg, bold=True)
    label(1572, 727, '16 tones met the exploratory 15 dB fit threshold', 22, muted, 1)
    x, y, w, h = 116, 754, 1452, 172
    for v in (62.5, 0, -62.5):
        yi = y + h*(.5-v/140)
        line(x, yi, x+w, yi, grid, 1.7, 1, (6, 5) if v else ())
        label(x-15, yi+7, f'{v:g}', 19, muted, 1)
    for j, row in data.items():
        xi = x + w*(j-67)/37
        yi = y + h*(.5-float(row['sweep_Hz'])/140)
        accent = gold if j == 87 else aqua
        line(xi, y+h/2, xi, yi, accent, 3)
        dot(xi, yi, 7, accent)
        label(xi, y+h+22, j, 19, accent, .5, True)
    label(x, 987, 'Tone number  ·  Only the selected tones are shown.', 20)
    label(x+w, 987, 'Dashed lines mark one tone spacing (±62.5 Hz).', 20, muted, 1)
    label(x, 1026, 'Among these 16 tones the median absolute sweep was 8 Hz. The largest was about half a tone spacing.', 22, fg)
    surface.write_to_png(str(folder / 'tones.png'))


overview()
detail()
