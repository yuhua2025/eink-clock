#!/usr/bin/env python3
"""后处理预处理后的链接脚本：把 region_table 段插入 SECTIONS 块内，
并保持 INCLUDE da14585_symbols.lds 在最后。"""
import sys

lds_path = sys.argv[1]
inc_path = sys.argv[2]
src = open(lds_path).read()
inc = open(inc_path).read()

# 移除 INCLUDE 行（稍后放回末尾）
lines = src.split('\n')
include_line = None
out = []
for ln in lines:
    if ln.strip().startswith('INCLUDE da14585_symbols.lds'):
        include_line = ln
    else:
        out.append(ln)
src = '\n'.join(out).rstrip()

# 找到 SECTIONS 块的闭合 '}'：从 'SECTIONS' 行开始，按大括号配平
lines = src.split('\n')
sec_start = next(i for i, l in enumerate(lines) if l.strip() == 'SECTIONS')
depth = 0
close_idx = None
for i in range(sec_start, len(lines)):
    for ch in lines[i]:
        if ch == '{':
            depth += 1
        elif ch == '}':
            depth -= 1
            if depth == 0:
                close_idx = i
                break
    if close_idx is not None:
        break

assert close_idx is not None, '未找到 SECTIONS 闭合括号'
# 在 __code_area_end__ 之后插入 region_table 段（紧邻 .data，避免固件镜像出现大空隙）
insert_at = None
for i, l in enumerate(lines):
    if '__code_area_end__' in l:
        insert_at = i + 1
        break
assert insert_at is not None, '未找到 __code_area_end__'
lines.insert(insert_at, inc.rstrip())
result = '\n'.join(lines)
if include_line:
    result += '\n' + include_line + '\n'
open(lds_path, 'w').write(result)
print(f'region_table 已插入 SECTIONS (行 {close_idx})，INCLUDE 保持末尾')
