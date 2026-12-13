#!/usr/bin/env python3
# 250x122 高分屏（122x250 物理）版式候选效果图
#   A: 沿用现字号 14px/71px，只按 250 宽重排（立刻消除位移，但整体偏小）
#   B: 16px 行高 + 84px 大字（按 1.14 放）
#   C: 17px 行高 + 84px 大字（按 1.21 放，最接近第一块板的视觉密度）
import re, os
from PIL import Image, ImageDraw, ImageFont

ROOT = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/epd/'
CN   = '/System/Library/Fonts/Hiragino Sans GB.ttc'
BIG  = '/System/Library/Fonts/Supplemental/Arial Black.ttf'
OUT  = '/Volumes/macmini/DIY/墨水屏/hema/250x122_版式候选.png'
W, H = 250, 122
SCALE = 3


def load(fn, name):
    s = open(ROOT + fn).read()
    m = re.search(r'\b' + name + r'\s*\[\s*\][^{=]*=\s*\{', s)
    st = m.end() - 1; dd = 0; i = st
    while i < len(s):
        if s[i] == '{': dd += 1
        elif s[i] == '}':
            dd -= 1
            if dd == 0: break
        i += 1
    b = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', s[st:i]))
    n = int.from_bytes(b[0:2], 'little'); r = {}
    for k in range(n):
        u = int.from_bytes(b[2+k*4:4+k*4], 'little'); o = int.from_bytes(b[4+k*4:6+k*4], 'little')
        r[u] = (b[o], b[o+1], b[o+2], b[o+3]-256 if b[o+3] > 127 else b[o+3],
                b[o+4]-256 if b[o+4] > 127 else b[o+4], o)
    return r, b


def bake_cn(size, chs, thr=70):
    f = ImageFont.truetype(CN, size, index=0)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in chs:
        u = ord(ch)
        adv = int(round(f.getlength(ch)))
        if ch == ' ':
            adv = int(round(6 * size / 14.0))
        bb = d.textbbox((0, 0), ch, font=f)
        if bb[2] <= bb[0] or bb[3] <= bb[1]:
            out[u] = bytes([adv & 0xff, 0, 0, 0, 0]); continue
        bw, bh, bx, by = bb[2]-bb[0], bb[3]-bb[1], bb[0], bb[1]
        img = Image.new('L', (bw, bh), 0)
        ImageDraw.Draw(img).text((-bx, -by), ch, font=f, fill=255)
        px = img.load(); ls = (bw+7)//8
        data = bytearray([adv & 0xff, bw & 0xff, bh & 0xff, bx & 0xff, by & 0xff])
        for r in range(bh):
            row = bytearray(ls)
            for c in range(bw):
                if px[c, r] >= thr: row[c >> 3] |= 0x80 >> (c % 8)
            data += row
        out[u] = bytes(data)
    return out, out


def bake_big(size, trk, colon_dy):
    f = ImageFont.truetype(BIG, size)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in '0123456789:':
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
        out[ord(ch)] = bytes(data)
    return out, out


def pack(glyphs):
    items = sorted(glyphs.items(), key=lambda kv: kv[0])
    hdr = 2 + len(items)*4
    buf = bytearray(hdr); cur = hdr; idx = {}
    for u, blob in items:
        idx[u] = cur; buf += blob; cur += len(blob)
    d = {}
    for u, o in idx.items():
        d[u] = (buf[o], buf[o+1], buf[o+2],
                buf[o+3]-256 if buf[o+3] > 127 else buf[o+3],
                buf[o+4]-256 if buf[o+4] > 127 else buf[o+4], o)
    return d, bytes(buf)


SF14, SF14B = load('sfont.h', 'sfont')
BG71, BG71B = load('font_bigtime.h', 'F_BIGTIME')
SF16, SF16B = pack(bake_cn(16, [chr(u) for u in SF14])[0])
SF17, SF17B = pack(bake_cn(17, [chr(u) for u in SF14])[0])
BG84, BG84B = pack(bake_big(84, -1, -7)[0])


class Scr:
    def __init__(self): self.a = [[0]*W for _ in range(H)]

    def px(self, x, y):
        if 0 <= x < W and 0 <= y < H: self.a[y][x] = 1

    def blit(self, info, fb, ch, x, y):
        u = ord(ch)
        if u not in info: return 0
        adv, bw, bh, bx, by, o = info[u]
        ls = (bw+7)//8; p = o+5
        for r in range(bh):
            for c in range(bw):
                if fb[p + (c >> 3)] & (0x80 >> (c % 8)):
                    self.px(x+bx+c, y+by+r)
            p += ls
        return adv

    def text(self, info, fb, s, x, y):
        for ch in s: x += self.blit(info, fb, ch, x, y)
        return x

    def rect(self, x1, y1, x2, y2):
        for x in range(x1, x2+1): self.px(x, y1); self.px(x, y2)
        for y in range(y1, y2+1): self.px(x1, y); self.px(x2, y)

    def box(self, x1, y1, x2, y2):
        for y in range(y1, y2+1):
            for x in range(x1, x2+1): self.px(x, y)

    def batt(self, x, y):
        self.rect(x, y, x+11, y+7); self.box(x+12, y+2, x+13, y+5)
        self.box(x+2, y+1, x+10, y+6)

    def band(self):
        ys = [y for y in range(H) if any(self.a[y])]
        return (min(ys), max(ys)) if ys else None

    def ink_x(self):
        xs = [x for y in range(H) for x in range(W) if self.a[y][x]]
        return (min(xs), max(xs)) if xs else None

    def img(self):
        im = Image.new('L', (W, H), 255)
        for y in range(H):
            for x in range(W):
                if self.a[y][x]: im.putpixel((x, y), 0)
        return im


def tw(info, s): return sum(info[ord(c)][0] for c in s if ord(c) in info)
def minby(info, s):
    v = [info[ord(c)][4] for c in s if ord(c) in info and info[ord(c)][1] > 0]
    return min(v) if v else 0


TOP = '2026-12-13 星期日 17℃'
BOT = '丙午马年冬月初五  9天后冬至'


def frame(finfo, ffb, big, bigB, top_ink, tink, bot_ink, bigstr='18:19', fname=''):
    s = Scr()
    t = tw(finfo, TOP)
    x0 = max(0, (W - (t + 6 + 14)) // 2)
    s.text(finfo, ffb, TOP, x0, top_ink - minby(finfo, TOP))
    s.batt(x0 + t + 6, top_ink + 3)
    bw = tw(big, bigstr)
    s.text(big, bigB, bigstr, (W - bw) // 2, tink - minby(big, bigstr))
    bl = tw(finfo, BOT)
    s.text(finfo, ffb, BOT, (W - bl) // 2, bot_ink - minby(finfo, BOT))
    return s


cases = [
    ('A  现字号 14px / 71px，只按 250 宽重排', SF14, SF14B, BG71, BG71B, 6, 32, 97),
    ('B  16px 行高 / 84px 大字',              SF16, SF16B, BG84, BG84B, 5, 28, 99),
    ('C  17px 行高 / 84px 大字',              SF17, SF17B, BG84, BG84B, 4, 27, 100),
]

pad = 16
rowh = H * SCALE + 34
canvas = Image.new('L', (W * SCALE + pad * 2, rowh * len(cases) + pad), 245)
dr = ImageDraw.Draw(canvas)
try:
    lab = ImageFont.truetype(CN, 15, index=0)
except Exception:
    lab = ImageFont.load_default()

for i, (name, fi, fb, bi, bb, ti, tm, tb) in enumerate(cases):
    s = frame(fi, fb, bi, bb, ti, tm, tb)
    y0 = pad + i * rowh
    dr.text((pad, y0), name, font=lab, fill=0)
    im = s.img().resize((W * SCALE, H * SCALE), Image.NEAREST)
    canvas.paste(im, (pad, y0 + 22))
    bx = s.band(); ix = s.ink_x()
    print('%-46s 墨迹 y %d..%d (屏高 %d, 上%d 下%d)  x %d..%d (左右 %d/%d)'
          % (name, bx[0], bx[1], H, bx[0], H - 1 - bx[1], ix[0], ix[1], ix[0], W - 1 - ix[1]))

canvas.save(OUT)
print('saved:', OUT)
