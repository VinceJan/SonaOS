# Changelog

All notable changes to **SonaOS** (`VinceJan/SonaOS`) are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [3.0.1] - 2026-12-24

Comprehensive connectivity, audio/playback, and runtime reliability hardening release verified with **34/34 live dual-daemon E2E checks**, **9 unit test suites**, and **`bench 5`** (0 leaks, 0 idle flushes, `2.69 MB` `RssAnon`).

### Fixed
- **Wi-Fi, Bluetooth, USB OTG & USB DAC Connectivity (`stub/linuxrc.c`, `src/shelf_net.*`, `src/shelf_wifi.c`, `src/shelf_bt.c`, `src/shelf_bt_avrcp.*`, `src/shelf_otg.c`, `src/shelf_aout_tinyalsa.c`, `src/shelf_audiod.c`)**:
  - **PID 1 & Radio Lifecycle**: Reap all reparented child daemons in `linuxrc` to eliminate zombie processes; bind `/run` ↔ `/var/run`, populate `/var/lib/dbus/machine-id`, filter zombie processes in `shelf_net.c`, serialize combo-chip radio ops with `shelf_net_radio_lock()`, close inherited FDs `>= 3` in spawned children, and extend AIC8800/CYWDHD firmware load timeouts (`20s`/`15s`).
  - **Wi-Fi**: Dual `/var/run` & `/run` `wpa_supplicant` socket probing with `PING`/`PONG` liveness check and stale socket cleanup; full `udhcpc` DHCP lifecycle (restart on association/SSID change, periodic retry, IP cleanup on disconnect + `SIOCGIFADDR` fallback); fixed `parse_saved()` `[CURRENT]` detection, `ADD_NETWORK` parsing, passphrase validation (8–63 chars / 64 hex), and failed-network recovery.
  - **Bluetooth, BT DAC & AVRCP**: Built-in D-Bus `org.bluez.Agent1` (`NoInputNoOutput`) with auto re-registration; BR/EDR discovery & Classic `Class` filtering; direct D-Bus adapter/device control with BlueALSA readiness check; fixed `bluealsa-aplay` (`bluealsactl soft-volume` instead of unsupported `--volume=software`, rollback on start failure); fixed OBEX cover header (`out[0] = id`) and double `take_phone_cmd()`; wired remote BT headset disconnect into `shelf-audiod` auto-pause.
  - **USB OTG & USB DAC**: Fixed `mount(2)` VFS flags, FAT BPB / ext2/3/4 support, UDC unbinding before `NormalDRP`, and sysfs `major:minor` node reconciliation for `/dev/snd/*` and `/dev/sd*`; fixed `resample_and_write()` unsigned underflow; hardened `shelf_audiod.c` (`FD_CLOEXEC`, bounded `bt_output_close()` kill/reap, immediate USB DAC write-failure auto-pause, `hci0` boot-fallback guard) while preserving all SonaOS per-output volume, ear-cap, and telemetry features.
- **Playback, Tags, Lyrics, Keys, Battery, Calculator & Video (`src/shelf_music.c`, `src/shelf_tags.c`, `src/shelf_embedded.c`, `src/shelf_battery.c`, `src/shelf_keys.c`, `src/calculator_engine.c`, `src/video/shelf_video_main.c`)**:
  - Serialized concurrent `shelf-musicd` state/config file writes with `d->io_lock`; fixed AIFF trailing-chunk static, gapless failure retry loop, `play_path` shuffle invalidation, `rescan` empty/deleted-track edge cases, manual stop/clear disarming `SLEEP_TRACK`, strict integer parsing on FIFO commands, and live mid-track ReplayGain updates.
  - Fixed `id3_txxx()` 1-byte stack overflow & UTF-16 BOM handling, ID3v2-prefixed FLAC tags, 4-byte MP4 `trkn`/`disk` atoms, UTF-8 SYLT synced lyrics & empty interlude lines, and FLAC comment block cap.
  - Fixed `shelf_battery.c` early `break` missing external power; fixed volume-key double-tap, `tap=none` double-tap reachability, and double-tap+hold repeat; fixed Calculator unary `-` after `*`/`/` and scientific notation chaining (`1e+12+1`); fixed Video pause-resume clean frame restoration, `audio_thread` FD leak & EOF hang.
- **SonaOS v3 UI & Lifecycle Hardening (`src/app_settings.c`, `src/settings/*`, `src/shelf_music_ui.c`, `src/music/*`, `src/app_clock.c`, `src/app_files.c`, `src/shelf_ui.c`)**:
  - Replaced single `back_page` in Settings with a 6-deep `back_stack` (fixes `System -> Display -> Theme` back loop); replaced ephemeral folder index in `music_browse.c` with path matching (fixes OOB read after rescan); fixed `music_cover.c` dangling `lv_image` pointers on active buffer free & LRU eviction (`LRU_MAX_BINDINGS = 16`); fixed 17 KB BT cover pixel leak & missing BT device name refresh in `settings_connect.c`; fixed empty/shrunk library reload in `shelf_music_ui.c`, `app_clock.c` tab-switch animation UAF, `settings_audio.c` volume slider cap clamp, and Wi-Fi/BT/OTG UI status contracts.

## [3.0.0] - 2026-12-24

Major **SonaOS v3.0.0** architecture, multi-theme, tactile motion, and HiBy R1 hardware-hardening release.

### Added
- **Runtime-Switchable Theme Engine (`src/shelf_theme.*`)**:
  - 4 curated presets: **Acoustic Daylight** (`daylight`), **Obsidian Night** (`obsidian`), **Deep Studio** (`studio`), and **Warm Paper** (`paper`).
  - 5 curated accents (*Terracotta*, *Teal*, *Amber*, *Indigo*, *Sage*) with automatic light/dark container and opaque selection tint derivation.
  - TF-card user override file (`/opt/shelf/theme.cfg`) supporting per-token hex colors, dark-mode flag, and adaptive drawer blur tint/darken settings, with live zero-heap re-theming and Settings **Theme Studio** (`PAGE_THEME`) preview & reset UI.
- **First-Principles Service Bus (`src/shelf_services.*`)**:
  - Decouples built-in apps from `shelf_ui.c` via registered shell operations (`toast`, `volume_hud`, `screen_off`, `open_app`, `open_settings`), single-slot back handler, and fixed-size zero-heap static registries for background ticks (`SHELF_SVC_MAX_BG_TICKS = 8`) and theme change listeners (`SHELF_SVC_MAX_THEME_CBS = 16`).
  - Single-point `stat()`-cached IPC readers (`shelf_svc_music_state()`, `shelf_svc_audio_state()`) avoiding redundant `/tmp/shelfd.state` and `/tmp/shelf-audiod.state` parses.
- **2-Column Artist Album Grid & Artist Detail Albums Gallery (`src/music/`)**:
  - Virtualized 2-column Artist Album Grid (`MUSIC_ARTIST_POOL_SIZE = 10` slots) backed by a bounded 12-slot `128×128` RGB565 LRU cover cache (`384 KB` max).
  - Artist Detail view featuring a horizontal Albums Gallery (up to 24 albums) with tap-to-filter and long-press play.
- **Tactile Motion Physics & Precision Loupes (`src/shelf_ui_kit.*`)**:
  - Interactive **Swipe-Deck (`shelf_swipe_deck_t`)** with Q-spring rubber-banding and frosted-glass Next/Prev track previews across Music Hero card, Mini-Player, Now Playing (WPS), Control Center media card, and Lockscreen.
  - **Collapsible Floating Headers (`shelf_collapsible_header_t`)** for search bars and breadcrumb trails with pinned top apron, hairline cue, and tap-to-scroll-top.
  - Directional sibling tab slides (`shelf_anim_page_slide()`) and Push/Pop transitions (`shelf_anim_push_in()` / `shelf_anim_pop_out()`) using `translate_x` with zero full-screen alpha layers.
  - Finger-safe **Floating Value & Keycap Loupes (`shelf_drag_bubble_t`)** for GEQ/PEQ/MSEB dB readouts, WPS seek time, volume/brightness sliders, and 3-inch IME keycap popups, plus motorized EQ reset animation.
- **Global Edge Gestures & Unified Volume HUD (`src/shelf_ui.c`)**:
  - Global `indev->read_cb` pointer hook enabling top-edge Control Center pull-down from inside **every app**.
  - Zero-misoperation bottom-edge drag home bar (`EDGE_BOTTOM_DRAG_Y = 770`) with distance/velocity commit thresholds and an IME-first guard.
  - Single-instance persistent top **Global Volume HUD** pill (`312×54`) with mute indicator and ear-protection max-volume cap marker (0 runtime allocs, 0 timers).

### Changed
- **Modular Source Architecture**:
  - Split monolithic Music UI into 6 focused modules under `src/music/` (`music_internal.h`, `music_cover.c`, `music_home.c`, `music_browse.c`, `music_wps.c`, `music_queue.c`) coordinated by `src/shelf_music_ui.c`.
  - Split monolithic Settings app into 5 focused modules (`src/app_settings.c` + `src/settings/{settings_internal.h,settings_audio.c,settings_connect.c,settings_system.c}`).
- **Adaptive Frosted Control Center**:
  - Drawer blur tint and darkening now follow active theme palette parameters (`blur_tint_rgb`, `blur_tint_pct`, `blur_darken_pct`) for seamless Daylight and Obsidian/Studio rendering.
- **64 MB RAM Benchmark (v3.0.0 `bench 5`)**:
  - Verified `2.70 MB` `RssAnon`, `7.52 MB` `VmRSS`, `0 / 0 / 0` memory/object/timer leaks (`0` active anim leaks), `0 / 0 / 0 / 0` idle flushes, and `1.59 ms` avg / `2 µs` p50 frame latency across 5 full multi-app cycles.

### Fixed
- **HiBy R1 Target Framebuffer & Wake Hardening (`src/main_target.c`, `src/shelf_power.c`)**:
  - Added cold-boot `/dev/fb0` pan-offset reset (`FBIOPAN_DISPLAY`) and synchronous double-buffer front/back flush before entering the event loop to eliminate cold-boot half-black or residual splash frames.
  - Added post-`FB_BLANK_UNBLANK` synchronous double-buffer flush while backlight is still `0` in `shelf_power.c` so waking from sleep never flashes stale or half-black panels.
  - Added evdev input draining on boot and wake transitions plus press carryover suppression (`lv_indev_wait_release()`), paired with adaptive main-loop pacing (`8 ms` active drag/anim, `16 ms` idle, `30 ms` sleep, `1.5 s` post-wake boost).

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
