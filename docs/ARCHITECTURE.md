[← Back to README](../README.md) · **English** | [简体中文](ARCHITECTURE.zh-CN.md)

# SonaOS System Architecture

**SonaOS** is a Tactile Acoustic Hi-Fi OS, phone-style launcher, and multi-process audio/media runtime for the **HiBy R1** portable audio player (Ingenic MIPS32r2, 480×800 RGB565 capacitive touchscreen, ~64 MB RAM, stock Linux 4.4.94 kernel and hardware drivers).

> **Upstream Compatibility Note**: SonaOS evolved from upstream `VangerXiao/shelf` and preserves 100% drop-in compatibility with the HiBy R1 `.Firmware/shelf/` multi-boot hook. On-disk paths (`/opt/shelf`), binary names (`shelf`, `shelf-audiod`, `shelf-musicd`, `shelf-video`), IPC sockets, and C symbols (`SHELF_*` / `shelf_*`) intentionally retain the `shelf` prefix.

This document describes the runtime topology, boot sequence, inter-process communication (IPC) protocols, persistent configuration formats, 64 MB RAM engineering architecture, and source module map.

---

## 1. Runtime Topology & Boot Flow

Shelf runs inside a minimal chroot mounted by the device's multi-boot hook (`S20switch`). All mutable binaries, assets, apps, configurations, and user libraries live on the TF card so updates never require flashing internal NAND or rebuilding the system image.

### TF Card to Runtime Mount Mapping

| TF Card Path (`.Firmware/shelf/`) | Runtime Path | Role |
| :--- | :--- | :--- |
| `rootfs.squashfs` (~53 KB) | `/` | Read-only minimal root containing `/linuxrc` and mountpoint stubs |
| `.Firmware/shelf/` | `/opt/shelf` | Bind-mounted Shelf root (`$SHELF_ROOT` on device) |
| `.Firmware/shelf/data/` | `/usr/data` | Bind-mounted writable persistence for Wi-Fi, BlueZ pairings, D-Bus, notifications, and app data (keeps internal NAND untouched) |
| `/dev/mmcblk0p1` (exFAT/vFAT) | `/card` | Full TF card mount for user music/photos/videos and next-boot marker |
| `tmpfs` | `/tmp`, `/run` | Writable volatile runtime for executable copies, Unix sockets, FIFOs, state snapshots, D-Bus, and `wpa_supplicant` |

### Boot Sequence (`stub/linuxrc.c`)

1. **Mount Volatile Filesystems**: Mounts `tmpfs` on `/tmp` (`mode=1777`) and `/run` (`mode=0755`), prepares `/run/dbus`, `/run/wpa_supplicant`, `/tmp/dbus`, `/tmp/mnt`, and writes a deterministic `/tmp/dbus/machine-id`.
2. **Bind Persistent Storage**: Creates `/opt/shelf/data/{bluetooth,dbus,wifi}` and bind-mounts `/opt/shelf/data` over `/usr/data`. Mounts `/dev/mmcblk0p1` at `/card` (trying `exfat` then `vfat`).
3. **Stage Binaries to RAM**: Because the TF card is FAT/exFAT and cannot reliably execute binaries in place, `linuxrc` copies executables from `/opt/shelf/<bin>` into `/tmp/<bin>` (`chmod 0755`).
4. **Spawn Background Daemons**: Starts `shelf-audiod` first, then `shelf-musicd`, redirecting each daemon's `stdout`/`stderr` to `/opt/shelf/<name>.log`. Both daemons outlive the foreground UI.
5. **Execute Foreground Shell & Crash Fail-Safe**: Copies and `fork`/`exec`s `/tmp/shelf` (logging to `/opt/shelf/shelf.log`) and blocks on `waitpid()`. If `shelf` ever exits unexpectedly, `linuxrc` writes `stock\n` to `/boot_target.txt`, calls `sync()`, and reboots back into stock HiByOS so the device is never stranded on a frozen frame.

### Four-Process Architecture

| Process | Binary | Lifecycle | Responsibilities |
| :--- | :--- | :--- | :--- |
| **UI Shell** | `shelf` | Foreground (`linuxrc` supervised) | LVGL 9.5 compositor, Home launcher, Control Center & Notifications drawer, Lockscreen, Pinyin IME, physical keys/power/battery/Wi-Fi/BT/OTG managers, and all built-in in-process apps |
| **Audio Service** | `shelf-audiod` | Persistent daemon | Hardware output routing (`internal` TinyALSA codec, `usb_dac`, `bluetooth`), per-route volume persistence, volume protection caps, system-wide DSP/EQ/PEQ/MSEB/FX chain, single-active PCM stream arbiter, and disconnect auto-pause |
| **Music Service** | `shelf-musicd` | Persistent daemon | Media library scanner (`music.db`), multi-format audio decoders, gapless playback, ReplayGain, independent queue, sleep timer with 5 s fade-out, and background live rescan |
| **Video Player** | `shelf-video` | On-demand foreground child | Forked by `shelf_video_launch()` after stopping `shelf-musicd`; decodes MPEG-1 Program Streams (`libmpeg2` + `dr_mp3`), renders 90°-rotated RGB565 frames directly to `/dev/fb0`, and streams audio PCM to `shelf-audiod` (`app=video`) |

### System Architecture Diagram

```mermaid
flowchart TD
    subgraph Storage["TF Card (.Firmware/shelf/ -> /opt/shelf)"]
        CFG["Configs (*.cfg, artist_exceptions.txt)"]
        ASSETS["assets/ (ui.ttf, icons/) & apps/"]
        MEDIA["music/, Pictures/, Videos/, music.db"]
        DATA["data/ (notify/, notes/, bluetooth/, wifi/)"]
    end

    INIT["stub/linuxrc (PID 1 in chroot)"] -->|"copies & starts"| AUDIOD["shelf-audiod (System Audio & DSP)"]
    INIT -->|"copies & starts"| MUSICD["shelf-musicd (Library & Decoders)"]
    INIT -->|"copies & supervises"| UI["shelf (LVGL 9.5 UI Shell & Built-in Apps)"]

    UI -->|"fork/exec on demand"| VIDEO["shelf-video (MPEG-1 Direct fb0 Player)"]

    UI <-->|"Unix Socket: /tmp/shelf-audiod.ctl"| AUDIOD
    AUDIOD -->|"Atomic Snapshot: .state & .eq"| UI

    UI -->|"FIFO: /tmp/shelfd.fifo"| MUSICD
    MUSICD -->|"Atomic Snapshot: .state, .list, .queue"| UI
    MUSICD -->|"Unix Socket: /tmp/shelf-audiod.pcm (s16le)"| AUDIOD
    VIDEO -->|"Unix Socket: /tmp/shelf-audiod.pcm (s16le)"| AUDIOD
    AUDIOD -.->|"Auto-pause on unplug: pause -> /tmp/shelfd.fifo"| MUSICD

    UI <-->|"Direct Read/Write"| ASSETS
    UI <-->|"Direct Read/Write"| DATA
    AUDIOD <-->|"audio.cfg, output.cfg"| CFG
    MUSICD <-->|"music.cfg, music.db"| MEDIA

    UI -->|"Direct Double-Buffer Pan"| FB["/dev/fb0 (480x800 RGB565)"]
    VIDEO -->|"Direct Rotated Blit"| FB
    EV["/dev/input/event* (Touch & Keys)"] --> UI
    AUDIOD -->|"TinyALSA / USB Audio / BlueZ"| HW_AUDIO["DAC / Headphones / BT"]
```

---

## 2. IPC Flows & Sequence Diagram

The following sequence illustrates playback startup, real-time DSP parameter changes from Settings, and hardware-triggered disconnect auto-pause:

```mermaid
sequenceDiagram
    participant UI as "shelf (UI Shell)"
    participant MD as "shelf-musicd"
    participant AD as "shelf-audiod"
    participant HW as "Audio Output / Jack"

    UI->>MD: write "play 3\n" -> /tmp/shelfd.fifo
    MD->>AD: connect /tmp/shelf-audiod.pcm ("v1 open rate=44100 channels=2 format=s16le app=music priority=10")
    AD-->>MD: "ok stream=1 period=1024"
    AD->>HW: open output (internal / usb_dac / bluetooth)
    loop Every 1024-frame period
        MD->>AD: stream interleaved s16le PCM frames
        AD->>AD: shelf_dsp_process() + volume/mute gain
        AD->>HW: shelf_aout_write()
    end
    MD-->>UI: atomic rename /tmp/shelfd.state (250 ms)

    Note over UI,AD: Real-time DSP tuning from Settings
    UI->>AD: "v1 peq band 2 250 3.5 1.2 0\n" -> /tmp/shelf-audiod.ctl
    AD->>AD: shelf_dsp_configure() + write /tmp/shelf-audiod.eq
    AD-->>UI: "ok"
    AD-->>UI: atomic rename /tmp/shelf-audiod.state (dsp_active=1)

    Note over HW,UI: Headphone / USB DAC / Bluetooth Unplug
    HW-->>AD: jack/USB/BT disconnect detected
    AD->>AD: disconnect_seq++, disconnect_reason="headphone"
    alt auto_pause_disconnect == 1 and music playing
        AD->>MD: write "pause\n" -> /tmp/shelfd.fifo
        MD->>MD: transition state -> paused
    end
    AD-->>UI: atomic rename /tmp/shelf-audiod.state (new disconnect_seq)
    UI->>UI: detect disconnect_seq change -> show toast
```

---

## 3. Complete IPC & Persistence Reference

### 3.1 System Audio Service (`shelf-audiod`)

Defined in `src/shelf_audioc.h` and implemented in `src/shelf_audiod.c`.

| Path | Mechanism | Purpose |
| :--- | :--- | :--- |
| `/tmp/shelf-audiod.ctl` | Unix `SOCK_STREAM` | Line-oriented request/reply control channel (`v1 <command>\n` → `ok ...` or `err ...`) |
| `/tmp/shelf-audiod.pcm` | Unix `SOCK_STREAM` | Single-active PCM ingress: handshake line `v1 open rate=<Hz> channels=2 format=s16le app=<id> priority=<int>\n`, followed by raw interleaved `int16_t` stereo frames (`PERIOD_FRAMES=1024`). Higher priority or matching `app` preempts the active stream; otherwise returns `err busy`. |
| `/tmp/shelf-audiod.state` | Atomic snapshot (`.tmp` + `rename`) | Rewritten on every state change and every 500 ms; parsed by `shelf_audioc_read_state()` |
| `/tmp/shelf-audiod.eq` | Atomic snapshot | Mirror of `shelf_eq_config_t` written immediately on every EQ/DSP change for Settings UI |

#### Control Socket Commands (`/tmp/shelf-audiod.ctl`)

All requests are prefixed with `v1 `:

| Command | Arguments / Range | Effect |
| :--- | :--- | :--- |
| `get_status` | — | Returns compact inline status (`version`, `volume`, `muted`, `output`, `usb_dac`, `eq_enabled`, `eq_preset`, `streaming`, `rate`, `source`) |
| `set_volume <0..100>` | Clamped to `[0, max_volume]` | Updates active route volume (hardware codec gain on `internal`, dB-curved software gain on `usb_dac`/`bluetooth`) and marks `output.cfg` dirty |
| `set_max_volume <50..100>` | Ear-protection ceiling | Updates `max_volume`, clamps current volume immediately if above cap |
| `set_boot_volume_limit <0\|20..80>` | `0` disables startup cap | Caps initial volume on next `shelf-audiod` boot |
| `set_auto_pause <0\|1>` | Boolean (default `1`) | Toggles automatic `pause` sent to `/tmp/shelfd.fifo` on headphone / USB DAC / BT disconnect |
| `output_disconnected <reason>` | `headphone` \| `usb_dac` \| `bluetooth` | Increments `disconnect_seq`, records `disconnect_reason`, triggers auto-pause (and `internal` fallback for BT) |
| `set_mute <0\|1>` | Boolean | Global mute toggle |
| `set_output <route>` | `internal` \| `usb_dac` \| `bluetooth` | Retargets live output (swaps route volume and reopens PCM device cleanly if streaming) |
| `eq <subcmd>` | `on` \| `off` \| `preset <0..7>` \| `band <0..9> <-12..12>` \| `reset` | Controls 10-band ISO graphic EQ (`31..16000 Hz`) |
| `tone [mode] <mode>` | `graphic` (`eq`) \| `peq` \| `mseb` | Selects active tone-shaping engine |
| `peq <subcmd>` | `on` \| `off` \| `preamp <-12..12>` \| `band <0..9> <freq> <gain> <q> <type>` \| `reset` | Controls 10-band parametric EQ (`type`: `0=peak`, `1=low_shelf`, `2=high_shelf`) |
| `mseb <subcmd>` | `on` \| `off` \| `<0..9> <-100..100>` \| `reset` | Controls 10-slider MSEB tone shaper |
| `width <on\|off\|0.0..2.0>` | Stereo width (`1.0` neutral) | Controls mid/side stereo width |
| `crossfeed <on\|off\|0..100\|angle 0\|30\|45\|60\|90>` | Headphone crossfeed | Controls crossfeed mix and virtual speaker angle |
| `bass <on\|off\|0..100>` | Perceptual bass | Controls low-frequency perceptual enhancement |
| `haas <on\|off\|0..100>` | Haas surround | Controls micro-delay spatial widening |
| `anti <on\|off\|0..100>` | Anti-fatigue | Controls listening-fatigue high-frequency smoothing |
| `fade <on\|off\|0..2000>` | Track fade (ms) | Configures track fade-in/fade-out duration |
| `stream_abort` | — | Drops the active PCM stream immediately without draining buffered audio |
| `quit` | — | Flushes dirty configs and cleanly shuts down `shelf-audiod` |

#### Key Fields in `/tmp/shelf-audiod.state`

`version`, `volume`, `muted`, `output`, `usb_dac`, `usb_dac_name`, `eq_enabled`, `eq_preset`, `tone_mode`, `peq_enabled`, `mseb_enabled`, `crossfeed_enabled`, `crossfeed`, `crossfeed_angle`, `width_enabled`, `width_pct`, `bass_enabled`, `bass_level`, `haas_enabled`, `haas_level`, `anti_enabled`, `anti_level`, `fade_enabled`, `fade_ms`, `streaming`, `source`, `rate`, `max_volume`, `boot_vol_limit`, `auto_pause_disconnect`, `disconnect_seq`, `disconnect_reason`, `dsp_active`, `tone_mode_name` (`off|graphic|peq|mseb`), `headphone_plugged` (`-1|0|1`).

---

### 3.2 Music Service (`shelf-musicd`)

Defined in `src/shelf_audio.h` and implemented in `src/shelf_music.c`.

| Path | Mechanism | Purpose |
| :--- | :--- | :--- |
| `/tmp/shelfd.fifo` | Named FIFO (`0666`) | Newline-delimited command ingress from UI (`shelf_audio_command()`) and `shelf-audiod` |
| `/tmp/shelfd.state` | Atomic snapshot | Rewritten on change and every 250 ms; parsed by `shelf_audio_read_state()` |
| `/tmp/shelfd.list` | Atomic TSV snapshot | Library catalog: `path\ttitle\tartist\talbum\tduration_ms\tformat\ttrack\talbum_artist\tdisc\n` |
| `/tmp/shelfd.queue` | Atomic newline list | Current active queue (one global library track index per line) |
| `/tmp/shelfd.queue.req` | Staging file | Written by `shelf_audio_write_queue()` before sending `queue_load` |

#### FIFO Commands (`/tmp/shelfd.fifo`)

| Command | Description |
| :--- | :--- |
| `play` / `play <idx>` / `play_path <abs_path>` | Start playback of current track, library index, or arbitrary audio file path |
| `toggle` / `pause` / `resume` / `stop` | Transport state controls |
| `next` / `prev` | Step forward/backward in active queue or library (honors shuffle & repeat modes) |
| `seek <ms>` / `seek_rel <delta_ms>` | Absolute or relative seek (supports paused resume-pending seek) |
| `set_mode <sequential\|repeat_all\|repeat_one\|shuffle>` | Sets playback order and builds/clears Fisher–Yates shuffle table |
| `set_rgain <off\|track\|album>` | Selects ReplayGain mode |
| `queue_load` | Atomically replaces playback queue from `/tmp/shelfd.queue.req` |
| `queue_play <qpos>` / `queue_remove <qpos>` / `queue_clear` | Jump to, remove from, or clear the independent playback queue |
| `queue_insert_next <lib_idx>` | Inserts a library track right after the currently playing track without interrupting audio |
| `queue_append <lib_idx>` | Appends a library track to the tail of the playback queue |
| `sleep off` | Cancels active sleep timer |
| `sleep track [0\|1]` | Stops/pauses after current track finishes (`1` requests device shutdown on fire) |
| `sleep <minutes> [0\|1]` | Sets timed sleep (`1..480` min) with a 5-second linear software fade-out (`SLEEP_FADE_MS=5000`) before pausing; increments `sleep_fired` so UI triggers shutdown if requested |
| `rescan` | Launches a non-blocking background `rescan_thread` that reports live `scan_found` progress and remaps the active track & queue seamlessly on completion |
| `quit` | Gracefully stops playback thread and exits `shelf-musicd` |

#### Key Fields in `/tmp/shelfd.state`

`state` (`stopped|playing|paused`), `track`, `total`, `scanning`, `scan_found`, `position_ms`, `duration_ms`, `title`, `path`, `artist`, `album`, `track_no`, `error`, `mode`, `rgain`, `queue`, `qpos`, `sleep_mode` (`off|track|timer`), `sleep_rem`, `sleep_shutdown`, `sleep_fired`.

---

### 3.3 Persistent Configuration & Data Files

All configuration files reside under `$SHELF_ROOT` (`/opt/shelf` on device) and are written atomically via `<file>.tmp` → `fflush()` → `fsync()` → `rename()` to prevent TF-card corruption on unexpected power loss. High-frequency changes (volume, EQ sliders, brightness) are debounced (`800–1200 ms`) to minimize flash wear.

| File / Directory | Owner Module | Format & Key Fields |
| :--- | :--- | :--- |
| `audio.cfg` | `shelf_eq.c` / `shelf-audiod` | Key=value: `enabled`, `preset`, `band0..9`, `tone_mode`, `peq_enabled`, `peq_preamp`, `peq0..9_{enabled,type,freq,gain,q}`, `mseb_enabled`, `mseb0..9`, `width*`, `crossfeed*`, `bass*`, `haas*`, `anti*`, `fade*` |
| `output.cfg` | `shelf_audiod.c` | Key=value: `output` (`internal\|usb_dac\|bluetooth`), `vol_internal`, `vol_usb_dac`, `vol_bluetooth`, `max_volume`, `boot_volume_limit`, `auto_pause_disconnect` |
| `music.cfg` | `shelf_music.c` | Key=value: `mode`, `rgain`, `last_path`, `last_start_ms`, `last_pos_ms` (saved every 10 s while playing & on commands for session resume) |
| `music.db` | `shelf_library.c` | Binary/cached metadata index accelerating subsequent library scans |
| `artist.cfg` | `shelf_artist.c` | Key=value: `split_artists`, `split_album_artists`, `separators` bitmask (`;`, `/`, `&`, `,`, `feat`, `vs`, `x`, `+`, `with`, `and` + CJK equivalents) |
| `artist_exceptions.txt` | `shelf_artist.c` | Line-delimited artist names never split (default `AC/DC`, up to 64 entries, `#` comments supported) |
| `music_ui.cfg` | `shelf_music_style.c` | Key=value: `style=apple\|qq\|classic` |
| `keys.cfg` | `shelf_keys.c` | Key=value: `<power\|play\|next\|vol_up\|vol_down>_{tap,double,hold}=<action>`, `screen_off_vol`, `screen_off_play` |
| `power.cfg` | `shelf_power.c` | Key=value: `auto_screen_off_sec` (default `60`), `idle_shutdown_min` (default `30`) |
| `display.cfg` | `shelf_power.c` | Key=value: `brightness` (`5..100`, debounced 800 ms) |
| `theme.cfg` | `shelf_theme.c` | Key=value: `preset` (`daylight\|obsidian\|studio\|paper`), `accent` (`terracotta\|teal\|amber\|indigo\|sage`), plus optional hex token overrides (`canvas`, `surface_card`, `on_surface`, `primary`, `secondary`, `outline*`, `blur_tint_rgb/pct`, `blur_darken_pct`, `is_dark`) |
| `data/notify/` | `shelf_notify.c` | One atomic JSON file per notification (`<app_id>__<key>.json` or `<app_id>__<ts>-<pid>-<seq>.json`) containing `app_id`, `key`, `title`, `body`, `priority` (`0..2`), `timestamp` |
| `data/<app_id>/` | `shelf_storage.c` | Private per-app storage (e.g. `data/notes/`, `data/bluetooth/`, `data/wifi/`) |

---

## 4. Service Bus, Edge Gestures & HiBy R1 Hardware Hardening (v3.0)

### 4.1 First-Principles Service Bus (`src/shelf_services.h/.c`)

To eliminate circular `extern` dependencies between built-in apps and `shelf_ui.c`, `shelf_services` provides a zero-heap runtime service bus initialized once via `shelf_svc_register_shell()`:

- **Shell Operations**: Routes `shelf_svc_toast()`, `shelf_svc_volume_hud()`, `shelf_svc_screen_off()`, `shelf_svc_open_app()`, `shelf_svc_open_settings()`, and `shelf_svc_take_pending_subpage()` without direct shell headers.
- **Single-Slot Back Handler & Static Registries**: Manages active foreground back consumption (`shelf_svc_set_back_handler()` / `shelf_svc_dispatch_back()`), a static background-tick array (`SHELF_SVC_MAX_BG_TICKS = 8`), and a static live theme-change listener array (`SHELF_SVC_MAX_THEME_CBS = 16`, 0 heap allocations).
- **Single-Point `stat()`-Cached IPC Readers**: `shelf_svc_music_state()` and `shelf_svc_audio_state()` track `(st_dev, st_ino, st_size, st_mtime)` on `/tmp/shelfd.state` and `/tmp/shelf-audiod.state`, skipping file open/parse whenever the atomic snapshot has not changed.

### 4.2 Global `indev->read_cb` Edge Gestures & Global Volume HUD (`src/shelf_ui.c`)

- **Pointer Interception Hook (`pointer_hook_t`)**: Wraps each pointer `lv_indev_t`'s `read_cb` (up to `MAX_POINTER_HOOKS = 4`) so edge gestures work consistently inside every app without per-app wiring:
  - **Top-Edge Pull-Down**: Opens the Frosted Control & Notification Center from any active app.
  - **Bottom-Edge Drag Home Bar (`EDGE_BOTTOM_DRAG_Y = 770`)**: Requires distance (`HOME_DRAG_COMMIT_DY = -56 px`) or flick velocity (`HOME_DRAG_FLICK_DY = -28 px`, `HOME_DRAG_FLICK_VY = -450 px/s`) to dismiss, and applies an **IME-first guard** so typing near the bottom row never accidentally closes the active app.
- **Persistent Global Volume HUD**: Single-instance top overlay pill (`312×54` at `y = 52`, `VOL_HUD_HOLD_MS = 1400 ms`) reused across physical key presses and slider drags with zero runtime allocations and zero dedicated timers; displays mute icon, volume fill, and ear-protection `max_volume` cap tick.

### 4.3 HiBy R1 Framebuffer & Wake Hardening (`src/main_target.c`, `src/shelf_power.c`)

- **Cold-Boot Pan Reset & Double-Buffer Flush**: `fb_prepare_cold_boot()` resets any residual bootloader/splash `xoffset`/`yoffset` via `FBIOPAN_DISPLAY` before `lv_linux_fbdev_set_file()` maps `/dev/fb0`. Immediately after `shelf_ui_init()`, `fb_flush_both_buffers()` synchronously invalidates and renders both front and back pages (`pass = 0..1`) so cold boot never presents a half-black frame.
- **Post-Unblank Wake Flush Before Backlight-On**: In `shelf_power.c`, `wake_flush_fb_buffers()` renders both `/dev/fb0` pages synchronously *after* `FB_BLANK_UNBLANK` while PWM backlight is still `0`, preventing panel power-on/DMA reset artifacts before illumination.
- **Evdev Wake Drain & Adaptive Loop Pacing**: On boot and screen-wake transitions, `main_target.c` drains stale kernel `input_event` queues (`drain_evdev_fd()`) and suppresses pressed-finger carryover via `lv_indev_wait_release()`. The main loop adapts touch polling and sleep ceilings dynamically:
  - Active drag / running animation / `1.5 s` post-wake boost (`WAKE_BOOST_MS = 1500`): `8 ms` touch poll, `2–6 ms` loop sleep.
  - Screen-on idle: `16 ms` touch poll, `4–16 ms` loop sleep.
  - Screen-off sleep: `30 ms` touch poll, `5–25 ms` loop sleep (physical key timer at `20 ms` stays responsive).

---

## 5. 64 MB RAM Engineering Architecture

The HiBy R1 exposes ~55 MB total kernel RAM (~19 MB available under typical load) with no GPU. Every subsystem in Shelf is engineered around strict memory ceilings and zero wasted frame renders.

### 4.1 Single-Mapping `mmap(MADV_RANDOM)` Font Engine

A full pan-CJK TrueType font (`assets/fonts/ui.ttf`, ~16 MB) cannot be loaded into heap or duplicated across 8 point sizes.

- **Single Shared Mapping**: `init_shared_font_mmap()` in `src/shelf_ui.c` maps `ui.ttf` once via `mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0)` and immediately advises the kernel with `madvise(map, size, MADV_RANDOM)`. Without `MADV_RANDOM`, random CJK glyph table lookups trigger 128 KB sequential Linux kernel readahead pages, inflating page cache pressure.
- **Per-Size Glyph Cache Caps**: All 8 global fonts share that single mapping through `lv_tiny_ttf_create_data_ex(..., LV_FONT_KERNING_NONE, cache_cnt)` with right-sized glyph budgets:

| Global Symbol | Size | Glyph Cache Cap | Primary Role |
| :--- | :---: | :---: | :--- |
| `g_font_12` | 12 px | 192 | Captions, badges, A–Z index strip |
| `g_font_14` | 14 px | 384 | Primary body text, list subtitles, tags |
| `g_font_18` | 18 px | 224 | List titles, input fields, primary buttons |
| `g_font_24` | 24 px | 96 | Subpage titles, modal titles, rollers |
| `g_font_30` | 30 px | 64 | Section titles, scrub bubble letter |
| `g_font_40` | 40 px | 48 | Numeric metrics, timers |
| `g_font_48` | 48 px | 48 | Root display headers, calculator primary readout |
| `g_font_72` | 72 px | 24 | Lockscreen / Clock hero time display |

- **Zero Kerning Overhead**: `LV_TINY_TTF_CACHE_KERNING_CNT` is set to `0` in `lv_conf.h` (because `ui.ttf` carries no legacy `kern` table), eliminating 8 unused kerning hash tables.
- **Symbol Fallback**: `g_font_12`..`g_font_24` attach `fallback = &lv_font_montserrat_14` in `shelf_theme_init()` so LVGL's built-in `LV_SYMBOL_*` glyphs (e.g. keyboard control symbols) render crisply without tofu rectangles.

### 4.2 Zero-Duplication Global Static Style Sheets

LVGL local style properties allocate dynamic property arrays per object. To avoid multiplying memory across lists and grids, `shelf_theme_init()` initializes a single static `g_shelf_styles` (`shelf_styles_t`) struct covering pages, cards (`card`, `card_md`, `card_sm`, `card_dark`), containers, pills, press states, all 8 button variants, typography roles, inputs, and chips. Modules with specialized chrome (`shelf_ui.c`, `app_calculator.c`, `app_gallery.c`) follow the same `static lv_style_t` one-time initialization pattern.

### 4.3 Fixed Virtualized Widget Pools

Instead of instantiating one LVGL subtree per library item, all scrollable data views reuse fixed widget pools synchronized to the viewport scroll offset:

| View | Module | Widget Pool | Bounded Backing Capacity |
| :--- | :--- | :--- | :--- |
| Music Browse (Tracks / Albums / Folders) | `src/music/music_browse.c` | `10` rows (`MUSIC_ROW_POOL_SIZE`) + `6` section headers (`MUSIC_SEC_POOL_SIZE`) | Arbitrary library size (`music_vlist_entry_t` index array) |
| 2-Column Artist Album Grid | `src/music/music_browse.c`, `src/music/music_cover.c` | `10` cards (`MUSIC_ARTIST_POOL_SIZE`, `5 rows × 2 cols`) | Bounded `12`-slot `128×128` RGB565 LRU cover cache (`384 KB`) |
| Music Playback Queue | `src/music/music_queue.c` | `10` rows (`MUSIC_QUEUE_POOL_SIZE`) | Up to `2048` queued tracks (`MUSIC_QUEUE_MAX_ITEMS`) |
| File Manager | `src/app_files.c` | `12` rows (`FILE_POOL_SLOTS`) | Up to `256` entries per directory (`FILE_MAX_ENTRIES`) |
| Photo Gallery Grid | `src/app_gallery.c` | `18` tiles (`6 rows × 3 cols`, `158×158` px) | Bounded `24`-slot RGB565 LRU cache (`24 × 49,928 B ≈ 1.14 MiB`), up to `240` images |

### 4.4 Lifecycle-Scoped Buffers & Allocator Hygiene

- **No Large Resident `.bss`**: Large transient buffers (decoded images, album covers, blurred backdrops, track lists, directory listings) are heap-allocated when an app opens and unconditionally freed in its `destroy()` callback (and dropped from LVGL's image cache via `lv_image_cache_drop()`).
- **Direct `mmap` for Large Transients**: On glibc host/target builds, `shelf_ui_init()` configures `mallopt(M_MMAP_THRESHOLD, 128 * 1024)` and `mallopt(M_TRIM_THRESHOLD, 128 * 1024)` so transient full-screen buffers (snapshots, blur, image decodes) are served via `mmap`/`munmap` and returned directly to the kernel instead of pinning high-water marks in the `brk` arena.
- **Bounded Codec Allocator**: `libogg`/`libopusfile` are compiled with `compas_opusfile_{malloc,calloc,realloc,free}` overrides (`src/opusfile_alloc.c`) to enforce deterministic bounds on target hardware.

### 4.5 Dirty-Checked Ticks (`0` Idle Flushes)

Every periodic timer (`ui_timer_cb` at 250 ms in `shelf_ui.c`, battery polling, connectivity icons, Music WPS, Clock, Control Center drawer) compares new values against cached snapshots (`g_last_minute`, `g_last_batt_*`, `g_last_wifi_vis`, `g_last_bt_vis`, etc.) and skips LVGL mutations when nothing changed. As verified by the `bench` harness, steady-state Home, Music WPS, Drawer, and Clock screens produce **`0` idle display flushes**.

### 4.6 RGB565 4×4 Bayer Ordered Dithering Pipeline (`src/shelf_image.c`)

Photos and album covers are decoded into tightly bounded RGB565 pixel buffers:

1. **Header Probe & Guardrails**: `shelf_image_probe()` rejects unsupported formats (e.g. progressive JPEG, >2.5M-pixel PNG/BMP, >16384 px dimensions) before allocating decode buffers, and parses EXIF Orientation (`0x0112`, values `1..8`).
2. **Power-of-Two Prescale**: Baseline JPEGs use TJpgDec's hardware-friendly `1/1`, `1/2`, `1/4`, `1/8` IDCT scaling (`JD_USE_SCALE`) to cap decoded memory below `IMG_MAX_JPEG_PIXELS` (1.5M pixels).
3. **Orientation-Aware Resampling**: Applies fixed-point bilinear interpolation for upscaling or mild downscaling (`< 2×`), and anti-aliased box averaging for heavy downscaling (`≥ 2×`), while compositing transparent PNG pixels onto Warm Stone (`#EAE7E1`) for cover thumbnails.
4. **4×4 Bayer Ordered Dithering**: `rgb888_to_rgb565_dither()` adds a 4×4 Bayer threshold matrix (`d >> 1` for 5-bit R/B, `d >> 2` for 6-bit G) before quantizing to RGB565, eliminating banding in skies, portraits, and gradients.

### 4.7 `lv_conf.h` Memory & Performance Budget

| Macro | Value | Rationale |
| :--- | :--- | :--- |
| `LV_COLOR_DEPTH` | `16` (RGB565) | Matches panel hardware; halves framebuffer & bitmap memory |
| `LV_DEF_REFR_PERIOD` | `16` ms | Removes LVGL's artificial 33 ms cap for smoother animations |
| `LV_LINUX_FBDEV_RENDER_MODE` | `DIRECT` (`BUFFER_COUNT=2`, `MMAP=1`) | Pan-flip double buffering via `FBIOPAN_DISPLAY` eliminates tearing without extra scratch RAM |
| `LV_OBJ_STYLE_CACHE` | `1` | Fast-skips absent style properties during layout & draw |
| `LV_CACHE_DEF_SIZE` | `1024 * 1024` (1 MiB) | Holds active screen PNGs/covers without re-inflating zlib every frame |
| `LV_IMAGE_HEADER_CACHE_DEF_CNT` | `96` (~4 KiB) | Caches icon header metadata across screen transitions |
| `LV_DRAW_LAYER_MAX_MEMORY` | `512 * 1024` (512 KiB) | Caps transient alpha-layer scratch allocation |
| `LV_DRAW_SW_CIRCLE_CACHE_SIZE` | `8` (~1 KiB) | Reuses anti-aliased quarter-circle masks for card/pill radii |
| `LV_DRAW_SW_SUPPORT_RGB565A8` | `1` | Required for LVGL 9.5 software scaling/transform of RGB565 covers |
| `LV_USE_SNAPSHOT` | `1` | Enables single-render bitmap snapshots for fast transitions |
| `LV_USE_IME_PINYIN` | `1` (6 candidates, default dict) | Built-in Chinese Pinyin input shared across apps |
| Unused widgets & SW formats | `0` | Compiles out 20+ unused widgets (`CHART`, `TABLE`, `CALENDAR`, `TABVIEW`, etc.) and unused color formats (`L8`, `AL88`, `I1`, `COMPLEX_GRADIENTS`) to shrink `.text` RSS |

---

## 6. Source Module Directory Map

| Layer | Files (`src/`) | Responsibility |
| :--- | :--- | :--- |
| **Entrypoints & Boot** | `stub/linuxrc.c`, `main_target.c`, `main_preview.c` | Target init stub, R1 fbdev/evdev hardened main loop & adaptive pacing, headless host preview & `bench` runner |
| **Shell, Service Bus & App Runtime** | `shelf.h`, `shelf_ui.c`, `shelf_services.h/.c`, `shelf_apps.c`, `shelf_app_api.h`, `shelf_app_registry.c`, `shelf_external_app.h`, `shelf_storage.c`, `shelf_log.c` | Home grid/dock, global `indev->read_cb` edge gestures, Volume HUD, `stat()`-cached IPC & shell service bus, app registry, storage & logging |
| **Theme Engine & UI Kit** | `shelf_theme.h/.c`, `shelf_ui_kit.h/.c`, `shelf_pinyin_lut.inc`, `shelf_icon.h/.c`, `shelf_ime.h/.c`, `shelf_drawer.h/.c`, `shelf_notify.h/.c`, `shelf_notify_ui.h/.c`, `shelf_lockscreen.h/.c`, `shelf_blur.h/.c` | Runtime multi-theme engine (`theme.cfg`), static styles, swipe-deck / collapsible headers / drag loupes, Pinyin A–Z scrubber, IME, adaptive Frosted Control Center, notifications & lockscreen |
| **Music Suite (`src/music/`)** | `shelf_music_ui.h/.c`, `src/music/{music_internal.h,music_cover.c,music_home.c,music_browse.c,music_wps.c,music_queue.c}` | Entry hub + 6-file domain split: 12-slot `384 KB` LRU cover cache, Editorial Home, 2-Col Artist Grid & Detail Gallery, Warm Obsidian WPS, virtualized Queue |
| **Settings Suite (`src/settings/`)** | `app_settings.c`, `src/settings/{settings_internal.h,settings_audio.c,settings_connect.c,settings_system.c}`, `shelf_eq_ui.h/.c`, `shelf_fx_ui.h/.c` | Root hub & 5-file domain split: Audio/DSP/Music subpages, Wi-Fi/BT/OTG connectivity, Theme Studio/Keys/Lock/Display/About |
| **Daily Built-in Apps** | `app_files.c`, `app_gallery.c`, `shelf_gallery.h/.c`, `app_clock.c`, `shelf_clock.h/.c`, `app_notes.c`, `shelf_notes.h/.c`, `app_calculator.c`, `calculator_engine.h/.c`, `app_video.c` | Files, Gallery + Viewer, Clock + Timer, Notes, Calculator, Video launcher |
| **Media & Image Helpers** | `shelf_image.h/.c`, `shelf_cover.h/.c`, `shelf_embedded.h/.c`, `shelf_lyrics.h/.c`, `shelf_artist.h/.c`, `shelf_music_style.h/.c`, `shelf_wps.h/.c` | Bayer-dithered image decoder, album art cache, ID3/FLAC embedded picture extraction, LRC lyrics, multi-artist splitter, Music UI styles |
| **System Audio Daemon** | `shelf_audiod.c`, `shelf_audioc.h/.c`, `shelf_dsp.h/.c`, `shelf_eq.h/.c`, `shelf_aout.h`, `shelf_aout_tinyalsa.c`, `shelf_aout_null.c` | `shelf-audiod` server, IPC client, biquad EQ/PEQ/MSEB/spatial DSP, TinyALSA & null audio backends |
| **Music Daemon & Codecs** | `shelf_music.c`, `shelf_audio.h/.c`, `shelf_library.h/.c`, `shelf_tags.h/.c`, `shelf_aiff.h/.c`, `vorbis_decoder.h/.c`, `alac_decoder.h/.c`, `mp4_demux.h/.c`, `aac_decoder.h/.c`, `opus_decoder.h/.c`, `opusfile_alloc.h/.c`, `audio_helpers.h`, `decoder_result.h` | `shelf-musicd` server, FIFO/state client, tag & library scanner, WAV/FLAC/MP3/AIFF/Vorbis/ALAC/AAC/Opus decoders |
| **Hardware & Connectivity** | `shelf_keys.h/.c`, `shelf_power.h/.c`, `shelf_battery.h/.c`, `shelf_net.h/.c`, `shelf_wifi.h/.c`, `shelf_bt.h/.c`, `shelf_bt_avrcp.h/.c`, `shelf_otg.h/.c` | Evdev key gestures & HOLD lock, PWM backlight & idle shutdown, battery gauge, Wi-Fi (`wpa_supplicant`), BlueZ A2DP/DAC/AVRCP, USB OTG mount watcher |
| **Video Player** | `shelf_video.h`, `shelf_video_launcher.c`, `src/video/shelf_video_main.c`, `src/video/shelf_mpegps.h/.c`, `src/video/shelf_mpeg2_alloc.c` | Process launcher, MPEG-1 PS demuxer, bounded `libmpeg2` allocator, direct `/dev/fb0` player |

---

**Related Documentation**: [Design System](DESIGN_SYSTEM.md) · [Development Guide](DEVELOPMENT.md)
