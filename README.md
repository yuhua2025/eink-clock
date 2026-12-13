# 墨水屏时钟 · eink-clock

把 2.13 寸盒马墨水屏价签（Dialog DA14585 + HINK-E0213A41-FPC，212×104）改成电子钟的完整项目：
**固件源码** + **蓝牙控制网页**，都放在这一个仓库里，网页由 GitHub Pages 直接托管。

- 网页（Pages）：**https://hema-clock.515166.xyz/**（自定义域名，已强制 HTTPS）
- 固件源码：[`firmware/`](firmware/) ｜ 编译与烧录：[`firmware/BUILD.md`](firmware/BUILD.md)
- 工具脚本：[`tools/`](tools/)（烘焙字体、生成二维码）

设备屏幕上印的二维码就是上面那个 Pages 地址，扫码即用。

## 界面

![时钟页](docs/效果图-时钟页.png)

三行版式：顶行公历日期 + 星期 + 温度 + 电池，中间 Arial Black 71px 超大时间，底行干支生肖 + 农历 + 节气倒计时。

![行距对比](docs/效果图-行距对比.png)

## 网页能干什么

纯静态单文件，无框架无 CDN，浏览器直连 BLE，不需要设备联网、不需要服务器。

| 功能 | 走的是 |
|---|---|
| 同步时间（含农历、星期） | `0xFF01` ← `0x91` |
| 切换 12/24 小时制 | `0xFF01` ← `0x90` |
| 走时误差校准 | `0xFF01` ← `0x92` |
| 显示配对页（二维码页） | `0xFF03` ← `0x01` |
| 显示图片（任意照片转单色） | `0xFF01` ← `0xA4` 分页 |

## GATT 协议

服务 `0xFF00`：

| 特征 | 长度 | 权限 | 用途 |
|---|---|---|---|
| `0xFF01` | 160B | 读写 | 指令通道，首字节为 opcode |
| `0xFF02` | 2B | 读 | 电池电压，单位 mV |
| `0xFF03` | 1B | 写 | 控制点：`0x01` 呼出配对页，`0x02` 恢复时钟 |

`0xFF01` 写入的指令：

| opcode | 含义 | 载荷 |
|---|---|---|
| `0x91` | 设置时间 | 年(u16 小端) + 月(0 基) + 日(1 基) + 时 + 分 + 秒 + 星期 + 农历年−2020 + 农历月−1 + 农历日 |
| `0x90` | 切换 12/24 小时制 | 无 |
| `0x92` | 走时误差校准 | `int16` 秒（小端） |
| `0xA0` / `0xA2` / `0xA3` | OTA 传输（本页面未使用） | — |
| `0xA4` | 图片分页 | 页号 + 最多 128 字节 |

读 `0xFF01` 返回设备状态：年(u16) 月 日 时 分 秒 + `int32` 对时后分钟数 + `int16` 校准值。

### 约定

- **农历由网页计算**（浏览器内置中国历 `toLocaleDateString('zh-CN-u-ca-chinese')`），固件只负责显示；
  闰月返回 `128 + 月份`。
- **显存**为 `104 行 × 27 字节 = 2808 字节`，每行 212 像素 + 4 位填充，**MSB 为最左像素**，
  **bit=1 白、bit=0 黑**。按 128 字节一页共 22 页推送，最后一页到达后整屏全刷。

> 必须用 **Chrome / Edge**（Web Bluetooth 只有 Chromium 系支持），iOS Safari 不行；
> 页面需在 `https` 或 `localhost` 下打开。显示图片或配对页后时钟会暂停刷新，点「同步时间」恢复。

## 目录

```
index.html          控制网页（Pages 入口）
firmware/           固件工程
  src/              源码（epd 驱动、字库、GATT 实现、主逻辑）
  third_party/      校验/加密等第三方源文件
  bin/hmcclock.bin  编好的固件，可直接烧
  jlink/            烧录与探针脚本
  BUILD.md          编译、烧录、踩坑记录
tools/              gen_qr.py（生成二维码数组）、font/（字库烘焙与预览）
docs/               效果图
```

## 快速开始

**只是想用**：手机 Chrome/Edge 打开 Pages 地址 → 连接设备 → 同步时间。

**想刷自己的固件**：

1. 下载 DA14585 SDK 6.0.22.1401，四个目录放进 `firmware/sdk/`
2. `cd firmware && make -j4`
3. 改 `src/config/user_config.h` 的 `EPD_VERSION`（**必须加 1，否则 selflash 会静默跳过写入**）
4. `JLinkExe -NoGui 1 -CommanderScript jlink/load_ram_verify.jlink`，再 `load_ram_run.jlink`
5. 断电冷启动，读 `g_flash_dbg` 探针确认写入

细节和一堆坑（版本门控、双镜像布局、探针地址漂移、1bit 字库阈值）都在 [`firmware/BUILD.md`](firmware/BUILD.md)。

## 说明

固件基于 [onlysky17/Clock](https://github.com/onlysky17/Clock) 的开源方案，做了 GCC 移植、
界面重做（真字库替换七段管、字体烘焙、三行版式）、图片通道，并把二维码指向本仓库的 Pages。
Dialog / Renesas SDK 未包含在本仓库中，请自行从官方下载。
