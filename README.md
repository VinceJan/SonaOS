<div align="center">

<p>
  <img src="docs/images/hero-banner.png" width="100%" alt="SonaOS — Tactile Acoustic Hi-Fi OS for HiBy R1" />
</p>

# SonaOS

**Tactile Acoustic Hi-Fi OS & LVGL 9.5 Shell for HiBy R1**

<p>
  <img src="https://img.shields.io/badge/Target-HiBy%20R1%20480%C3%97800-1E1D1B?style=flat-square" alt="Target: HiBy R1 480x800" />
  <img src="https://img.shields.io/badge/UI-LVGL%209.5-C84B31?style=flat-square" alt="UI: LVGL 9.5" />
  <img src="https://img.shields.io/badge/Memory-64%20MB%20RAM-2A7B6F?style=flat-square" alt="Memory: 64 MB RAM" />
  <img src="https://img.shields.io/badge/Audio-Hi--Res%20%2B%2010--Band%20DSP-4A4640?style=flat-square" alt="Audio: Hi-Res + 10-Band DSP" />
</p>

<p>
  <strong>English</strong> | <a href="README.zh-CN.md">简体中文</a>
</p>

</div>

---

**SonaOS** ([`VinceJan/SonaOS`](https://github.com/VinceJan/SonaOS)) is a standalone, touch-first Hi-Fi music OS, launcher, and daily utility shell written in C on LVGL 9.5 for the **HiBy R1** (Ingenic MIPS32, 480×800 RGB565, 64 MB RAM, stock Linux 4.4.94 kernel).

Built with a ground-up **Tactile Acoustic Material** visual system, disciplined 64 MB RAM engineering (`2.56 MB` private anonymous RAM, `0` idle redraws), studio-grade 10-band DSP controls, and hardware-first Hi-Fi DAP ergonomics.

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
      <img src="docs/images/music_artists.png" width="190" alt="Artists & Pinyin Index" /><br />
      <sub><strong>Pinyin A–Z Scrubber</strong><br />Zero-heap index bar & floating Mini-Player</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/music_wps.png" width="190" alt="Warm Obsidian Now Playing" /><br />
      <sub><strong>Warm Obsidian WPS</strong><br />Live Signal Path telemetry & Sleep Timer</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="25%">
      <img src="docs/images/drawer.png" width="190" alt="Control Center" /><br />
      <sub><strong>Frosted Control Center</strong><br />8 DSP/output tiles, 24px sliders & Now Playing</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/eq.png" width="190" alt="10-Band Graphic EQ" /><br />
      <sub><strong>Studio 10-Band GEQ</strong><br />Bidirectional faders, 0 dB hairline & presets</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/photos.png" width="190" alt="Gallery Mosaic" /><br />
      <sub><strong>Frameless Gallery</strong><br />Aspect-fill 3-col grid & 4×4 Bayer dithering</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/images/ime_cn.png" width="190" alt="10-Column Mobile IME" /><br />
      <sub><strong>10-Column Mobile IME</strong><br />Chinese Pinyin & English QWERTY in Notes</sub>
    </td>
  </tr>
</table>
</div>

## Highlights

### Tactile Acoustic Material Design System
- **Dual-Mode Acoustic Surfaces**: Warm Alabaster daylight (`#F8F7F4` / `#FFFFFF`) for calm browsing and daily tools paired with Warm Obsidian (`#141312` / `#1E1D1B`) for immersive Now Playing, Gallery Viewer, and Lockscreen surfaces.
- **RGB565 Hardware Craft**: Engineered specifically for 16-bit displays — bilinear anti-aliased artwork resampling with **4×4 Bayer ordered RGB565 dithering** to eliminate banding, pre-mixed opaque selection tints to avoid corner-clip seams, and crisp flat elevation without muddy drop shadows.
- **Unified Component Kit (`shelf_ui_kit`)**: Shared global static `lv_style_t` registry, Material 3 switches, four tactile slider styles, consistent confirmation dialogs, edge-gesture navigation, and Material Symbols Outlined iconography.

### Flagship Hi-Fi Music Suite
- **Editorial Browse & Discovery**: 112px album-art Hero card with vector vinyl fallback, Favorite Artists, Recent Plays, and unified browse tabs (**Music / Artists / Library / Folders**) with a floating Porcelain Mini-Player.
- **Zero-Heap A–Z & Chinese Pinyin Fast-Scrubber**: Instant touch-drag alphabet jumping across Artists, Library, Albums, and Singers via a static lookup table with zero heap allocations.
- **Audiophile Playback UX**: Warm Obsidian Now Playing screen with swipe-down dismiss, continuous drag scrubbing, live **Audio Signal Path** telemetry pill & 3-node signal sheet, Sleep Timer (including end-of-track & 5-second fade-out), 1-tap library rescan with live progress, and track long-press sheet (*Play Next*, *Append to Queue*, *Track Info*).
- **Broad Lossless & Lossy Support**: Native playback for **FLAC, ALAC (M4A), WAV, AIFF/AIFC, MP3, AAC/HE-AAC, Ogg Vorbis, and Opus**, plus **CUE sheet** virtual tracks, ReplayGain, gapless same-rate transitions, session resume, embedded/sidecar cover art, and synced LRC / enhanced-LRC lyrics.

### Studio Audio DSP & Hi-Fi DAP Ergonomics
- **Three Mutually Exclusive Tone Engines**:
  - **10-Band Graphic EQ**: Bidirectional ±12 dB vertical faders with center-zero hairline snap, preset picker, and automatic headroom compensation.
  - **10-Band Parametric EQ (PEQ)**: Editable frequency (20 Hz–20 kHz), gain, Q, filter type (peaking / low-shelf / high-shelf), preamp, and live frequency response curve.
  - **10-Control Bipolar MSEB**: Cascaded studio tone shaper with center-zero tactile sliders.
- **Independent Acoustic Enhancement Chain**: Crossfeed (with interaural angle), Stereo Width, Fade In/Out, Haas Surround, Perceptual Bass harmonics, Acoustic Anti-fatigue, and a stereo-linked peak limiter.
- **Built for Pocket & Blind Operation**: Screen-off blind physical key controls, pocket **HOLD** lock, auto screen-off & idle shutdown, automatic pause on headphone/DAC disconnect with toast notification, per-output volume memory, ear-protection max volume cap & boot volume limit, plus **USB DAC** hotplug routing and **Bluetooth DAC** receiver mode.

### Complete Built-in Utilities
- **10-Column Mobile Chinese/English IME**: Compact QWERTY layout with Chinese Pinyin candidate bar, hidden empty slots, and cursor-safe editing across Notes, Music, and Settings search.
- **Daily Tools**: Notes (auto-save + manual save notifications), Calculator, Clock (Local Clock, Alarms, and background-ticking Timer), Files browser, frameless 3-column aspect-fill Gallery + Obsidian photo viewer with EXIF/file info, foreground MPEG-1 Video player, interactive Lockscreen with swipe-up unlock, and a Gaussian-blurred Frosted Control & Notification Center.

## 64 MB RAM Benchmarks

Measured with the built-in deterministic stress benchmark (`shelf_host <out> bench 5`), running **5 consecutive full cycles** across Launcher, Music (Browse + WPS + Queue), Control/Notification Center, Settings (EQ / PEQ / MSEB / Audio / Display / About), Calculator, Notes + IME, Clock + Timer, Files, Gallery + Viewer, Video, and Lockscreen:

| Metric | Verified Result | Notes |
| --- | --- | --- |
| **Private Anonymous RAM (`RssAnon`)** | **2.56 MB** | Steady state after 5 full multi-app cycles |
| **Resident Set Size (`VmRSS`)** | **12.86 MB** | Includes shared read-only `mmap` font pages (`ui.ttf`) |
| **Stripped Target Binary (`shelf`)** | **2.38 MB** | Static `mipsel-linux-musl` binary (`-O2`, no-pie) |
| **Memory / Object / Timer Leaks** | **0 / 0 / 0** | Zero delta across cycles 1 → 5 (`0` active anim leaks) |
| **Idle Frame Flushes** | **0 / 0 / 0 / 0** | Zero dirty-checked redraws across Music WPS / Drawer / Clock / Home |
| **Avg Active Frame Latency** | **135.4 µs** | Host direct-mode RGB565 frame render average |
| **Frosted Drawer Blur Open** | **4.95 ms** | Full-screen downsampled Gaussian blur snapshot + open |

> How SonaOS stays within 64 MB: a single shared read-only `mmap(MADV_RANDOM)` font engine across 8 font sizes, global static `lv_style_t` styles, fixed virtualized widget pools (Music, Queue, Files, Gallery), a bounded `<= 1.14 MB` Gallery LRU thumbnail cache, and lifecycle-scoped buffers with no oversized resident `.bss`.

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
