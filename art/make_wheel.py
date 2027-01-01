"""Draws the menus wheel and packs it into the game's picture format.

    python art/make_wheel.py            draws everything and writes mod/override
    python art/make_wheel.py --preview  only draws, to look at it in build/art

Needs Microsoft Edge or Chrome for the drawing. Set BROWSER to use another
Chromium browser.
"""
import math
import os
import pathlib
import subprocess
import sys

import bam
from icons import ICONS

ROOT = pathlib.Path(__file__).resolve().parent.parent
WORK = ROOT / 'build' / 'art'
DETAIL = 2  # pixels in our pictures for each pixel of a 1080p screen

# Sizes in pixels on a 1080p screen.
WHEEL, SLICES, BUTTON = 640, 8, 220
RING_IN, RING_OUT = 130, 312.5
SLICE_IN, SLICE_OUT, GAP, CORNER = 152, 283, 12, 10

# Size and brightness of an icon that is normal, pressed, chosen or not available.
LOOKS = ((1, 1), (0.853, 0.69), (1.083, 1.5), (1, 0.42))

DEFS = (pathlib.Path(__file__).parent / 'filters.svg').read_text(encoding='utf-8')


def slice_outline(index):
    """The corners of a slice, counted with the clock from the right. Its sides run parallel to those of its neighbours."""
    middle, half = index * math.pi / 4, math.pi / 8
    room = GAP + CORNER
    shift = room / math.sin(half)
    centre = shift * math.cos(middle), shift * math.sin(middle)
    points = []

    def arc(radius, angles):
        points.extend((centre[0] + radius * math.cos(a), centre[1] + radius * math.sin(a)) for a in angles)

    def beside(radius, angle, side):
        points.append((radius * math.cos(angle) + side * GAP * math.sin(angle),
                       radius * math.sin(angle) - side * GAP * math.cos(angle)))

    first, last = middle - half, middle + half
    steps = [first + (last - first) * k / 10 for k in range(11)]
    arc(SLICE_OUT - room / math.tan(half), steps)
    beside(SLICE_OUT - CORNER, last, 1)
    beside(SLICE_IN + CORNER, last, 1)
    arc(SLICE_IN - shift, reversed(steps))
    beside(SLICE_IN + CORNER, first, -1)
    beside(SLICE_OUT - CORNER, first, -1)
    return points


def rim(points, start, end, color):
    """A band along the outline, between two distances from it (positive is outside)."""
    count, normals = len(points), []
    for i, here in enumerate(points):
        before, after = points[i - 1], points[(i + 1) % count]
        a, b = math.dist(before, here), math.dist(here, after)
        ux, uy = (here[0] - before[0]) / a, (here[1] - before[1]) / a
        vx, vy = (after[0] - here[0]) / b, (after[1] - here[1]) / b
        scale = ux * vx + uy * vy + 1
        normals.append(((uy + vy) / scale, -(ux + vx) / scale))
    out = []
    for i in range(count):
        j = (i + 1) % count
        corners = ((points[k][0] + normals[k][0] * d, points[k][1] + normals[k][1] * d)
                   for k, d in ((i, start), (i, end), (j, end), (j, start)))
        fill = color(points[i], points[j])
        shape = ' '.join(f'{x:.2f},{y:.2f}' for x, y in corners)
        out.append(f'<polygon points="{shape}" fill="{fill}" stroke="{fill}" stroke-width=".35"/>')
    return ''.join(out)


def plain(color):
    return lambda a, b: color


def lit(brightness, side):
    """Light falls in from the upper left. `side` -1 is the slope that looks the other way."""
    def color(a, b):
        length = math.dist(a, b)
        x, y = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        level = min(1, 0.3 + ((y - x) * math.sqrt(0.5) * side + 1) / 2 * 0.7) * brightness
        return f'rgb({level:.0f},{level * .985:.0f},{level * .985:.0f})'
    return color


def slice_body(index):
    points = ' '.join(f'{x:.2f},{y:.2f}' for x, y in slice_outline(index))
    return f'<polygon points="{points}" fill="#000" fill-opacity=".533"/>' + rim(slice_outline(index), -8, 8, plain('#000'))


def slice_frame(index, brightness):
    edge = slice_outline(index)
    return rim(edge, 0, -3.6, lit(brightness, 1)) + rim(edge, 0, 3.6, lit(brightness, -1))


def band(inner, outer):
    circle = lambda r: f'M{-r},0 a{r},{r} 0 1,0 {2 * r},0 a{r},{r} 0 1,0 {-2 * r},0Z '
    return f'd="{circle(outer)}{circle(inner)}"'


def ring():
    shape = band(RING_IN, RING_OUT)
    body = ''.join(f'<path fill-rule="evenodd" {shape} {look}/>'
                   for look in ('fill="#000"', 'fill="#fff" filter="url(#rock)"', 'fill="#fff" filter="url(#blot)"'))
    for color, width, depth in (('#0b0808', 2.6, 1.2), ('#453d3a', 3, 4), ('#120d0d', 2.4, 6.6)):
        for radius in (RING_OUT - depth, RING_IN + depth):
            body += f'<circle r="{radius}" fill="none" stroke="{color}" stroke-width="{width}"/>'
    return body + ''.join(slice_body(i) + slice_frame(i, 158) for i in range(SLICES))


def chosen(index):
    """The glow at the rim, the green line and the bright frame of the chosen slice."""
    return (f'<clipPath id="ring{index}"><path clip-rule="evenodd" {band(RING_IN, 312)}/></clipPath>'
            f'<g clip-path="url(#ring{index})"><g transform="rotate({index * 45}) translate(312 0) scale(1 1.75)">'
            '<circle r="62" fill="url(#glow)"/></g></g>'
            + slice_body(index) + rim(slice_outline(index), -3, -6.6, plain('#0f0')) + slice_frame(index, 205))


def svg(x, y, width, height, view, body, style=''):
    return (f'<svg style="position:absolute;left:{x}px;top:{y}px;{style}" width="{width}" height="{height}" '
            f'viewBox="{view}">{body}</svg>')


def icon(number, x, y, look):
    drawing, size, (cx, cy), units = ICONS[number]
    ux, uy = units if isinstance(units, tuple) else (units, units)
    scale, bright = look
    body = (f'<g transform="translate({cx} {cy}) scale({scale / ux} {scale / uy}) translate(-160 -160)">'
            f'<g filter="url(#stone)">{drawing}</g></g>')
    return svg(x, y, size * DETAIL, size * DETAIL, f'0 0 {size} {size}', body, f'filter:brightness({bright})')


def browser():
    places = [os.environ.get('BROWSER', '')]
    for base in ('ProgramFiles(x86)', 'ProgramFiles', 'LOCALAPPDATA'):
        for name in (r'Microsoft\Edge\Application\msedge.exe', r'Google\Chrome\Application\chrome.exe'):
            places.append(os.path.join(os.environ.get(base, ''), name))
    for place in places:
        if os.path.isfile(place):
            return place
    sys.exit('No Chromium browser found, set BROWSER')


def draw(name, width, height, body):
    """Starts the browser on a page with our drawing. It leaves a picture behind and stops."""
    page, picture = WORK / f'{name}.html', WORK / f'{name}.png'
    page.write_text(f'<!doctype html><meta charset="utf-8"><body style="margin:0">{DEFS}{body}', encoding='utf-8')
    picture.unlink(missing_ok=True)
    return picture, subprocess.Popen(
        [browser(), '--headless=new', '--disable-gpu', '--no-first-run', '--hide-scrollbars',
         '--force-device-scale-factor=1', '--default-background-color=00000000',
         f'--user-data-dir={WORK / ("profile-" + name)}', f'--window-size={width},{height}',
         f'--screenshot={picture}', page.as_uri()], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    side, half, cell = WHEEL * DETAIL, WHEEL // 2, BUTTON * DETAIL
    icons = ''.join(icon(n, k * cell, n * cell, look) for n in range(len(ICONS)) for k, look in enumerate(LOOKS))
    # For a chosen slice, the part of the wheel around it is enough.
    part, parts, places = 300, '', []
    for i in range(SLICES):
        place = (1 - i) % SLICES  # in the order of the wheel, like the icons
        x, y = (max(-half, min(half - part, round(222 * f(place * math.pi / 4)) - part // 2)) for f in (math.cos, math.sin))
        places.append(((x + half) * DETAIL, (y + half) * DETAIL))
        parts += svg(i % 4 * part * DETAIL, i // 4 * part * DETAIL, part * DETAIL, part * DETAIL, f'{x} {y} {part} {part}', chosen(place))
    jobs = [draw('ring', side, side, svg(0, 0, side, side, f'{-half} {-half} {WHEEL} {WHEEL}', ring())),
            draw('icons', cell * len(LOOKS), cell * len(ICONS), icons),
            draw('chosen', part * DETAIL * 4, part * DETAIL * 2, parts)]
    for picture, job in jobs:
        job.wait(90)
        if not picture.is_file():
            sys.exit(f'The browser did not draw {picture.name}')
    if '--preview' in sys.argv:
        return

    ring_picture, icon_picture, chosen_picture = (bam.read_png(picture) for picture, _ in jobs)
    frames = [bam.Frame(side, side, [(ring_picture, 0, 0)])]
    for i, place in enumerate(places):
        cut = chosen_picture.crop(i % 4 * part * DETAIL, i // 4 * part * DETAIL, part * DETAIL, part * DETAIL)
        frames.append(bam.Frame(side, side, [(cut, *place)]))
    for n, (_, size, _, _) in enumerate(ICONS):
        size *= DETAIL
        frames += [bam.Frame(size, size, [(icon_picture.crop(k * cell, n * cell, size, size), 0, 0)]) for k in range(len(LOOKS))]
    cycles = [(0, 1), (1, SLICES)] + [(1 + SLICES + len(LOOKS) * n, len(LOOKS)) for n in range(len(ICONS))]
    pages = bam.write(ROOT / 'mod' / 'override', 'BGCWHEEL', 71300, frames, cycles)
    print(f'{len(frames)} frames on {pages} pages')


if __name__ == '__main__':
    main()
