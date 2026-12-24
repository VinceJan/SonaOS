# Changelog

All notable changes to **SonaOS** (`VinceJan/SonaOS`) are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [2.0.0] - 2026-12-24

Initial **SonaOS** flagship release — a major visual, architectural, and Hi-Fi ergonomics overhaul built atop upstream [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf), while preserving 100% drop-in compatibility with `.Firmware/shelf/` and the `shelf` / `shelf-audiod` / `shelf-musicd` / `shelf-video` binaries.

### Added
- **Tactile Acoustic Material Design System (`src/shelf_theme.*`, `src/shelf_ui_kit.*`)**:
  - Unified Warm Alabaster daylight (`#F8F7F4`) and Warm Obsidian immersion (`#141312`) token system with global static `lv_style_t` registry.
  - Reusable LVGL 9.5 component kit: Material 3 switches, four slider variants (including center-zero snap), headers, cards, confirmation dialogs, toasts, and lightweight transitions.
  - Zero-heap Chinese Pinyin & A–Z fast-scrubber (`shelf_index_bar_t` + `shelf_pinyin_lut.inc`) across Music Artists, Library, Albums, and Singers.
- **Flagship Music v2 Experience**:
  - Editorial 112px album-cover Hero card with vector vinyl fallback.
  - Floating Porcelain Mini-Player across Browse tabs with continuous drag scrubbing and swipe-down WPS dismiss.
  - Live **Audio Signal Path** telemetry pill & 3-node signal sheet (`Format · Sample Rate · DSP/Bit-Perfect`).
  - Sleep Timer supporting fixed countdowns, *End of Track*, and 5-second fade-out.
  - 1-tap library rescan with live found-track progress, plus track long-press sheet (*Play Next*, *Append to Queue*, *Track Info*).
  - Smart marquee scrolling for long titles in Warm Obsidian WPS.
- **Hi-Fi DAP Blind-Operation & Safety Ergonomics**:
  - Screen-off blind physical key controls and pocket **HOLD** lock (`keys.cfg`).
  - Auto screen-off and idle power-off management (`power.cfg`), plus explicit Power confirm menu.
  - Automatic pause on headphone / USB DAC / BT disconnect with toast notification.
  - Per-output volume memory, ear-protection max volume cap, and safe boot volume limit.
  - Interactive Warm Obsidian Lockscreen with playback controls and true swipe-up unlock.
- **10-Column Mobile Chinese/English IME**:
  - Compact 10-column QWERTY layout with Chinese Pinyin candidate bar, hidden empty slots, cursor-safe Notes viewport resizing, and global search clear button.
- **Expanded Built-in Apps & Settings**:
  - Background-ticking Countdown Timer tab in Clock.
  - Frameless 3-column aspect-fill Gallery mosaic with deterministic sorting, clean relative paths, and Warm Obsidian photo viewer + info sheet.
  - Consumer-oriented Settings About page with collapsible technical details, Display settings page, and confirmation dialogs for Wi-Fi / Bluetooth / Alarm deletion.
- **Deterministic Benchmark Harness (`bench`)**:
  - Multi-cycle automated stress test measuring `RssAnon`, `VmRSS`, LVGL heap peak, object/timer/animation deltas, active frame latency percentiles, drawer blur open time, and idle redraw counts.

### Changed
- **64 MB RAM Optimization**:
  - Replaced per-size font file allocations with a single shared read-only `mmap(MADV_RANDOM)` mapping of `ui.ttf` across 8 font sizes with bounded glyph caches.
  - Tuned `lv_conf.h` and converted large static `.bss` buffers to lifecycle-scoped allocations (`-63%` `RssAnon` to `2.56 MB`, stripped target `shelf` binary reduced to `2.38 MB`, `0` leaks across 5 stress cycles).
  - Eliminated unnecessary periodic invalidations via dirty-checked ticks (`0 / 0 / 0 / 0` idle flushes across Music WPS, Drawer, Clock, and Home).
  - Bounded Gallery thumbnail LRU cache to `<= 1.14 MB` (24 slots).
- **RGB565 Display Craft**:
  - Upgraded artwork and photo resampling (`shelf_image.c`) to bilinear anti-aliasing with **4×4 Bayer ordered RGB565 dithering**.
  - Switched selected list row highlights to pre-mixed opaque tints (`0xFDF2EE` / `0xECF6F4`) to eliminate RGB565 corner-clip seams.
- **Shell, Control Center & DSP Polish**:
  - Clean 4+4 single-page Launcher with deduplicated Porcelain Dock and strict edge-gesture handling with per-view step-back callbacks.
  - Redesigned Frosted Control & Notification Center with 24px volume/brightness sliders, active Internal Output status tile, and real album-art Now Playing card.
  - Upgraded 10-band GEQ to bidirectional center-zero faders with preset picker; added muted OFF states across PEQ and FX controls.

### Fixed
- Eliminated object, timer, and animation leaks across repeated app open/close cycles.
- Fixed Notes text area clipping when the 10-column IME opens.
- Improved feedback states in Video and Files apps and cleaned up non-native Music style labels.

## [1.0.0] - Upstream Shelf Baseline

Baseline platform established by upstream [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf):
- HiBy R1 multi-boot stub (`stub/linuxrc`) and TF card `.Firmware/shelf/` bind-mount layout.
- Multi-process runtime split: `shelf` (LVGL 9.5 UI), `shelf-audiod` (tinyalsa + USB DAC + 10-band GEQ/PEQ/MSEB/FX DSP), `shelf-musicd` (library scanner, tagger, queue, ReplayGain, CUE, gapless playback, decoders for WAV/FLAC/MP3/Vorbis/AAC/Opus/ALAC/AIFF), and `shelf-video` (MPEG-1 PS + libmpeg2).
- Initial built-in app registry (`shelf_app_api.h`), Music, Settings, Calculator, Notes, Clock, Files, Gallery, Video, Wi-Fi, Bluetooth/BT DAC, USB OTG, and file-spool Notifications.
