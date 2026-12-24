<div align="center">

<p>
  <img src="docs/images/hero-banner.png" width="100%" alt="SonaOS — Tactile Acoustic Hi-Fi OS for HiBy R1" />
</p>

# SonaOS

**Tactile Acoustic Hi-Fi OS & LVGL 9.5 Shell for HiBy R1**

<p>
  <img src="https://img.shields.io/badge/Version-v3.0.0-C84B31?style=flat-square" alt="Version: v3.0.0" />
  <img src="https://img.shields.io/badge/Target-HiBy%20R1%20480%C3%97800-1E1D1B?style=flat-square" alt="Target: HiBy R1 480x800" />
  <img src="https://img.shields.io/badge/UI-LVGL%209.5-4A4640?style=flat-square" alt="UI: LVGL 9.5" />
  <img src="https://img.shields.io/badge/Memory-2.70%20MB%20RssAnon-2A7B6F?style=flat-square" alt="Memory: 2.70 MB RssAnon" />
  <img src="https://img.shields.io/badge/Themes-4%20Presets%20%2B%20Custom-6E2112?style=flat-square" alt="Themes: 4 Presets + Custom" />
</p>

<p>
  <strong>English</strong> | <a href="README.zh-CN.md">简体中文</a>
</p>

</div>

---

**SonaOS** ([`VinceJan/SonaOS`](https://github.com/VinceJan/SonaOS)) is a standalone, touch-first Hi-Fi music OS, launcher, and daily utility shell written in C on LVGL 9.5 for the **HiBy R1** (Ingenic MIPS32, 480×800 RGB565, 64 MB RAM, stock Linux 4.4.94 kernel).

Built with a runtime-switchable **Tactile Acoustic Material** theme engine (4 curated light/dark presets + 5 accents + TF-card `theme.cfg`), disciplined 64 MB RAM engineering (`2.70 MB` private anonymous RAM, `7.52 MB` `VmRSS`, `0` idle redraws), tactile spring-physics motion, studio-grade 10-band DSP controls, and hardened HiBy R1 framebuffer/evdev ergonomics.

> **Upstream & Drop-In Compatibility**: SonaOS evolved from upstream [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf) and remains **100% drop-in compatible** with the HiBy R1 `.Firmware/shelf/` multiboot hook and the `shelf` / `shelf-audiod` / `shelf-musicd` / `shelf-video` runtime binaries.

## Showcase

<div align="center">
<table>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/home.png" width="190" alt="Launcher Home" /><br />
      <sub><strong>Launcher & Porcelain Dock</strong><br />Warm Stone canvas, Matte Ceramic Squircles</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music.png" width="190" alt="Music Home" /><br />
      <sub><strong>Editorial Music Home</strong><br />112px cover Hero card, Favorites & Recents</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_artists.png" width="190" alt="2-Column Artist Album Grid" /><br />
      <sub><strong>2-Col Artist Album Grid</strong><br />Virtualized vinyl cards & Pinyin A–Z scrubber</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_wps.png" width="190" alt="Warm Obsidian Now Playing" /><br />
      <sub><strong>Warm Obsidian WPS</strong><br />Live Signal Path telemetry & Sleep Timer</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/dark_theme_page.png" width="190" alt="Runtime Theme Studio" /><br />
      <sub><strong>Runtime Theme Studio</strong><br />4 presets, 5 accents & custom <code>theme.cfg</code></sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/dark_drawer.png" width="190" alt="Obsidian Control Center" /><br />
      <sub><strong>Obsidian Control Center</strong><br />Dark frosted blur, 8 DSP tiles & Now Playing</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_artist_detail.png" width="190" alt="Artist Detail Albums Gallery" /><br />
      <sub><strong>Artist Detail & Albums</strong><br />Horizontal albums gallery & quick filter</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_hero_peek.png" width="190" alt="Hero Swipe-to-Peek Glass Preview" /><br />
      <sub><strong>Swipe-to-Peek Glass</strong><br />Q-spring frosted Next/Prev track preview</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/drawer.png" width="190" alt="Daylight Control Center" /><br />
      <sub><strong>Daylight Control Center</strong><br />Pull-down works inside every app</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/eq.png" width="190" alt="10-Band GEQ Drag Loupe" /><br />
      <sub><strong>Studio GEQ & Drag Loupe</strong><br />Finger-safe dB bubble & motorized reset</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/photos.png" width="190" alt="Gallery Mosaic" /><br />
      <sub><strong>Frameless Gallery</strong><br />Aspect-fill 3-col grid & 4×4 Bayer dithering</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/ime_cn.png" width="190" alt="10-Column Mobile IME" /><br />
      <sub><strong>10-Column Mobile IME</strong><br />Chinese Pinyin, keycap popup & Notes</sub>
    </td>
  </tr>
</table>
</div>

## Highlights

### Runtime Multi-Theme Engine (`shelf_theme`)
- **4 Curated Presets + 5 Accents**: Switch live between **Acoustic Daylight** (`daylight`), **Obsidian Night** (`obsidian`), **Deep Studio** (`studio`), and **Warm Paper** (`paper`), paired with 5 curated accents (*Terracotta*, *Teal*, *Amber*, *Indigo*, *Sage*).
- **Zero-Heap Live Re-Theming & Custom `theme.cfg`**: Every `SHELF_COL_*` token resolves through a single static active palette struct (`shelf_theme_active()`), rebinding `g_shelf_styles` and broadcasting to listeners with zero heap allocations. Drop overrides into `/opt/shelf/theme.cfg` on the TF card for custom palettes and adaptive drawer blur tints.
- **RGB565 Hardware Craft**: Engineered specifically for 16-bit displays — bilinear anti-aliased artwork resampling with **4×4 Bayer ordered RGB565 dithering**, pre-mixed opaque selection tints (`LV_OPA_COVER`) to eliminate corner-clip seams, and crisp flat elevation without drop shadows.

### Tactile Motion Physics & Global Edge Gestures
- **Global `indev->read_cb` Edge Gestures**: Top-edge Control Center pull-down works seamlessly inside **every app**; bottom-edge drag home bar features velocity/distance commit thresholds and an **IME-first guard** to prevent accidental exits while typing.
- **Unified Global Volume HUD**: Persistent single-instance top pill HUD triggered by physical keys or audio changes, displaying live volume, mute state, and the ear-protection max-volume cap tick with zero runtime allocations.
- **Q-Spring Swipe-Deck & Collapsible Chrome**: Drag horizontally on the Music Hero card, Mini-Player, Now Playing (WPS), Control Center media card, or Lockscreen to reveal frosted-glass Next/Prev track previews; collapsible floating search and breadcrumb headers tuck smoothly on scroll with tap-to-top reset; directional horizontal tab slides and Push/Pop transitions animate via `translate_x` (zero full-screen alpha layer overhead).
- **Finger-Safe Precision Loupes**: Floating value and keycap loupes (`shelf_drag_bubble_t`) keep dB readouts (GEQ/PEQ/MSEB), seek timestamps (WPS), volume/brightness percentages, and 3-inch IME keycaps clearly visible above your fingertip, paired with motorized EQ reset animations.

### First-Principles Modular Architecture & HiBy R1 Hardening
- **Service Bus & Modular App Splits**: Centralized `shelf_services` bus decouples apps from the shell with single-point `stat()`-cached IPC readers (`/tmp/shelfd.state`, `/tmp/shelf-audiod.state`) and fixed-size static background-tick / theme-listener registries. Music (`src/music/`, 6 files including a bounded `384 KB` 12-slot `128×128` RGB565 LRU cover cache) and Settings (`src/settings/`, 5 files) are cleanly split by domain.
- **HiBy R1 Target Framebuffer & Wake Hardening**: Eliminates cold-boot and wake half-black `/dev/fb0` frames by resetting bootloader pan offsets before LVGL init and synchronously flushing both front/back double buffers after `FB_BLANK_UNBLANK` while backlight is still `0`. Evdev wake draining suppresses touch carryover, while adaptive loop pacing (`8 ms` active / `16 ms` idle / `30 ms` sleep with `1.5 s` post-wake boost) keeps drags fluid and battery frugal.

### Flagship Hi-Fi Music Suite & Studio Audio DSP
- **Editorial Browse, 2-Column Artist Grid & Albums Gallery**: 112px album-art Hero card with vector vinyl fallback, 2-column virtualized Artist Album Grid, Artist Detail horizontal Albums Gallery with quick filter, zero-heap A–Z & Chinese Pinyin fast-scrubber, and a floating Mini-Player.
- **Audiophile Playback UX**: Warm Obsidian Now Playing screen with swipe-down dismiss, continuous drag scrubbing with time loupe, live **Audio Signal Path** telemetry pill & 3-node signal sheet, Sleep Timer (including end-of-track & 5-second fade-out), 1-tap live library rescan, and track long-press sheet (*Play Next*, *Append to Queue*, *Track Info*).
- **Broad Lossless & Lossy Support**: Native playback for **FLAC, ALAC (M4A), WAV, AIFF/AIFC, MP3, AAC/HE-AAC, Ogg Vorbis, and Opus**, plus **CUE sheet** virtual tracks, ReplayGain, gapless same-rate transitions, session resume, embedded/sidecar cover art, and synced LRC / enhanced-LRC lyrics.
- **Three Mutually Exclusive Tone Engines + Acoustic Chain**: **10-Band Graphic EQ** (bidirectional ±12 dB faders, drag loupe, motorized reset), **10-Band Parametric EQ (PEQ)** (freq/gain/Q/type + live response curve), **10-Control Bipolar MSEB**, plus independent Crossfeed, Stereo Width, Fade In/Out, Haas Surround, Perceptual Bass, Acoustic Anti-fatigue, and stereo-linked peak limiter.
- **Built for Pocket & Blind Operation**: Screen-off physical key controls, pocket **HOLD** lock, auto screen-off & idle shutdown, automatic pause on headphone/DAC/BT disconnect, per-output volume memory, ear-protection max volume cap & boot volume limit, **USB DAC** hotplug routing, and **Bluetooth DAC** receiver mode.

### Complete Built-in Utilities
- **10-Column Mobile Chinese/English IME**: Compact QWERTY layout with keycap popup loupe, Chinese Pinyin candidate bar, hidden empty slots, and cursor-safe editing across Notes, Music, and Settings search.
- **Daily Tools**: Notes (auto-save + manual save notifications), Calculator, Clock (Local Clock, Alarms, and background-ticking Timer), Files browser with collapsible breadcrumb bar, frameless 3-column aspect-fill Gallery + Obsidian photo viewer with EXIF/file info, foreground MPEG-1 Video player, interactive Lockscreen with swipe-up unlock & swipe-deck controls, and an adaptive-tint Frosted Control & Notification Center.

## 64 MB RAM Benchmarks

Measured with the built-in deterministic stress benchmark (`shelf_host <out> bench 5`), running **5 consecutive full cycles** across Launcher, Music (Home + 2-Col Artists + Detail + WPS + Queue), Control/Notification Center, Settings (Theme Studio / EQ / PEQ / MSEB / Audio / Display / About), Calculator, Notes + IME, Clock + Timer, Files, Gallery + Viewer, Video, and Lockscreen:

| Metric | Verified Result (v3.0.0) | Notes |
| --- | --- | --- |
| **Private Anonymous RAM (`RssAnon`)** | **2.70 MB** | Steady state after 5 full multi-app cycles |
| **Resident Set Size (`VmRSS`)** | **7.52 MB** | Includes shared read-only `mmap` font pages (`ui.ttf`) |
| **Memory / Object / Timer Leaks** | **0 / 0 / 0** | Zero delta across cycles 1 → 5 (`0` active anim leaks) |
| **Idle Frame Flushes** | **0 / 0 / 0 / 0** | Zero dirty-checked redraws across Music WPS / Drawer / Clock / Home |
| **Active Frame Latency** | **1.59 ms avg / 2 µs p50** | Host direct-mode RGB565 frame render latency |

> How SonaOS stays within 64 MB: a single shared read-only `mmap(MADV_RANDOM)` font engine across 8 font sizes, zero-heap runtime-rebound static `lv_style_t` styles, `stat()`-cached IPC snapshots, fixed virtualized widget pools (Music, Artists 2-Col Grid, Queue, Files, Gallery), bounded LRU thumbnail caches (`384 KB` Music covers + `<= 1.14 MB` Gallery tiles), and lifecycle-scoped buffers with no oversized resident `.bss`.

## Architecture Snapshot

```mermaid
flowchart LR
    subgraph Card["TF Card (.Firmware/shelf/ -> /opt/shelf)"]
        CFG["Configs & Cache<br/>(music.db, *.cfg, data/)"]
        MEDIA["Media & Assets<br/>(music/, Pictures/, assets/)"]
    end

    subgraph Runtime["SonaOS Runtime on HiBy R1 (Linux 4.4.94, 64 MB RAM)"]
        UI["shelf<br/>(LVGL 9.5 UI Shell & Apps)"]
        MUSICD["shelf-musicd<br/>(Scanner, Queue, Multi-Format Decoders)"]
        AUDIOD["shelf-audiod<br/>(10-Band DSP, Mixer, tinyalsa / USB DAC)"]
        VIDEOD["shelf-video<br/>(MPEG-1 PS Demux & libmpeg2)"]
    end

    UI <-->|"/tmp/shelfd.fifo<br/>/tmp/shelfd.state, .list"| MUSICD
    UI <-->|"/tmp/shelf-audiod.ctl<br/>/tmp/shelf-audiod.state, .eq"| AUDIOD
    MUSICD -->|"PCM S16_LE<br/>(/tmp/shelf-audiod.pcm)"| AUDIOD
    UI -.->|"Foreground handoff"| VIDEOD
    VIDEOD -.->|"PCM audio"| AUDIOD
    AUDIOD -->|"tinyalsa"| HW["Internal Codec / USB DAC / BT"]
    Card -.->|"Bind mount"| Runtime
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the complete IPC protocol, process lifecycle, config file schema, and memory budget breakdown.

## Quick Start & Build

### 1. Stage External Dependencies
Clone the repository, initialize the `cJSON` submodule, and place **LVGL v9.5.0** and your UI font in the expected paths (both are intentionally untracked):

```sh
git clone https://github.com/VinceJan/SonaOS.git
cd SonaOS
git submodule update --init src/cjson

# Place LVGL v9.5.0 (with framebuffer/evdev support) at ./lvgl/
# Place a Noto Sans CJK TTF subset at ./assets/fonts/ui.ttf
```

### 2. Host Preview & Stress Benchmark
Build the host preview UI, null-sink daemons, and video player on Linux (or WSL):

```sh
make host
```

Render RGB565 preview captures (480×800 `.raw`) against a local preview root containing `apps/`, `assets/`, `music/`, and `Pictures/`:

```sh
# Render default screens (home, page2, music)
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out all

# Render a specific screen (e.g. drawer, eq, music-wps, ime-cn, settings-peq)
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out music-wps

# Run the 5-cycle RAM, leak, latency, and idle-flush benchmark
SHELF_ROOT=/path/to/preview_root ./build_host/shelf_host /tmp/out bench 5
```

### 3. Cross-Compile for HiBy R1 (`mipsel-linux-musl`)
With the `mipsel-linux-musl` cross-toolchain installed (override `CROSS=` if not at `/opt/compas-tc/mipsel-linux-musl-cross/bin/mipsel-linux-musl-`):

```sh
make target
# Outputs in build_target/: shelf, shelf-audiod, shelf-musicd, shelf-video
# Copy directly into your TF card's .Firmware/shelf/ directory (100% hook-compatible)

# Optional QEMU test binaries (null audio sink) & standalone MPEG-1 probe
make test-daemon
make video-test
```

For full setup instructions, asset generation scripts, and built-in app development, see [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Documentation

| Topic | English | 简体中文 |
| --- | --- | --- |
| **System Architecture & 64 MB RAM Guide** | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | [docs/ARCHITECTURE.zh-CN.md](docs/ARCHITECTURE.zh-CN.md) |
| **Tactile Acoustic Design System** | [docs/DESIGN_SYSTEM.md](docs/DESIGN_SYSTEM.md) | [docs/DESIGN_SYSTEM.zh-CN.md](docs/DESIGN_SYSTEM.zh-CN.md) |
| **Development & App Authoring Guide** | [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | [docs/DEVELOPMENT.zh-CN.md](docs/DEVELOPMENT.zh-CN.md) |
| **Release History** | [CHANGELOG.md](CHANGELOG.md) | [CHANGELOG.md](CHANGELOG.md) |
| **Contributing Guidelines** | [CONTRIBUTING.md](CONTRIBUTING.md) | [CONTRIBUTING.md](CONTRIBUTING.md) |

## Credits, Upstream & Licensing

- **Upstream Foundation**: SonaOS evolved from [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf), which established the HiBy R1 multi-boot stub, audio/music daemon split, decoder integration, and core LVGL shell. All binary names (`shelf`, `shelf-audiod`, `shelf-musicd`, `shelf-video`) and `.Firmware/shelf/` card paths are preserved for seamless drop-in compatibility.
- **UI Framework & Iconography**: Powered by [LVGL v9.5.0](https://lvgl.io/) (MIT) and Google [Material Symbols / Material Icons](https://fonts.google.com/icons) (Apache-2.0, see `assets/icons-src/LICENSE`).
- **Vendored Libraries & Codecs**: `src/cjson` (MIT), `third_party/dr_libs` (MIT-0 / Public Domain), `third_party/stb_vorbis` (MIT / Public Domain), `third_party/alac` (MIT), `third_party/tinyalsa` (BSD-3-Clause), `third_party/faad2` (GPLv2), `third_party/opus`, `third_party/libogg`, `third_party/opusfile` (BSD-3-Clause), `third_party/libmpeg2` (GPLv2), `third_party/dbus` (AFL-2.1 / GPLv2), and `third_party/jpeg` (IJG).
- **Licensing Notice**: Upstream [`VangerXiao/shelf`](https://github.com/VangerXiao/shelf) does not include a repository-wide root license file; SonaOS does not invent a separate root license. Please consult the upstream repository and the individual license files inside `third_party/` and `assets/icons-src/` before redistribution.
