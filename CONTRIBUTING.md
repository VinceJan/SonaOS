# Contributing to SonaOS

Thank you for your interest in contributing to **SonaOS** (`VinceJan/SonaOS`). Because SonaOS targets the **HiBy R1** (480×800 RGB565 touchscreen, Ingenic MIPS32, **64 MB total RAM**), every contribution must balance visual craft with disciplined embedded engineering.

## Development Workflow

1. **Fork & Branch**: Create a focused branch from `main` (e.g. `feat/sleep-timer-presets` or `fix/gallery-exif-orientation`).
2. **Keep Changes Scoped**: Follow YAGNI/KISS — keep commits small, readable, and focused on one subsystem or bug fix.
3. **Preserve Drop-In Compatibility**: Keep the `.Firmware/shelf/` bind-mount layout and `shelf` / `shelf-audiod` / `shelf-musicd` / `shelf-video` runtime contract compatible unless a breaking change is explicitly discussed.
4. **Update Bilingual Docs When Relevant**: If you change IPC contracts, config files, design tokens, or build targets, update the corresponding English and Simplified Chinese docs under `docs/`.

## Non-Negotiable Engineering Rules

### 1. 64 MB RAM & Lifecycle Discipline
- **No Unbounded Widget Trees**: Lists of songs, artists, files, or photos must use fixed-size virtualized widget pools, never one LVGL widget per item.
- **No Large Resident `.bss` Buffers**: Allocate large temporary or view-scoped buffers on open and free them cleanly in the app's `destroy` callback.
- **Reuse `g_shelf_styles`**: Prefer the shared global static `lv_style_t` registry in `src/shelf_theme.h` over creating per-widget style allocations.
- **Zero Leaks Across Cycles**: Every `lv_timer_t`, `lv_anim_t`, heap allocation, and registered back handler created in `create` must be torn down in `destroy`.

### 2. Zero Idle Redraws
- Never call `lv_label_set_text()`, `lv_obj_invalidate()`, or `lv_bar_set_value()` unconditionally inside periodic ticks.
- Always compare against cached state before mutating an LVGL object so idle views (`Music WPS`, `Control Center`, `Clock`, `Home`) produce **0 idle flushes**.

### 3. Tactile Acoustic Material & RGB565 Craft
- Follow the color tokens, 4/8 px spacing grid, and `>= 48×48 px` touch targets defined in [docs/DESIGN_SYSTEM.md](docs/DESIGN_SYSTEM.md).
- **No Vertical Gradients or Drop Shadows**: Avoid 16-bit banding and expensive software blur fills on standard UI chrome.
- **Opaque Selection Tints**: Use pre-mixed opaque row highlights (e.g., `0xFDF2EE` / `0xECF6F4`) instead of semi-transparent overlays on rounded cards to prevent RGB565 corner-clip seams.
- **Dithered Bitmaps**: Route scaled artwork/photos through `shelf_image.c` so bilinear resampling and 4×4 Bayer RGB565 dithering are preserved.
- **Respect Safe Zones**: Keep interactive controls clear of the bottom Home bar (`y = 756..800`) and top edge pull-down zone (`y < 36`).

## Pre-PR Verification Checklist

Before opening a pull request, run the following checks on Linux / WSL:

### 1. Zero-Warning Build
```sh
make clean
make host
# If you have the mipsel-linux-musl toolchain installed:
make target
```
Ensure both `host` and (when available) `target` compile with zero warnings under `-Wall`.

### 2. 5-Cycle Memory, Leak & Idle-Flush Benchmark
```sh
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/shelf_bench bench 5
```
Verify the `BENCH_CYCLE` and `BENCH_SUMMARY` output:
- `objs`, `timers`, and `anims` remain flat across cycles `1` through `5` (`0` leaks).
- `RssAnon` stays lean (target `<= 3 MB`).
- `idle_flushes_music_wps=0 idle_flushes_drawer=0 idle_flushes_clock=0`.

### 3. Visual Screenshot Inspection
For any UI change, render the affected preview screens and inspect the resulting 480×800 images for clipping, alignment, touch-target clearance, and RGB565 artifacts:

```sh
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/shelf_out <target>
# Examples: all, drawer, eq, settings-peq, music-wps, music-artists, ime-cn, open:photos
```

### 4. Clean Repository Hygiene
- Never commit local build outputs (`build_host/`, `build_target/`), staged dependencies (`lvgl/`, `assets/fonts/`), runtime configs (`*.cfg`, `music.db`), raw framebuffer dumps (`*.raw`), or local machine paths.
- Keep `git status` clean of unintended untracked files before pushing.

## Pull Request Description

Include in your PR description:
- **What & Why**: Concise summary of the user-facing or engineering improvement.
- **Verification**: Paste the `BENCH_CYCLE` / `BENCH_SUMMARY` lines if memory, timers, or rendering were touched.
- **Screenshots**: Before/after 480×800 PNGs for any visual or layout change.
