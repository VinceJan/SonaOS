[← Back to README](../README.md) · **English** | [简体中文](DEVELOPMENT.zh-CN.md)

# SonaOS Development Guide

This guide covers setting up a local build environment for **SonaOS**, running the headless host preview & benchmark harness, building a new built-in app, regenerating UI/launcher icon assets, and passing the pre-merge quality gates.

> **Naming Note**: SonaOS retains `shelf` binary names (`shelf`, `shelf_host`, `shelf-audiod`, `shelf-musicd`, `shelf-video`), `$SHELF_ROOT`, and `shelf_*` / `SHELF_*` C APIs for 100% compatibility with the HiBy R1 `.Firmware/shelf/` multi-boot layout.

---

## 1. Prerequisites & Workspace Setup

### Host Toolchain (Required)

Develop on Linux (or WSL2 on Windows) with:

- `gcc` (C11/GNU11 compatible) and `make`
- `python3` with `Pillow` (`pip install pillow`) for icon generation and RGB565 `.raw` screenshot inspection

### Required External Dependencies

The `Makefile` expects the following directories alongside the repository sources:

| Path | Requirement | Notes |
| :--- | :--- | :--- |
| `lvgl/` | **LVGL v9.5.0** | Includes the framebuffer pan-flip double-buffer patch for target `fbdev` builds (`LV_LINUX_FBDEV_RENDER_MODE = DIRECT`, `BUFFER_COUNT = 2`) |
| `src/cjson/` | **cJSON** (`cJSON.c`, `cJSON.h`) | Pinned JSON parser used by app manifest scanning (`shelf_apps.c`) and notifications (`shelf_notify.c`) |
| `assets/fonts/ui.ttf` | Pan-CJK TrueType font | Must use TrueType (`glyf`) outlines for `lv_tiny_ttf` (not CFF `.otf`) |
| `assets/icons-src/` *(optional)* | `MaterialSymbolsOutlined.ttf` + `.codepoints` | Required only when regenerating PNG icons via `tools/make_ui_icons.py` or `tools/make_demo_apps.py` |

Vendored codec and system libraries (`tinyalsa`, `dr_libs`, `stb_vorbis`, `alac`, `faad2`, `opus`, `opusfile`, `libogg`, `dbus`, `jpeg`, `libmpeg2`) are already checked into `third_party/`.

### MIPS32 Cross-Toolchain (Optional, Target Device Builds)

To build static binaries for the HiBy R1 (Ingenic MIPS32r2, musl libc), install a `mipsel-linux-musl` cross-compiler and pass `CROSS=` to `make`:

```bash
make target CROSS=/path/to/mipsel-linux-musl-
```

Target compilation enforces:
```text
-O2 -g -Wall -march=mips32r2 -mabi=32 -mfp32 -mno-odd-spreg -ffp-contract=off
-static -no-pie -lpthread -lm
```

---

## 2. Build Targets & Host Preview Workflow

### `Makefile` Targets

| Command | Outputs | Purpose |
| :--- | :--- | :--- |
| `make host` | `build_host/shelf_host`, `build_host/shelf-audiod`, `build_host/shelf-musicd`, `build_host/shelf-video` | Headless x86_64/arm64 host preview shell + null-output daemons for fast UI/IPC iteration |
| `make target` | `build_target/shelf`, `build_target/shelf-audiod`, `build_target/shelf-musicd`, `build_target/shelf-video` | Static MIPS32r2 binaries ready to copy into `.Firmware/shelf/` on the TF card |
| `make test-daemon` | `build_target/shelf-audiod_test`, `build_target/shelf-musicd_test` | Target-arch daemon builds with null audio output for device/QEMU testing |
| `make video-test` | `build_host/video_test`, `build_target/video_test` | Standalone MPEG-1 Program Stream decoder test harness |
| `make clean` | Removes `build_host/` and `build_target/` | Clean rebuild |

### Headless Host Preview (`shelf_host`)

`shelf_host` renders the full 480×800 RGB565 LVGL framebuffer into raw bitmap dumps (`.raw`) without requiring SDL, X11, or physical hardware. Set `SHELF_ROOT` to a directory containing `assets/`, `apps/`, and optional sample `music/` / `Pictures/` folders:

```bash
# Build host binaries
make -j$(nproc) host

# Render default set (home.raw, page2.raw, app.raw)
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots all

# Render any specific built-in app by manifest id
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots open:settings
```

#### Common Preview Targets (`src/main_preview.c`)

| Category | Targets |
| :--- | :--- |
| **Shell & Chrome** | `all`, `home-cc`, `app-chrome`, `drawer`, `drawer-music`, `drawer-notify`, `drawer-notify-item`, `banner`, `lock`, `lock-unlock` |
| **Generic App Open** | `open:<app_id>` (e.g. `open:music`, `open:settings`, `open:files`, `open:photos`, `open:clock`, `open:notes`, `open:calculator`, `open:video`) |
| **Music & WPS** | `music-browse`, `music-home-playing`, `music-home-scrolled`, `music-artists`, `music-library`, `music-albums`, `music-album-detail`, `music-singers`, `music-singer-detail`, `music-wps`, `music-wps-lyrics`, `music-wps-compas`, `music-wps-minimal`, `music-wps-queue`, `music-queue`, `music-qq`, `music-classic` |
| **Settings & DSP** | `settings-eq`, `settings-peq`, `settings-mseb`, `settings-fx`, `settings-audio`, `settings-music-ui`, `settings-artist`, `settings-wifi`, `settings-bt`, `settings-bt-dac`, `settings-otg`, `settings-wps`, `settings-keys`, `settings-lock`, `settings-display`, `settings-about`, `settings-search` |
| **Apps & IME** | `calc-result`, `ime-notes`, `ime-cn`, `notes-populated`, `notes-save`, `clock-alarm`, `clock-timer`, `gallery-view`, `gallery-info` |
| **Benchmark** | `bench [cycles]` (default `5` full-app open/close cycles + idle-flush counters) |

#### Converting RGB565 `.raw` Dumps to PNG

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

## 3. How to Build a New Built-in App

Shelf discovers built-in apps through a zero-boilerplate ELF constructor registry (`src/shelf_app_api.h`). **Never add per-app `if (strcmp(id, ...))` branches to `src/shelf_ui.c`.**

### Step 1: Create the App Manifest Folder (`apps/<id>/`)

Each app is a directory under `<SHELF_ROOT>/apps/<id>/` with an `app.json` manifest and an 80×80 PNG icon (`icon.png`). Valid IDs start with `[a-z0-9]` and contain only `[a-z0-9_-]` (max 32 chars).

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

Supported `permissions` tokens (reserved for external app documentation/runtime): `notify` (`notifications`), `network`, `storage`, `audio`, `background`.

### Step 2: Implement `src/app_<id>.c`

Implement `shelf_app_ops_t` (`create`, optional `tick`, optional `destroy`) and register it with `SHELF_APP_REGISTER(...)`:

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
        /* close subpage and stay inside app */
        return true;
    }
    return false; /* let launcher close the app */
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
    /* Called periodically by the launcher timer; always dirty-check before touching LVGL! */
}

static void app_destroy(void)
{
    /* Mandatory clean teardown: cancel timers/anims, unregister back handler, free heap, NULL pointers */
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

> **Lifecycle Rules**:
> - Always call `shelf_ui_register_back_handler(NULL)` in `destroy()`.
> - Delete every `lv_timer_t` and `lv_anim_t` you created, free all heap buffers, and NULL static widget pointers before returning from `destroy()`.
> - Keep interactive content at or above `y = 754` (`SHELF_HOME_SAFE_Y`).
> - For private app files, use `shelf_storage_app_file("metronome", "state.cfg", path, sizeof(path))`; for system notifications, use `shelf_notify_post("metronome", "key", "Title", "Body", 1)`.

### Step 3: Wire into `Makefile` & Test

1. Add `src/app_metronome.c` to `UI_COMMON_SRCS` in `Makefile`.
2. Build and preview:
   ```bash
   make -j$(nproc) host
   SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp/shelf_shots open:metronome
   ```

---

## 4. Icon & Launcher Asset Pipeline

Shelf keeps icon generation deterministic and script-driven so every glyph stays visually unified without manual image editing.

### 4.1 System UI Icons (`tools/make_ui_icons.py`)

- **Input**: `assets/icons-src/MaterialSymbolsOutlined.ttf` and `MaterialSymbolsOutlined.codepoints`.
- **Output**: 48×48 white RGBA PNGs in `assets/icons/<name>.png` (and `<name>_fill.png` for toggle-active icons listed in `FILLED`).
- **Variable Font Axes**: Outlined `(FILL=0, GRAD=0, opsz=24, wght=400)` and Filled `(FILL=1, GRAD=0, opsz=24, wght=400)`.
- **Adding a New UI Icon**:
  1. Append the Material Symbols name to the explicit `ICONS` list (and `FILLED` if an active fill variant is needed) in `tools/make_ui_icons.py`.
  2. Run `python3 tools/make_ui_icons.py`.
  3. Reference it in C with `shelf_ui_icon(parent, "<name>", x, y, 24, color)`. LVGL recolors the white glyph at draw time.

### 4.2 Launcher App Icons (`tools/make_demo_apps.py`)

- Generates `apps/<id>/icon.png` and `apps/<id>/app.json` using the **Matte Ceramic Tonal Squircle** specification:
  - Rendered at 4× supersampling (`320×320`) and downscaled with `Image.LANCZOS` to `80×80`.
  - Corner radius `22%`, crisp `1 px` tonal rim (`border_w = 4` before 4× downscale), **zero vertical gradient** (prevents RGB565 banding).
  - Filled Material Symbols glyph (`[FILL=1.0, GRAD=0.0, opsz=48.0, wght=500.0]`) at `52%` tile size.
  - Hero `music` app uses solid Acoustic Terracotta (`#C84B31` bg, `#FFFFFF` glyph, `#B03E26` rim); companion apps use curated ceramic tonal pairs; extra demo apps automatically derive harmonized ceramic pairs (`L≈91%, S≈35%` background; `L≈34%, S≈55%` foreground) from a seed hue.
- **Usage**:
  ```bash
  # Regenerate all app icons & manifests into ./apps
  python3 tools/make_demo_apps.py apps

  # Regenerate a single app folder
  python3 tools/make_demo_apps.py apps music
  ```

### 4.3 Standalone Unit Tests in `tools/`

In addition to `make host` / `make video-test`, `tools/` includes focused C unit harnesses (`test_calculator.c`, `test_decode.c`, `test_dsp.c`, `test_embedded.c`, `test_library.c`, `test_modules.c`, `test_notify.c`, `test_tags.c`, `test_video_mpeg1.c`, `test_wifi.c`) and synthetic audio fixture generator `tools/make_test_audio.py`.

---

## 5. Quality Gate & Verification Checklist

Before committing or deploying changes to a device, run through all four verification gates:

### 1. Strict Compiler Warning Gate

Compile every modified `.c` file with strict warnings enabled and confirm zero warnings:

```bash
gcc -fsyntax-only -Wall -Wextra -Werror=implicit-function-declaration \
    -DLV_CONF_INCLUDE_SIMPLE -DHOST_PREVIEW \
    -I. -Ilvgl -Ilvgl/src -Ithird_party/dr_libs -Ithird_party/stb_vorbis -Ithird_party/alac \
    src/your_modified_file.c
```

And run a clean `make -j$(nproc) host` (plus `make -j$(nproc) target` when the MIPS cross-toolchain is available).

### 2. Five-Cycle Memory Leak & Idle-Flush Benchmark (`bench`)

```bash
SHELF_ROOT="$PWD" ./build_host/shelf_host /tmp bench 5
```

Inspect the output and confirm:
- **Zero Object / Timer / Animation Leaks**: `objs`, `timers`, and `anims` in `BENCH_CYCLE c=1..5` return to the baseline reported in `BENCH_START`.
- **Flat RSS & Heap**: `rss_kb` and `heap_kb` stabilize across cycles 2–5 with no upward drift.
- **Zero Idle Flushes**: `BENCH_IDLE_HOME flushes=0` and `idle_flushes_music_wps=0`, `idle_flushes_drawer=0`, `idle_flushes_clock=0`.

### 3. Visual Screenshot Regression Check

Render all affected preview targets via `shelf_host`, convert `.raw` → `.png`, and visually check:
- Alignment to the `20 px` side margin (`SHELF_CONTENT_W = 440`) and `y <= 754` safe bottom.
- Zero text clipping or overlapping labels (including Chinese strings and long filenames).
- Zero RGB565 banding, zero `y=24` rounded-card alpha seams, and clean press/disabled state contrast.

### 4. Architecture & Persistence Hygiene

- New built-in apps register via `SHELF_APP_REGISTER` with zero per-app branches in `shelf_ui.c`.
- Shared static styles (`g_shelf_styles` or module `static lv_style_t`) used instead of repeated per-widget style allocations.
- All configuration file writes use atomic `<path>.tmp` + `fsync()` + `rename()` and debounce slider/volume updates.

---

**Related Documentation**: [System Architecture](ARCHITECTURE.md) · [Design System](DESIGN_SYSTEM.md)
