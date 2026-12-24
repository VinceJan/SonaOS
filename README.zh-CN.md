<div align="center">

<p>
  <img src="docs/images/hero-banner.png" width="100%" alt="SonaOS — 面向 HiBy R1 的声学触感 Hi-Fi 便携操作系统" />
</p>

# SonaOS

**面向 HiBy R1 的声学触感 Hi-Fi 便携操作系统**

<p>
  <img src="https://img.shields.io/badge/Target-HiBy%20R1%20480%C3%97800-1E1D1B?style=flat-square" alt="目标设备：HiBy R1 480x800" />
  <img src="https://img.shields.io/badge/UI-LVGL%209.5-C84B31?style=flat-square" alt="界面引擎：LVGL 9.5" />
  <img src="https://img.shields.io/badge/Memory-64%20MB%20RAM-2A7B6F?style=flat-square" alt="内存目标：64 MB RAM" />
  <img src="https://img.shields.io/badge/Audio-Hi--Res%20%2B%2010--Band%20DSP-4A4640?style=flat-square" alt="音频能力：Hi-Res + 10 段 DSP" />
</p>

<p>
  <a href="README.md">English</a> | <strong>简体中文</strong>
</p>

</div>

---

**SonaOS**（[`VinceJan/SonaOS`](https://github.com/VinceJan/SonaOS)）是一套基于 C 语言与 LVGL 9.5 构建的触控桌面、Hi-Fi 音乐播放套件与日常工具操作系统，专为 **HiBy R1**（君正 MIPS32、480×800 RGB565 屏幕、64 MB 内存、原厂 Linux 4.4.94 内核）打造。

系统围绕全新 **Tactile Acoustic Material（触感声学材质）** 视觉体系重构，贯彻严苛的 64 MB 内存工程规范（仅 `2.56 MB` 私有匿名内存、`0` 静态空刷），集成录音室级 10 段音频 DSP 控制台，并深度打磨便携 Hi-Fi 播放器的盲操与护耳体验。

> **上游与无缝兼容说明**：SonaOS 演进自上游项目 [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf)，并与 HiBy R1 的 `.Firmware/shelf/` 多系统引导钩子及 `shelf` / `shelf-audiod` / `shelf-musicd` / `shelf-video` 二进制文件保持 **100% 原地替换兼容**。

## 界面一览

<div align="center">
<table>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/home.png" width="190" alt="桌面与瓷釉底栏" /><br />
      <sub><strong>主屏桌面与瓷釉 Dock</strong><br />暖石底面与哑光陶瓷方圆图标</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music.png" width="190" alt="音乐主页" /><br />
      <sub><strong>杂志风音乐主页</strong><br />112px 封面主卡、常听艺人及最近播放</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_artists.png" width="190" alt="艺人列表与拼音索引" /><br />
      <sub><strong>拼音 A–Z 快速索引</strong><br />零堆内存侧边检索与悬浮迷你播放条</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_wps.png" width="190" alt="暖黑曜石播放页" /><br />
      <sub><strong>暖黑曜石正在播放</strong><br />实时音频信号链路胶囊与睡眠定时</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/drawer.png" width="190" alt="控制与通知中心" /><br />
      <sub><strong>磨砂控制与通知中心</strong><br />8 枚音效/输出磁贴、24px 滑杆与播放卡片</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/eq.png" width="190" alt="十段图形均衡器" /><br />
      <sub><strong>录音室十段图形 EQ</strong><br />零点双向推子、预设选择与数值胶囊</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/photos.png" width="190" alt="无边框图库" /><br />
      <sub><strong>无边框满幅图库</strong><br />三列等比裁切网格与 4×4 Bayer 抖动</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/ime_cn.png" width="190" alt="十列移动端输入法" /><br />
      <sub><strong>十列中英拼音输入法</strong><br />紧凑全键盘、拼音候选栏与记事编辑</sub>
    </td>
  </tr>
</table>
</div>

## 核心特性

### 触感声学材质（Tactile Acoustic Material）设计体系
- **明暗双声学表面**：日常浏览与工具应用采用温暖的雪花石膏日间表面（`#F8F7F4` / `#FFFFFF`），而播放页、图库大图查看器与锁屏切入沉静的暖黑曜石沉浸表面（`#141312` / `#1E1D1B`）。
- **RGB565 16 位屏幕专属工艺**：针对 16 位色深硬件彻底规避色带与锯齿——封面与相册采用双线性抗锯齿缩放并叠加 **4×4 Bayer 有序抖动**；选中行使用预混合不透明浅底色消除圆角裁剪接缝；摒弃廉价模糊阴影，以克制的描边与层级建立质感。
- **统一组件库（`shelf_ui_kit`）**：全局静态 `lv_style_t` 样式表、Material 3 拨动开关、四种触感滑杆、统一确认弹窗、边缘返回手势以及 Google Material Symbols Outlined 矢量图标集。

### 旗舰级 Hi-Fi 音乐套件
- **杂志感主页与统一浏览**：112px 大封面主播放卡（无图时优雅降级为矢量黑胶占位）、常听艺人、最近播放，以及**音乐 / 艺人 / 曲库 / 文件夹**四栏导航，底部悬浮瓷釉迷你播放条随时掌控播放。
- **零堆内存 A–Z 与中文拼音快速索引**：在艺人、曲库、专辑与歌手视图中滑动侧栏即可瞬时定位，基于静态查找表实现，零动态内存分配。
- **面向发烧友的播放交互**：暖黑曜石播放页支持下滑收起、连续拖拽定位进度、实时 **音频信号链路（Audio Signal Path）** 胶囊与三节点详情抽屉、睡眠定时器（支持播完当前曲目与 5 秒淡出）、带实时进度反馈的一键重扫曲库，以及曲目长按菜单（下一首播放 / 加入队尾 / 曲目详情）。
- **全格式无损与有损解码**：原生支持 **FLAC、ALAC (M4A)、WAV、AIFF/AIFC、MP3、AAC/HE-AAC、Ogg Vorbis、Opus**，完整支持 **CUE 分轨**、ReplayGain、同采样率无缝切换、断点记忆、内嵌/外置封面以及同步 LRC / 逐字增强 LRC 歌词。

### 录音室级音频 DSP 与 Hi-Fi 硬件人体工学
- **三套互斥调音引擎**：
  - **10 段图形均衡器（GEQ）**：±12 dB 零点双向垂直推子、中心零点吸附、预设选择器与自动前级衰减防削波。
  - **10 段参数均衡器（PEQ）**：独立调节频点（20 Hz–20 kHz）、增益、Q 值、滤波器类型（峰值 / 低架 / 高架）与前级增益，并实时绘制频响曲线。
  - **10 项双极 MSEB 调音**：级联式声学微调，配合零点双向滑杆直观调节冷暖、厚度与齿音。
- **独立音质增强管线**：交叉馈送（支持声像角度）、立体声场宽度、淡入淡出、哈斯环绕、低音谐波增强、抗听觉疲劳与立体声联动峰值限幅器。
- **专为口袋与盲操打磨**：熄屏物理按键盲操与口袋 **HOLD** 锁定、自动息屏与空闲关机、耳机/DAC 拔出自动暂停并弹出提示、分输出设备独立音量记忆、护耳最大音量限制与开机安全音量上限，并支持 **USB DAC** 热插拔路由与 **蓝牙 DAC** 接收模式。

### 完整的日常系统工具
- **十列移动端中英输入法**：紧凑型 QWERTY 键盘、中文拼音候选栏（自动隐藏空槽位）与不遮挡光标的自适应编辑区，贯通记事、音乐与设置搜索。
- **内置应用矩阵**：记事（自动保存与手动保存通知）、计算器、时钟（本地时钟、闹钟与后台持续走时的计时器）、文件管理、无边框三列满幅图库与黑曜石大图信息查看器、前台 MPEG-1 视频播放器、支持真正上滑解锁的交互锁屏，以及高斯模糊磨砂控制与通知中心。

## 64 MB 内存实测基准

以下数据来自内置的确定性压测命令（`shelf_host <out> bench 5`），连续执行 **5 轮完整跨应用切换循环**（主屏桌面、音乐主页/播放页/队列、控制与通知中心、设置含 EQ/PEQ/MSEB/音频/显示/关于、计算器、记事与输入法、时钟与计时器、文件、图库与大图查看、视频及锁屏）：

| 关键指标 | 实测结果 | 说明 |
| --- | --- | --- |
| **私有匿名内存（`RssAnon`）** | **2.56 MB** | 5 轮全应用压测后稳定值 |
| **常驻内存集（`VmRSS`）** | **12.86 MB** | 含只读共享 `mmap` 字体文件页（`ui.ttf`） |
| **目标端精简体积（`shelf`）** | **2.38 MB** | 静态链接 `mipsel-linux-musl` 可执行文件（`-O2`, `no-pie`） |
| **内存 / 控件 / 定时器泄漏** | **0 / 0 / 0** | 第 1 轮至第 5 轮零增长（残留动画 `0`） |
| **静态空刷次数** | **0 / 0 / 0 / 0** | 音乐播放页 / 控制抽屉 / 时钟 / 桌面静置零重绘 |
| **活跃帧平均耗时** | **135.4 µs** | 宿主机直出 RGB565 帧平均渲染时间 |
| **控制中心磨砂展开耗时** | **4.95 ms** | 全屏降采样高斯模糊截屏 + 抽屉展开 |

> 64 MB 内存控制的核心手段：8 档字号共享单一只读 `mmap(MADV_RANDOM)` 字体映射、全局静态 `lv_style_t` 零重复样式、固定容量的虚拟化列表对象池（音乐/队列/文件/图库）、上限 `<= 1.14 MB` 的图库 LRU 缩略图缓存，以及严格随视图生命周期分配释放的缓冲区（无常驻大 `.bss`）。

## 系统架构概览

```mermaid
flowchart LR
    subgraph Card["TF 卡目录 (.Firmware/shelf/ -> /opt/shelf)"]
        CFG["配置与缓存<br/>(music.db, *.cfg, data/)"]
        MEDIA["媒体与资源<br/>(music/, Pictures/, assets/)"]
    end

    subgraph Runtime["SonaOS 运行时 (HiBy R1 · Linux 4.4.94 · 64 MB RAM)"]
        UI["shelf<br/>(LVGL 9.5 界面外壳与内置应用)"]
        MUSICD["shelf-musicd<br/>(曲库扫描、播放队列、多格式解码)"]
        AUDIOD["shelf-audiod<br/>(10 段 DSP、混音、tinyalsa / USB DAC)"]
        VIDEOD["shelf-video<br/>(MPEG-1 PS 解复用与 libmpeg2)"]
    end

    UI <-->|"/tmp/shelfd.fifo<br/>/tmp/shelfd.state, .list"| MUSICD
    UI <-->|"/tmp/shelf-audiod.ctl<br/>/tmp/shelf-audiod.state, .eq"| AUDIOD
    MUSICD -->|"PCM S16_LE<br/>(/tmp/shelf-audiod.pcm)"| AUDIOD
    UI -.->|"前台接管"| VIDEOD
    VIDEOD -.->|"PCM 音频流"| AUDIOD
    AUDIOD -->|"tinyalsa"| HW["机内解码 / USB DAC / 蓝牙"]
    Card -.->|"绑定挂载"| Runtime
```

完整的 IPC 协议、进程启动链路、配置文件规范与内存预算拆解请参阅 [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md)。

## 快速开始与构建

### 1. 准备外部依赖
克隆仓库并初始化 `cJSON` 子模块，随后将 **LVGL v9.5.0** 源码与界面字体放置到对应目录（两者均有意不纳入版本控制）：

```sh
git clone https://github.com/VinceJan/SonaOS.git
cd SonaOS
git submodule update --init src/cjson

# 将 LVGL v9.5.0（含帧缓冲/evdev 补丁）放入 ./lvgl/
# 将 Noto Sans CJK 子集字体放入 ./assets/fonts/ui.ttf
```

### 2. 宿主机预览与压测
在 Linux（或 WSL）环境下编译宿主机预览界面、空音频槽守护进程及视频播放器：

```sh
make host
```

指定包含 `apps/`、`assets/`、`music/` 与 `Pictures/` 的本地预览根目录，即可导出 480×800 RGB565 `.raw` 画面或运行内存压测：

```sh
# 渲染默认页面（主屏、次页、音乐）
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out all

# 渲染指定界面（如 drawer、eq、music-wps、ime-cn、settings-peq）
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out music-wps

# 运行 5 轮内存、泄漏、帧耗时与静态空刷基准测试
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out bench 5
```

### 3. 交叉编译 HiBy R1 目标程序（`mipsel-linux-musl`）
安装 `mipsel-linux-musl` 交叉编译工具链后（若路径不是 `/opt/compas-tc/mipsel-linux-musl-cross/bin/mipsel-linux-musl-`，可通过 `CROSS=` 覆盖）：

```sh
make target
# 产物位于 build_target/：shelf、shelf-audiod、shelf-musicd、shelf-video
# 可直接覆盖拷贝至 TF 卡 .Firmware/shelf/ 目录，100% 兼容原有引导钩子

# 可选：用于 QEMU 测试的空音频槽守护进程与独立 MPEG-1 解码探测程序
make test-daemon
make video-test
```

更多环境配置、图标与资源生成脚本以及新增内置应用教程，请参阅 [docs/DEVELOPMENT.zh-CN.md](docs/DEVELOPMENT.zh-CN.md)。

## 文档索引

| 主题 | English | 简体中文 |
| --- | --- | --- |
| **系统架构与 64 MB 内存工程指南** | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md) |
| **触感声学设计系统规范** | [docs/DESIGN_SYSTEM.md](docs/DESIGN_SYSTEM.md) | [docs/DESIGN_SYSTEM.zh-CN.md](docs/DESIGN_SYSTEM.zh-CN.md) |
| **开发指南与内置应用编写** | [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | [docs/DEVELOPMENT.zh-CN.md](docs/DEVELOPMENT.zh-CN.md) |
| **版本更新日志** | [CHANGELOG.md](CHANGELOG.md) | [CHANGELOG.md](CHANGELOG.md) |
| **贡献指南** | [CONTRIBUTING.md](CONTRIBUTING.md) | [CONTRIBUTING.md](CONTRIBUTING.md) |

## 致谢、上游与许可说明

- **上游项目**：SonaOS 演进自 [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf)，该项目奠定了 HiBy R1 多系统引导存根、音频/音乐双守护进程架构、解码器集成与 LVGL 外壳基础。SonaOS 完整保留了二进制名称（`shelf`、`shelf-audiod`、`shelf-musicd`、`shelf-video`）与 `.Firmware/shelf/` 目录结构，确保无缝原地替换。
- **界面与图标**：基于 [LVGL v9.5.0](https://lvgl.io/)（MIT）构建；系统与桌面图标源自 Google [Material Symbols / Material Icons](https://fonts.google.com/icons)（Apache-2.0，详见 `assets/icons-src/LICENSE`）。
- **内置第三方库与解码器**：`src/cjson`（MIT）、`third_party/dr_libs`（MIT-0 / Public Domain）、`third_party/stb_vorbis`（MIT / Public Domain）、`third_party/alac`（MIT）、`third_party/tinyalsa`（BSD-3-Clause）、`third_party/faad2`（GPLv2）、`third_party/opus` / `third_party/libogg` / `third_party/opusfile`（BSD-3-Clause）、`third_party/libmpeg2`（GPLv2）、`third_party/dbus`（AFL-2.1 / GPLv2）及 `third_party/jpeg`（IJG）。
- **许可声明**：上游 [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf) 未在仓库根目录提供统一开源许可证文件，SonaOS 亦不另行增设根目录许可证。二次分发前请参阅上游仓库以及 `third_party/` 与 `assets/icons-src/` 中各组件的独立许可文件。
