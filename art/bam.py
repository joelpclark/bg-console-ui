"""Reads PNG files and writes the game's picture files: BAM V2 with its PVRZ pages."""
import struct
import zlib

PAGE = 1024


class Picture:
    def __init__(self, width, height, data=None):
        self.width, self.height = width, height
        self.data = data if data is not None else bytearray(width * height * 4)

    def crop(self, x, y, width, height):
        out = Picture(width, height)
        for row in range(height):
            start = ((y + row) * self.width + x) * 4
            out.data[row * width * 4:(row + 1) * width * 4] = self.data[start:start + width * 4]
        return out

    def paste(self, other, x, y):
        for row in range(other.height):
            start = ((y + row) * self.width + x) * 4
            self.data[start:start + other.width * 4] = other.data[row * other.width * 4:(row + 1) * other.width * 4]

    def used(self):
        """The part that is not fully transparent: x, y, width, height."""
        alpha = [self.data[y * self.width * 4 + 3:(y + 1) * self.width * 4:4] for y in range(self.height)]
        rows = [y for y, line in enumerate(alpha) if any(line)]
        if not rows:
            return 0, 0, 4, 4
        left = min(next(x for x, a in enumerate(alpha[y]) if a) for y in rows)
        right = max(self.width - next(x for x, a in enumerate(reversed(alpha[y])) if a) for y in rows)
        return left, rows[0], right - left, rows[-1] + 1 - rows[0]


def read_png(file):
    data = open(file, 'rb').read()
    at, packed, width, height, kind = 8, b'', 0, 0, 0
    while at < len(data):
        size, name = struct.unpack_from('>I4s', data, at)
        if name == b'IHDR':
            width, height, depth, kind = struct.unpack_from('>IIBB', data, at + 8)
            assert depth == 8 and kind in (2, 6), 'only 8-bit RGB or RGBA'
        elif name == b'IDAT':
            packed += data[at + 8:at + 8 + size]
        at += 12 + size
    raw, step = zlib.decompress(packed), 4 if kind == 6 else 3
    stride, before, rows = width * step, bytes(width * step), []
    for y in range(height):
        method, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if method == 1:
            for i in range(step, stride):
                line[i] = (line[i] + line[i - step]) & 255
        elif method == 2:
            line = bytearray((a + b) & 255 for a, b in zip(line, before))
        elif method == 3:
            for i in range(stride):
                line[i] = (line[i] + ((line[i - step] if i >= step else 0) + before[i]) // 2) & 255
        elif method == 4:
            for i in range(stride):
                a, b = (line[i - step], before[i]) if i >= step else (0, before[i])
                c = before[i - step] if i >= step else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        before = bytes(line)
        rows.append(before)
    if step == 4:
        return Picture(width, height, bytearray(b''.join(rows)))
    out = bytearray(b'\xff' * (width * height * 4))
    flat = b''.join(rows)
    for channel in range(3):
        out[channel::4] = flat[channel::3]
    return Picture(width, height, out)


def _alpha(values):
    high, low = max(values), min(values)
    if high == low:
        return bytes((high, low)) + bytes(6)
    table = [high, low] + [((7 - i) * high + i * low) // 7 for i in range(1, 7)]
    nearest, bits = {}, 0
    for i, value in enumerate(values):
        if value not in nearest:
            nearest[value] = min(range(8), key=lambda k: abs(table[k] - value))
        bits |= nearest[value] << (3 * i)
    return bytes((high, low)) + bits.to_bytes(6, 'little')


def _color(pixels, alpha):
    """Two colours and the steps between them, along the line the visible pixels lie on."""
    seen = [p for p, a in zip(pixels, alpha) if a] or pixels
    low, high = [min(p[c] for p in seen) for c in range(3)], [max(p[c] for p in seen) for c in range(3)]
    middle = [(a + b) / 2 for a, b in zip(low, high)]
    main = max(range(3), key=lambda c: high[c] - low[c])
    for c in range(3):  # colours that fall while the main one rises
        if c != main and sum((p[c] - middle[c]) * (p[main] - middle[main]) for p in seen) < 0:
            low[c], high[c] = high[c], low[c]
    pack = lambda p: (round(p[0] * 31 / 255) << 11) | (round(p[1] * 63 / 255) << 5) | round(p[2] * 31 / 255)
    first, second = pack(high), pack(low)
    if first == second:
        return struct.pack('<HHI', first, second, 0)
    swap = first < second
    if swap:
        first, second = second, first
        high, low = low, high
    span = [a - b for a, b in zip(high, low)]
    length = sum(s * s for s in span) or 1
    order, bits = (1, 3, 2, 0), 0  # from the second colour to the first
    for i, p in enumerate(pixels):
        at = sum((p[c] - low[c]) * span[c] for c in range(3)) / length
        bits |= order[min(3, max(0, int(at * 3 + 0.5)))] << (2 * i)
    return struct.pack('<HHI', first, second, bits)


def _dxt5(picture):
    out, data, stride, empty = [], bytes(picture.data), picture.width * 4, bytes(16)
    clear = bytes(64)
    for y in range(0, picture.height, 4):
        rows = [data[(y + k) * stride:(y + k + 1) * stride] for k in range(4)]
        for x in range(0, stride, 16):
            block = b''.join(r[x:x + 16] for r in rows)
            if block == clear:
                out.append(empty)
                continue
            alpha = block[3::4]
            out.append(_alpha(alpha) + _color(list(zip(block[0::4], block[1::4], block[2::4])), alpha))
    return b''.join(out)


def page_bytes(picture):
    header = struct.pack('<4sIIIIIIIIIIII', b'PVR\x03', 0, 11, 0, 0, 0, picture.height, picture.width, 1, 1, 1, 1, 0)
    body = header + _dxt5(picture)
    return struct.pack('<I', len(body)) + zlib.compress(body, 9)


class Frame:
    """A picture of `width` x `height`, made of parts at a position in it."""

    def __init__(self, width, height, parts):
        self.width, self.height, self.parts = width, height, parts


def write(folder, name, first_page, frames, cycles):
    """`cycles` are pairs of first frame and number of frames."""
    jobs = []
    for number, frame in enumerate(frames):
        for picture, x, y in frame.parts:
            left, top, width, height = picture.used()
            limit = PAGE - 8
            for dy in range(0, height, limit):
                for dx in range(0, width, limit):
                    piece = picture.crop(left + dx, top + dy, min(limit, width - dx), min(limit, height - dy))
                    jobs.append((number, piece, x + left + dx, y + top + dy))
    # Fill the pages in rows, the tallest pieces first.
    pages, blocks, x, y, row = [], [], PAGE, PAGE, 0
    for job in sorted(range(len(jobs)), key=lambda j: -jobs[j][1].height):
        number, piece, px, py = jobs[job]
        width, height = (piece.width + 7) // 4 * 4, (piece.height + 7) // 4 * 4
        if x + width > PAGE:
            x, y, row = 0, y + row, 0
        if y + height > PAGE:
            pages.append(Picture(PAGE, PAGE))
            x, y, row = 0, 0, 0
        pages[-1].paste(piece, x, y)
        blocks.append((number, (first_page + len(pages) - 1, x, y, piece.width, piece.height, px, py)))
        x, row = x + width, max(row, height)
    blocks.sort()
    frame_table, block_table = b'', b''
    for number, frame in enumerate(frames):
        mine = [b for n, b in blocks if n == number]
        frame_table += struct.pack('<4h2H', frame.width, frame.height, 0, 0, len(block_table) // 28, len(mine))
        block_table += b''.join(struct.pack('<7I', *b) for b in mine)
    cycle_table = b''.join(struct.pack('<2H', count, start) for start, count in cycles)
    at = 32
    header = struct.pack('<8s6I', b'BAM V2  ', len(frames), len(cycles), len(blocks), at, at + len(frame_table),
                         at + len(frame_table) + len(cycle_table))
    folder.mkdir(parents=True, exist_ok=True)
    (folder / f'{name}.BAM').write_bytes(header + frame_table + cycle_table + block_table)
    for i, page in enumerate(pages):
        (folder / f'MOS{first_page + i:04d}.PVRZ').write_bytes(page_bytes(page))
    return len(pages)
