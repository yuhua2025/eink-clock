# 烘焙 v6 大字库：Arial Black 71px、字距 -1、冒号光学居中（上移 7px）
# 输出 build_hmcclock/src/epd/font_bigtime.h，并打印量测
from PIL import Image, ImageDraw, ImageFont

FP = '/System/Library/Fonts/Supplemental/Arial Black.ttf'
SIZE, TRK, COLON_DY = 71, -1, -7
BIGCH = '0123456789:'
OUT = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/epd/font_bigtime.h'

def bake(size, trk, colon_dy):
    f = ImageFont.truetype(FP, size)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in BIGCH:
        adv = int(round(f.getlength(ch))) + trk
        bb = d.textbbox((0, 0), ch, font=f)
        bw, bh = bb[2]-bb[0], bb[3]-bb[1]
        by = bb[1] + (colon_dy if ch == ':' else 0)
        img = Image.new('L', (max(bw, 1), max(bh, 1)), 0)
        ImageDraw.Draw(img).text((-bb[0], -bb[1]), ch, font=f, fill=255)
        px = img.load(); ls = (bw+7)//8
        data = bytearray([adv & 0xff, bw & 0xff, bh & 0xff, bb[0] & 0xff, by & 0xff])
        for r in range(bh):
            row = bytearray(ls)
            for c in range(bw):
                if px[c, r] > 127: row[c >> 3] |= 0x80 >> (c % 8)
            data += row
        out[ch] = bytes(data)
    return out

glyphs = bake(SIZE, TRK, COLON_DY)
items = sorted(glyphs.items(), key=lambda kv: ord(kv[0]))
hdr = 2 + len(items)*4
body = bytearray(); offs = []; cur = hdr
for _, b in items:
    offs.append(cur); body += b; cur += len(b)
blob = bytearray(len(items).to_bytes(2, 'little'))
for (ch, _), o in zip(items, offs):
    blob += ord(ch).to_bytes(2, 'little'); blob += o.to_bytes(2, 'little')
blob += body

lines = ['#ifndef __F_BIGTIME__', '#define __F_BIGTIME__', '',
         '#define F_BIGTIME_size  %d' % len(blob),
         'static const unsigned char F_BIGTIME[] __attribute__((aligned(4))) = {']
for i in range(0, len(blob), 16):
    lines.append('\t' + ', '.join('0x%02x' % b for b in blob[i:i+16]) + ',')
lines += ['};', '', '#endif']
open(OUT, 'w').write('\n'.join(lines) + '\n')

print('写入 %s  %d 字节  %d 字符' % (OUT, len(blob), len(items)))
for ch, b in items:
    print('  %s adv %2d  bw %2d  bh %2d  bx %+d  by %+d'
          % (ch, b[0], b[1], b[2], b[3]-256 if b[3] > 127 else b[3], b[4]-256 if b[4] > 127 else b[4]))
