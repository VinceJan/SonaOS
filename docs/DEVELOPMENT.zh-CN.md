[← 返回 README](../README.zh-CN.md) · [English](DEVELOPMENT.md) | **简体中文**

# SonaOS 开发指南

本文档说明 **SonaOS** 本地构建环境搭建、宿主机无界面预览与压测工作流、从零开发内置应用、图标与启动器资源生成管线，以及合入前的质量检查清单。

> **命名说明**：为保持与 HiBy R1 `.Firmware/shelf/` 多系统引导结构的 100% 兼容，SonaOS 在二进制文件名（`shelf`、`shelf_host`、`shelf-audiod`、`shelf-musicd`、`shelf-video`）、环境变量（`$SHELF_ROOT`）及 C 接口符号（`shelf_*` / `SHELF_*`）中统一保留 `shelf` 前缀。

---

## 1. 环境准备与依赖说明

### 宿主机工具链（必选）

建议在 Linux（或 Windows WSL2）下进行开发，需安装：

- `gcc`（支持 C11/GNU11）与 `make`
- `python3` 与 `Pillow`（`pip install pillow`），用于生成图标及将 RGB565 `.raw` 截图转为 PNG 查看

### 外部依赖目录

`Makefile` 要求仓库根目录旁具备以下依赖：

| 路径 | 依赖内容 | 说明 |
| :--- | :--- | :--- |
| `lvgl/` | **LVGL v9.5.0** | 需包含针对目标机 `fbdev` 的双缓冲 Pan 翻页补丁（`LV_LINUX_FBDEV_RENDER_MODE = DIRECT`、`BUFFER_COUNT = 2`） |
| `src/cjson/` | **cJSON**（`cJSON.c`、`cJSON.h`） | 应用清单扫描（`shelf_apps.c`）与通知系统（`shelf_notify.c`）使用的 JSON 解析器 |
| `assets/fonts/ui.ttf` | 完整中日韩 TrueType 字体 | 必须为 TrueType（`glyf`）轮廓以兼容 `lv_tiny_ttf`（不可直接使用 CFF `.otf`） |
| `assets/icons-src/` *（可选）* | `MaterialSymbolsOutlined.ttf` 与 `.codepoints` | 仅在通过 `tools/make_ui_icons.py` 或 `tools/make_demo_apps.py` 重新生成图标时需要 |

第三方编解码与系统库（`tinyalsa`、`dr_libs`、`stb_vorbis`、`alac`、`faad2`、`opus`、`opusfile`、`libogg`、`dbus`、`jpeg`、`libmpeg2`）均已内置在 `third_party/` 目录中。

### MIPS32 交叉编译工具链（可选，设备端构建）

若需编译可直接部署到 HiBy R1（君正 MIPS32r2、musl libc）的静态二进制，请安装 `mipsel-linux-musl` 交叉编译器并通过 `CROSS=` 指定前缀：

```bash
make target CROSS=/path/to/mipsel-linux-musl-
```

目标端固定编译选项如下：
```text
-O2 -g -Wall -march=mips32r2 -mabi=32 -mfp32 -mno-odd-spreg -ffp-contract=off
-static -no-pie -lpthread -lm
```

---

## 2. 构建目标与宿主机预览工作流

### `Makefile` 构建目标

| 命令 | 产出文件 | 用途 |
| :--- | :--- | :--- |
| `make host` | `build_host/shelf_host`、`build_host/shelf-audiod`、`build_host/shelf-musicd`、`build_host/shelf-video` | 宿主机无界面预览壳层与空输出守护进程，用于日常 UI 与 IPC 快速迭代 |
| `make target` | `build_target/shelf`、`build_target/shelf-audiod`、`build_target/shelf-musicd`、`build_target/shelf-video` | 交叉编译的 MIPS32r2 静态二进制，可直接拷入 TF 卡 `.Firmware/shelf/` |
| `make test-daemon` | `build_target/shelf-audiod_test`、`build_target/shelf-musicd_test` | 带空音频输出后端的目标架构守护进程测试构建 |
| `make video-test` | `build_host/video_test`、`build_target/video_test` | 独立的 MPEG-1 Program Stream 解码测试工具 |
| `make clean` | 删除 `build_host/` 与 `build_target/` | 清理全部构建产物 |

### 宿主机无界面预览（`shelf_host`）

`shelf_host` 直接在内存中渲染 480×800 RGB565 帧缓冲并导出 `.raw` 文件，无需 SDL、X11 或真机即可验证布局、动效与内存占用。运行时通过 `SHELF_ROOT` 指向包含 `assets/`、`apps/` 以及测试 `music/`、`Pictures/` 的目录：

```bash
# 编译宿主机产物
make -j$(nproc) host

# 渲染默认三张基础预览（home.raw、page2.raw、app.raw）
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots all

# 直接打开任意已注册内置应用
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots open:settings
```

#### 常用预览目标列表（`src/main_preview.c`）

| 分类 | 可用目标名 |
| :--- | :--- |
| **壳层与系统浮层** | `all`、`home-cc`、`app-chrome`、`drawer`、`drawer-music`、`drawer-notify`、`drawer-notify-item`、`banner`、`lock`、`lock-unlock` |
| **按 ID 打开应用** | `open:<app_id>`（如 `open:music`、`open:settings`、`open:files`、`open:photos`、`open:clock`、`open:notes`、`open:calculator`、`open:video`） |
| **音乐与正在播放页** | `music-browse`、`music-home-playing`、`music-home-scrolled`、`music-artists`、`music-library`、`music-albums`、`music-album-detail`、`music-singers`、`music-singer-detail`、`music-wps`、`music-wps-lyrics`、`music-wps-compas`、`music-wps-minimal`、`music-wps-queue`、`music-queue`、`music-qq`、`music-classic` |
| **设置与音频 DSP** | `settings-eq`、`settings-peq`、`settings-mseb`、`settings-fx`、`settings-audio`、`settings-music-ui`、`settings-artist`、`settings-wifi`、`settings-bt`、`settings-bt-dac`、`settings-otg`、`settings-wps`、`settings-keys`、`settings-lock`、`settings-display`、`settings-about`、`settings-search` |
| **其他应用与输入法** | `calc-result`、`ime-notes`、`ime-cn`、`notes-populated`、`notes-save`、`clock-alarm`、`clock-timer`、`gallery-view`、`gallery-info` |
| **性能与内存压测** | `bench [cycles]`（默认执行 `5` 轮全应用打开/关闭循环与空闲刷新计数） |

#### 将 480×800 RGB565 `.raw` 转为 PNG 查看

```bash
python3 -c '
import struct, sys
from PIL import Image
raw = open(sys.argv[1], "rb").read()
img = Image.new("RGB", (480, 800))
px = []
for (v,) in struct.iter_unpack("<H", raw):
    r = ((v >> 11) & 0x1F) * 255 // 31
    g = ((v >> 5)  & 0x3F) * 255 // 63
    b = (v         & 0x1F) * 255 // 31
    px.append((r, g, b))
img.putdata(px)
img.save(sys.argv[2])
' /tmp/shelf_shots/home.raw /tmp/shelf_shots/home.png
```

---

## 3. 从零开发一个内置应用

Shelf 通过 ELF 构造函数自动注册表（`src/shelf_app_api.h`）发现内置应用。**严禁在 `src/shelf_ui.c` 中新增按应用 ID 判断的硬编码分支。**

### 第 1 步：创建应用清单目录（`apps/<id>/`）

在 `<SHELF_ROOT>/apps/<id>/` 下创建 `app.json` 与 80×80 PNG 图标（`icon.png`）。应用 ID 必须以 `[a-z0-9]` 开头，仅允许 `[a-z0-9_-]`，最长 32 字符。

```json
{
  "id": "metronome",
  "name": "节拍器",
  "icon": "icon.png",
  "order": 9,
  "color": "#2A7B6F",
  "version": "1.0.0",
  "permissions": ["audio"]
}
```

清单支持的 `permissions` 声明项（供文档与未来外部应用运行时使用）：`notify`（`notifications`）、`network`、`storage`、`audio`、`background`。

### 第 2 步：编写 `src/app_<id>.c`

实现 `shelf_app_ops_t`（`create`、可选 `tick`、可选 `destroy`）并用 `SHELF_APP_REGISTER(...)` 注册：

```c
#include "shelf_app_api.h"
#include "shelf_ui_kit.h"

#include <stdio.h>

static lv_obj_t * g_bpm_lbl;
static lv_timer_t * g_beat_timer;
static int g_bpm = 120;
static bool g_subpage_open;

static bool app_handle_back(void)
{
    if (g_subpage_open) {
        g_subpage_open = false;
        /* 关闭应用内子页面，继续留在应用内 */
        return true;
    }
    return false; /* 交由桌面关闭当前应用 */
}

static void on_tap_tempo(lv_event_t * e)
{
    (void) e;
    g_bpm = (g_bpm >= 200) ? 60 : g_bpm + 10;
    if (g_bpm_lbl) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d BPM", g_bpm);
        lv_label_set_text(g_bpm_lbl, buf);
    }
    shelf_ui_show_toast("节拍已更新");
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    g_subpage_open = false;
    shelf_ui_apply_page(parent, false);
    shelf_ui_register_back_handler(app_handle_back);

    const char * title = (app && app->name[0]) ? app->name : "节拍器";
    shelf_ui_header_large(parent, title, "声学练习工具", NULL, NULL, NULL, NULL);

    lv_obj_t * card = shelf_ui_card_group(parent, 148, 160);
    g_bpm_lbl = shelf_ui_label(card, "120 BPM", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_center(g_bpm_lbl);

    shelf_ui_button(parent, SHELF_MARGIN_X, 332, SHELF_CONTENT_W, 56,
                    SHELF_BTN_FILLED, "add", "提高速度 (+10)", on_tap_tempo, NULL);
}

static void app_tick(void)
{
    /* 由桌面定时器周期调用；修改任何 LVGL 属性前务必做脏检查！ */
}

static void app_destroy(void)
{
    /* 必须彻底清理：注销返回拦截、销毁定时器/动画、释放堆内存并置空指针 */
    shelf_ui_register_back_handler(NULL);
    if (g_beat_timer) {
        lv_timer_delete(g_beat_timer);
        g_beat_timer = NULL;
    }
    g_bpm_lbl = NULL;
    g_subpage_open = false;
}

static const shelf_app_ops_t g_metronome_ops = {
    .id = "metronome",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_metronome_ops);
```

> **生命周期规范**：
> - `destroy()` 中务必调用 `shelf_ui_register_back_handler(NULL)`。
> - 销毁应用内创建的全部 `lv_timer_t` 与 `lv_anim_t`，释放堆缓冲区并将静态控件指针置 `NULL`。
> - 所有可点击控件必须位于 `y <= 754`（`SHELF_HOME_SAFE_Y`）安全区内。
> - 应用私有文件请通过 `shelf_storage_app_file("metronome", "state.cfg", path, sizeof(path))` 获取路径；推送系统通知请调用 `shelf_notify_post("metronome", "key", "标题", "正文", 1)`。

### 第 3 步：加入 `Makefile` 并预览

1. 在 `Makefile` 的 `UI_COMMON_SRCS` 中添加 `src/app_metronome.c`。
2. 编译并渲染预览：
   ```bash
   make -j$(nproc) host
   SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots open:metronome
   ```

---

## 4. 图标与桌面资源生成管线

Shelf 所有系统图标与桌面应用图标均由脚本确定性生成，保证视觉一致且便于代码审查。

### 4.1 系统 UI 图标（`tools/make_ui_icons.py`）

- **输入**：`assets/icons-src/MaterialSymbolsOutlined.ttf` 与 `MaterialSymbolsOutlined.codepoints`。
- **输出**：在 `assets/icons/` 下生成 48×48 白色透明底 RGBA PNG（同时为 `FILLED` 列表中的激活态图标生成 `<name>_fill.png`）。
- **可变字体轴参数**：线框版 `(FILL=0, GRAD=0, opsz=24, wght=400)`，实心版 `(FILL=1, GRAD=0, opsz=24, wght=400)`。
- **新增系统图标流程**：
  1. 在 `tools/make_ui_icons.py` 的 `ICONS` 列表中显式追加 Material Symbols 图标名（如需实心激活态则同时加入 `FILLED`）。
  2. 执行 `python3 tools/make_ui_icons.py`。
  3. 在 C 代码中调用 `shelf_ui_icon(parent, "<name>", x, y, 24, color)`，由 LVGL 运行时按目标色着色。

### 4.2 桌面应用图标（`tools/make_demo_apps.py`）

- 按 **哑光陶瓷柔和方圆（Matte Ceramic Tonal Squircle）** 规范生成 `apps/<id>/icon.png` 与 `apps/<id>/app.json`：
  - 4 倍超采样（`320×320`）绘制后以 `Image.LANCZOS` 下采样至 `80×80`。
  - 圆角半径 `22%`，`1 px` 精细同色系外框（4× 下采样前 `border_w = 4`），**零纵向渐变**（杜绝 RGB565 色带）。
  - 居中实心 Material Symbols 字形（`[FILL=1.0, GRAD=0.0, opsz=48.0, wght=500.0]`），占图标边长 `52%`。
  - 音乐主应用采用实心声学赤陶（底色 `#C84B31`、图标 `#FFFFFF`、外框 `#B03E26`）；其余内置应用采用精选陶瓷柔和配色对；扩展演示应用按种子色相自动推导协调配色（底色 `L≈91%, S≈35%`，前景 `L≈34%, S≈55%`）。
- **使用方式**：
  ```bash
  # 重新生成全部应用图标与清单至 ./apps
  python3 tools/make_demo_apps.py apps

  # 仅重新生成单个应用目录
  python3 tools/make_demo_apps.py apps music
  ```

### 4.3 `tools/` 下的独立单元测试

除 `make host` 与 `make video-test` 外，`tools/` 目录还包含多个独立 C 单测（`test_calculator.c`、`test_decode.c`、`test_dsp.c`、`test_embedded.c`、`test_library.c`、`test_modules.c`、`test_notify.c`、`test_tags.c`、`test_video_mpeg1.c`、`test_wifi.c`）以及测试音频生成脚本 `tools/make_test_audio.py`。

---

## 5. 质量门禁与验证清单

提交代码或部署真机前，请逐项通过以下四道检查：

### 1. 严格编译告警检查

对所有改动过的 `.c` 文件执行严格告警语法检查，确认零告警：

```bash
gcc -fsyntax-only -Wall -Wextra -Werror=implicit-function-declaration \
    -DLV_CONF_INCLUDE_SIMPLE -DHOST_PREVIEW \
    -I. -Ilvgl -Ilvgl/src -Ithird_party/dr_libs -Ithird_party/stb_vorbis -Ithird_party/alac \
    src/your_modified_file.c
```

随后执行完整 `make -j$(nproc) host`（如已安装 MIPS 工具链则同步执行 `make -j$(nproc) target`）。

### 2. 五轮内存泄漏与空闲刷新压测（`bench`）

```bash
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp bench 5
```

核对输出指标：
- **零对象 / 定时器 / 动画泄漏**：`BENCH_CYCLE c=1..5` 结束后的 `objs`、`timers`、`anims` 数量应回落至 `BENCH_START` 基线。
- **RSS 与堆水位平稳**：第 2–5 轮的 `rss_kb` 与 `heap_kb` 保持水平无递增漂移。
- **静态零刷新**：`BENCH_IDLE_HOME flushes=0`，且 `idle_flushes_music_wps=0`、`idle_flushes_drawer=0`、`idle_flushes_clock=0`。

### 3. 视觉截图回归核验

使用 `shelf_host` 渲染受影响的预览目标并转换为 PNG，重点检查：
- 左右边距对齐 `20 px`（`SHELF_CONTENT_W = 440`），底部交互元素不越过 `y = 754`。
- 中英文标题、长文件名无截断错位或互相遮挡。
- 无 RGB565 色带、无圆角卡片 `y = 24` 半透明横缝、按压态与禁用态对比度清晰。

### 4. 架构与持久化规范复核

- 新增内置应用通过 `SHELF_APP_REGISTER` 注册，不向 `shelf_ui.c` 侵入应用分支。
- 复用 `g_shelf_styles` 或模块级 `static lv_style_t`，避免循环内为每个控件重复分配局部样式。
- 所有持久化配置文件写入遵循 `<path>.tmp` + `fsync()` + `rename()` 原子替换，并对滑块/音量高频改动做好防抖合并。

---

**关联文档**：[系统架构](ARCHITECTURE.zh-CN.md) · [设计系统](DESIGN_SYSTEM.zh-CN.md)
