#!/usr/bin/env python3
"""从 HMCLOCK Keil 工程提取 DA14585 target 的源文件/宏/include，生成 GCC Makefile。"""
import xml.etree.ElementTree as ET, re, os

UVPROJ = '/Volumes/macmini/DIY/墨水屏/hema/HMCLOCK/Keil_5/ble_app_peripheral.uvprojx'
BUILD = '/Volumes/macmini/DIY/墨水屏/hema/build_hmcclock'
SRC_DIR = os.path.join(BUILD, 'src')   # HMCLOCK/src 已拷贝
SDK_DIR = os.path.join(BUILD, 'sdk')   # 从下载目录同步

r = ET.parse(UVPROJ).getroot()
t = [x for x in r.findall('.//Targets/Target') if x.findtext('TargetName') == 'DA14585'][0]

# ---- 源文件（type1=C, type2=asm）。排除 ARM/IAR startup，用 GCC 版替代 ----
csrc, asmsrc = [], []
for f in t.findall('.//Files/File'):
    ft = f.findtext('FileType', '')
    fp = f.findtext('FilePath', '').strip().replace('\\', '/')
    norm = None
    m = re.search(r'(sdk|third_party)/(.+)', fp)
    if m:
        norm = m.group(1) + '/' + m.group(2)
    elif '/src/' in fp or fp.startswith('../src') or fp.startswith('./../src'):
        mm = re.search(r'(?:src)/(.+)', fp)
        if mm:
            norm = 'src/' + mm.group(1)
    if not norm:
        continue
    # ARM/IAR 汇编 startup 跳过，用 GCC 版
    if '/ARM/' in norm or '/IAR/' in norm:
        continue
    # 其他芯片专用 / FPGA 文件：DA14585 target 下为空或不参与，源码缺失也不影响
    skip_pat = ('DA14531', 'DA14535', 'fpga', '_531', 'ble_arp_fpga', 'system_DA14535', 'system_library')
    if any(s in norm for s in skip_pat):
        continue
    if ft == '1' and norm.endswith('.c'):
        csrc.append(norm)
    elif ft == '2' and (norm.endswith('.S') or norm.endswith('.s')):
        asmsrc.append(norm)

# GCC 启动文件/中断向量表
gcc_asm = [
    'sdk/platform/arch/boot/GCC/startup_DA14585_586.S',
    'sdk/platform/arch/boot/GCC/ivtable_DA14585_586.S',
]

# ---- include 路径：从 Keil 相对路径提取 sdk/xxx、third_party/xxx、src/xxx ----
vc = t.find('.//Cads/VariousControls')
raw_incs = [x.strip().replace('\\', '/') for x in vc.findtext('IncludePath', '').split(';') if x.strip()]
incs = set()
for x in raw_incs:
    m = re.search(r'(sdk|third_party)/(.+)', x)
    if m:
        incs.add(m.group(1) + '/' + m.group(2)); continue
    m = re.search(r'(?:src)/(.+)', x)
    if m:
        incs.add('src/' + m.group(1)); continue
    if x.endswith('/src') or x.endswith('src'):
        incs.add('src')
# Keil 清单未列全但实际需要的目录
incs.add('sdk/platform/utilities/otp_cs')
incs.add('sdk/platform/utilities/otp_hdr')
incs.add('third_party/rand')
incs.add('third_party/hash')
incs = sorted(incs)

# ---- 配置头文件强制包含（来自 MiscControls）----
misc = vc.findtext('MiscControls', '')
forced = re.findall(r'-include\s+(\S+\.h)', misc)

# 去重保序
def uniq(seq):
    seen = set(); out = []
    for x in seq:
        if x not in seen:
            seen.add(x); out.append(x)
    return out

csrc, asmsrc = uniq(csrc), uniq(gcc_asm)
incs = uniq(incs)

# 校验文件存在
missing = [p for p in csrc + asmsrc if not os.path.exists(os.path.join(BUILD, p))]
print(f'C源文件: {len(csrc)}, 汇编: {len(asmsrc)}, include: {len(incs)}, 强制包含: {forced}')
if missing:
    print('缺失文件:', len(missing))
    for m in missing[:30]:
        print('  MISS', m)

lines = []
lines.append('# 自动生成：HMCLOCK DA14585 GCC 工程（由 Keil uvprojx 转换）')
lines.append('CROSS ?= arm-none-eabi-')
lines.append('CC      := $(CROSS)gcc')
lines.append('AS      := $(CROSS)gcc')
lines.append('LD      := $(CROSS)gcc')
lines.append('OBJCOPY := $(CROSS)objcopy')
lines.append('SIZE    := $(CROSS)size')
lines.append('')
lines.append('TARGET := hmcclock')
lines.append('BUILD_DIR := build')
lines.append('')
lines.append('# Cortex-M0 / armv6-m')
lines.append('CPUFLAGS := -mcpu=cortex-m0 -mthumb -march=armv6-m -mfloat-abi=soft')
lines.append('')
lines.append('# 强制包含配置头（等价于 Keil MiscControls）')
lines.append('FORCE_INC := ' + ' '.join('-include ' + h for h in forced))
lines.append('')
lines.append('# include 路径')
for i in range(0, len(incs), 8):
    chunk = ' '.join('-I' + p for p in incs[i:i+8])
    op = '+=' if i else ':='
    lines.append(f'INCS {op} {chunk}' if i == 0 else f'INCS += {chunk}')
lines.append('')
lines.append('DEFS := -D__DA14585__ -DDA14585 -DKE_MSG_SEND=ke_msg_send')
lines.append('')
lines.append('CFLAGS := $(CPUFLAGS) $(DEFS) $(FORCE_INC) $(INCS) \\')
lines.append('          -Os -ffunction-sections -fdata-sections -fno-builtin \\')
lines.append('          -std=gnu11 -Wall -Wno-unused-parameter -g')
lines.append('AFLAGS := $(CPUFLAGS) $(DEFS) $(INCS) -x assembler-with-cpp')
lines.append('')
lines.append('# 链接脚本需先用 C 预处理')
lines.append('LDS_CPP := $(CC) -E -P -x c $(DEFS) $(INCS)')
lines.append('LDS_SRC := sdk/common_project_files/ldscripts/ldscript_DA14585_586.lds.S')
lines.append('LDS     := $(BUILD_DIR)/ldscript.lds')
lines.append('')
lines.append('# DA14585 system_library 用 IAR 预编译库（ELF/ar，GCC 可链接）')
lines.append('SYSLIB := sdk/platform/system_library/output/IAR/da14585_586.a')
lines.append('')
lines.append('LDFLAGS := $(CPUFLAGS) -T $(LDS) --specs=nano.specs --specs=nosys.specs \\')
lines.append('           -L$(BUILD_DIR) -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections')
lines.append('')
lines.append('SRCS := ' + ' \\\n        '.join(csrc))
lines.append('ASMS := ' + ' \\\n        '.join(asmsrc))
lines.append('OBJS := $(addprefix $(BUILD_DIR)/,$(SRCS:.c=.o) $(ASMS:.S=.o))')
lines.append('')
lines.append('.PHONY: all clean')
lines.append('all: $(BUILD_DIR)/$(TARGET).bin')
lines.append('')
lines.append('$(LDS): $(LDS_SRC)')
lines.append('\t@mkdir -p $(dir $@)')
lines.append('\t$(LDS_CPP) $< -o $@')
# 链接脚本 INCLUDE da14585_symbols.lds（ROM 符号表），需复制到 build 供 -L 搜索
lines.append('\t@cp sdk/common_project_files/misc/da14585_symbols.lds $(BUILD_DIR)/')
# Keil 的 Region$$Table$$Base 是链接器自动生成的 scatter-load 表；
# HMCLOCK 的 selflash() 读 +0x10 处作为固件结束地址。用 region_table.inc 构造兼容表。
lines.append('\t@python3 finalize_lds.py $@ region_table.inc')
lines.append('')
lines.append('$(BUILD_DIR)/%.o: %.c $(LDS)')
lines.append('\t@mkdir -p $(dir $@)')
lines.append('\t$(CC) $(CFLAGS) -c $< -o $@')
lines.append('')
lines.append('$(BUILD_DIR)/%.o: %.S $(LDS)')
lines.append('\t@mkdir -p $(dir $@)')
lines.append('\t$(AS) $(AFLAGS) -c $< -o $@')
lines.append('')
lines.append('$(BUILD_DIR)/$(TARGET).elf: $(OBJS) $(LDS) $(SYSLIB)')
lines.append('\t$(LD) $(OBJS) $(SYSLIB) $(LDFLAGS) -o $@')
lines.append('\t$(SIZE) $@')
lines.append('')
lines.append('$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf')
lines.append('\t$(OBJCOPY) -O binary $< $@')
lines.append('')
lines.append('clean:')
lines.append('\trm -rf $(BUILD_DIR)')

open(os.path.join(BUILD, 'Makefile'), 'w').write('\n'.join(lines) + '\n')
print('已生成:', os.path.join(BUILD, 'Makefile'))
