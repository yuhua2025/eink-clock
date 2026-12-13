#!/usr/bin/env python3
"""把网址生成固件用的二维码数组（QR_31x31[31][4]），并回读校验。

原固件里的二维码是硬编码位图，不是字符串，所以换网址必须重新生成这个数组。
格式约定（见 firmware/src/epd/epd_gui.c 的 draw_qr_code）：
  - 29×29（QR version 3）外面套 1 模块白边 = 31×31
  - 每行 4 字节，MSB 为最左，bit=1 画黑，bit=0 留白，第 32 位空置

用法：
  pip install segno
  python3 gen_qr.py "https://example.github.io/repo/"

输出可直接替换 firmware/src/user_custs1_impl.c 里的 QR_31x31 数组。
改完记得把 user_config.h 里的 EPD_VERSION 加 1，否则 selflash 版本门控会跳过写入。
"""
import sys, subprocess, shutil

try:
    import segno
except ImportError:
    sys.exit("需要先安装: pip install segno")

URL = sys.argv[1] if len(sys.argv) > 1 else "https://yuhua2025.github.io/eink-clock/"
N, QUIET = 31, 1

qr = segno.make(URL, error='l', version=3, boost_error=False)
mat = qr.matrix
if len(mat) + 2 * QUIET != N:
    sys.exit("矩阵尺寸 %dx%d 与 %d 不符，请调整 version/quiet" % (len(mat), len(mat), N))

grid = [[0] * N for _ in range(N)]
for y, row in enumerate(mat):
    for x, v in enumerate(row):
        grid[y + QUIET][x + QUIET] = 1 if v else 0

rows = []
for y in range(N):
    vals = []
    for b in range(4):
        v = 0
        for k in range(8):
            x = b * 8 + k
            if x < N and grid[y][x]:
                v |= 0x80 >> k
        vals.append(v)
    rows.append(vals)

body = "\n".join("    {" + ", ".join("0x%02X" % v for v in row) + "}," for row in rows)
print("// URL: %s  (%d 字节)" % (URL, len(URL)))
print("const unsigned char QR_31x31[31][4] = {")
print(body)
print("};")

# 回读校验：渲染成 PNG 再解码（macOS 用 Vision，需要 swift）
if shutil.which("swift"):
    from PIL import Image
    S, Q = 12, 4
    im = Image.new("L", ((N + 2 * Q) * S, (N + 2 * Q) * S), 255)
    for y in range(N):
        for x in range(N):
            if grid[y][x]:
                for dy in range(S):
                    for dx in range(S):
                        im.putpixel(((x + Q) * S + dx, (y + Q) * S + dy), 0)
    im.save("/tmp/qr_check.png")
    swift = '''
import Foundation
import Vision
import AppKit
let p = "/tmp/qr_check.png"
guard let i = NSImage(contentsOfFile: p), let t = i.tiffRepresentation,
      let b = NSBitmapImageRep(data: t), let cg = b.cgImage else { exit(1) }
let r = VNDetectBarcodesRequest(); r.symbologies = [.qr]
try VNImageRequestHandler(cgImage: cg, options: [:]).perform([r])
for x in r.results ?? [] { print("decoded:", x.payloadStringValue ?? "nil") }
'''
    open("/tmp/qr_check.swift", "w").write(swift)
    print(subprocess.run(["swift", "/tmp/qr_check.swift"], capture_output=True, text=True).stdout.strip())
