#!/usr/bin/env python3
# 122x250 高分屏（逻辑 250x122）专用字库
#   font_small16.h : 冬青黑体 W3 16px 阈值 70（与 sfont 同口径，等比放大 1.14）
#   font_bigtime84.h: Arial Black 84px，字距 -1，冒号 dy -7（24 制）
#   font_bigtime72.h: Arial Black 72px，字距 -1，冒号 dy -6（12 制，右侧留角标位）
#   font_label16.h  : 上午/下午/晚上，W3 16px 阈值 70
import re
from PIL import Image, ImageDraw, ImageFont

SRC = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock/src/epd/'
CN  = '/System/Library/Fonts/Hiragino Sans GB.ttc'
BIG = '/System/Library/Fonts/Supplemental/Arial Black.ttf'


def read_keys(fn, name):
    s = open(SRC + fn).read()
    m = re.search(r'\b' + name + r'\s*\[\s*\][^{=]*=\s*\{', s)
    st = m.end() - 1; dd = 0; i = st
    while i < len(s):
        if s[i] == '{': dd += 1
        elif s[i] == '}':
            dd -= 1
            if dd == 0: break
        i += 1
    b = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', s[st:i]))
    n = int.from_bytes(b[0:2], 'little')
    return [int.from_bytes(b[2+k*4:4+k*4], 'little') for k in range(n)]


def pack_write(path, name, glyphs, comment):
    items = sorted(glyphs.items(), key=lambda kv: kv[0])
    hdr = 2 + len(items) * 4
    body = bytearray(); offs = []; cur = hdr
    for _, blob in items:
        offs.append(cur); body += blob; cur += len(blob)
    out = bytearray(len(items).to_bytes(2, 'little'))
    for (u, _), o in zip(items, offs):
        out += u.to_bytes(2, 'little'); out += o.to_bytes(2, 'little')
    out += body
    lines = ['#ifndef __%s__' % name, '#define __%s__' % name, '',
             '/* %s */' % comment,
             '#define %s_size  %d' % (name, len(out)),
             'static const unsigned char %s[] __attribute__((aligned(4))) = {' % name]
    for i in range(0, len(out), 16):
        lines.append('\t' + ', '.join('0x%02x' % b for b in out[i:i+16]) + ',')
    lines += ['};', '', '#endif']
    open(path, 'w').write('\n'.join(lines) + '\n')
    return len(out), len(items)


def bake_cn(size, chs, thr=70, space_adv=None):
    f = ImageFont.truetype(CN, size, index=0)
    d = ImageDraw.Draw(Image.new('L', (8, 8)))
    out = {}
    for ch in chs:
        u = ord(ch)
        adv = int(round(f.getlength(ch)))
        if space_adv and ch == ' ':
            adv = space_adv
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
    return out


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
    return out


chars16 = [chr(u) for u in read_keys('sfont.h', 'sfont')]
print('sfont16 字符数', len(chars16))
n, c = pack_write(SRC + 'font_small16.h', 'F_SMALL16',
                  bake_cn(16, chars16, 70, space_adv=7),
                  '小字 16px：冬青黑体 W3 16px 阈值 70（122x250 高分屏，与 sfont 同口径）')
print('font_small16.h  %d 字节 %d 字符' % (n, c))

n, c = pack_write(SRC + 'font_bigtime84.h', 'F_BIGTIME84', bake_big(84, -1, -7),
                  'Arial Black 84px 字距-1 冒号上移7（24 制，250 宽）')
print('font_bigtime84.h %d 字节 %d 字符' % (n, c))

n, c = pack_write(SRC + 'font_bigtime72.h', 'F_BIGTIME72', bake_big(72, -1, -6),
                  'Arial Black 72px 字距-1 冒号上移6（12 制，右侧留角标）')
print('font_bigtime72.h %d 字节 %d 字符' % (n, c))

n, c = pack_write(SRC + 'font_label16.h', 'F_LABEL16', bake_cn(16, '上午下午晚上', 70),
                  '12 小时制角标 16px：上午/下午/晚上，W3 阈值 70')
print('font_label16.h  %d 字节 %d 字符' % (n, c))
