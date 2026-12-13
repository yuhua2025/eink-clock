# 烘焙字库：小字（中文+ASCII，13px 墨高）+ 大字（Arial Black 40px 墨高）
# 输出项目格式头文件，供固件直接使用；预览脚本读同一份二进制，保证所见即所得
import re, glob
from PIL import Image, ImageDraw, ImageFont

ROOT = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/'

# ---------- 字符集 ----------
chars = set(chr(c) for c in range(0x20, 0x7f))
for f in glob.glob(ROOT + '**/*.c', recursive=True) + glob.glob(ROOT + '**/*.h', recursive=True):
    try: s = open(f, encoding='utf-8', errors='ignore').read()
    except: continue
    for m in re.findall(r'"([^"\\]*(?:\\.[^"\\]*)*)"', s):
        for ch in m:
            if ord(ch) > 0x2e00: chars.add(ch)
GAN = '甲乙丙丁戊己庚辛壬癸'
ZHI = '子丑寅卯辰巳午未申酉戌亥'
SHENG = '鼠牛虎兔龙蛇马羊猴鸡狗猪'
chars |= set(GAN + ZHI + SHENG + '卅后天年℃○°　')

def bake(fontpath, index, size, chs, adv_override=None, pad_tracking=0, cjk_extra=0):
    """返回 {ucs: blob}，blob = adv,bw,bh,bx,by + 位图"""
    f = ImageFont.truetype(fontpath, size, index=index)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in chs:
        u = ord(ch)
        adv = int(round(f.getlength(ch)))
        if adv_override and ch in adv_override: adv = adv_override[ch]
        if u > 0x2e00: adv += cjk_extra
        adv += pad_tracking
        try: bb = d.textbbox((0, 0), ch, font=f)
        except Exception: continue
        if bb[2] <= bb[0] or bb[3] <= bb[1]:
            # 空格等无墨迹字符：保留 advance，位图为空
            out[u] = bytes([adv & 0xff, 0, 0, 0, 0])
            continue
        bw, bh = bb[2]-bb[0], bb[3]-bb[1]
        bx, by = bb[0], bb[1]
        img = Image.new('L', (max(bw, 1), max(bh, 1)), 0)
        ImageDraw.Draw(img).text((-bx, -by), ch, font=f, fill=255)
        px = img.load()
        lsize = (bw+7)//8
        data = bytearray([adv & 0xff, bw & 0xff, bh & 0xff, bx & 0xff, by & 0xff])
        for r in range(bh):
            row = bytearray(lsize)
            for c in range(bw):
                if px[c, r] > 127: row[c >> 3] |= 0x80 >> (c % 8)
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
    lines = ['#ifndef __%s__' % name, '#define __%s__' % name, '',
             '#define %s_size  %d' % (name, len(out)),
             'static const unsigned char %s[] __attribute__((aligned(4))) = {' % name]
    for i in range(0, len(out), 16):
        lines.append('\t' + ', '.join('0x%02x' % b for b in out[i:i+16]) + ',')
    lines += ['};', '', '#endif']
    open(path, 'w').write('\n'.join(lines)+'\n')
    return len(out), len(items)

# ---------- 小字：13px 墨高 ----------
def small_narrow():
    g = bake('/System/Library/Fonts/Hiragino Sans GB.ttc', 0, 14, sorted(chars),
             cjk_extra=0, adv_override={' ': 6})
    n, c = write_header('/tmp/hema_review/v2/font_small_w3n.h', 'sfont_w3n', g)
    print('小字[w3n adv14] %d 字节 %d 字符' % (n, c))
    return g

def small(weight_index, tag, size):
    g = bake('/System/Library/Fonts/Hiragino Sans GB.ttc', weight_index, size,
             sorted(chars), cjk_extra=1, adv_override={' ': 6})
    n, c = write_header('/tmp/hema_review/v2/font_small_%s.h' % tag, 'sfont_%s' % tag, g)
    hs = [g[ord(ch)][2] for ch in '四国年一月' if ord(ch) in g]
    adv = [g[ord(ch)][0] for ch in '四国' if ord(ch) in g]
    print('小字[%s] %d 字节 %d 字符  中文墨高=%s  中文adv=%s  数字adv=%d'
          % (tag, n, c, hs, adv, g[ord('2')][0]))
    return g

g_w3 = small(0, 'w3', 14)
g_w3n = small_narrow()
g_w6 = small(2, 'w6', 14)

# ---------- 大字：Arial Black，墨高 40，加 3px 字距 ----------
BIGCH = '0123456789:'
g = bake('/System/Library/Fonts/Supplemental/Arial Black.ttf', 0, 53, BIGCH, pad_tracking=2)
n, c = write_header('/tmp/hema_review/v2/font_big.h', 'F_BIGTIME2', g)
w = sum(g[ord(ch)][0] for ch in '21:0') + g[ord('2')][1]
print('大字 %d 字节 %d 字符  "21:02" 墨宽=%d 墨高=%d  adv=%d'
      % (n, c, w, g[ord('0')][2], g[ord('0')][0]))
