# v3 字库：中文用 冬青黑体 W6（14px，阈值 110，笔画不掉），西文用 W3（14px，阈值 127，较窄）
# 原因：W3 在 1 位阈值下中文横/点是 1px 抗锯齿，被 >127 判定丢弃 → 实机出现断笔
import re, glob
from PIL import Image, ImageDraw, ImageFont

ROOT = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/'
CN = '/System/Library/Fonts/Hiragino Sans GB.ttc'

chars = set(chr(c) for c in range(0x20, 0x7f))
for f in glob.glob(ROOT + '**/*.c', recursive=True) + glob.glob(ROOT + '**/*.h', recursive=True):
    try: s = open(f, encoding='utf-8', errors='ignore').read()
    except: continue
    for m in re.findall(r'"([^"\\]*(?:\\.[^"\\]*)*)"', s):
        for ch in m:
            if ord(ch) > 0x7e: chars.add(ch)
chars |= set('甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥')
chars |= set('鼠牛虎兔龙蛇马羊猴鸡狗猪')
chars |= set('卅后天年℃○　')

def bake(fontpath, index, size, threshold, chs, adv_override=None, cjk_extra=0):
    f = ImageFont.truetype(fontpath, size, index=index)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in chs:
        u = ord(ch)
        adv = int(round(f.getlength(ch)))
        if adv_override and ch in adv_override: adv = adv_override[ch]
        if u > 0x2e00: adv += cjk_extra
        bb = d.textbbox((0, 0), ch, font=f)
        if bb[2] <= bb[0] or bb[3] <= bb[1]:
            out[u] = bytes([adv & 0xff, 0, 0, 0, 0])
            continue
        bw, bh = bb[2]-bb[0], bb[3]-bb[1]
        bx, by = bb[0], bb[1]
        img = Image.new('L', (bw, bh), 0)
        ImageDraw.Draw(img).text((-bx, -by), ch, font=f, fill=255)
        px = img.load()
        lsize = (bw+7)//8
        data = bytearray([adv & 0xff, bw & 0xff, bh & 0xff, bx & 0xff, by & 0xff])
        for r in range(bh):
            row = bytearray(lsize)
            for c in range(bw):
                if px[c, r] >= threshold: row[c >> 3] |= 0x80 >> (c % 8)
            data += row
        out[u] = bytes(data)
    return out

def write_header(path, name, glyphs):
    items = sorted(glyphs.items(), key=lambda kv: kv[0])
    hdr = 2 + len(items)*4
    body = bytearray(); offs = []; cur = hdr
    for u, blob in items:
        offs.append(cur); body += blob; cur += len(blob)
    out = bytearray(len(items).to_bytes(2, 'little'))
    for (u, _), o in zip(items, offs):
        out += u.to_bytes(2, 'little'); out += o.to_bytes(2, 'little')
    out += body
    lines = ['#ifndef %s' % name, '#define %s' % name, '',
             '#define %s_size  %d' % (name, len(out)),
             'static const unsigned char %s[] __attribute__((aligned(4))) = {' % name]
    for i in range(0, len(out), 16):
        lines.append('\t' + ', '.join('0x%02x' % b for b in out[i:i+16]) + ',')
    lines += ['};', '', '#endif']
    open(path, 'w').write('\n'.join(lines)+'\n')
    return len(out), len(items)

ascii_chs = [c for c in chars if ord(c) < 0x80]
cjk_chs   = [c for c in chars if ord(c) >= 0x80]

g = {}
g.update(bake(CN, 2, 13, 110, ascii_chs, adv_override={' ': 6}))   # 西文 W6@13px，字重与中文一致
g.update(bake(CN, 2, 14, 110, cjk_chs))                            # 中文 W6
n, c = write_header('/tmp/hema_review/v2/font_small_v3.h', 'sfont', g)
print('小字 v3: %d 字节 %d 字符 (西文%d + 中文%d)' % (n, c, len(ascii_chs), len(cjk_chs)))

