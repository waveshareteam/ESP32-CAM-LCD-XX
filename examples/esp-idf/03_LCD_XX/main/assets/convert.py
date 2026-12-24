"""Build the two LVGL 8 RGB565 images from uncompressed 24-bit BMP files."""

from pathlib import Path
import struct
import sys


def samples(count, source, scale):
    # Align pixel centres and crop the excess equally on both sides.
    for i in range(count):
        pos = (i + 0.5 - count / 2) * scale + (source - 1) / 2
        pos = max(0, min(source - 1, pos))
        lo = int(pos)
        yield lo, min(lo + 1, source - 1), pos - lo


def render(path, width, height, swap):
    bmp = path.read_bytes()
    offset, dib, w, h, planes, bits, compression = struct.unpack_from('<IIiiHHI', bmp, 10)
    if (bmp[:2] != b'BM' or dib < 40 or w <= 0 or not h or planes != 1
            or bits != 24 or compression != 0):
        raise ValueError(f'{path}: expected an uncompressed 24-bit BMP')
    stride = (w * 3 + 3) & ~3
    if offset < 14 + dib or offset + stride * abs(h) > len(bmp):
        raise ValueError(f'{path}: invalid pixel data')
    rows = [memoryview(bmp)[i:i + w * 3] for i in range(offset, offset + stride * abs(h), stride)]
    if h > 0:
        rows.reverse()

    scale = min(w / width, abs(h) / height)
    columns = list(samples(width, w, scale))
    for y0, y1, fy in samples(height, abs(h), scale):
        top, bottom = rows[y0], rows[y1]
        for x0, x1, fx in columns:
            def channel(c):
                a, b = x0 * 3 + c, x1 * 3 + c
                upper = top[a] * (1 - fx) + top[b] * fx
                lower = bottom[a] * (1 - fx) + bottom[b] * fx
                return round(upper * (1 - fy) + lower * fy)

            pixel = (channel(2) >> 3) << 11 | (channel(1) >> 2) << 5 | (channel(0) >> 3)
            yield (pixel >> 8 | (pixel & 255) << 8) if swap else pixel


def generate(output, width, height, swap):
    with output.open('w', encoding='ascii') as out:
        out.write('#include "lvgl.h"\n')
        for name in ('img1', 'img2'):
            path = Path(__file__).with_name(name + '.bmp')
            out.write(f'static const uint16_t {name}_map[] = {{\n')
            for i, pixel in enumerate(render(path, width, height, swap), 1):
                out.write(f'0x{pixel:04x},')
                if i % 16 == 0:
                    out.write('\n')
            out.write(f'''}};
const lv_img_dsc_t {name} = {{
    .header = {{.cf = LV_IMG_CF_TRUE_COLOR, .w = {width}, .h = {height}}},
    .data_size = sizeof({name}_map), .data = (const uint8_t *){name}_map,
}};
''')


if __name__ == '__main__':
    generate(Path(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4] == 'qspi')
