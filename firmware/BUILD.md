# 固件：编译与烧录

> 只想刷、不想编译？直接看 [`../docs/刷固件.md`](../docs/刷固件.md)，下 Release 里的成品 bin 即可，不需要 SDK。
> 接线：`VTref→TP1(VCC)`、`GND→TP2`、`SWDIO→TP6(DIO)`、`SWCLK→TP5(CLK)`，详见 [`../docs/接线图.png`](../docs/接线图.png)。

DA14585 + 2.13" 墨水屏（HINK-E0213A41-FPC，212×104）电子钟固件，GCC 构建、J-Link 烧录。

## 1. 依赖

| 工具 | 说明 |
|---|---|
| `arm-none-eabi-gcc` | 本项目用 14.3.1 验证通过 |
| `SEGGER J-Link` | 本项目用 V8.84（老克隆探针也能用） |
| `python3` | 生成 Makefile / 处理链接脚本 / 生成字库和二维码 |

## 2. 准备 SDK（不入库，13MB）

到 Renesas 下载 **DA14585 SDK 6.0.22.1401**，把下面四个目录拷到本目录的 `sdk/` 下：

```
sdk/app_modules
sdk/ble_stack
sdk/common_project_files
sdk/platform
```

`third_party/` 已随仓库提供（crc32 / hash / irng / micro_ecc / rand），不必再从 SDK 拷。

## 3. 编译

```bash
make -j4                 # 产物 build/hmcclock.bin
```

- `Makefile` 由 `gen_makefile.py` 从 Keil 的 uvprojx 自动生成，改了源文件列表就重新生成一次。
- `region_table.inc` + `finalize_lds.py` 用来兼容 Keil 的 `Region$$Table`，`finalize_lds.py` 必须在构建目录里跑（Makefile 已处理）。
- **`lds.S` 预处理不能带 `-include`**，否则段布局会错。
- IAR 预编译库 `sdk/platform/system_library/output/IAR/da14585_586.a` 可被 GCC 直接链接，链接期的 `Forcing branch to absolute symbol` 警告是正常的。
- heap 已缩小以避免 RAM 溢出，别随手改大。

## 4. 烧录

```bash
JLinkExe -NoGui 1 -CommanderScript jlink/load_ram_verify.jlink   # 载入 RAM 并校验
JLinkExe -NoGui 1 -CommanderScript jlink/load_ram_run.jlink      # 跳到 0x07FC0210 运行
```

固件在 RAM 里跑起来后会调用 `selflash()` 把自身写到 SPI flash 的非活动槽，写完自动重启。
断电冷启动才是真正的“刷好了”状态。

要点：

- **`-NoGui 1`**，V8.84 已弃用 `-nogui`，写成 `-nogui` 会报参数解析错误。
- **`g` 不接受地址参数**，必须先 `setpc 0x07FC0210` 再 `g`。
- **SPI flash 不映射到 CPU 地址**，`mem32`/`savebin` 读 `0x04000000` 一律 "Could not read memory"，属正常现象，不代表没写进去。

## 5. 版本门控（最容易踩的坑）

`selflash()` 只有在 **`EPD_VERSION != 当前活动镜像的版本号`** 时才写入，否则**静默跳过**。
所以改完固件**必须**把 `src/config/user_config.h` 里的 `EPD_VERSION` 加 1，例如
`0xA50f0011` → `0xA50f0012`，否则 `loadbin` / `verifybin` 全部报 OK，但 flash 里还是旧固件。

目前版本：`0xA50f0011`（大字 71px + 冒号居中 + 图片通道 + 二维码指向本项目 Pages + 0xFF03 呼出配对页）。

### 双镜像布局

| 地址 | 内容 |
|---|---|
| `0x1F000` | image1（64 字节头 + 固件） |
| `0x38000` | product header（`0x00005270`） |
| `0x39000` | 16 字节屏幕配置（type + pinout） |
| `0x3A000`+10/12 | xres / yres |
| `0x40000` | image0（64 字节头 + 固件） |

镜像头：`70 51 AA <flag>` + size + crc + … + `EPD_VERSION`（偏移 `0x1C`）。
flag 每次写入 +1，两个槽交替；`active = flag 大的那个`。

## 6. 验证写入（本板没有串口）

`CFG_PRINTF` 已关闭，`printk` 无效。`spi_flash.c` 里有个 RAM 探针：

```c
volatile u32 g_flash_dbg[10] __attribute__((used));
```

刷完读它：

```bash
arm-none-eabi-nm build/hmcclock.elf | grep g_flash_dbg   # 地址每次编译都会变！
JLinkExe -NoGui 1 -CommanderScript jlink/read_probe.jlink  # 把地址填进去再跑
```

字段含义：

| 下标 | 含义 |
|---|---|
| `[0]` | 魔数 `0xF1A5F1A5` |
| `[2]` | 固件字节数（应与 bin 大小一致） |
| `[4]` | `(image0_flag << 8) | image1_flag`，`0xFF` 表示空槽 |
| `[5]` | 本次启动的活动镜像号 |
| `[7]` / `[8]` | 本固件 `EPD_VERSION` / flash 中活动镜像的版本 |
| `[9]` | `0x600D00xx` = 已写入，`new_flag=xx`；`0x5C1B0000` = 版本相同跳过 |

**看到 `0x5C1B` 不等于没写入**：RAM 起来那一轮已经写完并自动重启，第二轮比较才发现版本相同。
判断依据是 `[4]` 里 flag 有没有 +1。

## 7. 字体与二维码

- `src/epd/sfont.h`：小字（冬青黑体 W3 @14px，阈值 ≥70，262 字符）
- `src/epd/font_bigtime.h`：大字（Arial Black 71px，字距 −1，冒号上移 7px 光学居中，11 字符）
- 字库是自定义格式：`总数(u16)` + 每字符 `ucs(u16)/offset(u16)`，字符数据为
  `adv, bw, bh, bx(有符号), by(有符号)` + 每行 `(bw+7)/8` 字节位图，MSB 在最左。
- 生成脚本在 `tools/font/`。**1 位阈值化时阈值过低会把 14px 中文的细横/点整笔丢掉**，
  阈值高于 127 也会丢，实测 ≥70 最稳；别用闭运算补缝隙，会把 1px 字白填死。
- 二维码是硬编码位图（29×29 version 3 + 1 模块白边 = 31×31），换网址用
  `tools/gen_qr.py <url>` 重新生成数组，替换 `QR_31x31` 后记得递增 `EPD_VERSION`。
