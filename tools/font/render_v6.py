# v6 渲染：读工程真实字库 font_bigtime.h(71px/-1/冒号居中) + sfont.h，按固件坐标绘制
import re
from PIL import Image, ImageDraw

ROOT = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/epd/'
W, H = 212, 104
Y_TOP, Y_BIG, Y_BOT = 1, -2, 87        # layouts[0].y[] 实际值
XBIG = 0                               # 大时间水平微调（advance 居中：全部 1440 个时间最小留白 4/3px）
TOP = '2026-12-13 星期日 14℃'
BOT = '丙午马年冬月初五  9天后冬至'

def load(fn, name):
    s = open(ROOT + fn).read()
    m = re.search(r'\b' + name + r'\s*\[\s*\][^{=]*=\s*\{', s)
    st = m.end() - 1; d = 0; i = st
    while i < len(s):
        if s[i] == '{': d += 1
        elif s[i] == '}':
            d -= 1
            if d == 0: break
        i += 1
    b = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', s[st:i]))
    n = int.from_bytes(b[0:2], 'little'); r = {}
    for k in range(n):
        u = int.from_bytes(b[2+k*4:4+k*4], 'little')
        o = int.from_bytes(b[4+k*4:6+k*4], 'little')
        r[u] = (b[o], b[o+1], b[o+2],
                b[o+3]-256 if b[o+3] > 127 else b[o+3],
                b[o+4]-256 if b[o+4] > 127 else b[o+4], o)
    return r, b

SF, SFB = load('sfont.h', 'sfont')
BG, BGB = load('font_bigtime.h', 'F_BIGTIME')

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
                if fb[p+(c >> 3)] & (0x80 >> (c % 8)):
                    self.px(x+bx+c, y+by+r)
            p += ls
        return adv
    def text(self, info, fb, s, x, y):
        for ch in s: x += self.blit(info, fb, ch, x, y)
        return x
    def tw(self, info, s):
        return sum(info[ord(c)][0] for c in s if ord(c) in info)
    def rect(self, x1, y1, x2, y2):
        for x in range(x1, x2+1): self.px(x, y1); self.px(x, y2)
        for y in range(y1, y2+1): self.px(x1, y); self.px(x2, y)
    def box(self, x1, y1, x2, y2):
        for y in range(y1, y2+1):
            for x in range(x1, x2+1): self.px(x, y)
    def batt(self, x, y, p=100):
        self.rect(x, y, x+11, y+7)
        self.box(x+12, y+2, x+13, y+5)
        w = (10*p+99)//100
        if w > 0: self.box(x+11-w, y+1, x+10, y+6)
    def bbox(self, ylo=0, yhi=H):
        xs = [x for y in range(ylo, yhi) for x in range(W) if self.a[y][x]]
        ys = [y for y in range(ylo, yhi) if any(self.a[y])]
        return (min(xs), max(xs), min(ys), max(ys)) if xs else None
    def bands(self):
        rows = [y for y in range(H) if any(self.a[y])]
        out = []
        for y in rows:
            if out and y == out[-1][1]+1: out[-1][1] = y
            else: out.append([y, y])
        return ['%d..%d' % (a, b) for a, b in out]
    def img(self):
        im = Image.new('L', (W, H), 255)
        for y in range(H):
            for x in range(W):
                if self.a[y][x]: im.putpixel((x, y), 0)
        return im
    def save(self, path, k=4):
        self.img().resize((W*k, H*k), Image.NEAREST).convert('RGB').save(path)

def clock(tm, path, k=4, ytop=Y_TOP, ybig=Y_BIG, ybot=Y_BOT, xbig=XBIG):
    s = Scr()
    tw = s.tw(SF, TOP); total = tw+6+14; x0 = max(0, (W-total)//2)
    s.text(SF, SFB, TOP, x0, ytop); s.batt(x0+tw+6, ytop+3, 100)
    ttw = s.tw(BG, tm)
    s.text(BG, BGB, tm, (W-ttw)//2 + xbig, ybig)
    s.text(SF, SFB, BOT, (W-s.tw(SF, BOT))//2, ybot)
    print('  行带 %s' % s.bands())
    bb = s.bbox(18, 86)
    print('  大时间墨迹 x %d..%d (%d宽, L%d R%d)  y %d..%d (高%d)'
          % (bb[0], bb[1], bb[1]-bb[0]+1, bb[0], W-1-bb[1], bb[2], bb[3], bb[3]-bb[2]+1))
    s.save(path, k)
    return s

print('=== v6 (71px, 冒号居中) 满电 ===')
a = clock('14:35', '/tmp/hema_review/v2/v6_clock.png')
print('=== v6 其他时间（检查左右留白稳定）===')
for t in ['11:11', '00:00', '20:48', '08:08']:
    s = Scr(); ttw = s.tw(BG, t)
    s.text(BG, BGB, t, (W-ttw)//2 + XBIG, Y_BIG)
    bb = s.bbox()
    print('  %s  ink x %d..%d  L%d R%d' % (t, bb[0], bb[1], bb[0], W-1-bb[1]))

a.save('/Volumes/macmini/DIY/墨水屏/hema/界面效果图_v6_71px_冒号居中.png')

# 冒号居中前后对比（8x 放大裁中间区域）
def crop_colon(path, dy):
    s = Scr()
    bgs = dict(BG)
    ttw = s.tw(BG, '14:35')
    x = (W-ttw)//2 + XBIG
    for ch in '14:35':
        if ch == ':' and dy:
            adv, bw, bh, bx, by, o = bgs[ord(ch)]
            # 造一个平移后的临时字形
            fb2 = bytearray(BGB[o:o+5+(bw+7)//8*bh])
            fb2[4] = (fb2[4] + dy) & 0xff
            s.blit({ord(ch): (adv, bw, bh, bx, (by+dy) & 0xff, 0)}, bytes(fb2), ch, x, Y_BIG)
            x += adv
        else:
            x += s.blit(BG, BGB, ch, x, Y_BIG)
    img = s.img().crop((60, 20, 150, 84)).resize((90*6, 64*6), Image.NEAREST).convert('RGB')
    img.save(path)
    return s

c0 = crop_colon('/tmp/hema_review/v2/colon_before.png', 0)
c1 = crop_colon('/tmp/hema_review/v2/colon_after.png', -7)
for tag, c in (('基线下沉(原)', c0), ('光学居中(新)', c1)):
    bb = c.bbox()
    print('%s 冒号所在整串墨迹 x %d..%d y %d..%d' % (tag, bb[0], bb[1], bb[2], bb[3]))

im0 = Image.open('/tmp/hema_review/v2/colon_before.png')
im1 = Image.open('/tmp/hema_review/v2/colon_after.png')
cv = Image.new('RGB', (im0.size[0], im0.size[1]*2+40), (255, 255, 255))
d = ImageDraw.Draw(cv)
cv.paste(im0, (0, 18)); cv.paste(im1, (0, 18+im0.size[1]+22))
d.text((6, 4), 'colon as-is (baseline)', fill=(0, 0, 0))
d.text((6, 18+im0.size[1]+8), 'colon optically centered (shift up 7px)', fill=(0, 0, 0))
cv.save('/Volumes/macmini/DIY/墨水屏/hema/界面效果图_v6_冒号对齐对比.png')
print('对比图已存')
