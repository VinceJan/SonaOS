<div align="center">

<p>
  <img src="docs/images/hero-banner.png" width="100%" alt="SonaOS — 面向 HiBy R1 的声学触感 Hi-Fi 便携操作系统" />
</p>

# SonaOS

**面向 HiBy R1 的声学触感 Hi-Fi 便携操作系统**

<p>
  <img src="https://img.shields.io/badge/Version-v3.0.0-C84B31?style=flat-square" alt="版本：v3.0.0" />
  <img src="https://img.shields.io/badge/Target-HiBy%20R1%20480%C3%97800-1E1D1B?style=flat-square" alt="目标设备：HiBy R1 480x800" />
  <img src="https://img.shields.io/badge/UI-LVGL%209.5-4A4640?style=flat-square" alt="界面引擎：LVGL 9.5" />
  <img src="https://img.shields.io/badge/Memory-2.70%20MB%20RssAnon-2A7B6F?style=flat-square" alt="内存占用：2.70 MB RssAnon" />
  <img src="https://img.shields.io/badge/Themes-4%20Presets%20%2B%20Custom-6E2112?style=flat-square" alt="主题体系：4 预设 + 自定义" />
</p>

<p>
  <a href="README.md">English</a> | <strong>简体中文</strong>
</p>

</div>

---

**SonaOS**（[`VinceJan/SonaOS`](https://github.com/VinceJan/SonaOS)）是一套基于 C 语言与 LVGL 9.5 构建的触控桌面、Hi-Fi 音乐播放套件与日常工具操作系统，专为 **HiBy R1**（君正 MIPS32、480×800 RGB565 屏幕、64 MB 内存、原厂 Linux 4.4.94 内核）打造。

系统围绕可实时热切换的 **Tactile Acoustic Material（触感声学材质）** 多主题引擎（4 套明暗精选预设 + 5 种强调色 + TF 卡 `theme.cfg` 自定义覆写）构建，贯彻严苛的 64 MB 内存工程规范（`2.70 MB` 私有匿名内存、`7.52 MB` `VmRSS`、`0` 静态空刷），融合 Q 弹触感动效、录音室级 10 段音频 DSP 与深度加固的 HiBy R1 帧缓冲及盲操体验。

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
      <img src="docs/images/music_artists.png" width="190" alt="双列艺人专辑网格" /><br />
      <sub><strong>双列艺人专辑网格</strong><br />虚拟化唱片卡片与拼音 A–Z 快滑条</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_wps.png" width="190" alt="暖黑曜石播放页" /><br />
      <sub><strong>暖黑曜石正在播放</strong><br />实时音频信号链路胶囊与睡眠定时</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/dark_theme_page.png" width="190" alt="实时主题与配色工作室" /><br />
      <sub><strong>实时主题与配色</strong><br />4 预设、5 强调色与 <code>theme.cfg</code> 自定义</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/dark_drawer.png" width="190" alt="暗夜黑曜控制中心" /><br />
      <sub><strong>暗夜磨砂控制中心</strong><br />深色模糊底板、8 枚音效磁贴与播控</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_artist_detail.png" width="190" alt="艺人详情与专辑画廊" /><br />
      <sub><strong>艺人详情与专辑画廊</strong><br />横向专辑画廊点选筛选与一键全播</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_hero_peek.png" width="190" alt="主卡滑动磨砂切歌预览" /><br />
      <sub><strong>滑动磨砂切歌预览</strong><br />Q 弹 Swipe-Deck 下一曲玻璃预显</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/drawer.png" width="190" alt="日间控制与通知中心" /><br />
      <sub><strong>日间控制与通知中心</strong><br />全应用顶部边缘下拉直达</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/eq.png" width="190" alt="十段图形均衡器与悬浮读数镜" /><br />
      <sub><strong>录音室 GEQ 与读数镜</strong><br />避指悬浮 dB 气泡与电动平滑复位</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/photos.png" width="190" alt="无边框图库" /><br />
      <sub><strong>无边框满幅图库</strong><br />三列等比裁切网格与 4×4 Bayer 抖动</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/ime_cn.png" width="190" alt="十列移动端输入法" /><br />
      <sub><strong>十列中英拼音输入法</strong><br />按键浮起放大、拼音候选与记事编辑</sub>
    </td>
  </tr>
</table>
</div>

## 核心特性

### 实时多主题引擎（`shelf_theme`）
- **4 套精选预设 + 5 种强调色**：无需重启即可在**声学暖白（Acoustic Daylight）**、**暗夜黑曜（Obsidian Night）**、**墨玉青黛（Deep Studio）**与**羊皮纸（Warm Paper）**间瞬时切换，自由搭配 *陶土红 / 青黛绿 / 琥珀金 / 黛青蓝 / 鼠尾草* 五种强调色。
- **零堆内存热切与 `theme.cfg` 自定义**：全部 `SHELF_COL_*` 令牌通过单一静态活跃调色板（`shelf_theme_active()`）动态解析，零堆分配刷新全局 `g_shelf_styles` 并广播至已注册视图；同时支持在 TF 卡 `/opt/shelf/theme.cfg` 中自由覆写任意色彩与磨砂滤镜参数。
- **RGB565 16 位屏幕专属工艺**：封面与相册采用双线性抗锯齿缩放并叠加 **4×4 Bayer 有序抖动**；选中行使用预混合不透明底色（`LV_OPA_COVER`）消除圆角裁剪接缝；全系统零投影阴影，以克制描边与明度阶梯建立层次。

### 触感动效物理与全局边缘手势
- **全局 `indev->read_cb` 边缘手势**：顶部下拉控制中心在**任意内置应用内**均可随时呼出；底部上滑返回桌面引入位移/速度双重确认阈值与 **IME 输入法优先防误触护栏**，彻底告别打字误退。
- **全局统一音量 HUD 胶囊**：单实例常驻顶部弹窗（零运行时分配、零常驻定时器），物理音量键调节即刻呈现当前音量、静音态与护耳最大音量上限刻度。
- **Q 弹滑动切歌卡与可折叠悬浮栏**：音乐主卡、迷你播放条、播放页（WPS）、控制中心播控卡与锁屏均接入 `shelf_swipe_deck`，横向拖拽即可露出磨砂玻璃下一曲/上一曲预显；搜索栏与面包屑栏支持随滚动平滑折叠并一键点顶回滚；兄弟标签切换与 Push/Pop 导航通过 `translate_x` 方向滑动完成，避免全屏半透明合成层开销。
- **避指悬浮读数与键帽放大镜**：`shelf_drag_bubble_t` 在手指上方精准呈现均衡器 dB 值（GEQ/PEQ/MSEB）、播放页拖拽时间戳、音量/亮度读数与 3 英寸小屏按键放大镜，搭配均衡器一键电动平滑复位动画。

### 第一性原理模块化架构与 HiBy R1 硬件加固
- **服务总线与领域拆分**：全新 `shelf_services` 总线彻底解除应用对壳层的耦合，提供单点 `stat()` 缓存的守护进程状态读取（`/tmp/shelfd.state`、`/tmp/shelf-audiod.state`）与零堆内存静态后台定时/主题监听注册表；音乐套件（`src/music/` 6 文件，含上限 `384 KB` 的 12 槽 `128×128` RGB565 LRU 封面缓存）与设置中心（`src/settings/` 5 文件）按职责清晰拆分。
- **HiBy R1 帧缓冲与唤醒专项加固**：冷启动前重置引导残留的 `/dev/fb0` pan 偏移；息屏唤醒时先执行 `FB_BLANK_UNBLANK`，在背光保持关闭的情况下同步双刷前后两块帧缓冲后再点亮背光，彻底根治半黑屏/残帧；唤醒时同步清空 evdev 残留事件并抑制触控连带触发，配合自适应事件循环节拍（拖动/动画 `8 ms`、常亮空闲 `16 ms`、息屏 `30 ms` 及唤醒后 `1.5 s` 提速窗）兼顾跟手与续航。

### 旗舰级 Hi-Fi 音乐套件与录音室级 DSP
- **杂志风主页、双列艺人网格与专辑画廊**：112px 封面主卡（矢量黑胶占位）、双列虚拟化艺人唱片网格、艺人详情横向专辑画廊与快速筛选、零堆内存 A–Z / 中文拼音快滑索引以及底部悬浮迷你播放条。
- **发烧友播放体验**：暖黑曜石播放页支持下滑收起、带时间戳悬浮气泡的连续拖拽定位、实时 **音频信号链路（Audio Signal Path）** 胶囊与三节点详情抽屉、睡眠定时器（含播完当前曲目与 5 秒淡出）、带实时进度的一键重扫曲库以及曲目长按菜单。
- **全格式无损与有损解码**：原生支持 **FLAC、ALAC (M4A)、WAV、AIFF/AIFC、MP3、AAC/HE-AAC、Ogg Vorbis、Opus**，完整支持 **CUE 分轨**、ReplayGain、同采样率无缝切换、断点记忆、内嵌/外置封面以及同步 LRC / 逐字增强 LRC 歌词。
- **三套互斥调音引擎 + 独立增强链**：**10 段图形均衡器（GEQ）**（双向 ±12 dB 推子、悬浮读数镜与电动复位）、**10 段参数均衡器（PEQ）**（频点/增益/Q 值/滤波器类型 + 实时频响曲线）、**10 项双极 MSEB**，叠加独立交叉馈送、立体声宽、淡入淡出、哈斯环绕、听感低音、抗听觉疲劳与立体声联动峰值限幅器。
- **口袋盲操与护耳安全**：熄屏物理按键盲操与口袋 **HOLD** 锁、自动息屏与空闲关机、耳机/USB DAC/蓝牙断开自动暂停提示、分输出通路独立音量记忆、护耳最大音量限制与开机安全音量上限，支持 **USB DAC** 热插拔路由与 **蓝牙 DAC** 接收模式。

### 完整的日常系统工具
- **十列移动端中英输入法**：紧凑型 QWERTY 键盘、键帽弹出放大镜、中文拼音候选栏（隐藏空槽位）与不遮挡光标的自适应编辑区，贯通记事、音乐与设置搜索。
- **内置应用矩阵**：记事（自动保存与手动保存通知）、计算器、时钟（本地时钟、闹钟与后台计时器）、带可折叠面包屑栏的文件管理、无边框三列满幅图库与黑曜石大图 EXIF 查看器、前台 MPEG-1 视频播放器、支持真上滑解锁与滑动切歌的交互锁屏，以及随主题自适应着色的磨砂控制与通知中心。

## 64 MB 内存实测基准

以下数据来自内置的确定性压测命令（`shelf_host <out> bench 5`），连续执行 **5 轮完整跨应用切换循环**（主屏桌面、音乐主页/双列艺人/详情/播放页/队列、控制与通知中心、设置含主题工作室/EQ/PEQ/MSEB/音频/显示/关于、计算器、记事与输入法、时钟与计时器、文件、图库与大图查看、视频及锁屏）：

| 关键指标 | 实测结果（v3.0.0） | 说明 |
| --- | --- | --- |
| **私有匿名内存（`RssAnon`）** | **2.70 MB** | 5 轮全应用压测后稳定值 |
| **常驻内存集（`VmRSS`）** | **7.52 MB** | 含只读共享 `mmap` 字体文件页（`ui.ttf`） |
| **内存 / 控件 / 定时器泄漏** | **0 / 0 / 0** | 第 1 轮至第 5 轮零增长（残留动画 `0`） |
| **静态空刷次数** | **0 / 0 / 0 / 0** | 音乐播放页 / 控制抽屉 / 时钟 / 桌面静置零重绘 |
| **活跃帧延迟** | **平均 1.59 ms / p50 2 µs** | 宿主机直出 RGB565 帧渲染延迟 |

> 64 MB 内存控制的核心手段：8 档字号共享单一只读 `mmap(MADV_RANDOM)` 字体映射、零堆内存运行时重绑定的全局静态 `lv_style_t` 样式表、`stat()` 缓存的 IPC 状态读取、固定容量虚拟化列表/网格对象池（音乐、双列艺人、队列、文件、图库）、有界 LRU 缩略图缓存（`384 KB` 音乐封面 + `<= 1.14 MB` 图库网格），以及严格随视图生命周期释放的缓冲区。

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
