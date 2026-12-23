"""Draw the three measured local environments using Pycairo, no engine required."""
from itertools import combinations
import argparse
import math
from pathlib import Path
import statistics

from shells import load, centroids, shell, analyze, verify, rows


def rotate(p, az, el):
    x, y, z = p
    a = math.cos(az)*x - math.sin(az)*z
    b = math.sin(az)*x + math.cos(az)*z
    return (a, math.cos(el)*y-math.sin(el)*b, math.sin(el)*y+math.cos(el)*b)


def camera(scenes):
    # Identical orthographic view and scale for the three neighbourhoods.
    # Maximise minimum projected separation. This does not change the analysis.
    def score(angles):
        xy = [[rotate(x, *angles)[:2] for x in xyz] for xyz in scenes]
        return min(math.dist(a, b) for pts in xy for a, b in combinations(pts, 2))
    return max(((i*.04, j*.04) for i in range(79) for j in range(-38, 39)), key=score)


def render(root, table, filename):
    import cairo
    base = root/'connected'/'material'
    box, _, cold = load(base/'expanded.axq')
    box2, _, hot = load(base/'heated.axq')
    panels = [(centroids(cold), box), ([p[0] for p in cold], box), (centroids(hot), box2)]
    near = [shell(coords, 0, L) for coords, L in panels]
    scenes = [[(0., 0., 0.)] + [v for _, v in r[:12]] for r in near]
    az, el = camera(scenes)
    width, height = 1260, 900
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, width*2, height*2)
    c = cairo.Context(surface)
    c.scale(2, 2)
    ink, gray, line = 'eff8ff', 'a4bbd3', '29425a'
    teal, gold, blue = '60e8d0', 'ffc474', '8cb6ff'
    dark = '091421'

    def rgb(h):
        return tuple(int(h[i:i+2],16)/255 for i in (0, 2, 4))

    def color(h, alpha=1.):
        c.set_source_rgba(*rgb(h), alpha)

    def text(x, y, s, px=16, h=ink, bold=0, align=0):
        c.select_font_face('Noto Sans', 0, bold)
        c.set_font_size(px)
        a = c.text_extents(s).x_advance
        if x-align*a < 14 or x+(1-align)*a > width-14:
            raise ValueError(f'Text outside plot: {s}')
        color(h)
        c.move_to(x-align*a, y)
        c.show_text(s)

    def rule(x, y, u, v, h=line, w=1, alpha=1.):
        color(h, alpha)
        c.set_line_width(w)
        c.move_to(x,y)
        c.line_to(u,v)
        c.stroke()

    def dot(x, y, r, h):
        color(h)
        c.arc(x, y, r, 0, math.tau)
        c.fill()

    def sphere(x, y, r, h, opacity):
        x1, y1 = x-.35*r, y-.45*r
        g = cairo.RadialGradient(x1, y1, 0., x1, y1, 1.65*r)
        for t, f in [(0., .9), (.18, .35), (.39, 0.), (.72, -.46), (.95, -.78), (1., -.26)]:
            parts = [(p+(1-p)*f if f>=0 else p*(1+f)) for p in rgb(h)]
            g.add_color_stop_rgba(t, *parts, opacity)
        c.set_source(g)
        c.arc(x, y, r, 0, math.tau)
        c.fill_preserve()
        color(h,.56)
        c.set_line_width(.9)
        c.stroke()

    def fmt(x, digits=2):
        return f'{x:.{digits}f}'.replace('.', ',')

    color(dark)
    c.paint()
    text(42, 40, 'AXIOM    /    СТРУКТУРА', 15, teal, 1)
    text(1218, 40, 'Параводород     ·     32 молекулы     ·     опыт 65623408', 15, gray, 0, 1)
    text(40, 88, 'Где виден кристаллический порядок', 34, ink, 1)
    text(42, 124, 'В центре молекула № 1. Линии соединяют её близких соседей. Пустое кольцо отмечает соседа за пределом отсечки.', 17, gray)
    rule(42, 150, 1218, 150)
    for x in (429, 831):
        rule(x, 174, x, 639)
    titles = [('Усреднение по пути', '4,2 K    ·    256 срезов', teal),
              ('Первый срез того же пути', '4,2 K    ·    без усреднения', blue),
              ('Нагретая копия', '60 K    ·    центроиды 16 срезов', gold)]
    for i, (points, L) in enumerate(panels):
        tx, detail, h = titles[i]
        mid = 228+402*i
        text(mid, 198, tx, 20, ink, 1, .5)
        text(mid, 229, detail, 16, h, 0, .5)
        cutoff = (1 + math.sqrt(2))/2 * statistics.fmean(d for d,_ in near[i][:12])
        coords = scenes[i]
        projected = [rotate(v, az, el) for v in coords]
        screen = [(mid+x*30, 385-y*30, z) for x, y, z in projected]
        for j,k in combinations(range(1,13),2):
            valid = max(math.dist(coords[j], coords[k]), math.hypot(*coords[j]),
                        math.hypot(*coords[k])) < cutoff
            if valid:
                x,y,z = screen[j]
                u,v,w = screen[k]
                rule(x,y,u,v,h,1.8,.46+.044*(z+w))
        for j in sorted(range(13), key=lambda j: screen[j][2]):
            x,y,z = screen[j]
            if j and math.hypot(*coords[j]) >= cutoff:
                dot(x,y,10,'8197ac')
                dot(x,y,7.7,dark)
            else:
                sphere(x, y, 11.6+.44*z if j else 14.5, h if j else 'ffe9bc', .99 if not j else .88+.025*z)
        counts, _, gap, labels = analyze(points, L)
        text(mid, 554, str(counts[0])+' из 32', 26, h, 1, .5)
        text(mid, 582, 'с локальным порядком ГЦК', 15, gray, 0, .5)
        for j, kind in enumerate(labels):
            dot(mid-135+18*(j%16), 609+18*(j//16), 5.5, h if kind=='fcc' else '314861')
    rule(42, 661, 1218, 661)
    text(42, 702, 'Две серии по 12 опытов', 21, ink, 1)
    text(1218, 702, 'Число центров с гранецентрированным кубическим окружением', 15, gray, 0, 1)
    records = [r for r in table if r['group'] in ('paired', 'batch')]
    for j, (what, key, label, tint) in enumerate([
            ('input', 'fcc', 'До охлаждения', gray),
            ('crystal', 'fcc', 'Центроиды при 21 K', ink),
            ('expanded', 'fcc', 'Центроиды при 4,2 K', teal),
            ('heated', 'fcc', 'Центроиды при 60 K', gold)]):
        values = [int(r[key]) for r in records if r['state']==what]
        x = 42 + j*301
        text(x, 743, label, 16, gray)
        text(x, 776, str(sum(values))+' / '+str(len(values)*32), 23, tint, 1)
    rule(42, 800, 1218, 800)
    n = statistics.fmean(float(r['slice_fcc']) for r in records if r['state']=='expanded')
    text(42, 837, 'На отдельных срезах при 4,2 K строгий критерий проходит в среднем '+fmt(n)+' центра из 32. Усреднение сглаживает разброс.', 16, ink)
    text(42, 869, 'Две ветки от 21 K. Нагревали копию при прежнем объёме. Холодную ветку расширяли при одной атмосфере.', 16, gray)
    surface.write_to_png(str(filename))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('samples', type=Path)
    parser.add_argument('csv', type=Path)
    parser.add_argument('png', type=Path)
    args = parser.parse_args()
    if args.png.exists():
        parser.error('Choose an unused image name')
    data = list(rows(args.samples, True))
    verify(data, args.csv)
    render(args.samples, data, args.png)
