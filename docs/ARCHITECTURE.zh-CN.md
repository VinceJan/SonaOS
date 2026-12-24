[← 返回 README](../README.zh-CN.md) · [English](ARCHITECTURE.md) | **简体中文**

# SonaOS 系统架构

**SonaOS** 是面向 **HiBy R1** 便携音频播放器（君正 MIPS32r2、480×800 RGB565 电容触摸屏、约 64 MB 内存、原厂 Linux 4.4.94 内核及驱动）打造的声学触感 Hi-Fi 便携操作系统与多进程音视频运行时。

> **上游兼容性说明**：SonaOS 演进自上游项目 `VangerXiao/shelf`，与 HiBy R1 的 `.Firmware/shelf/` 多系统引导钩子保持 100% 原地兼容。设备路径（`/opt/shelf`）、进程二进制名（`shelf`、`shelf-audiod`、`shelf-musicd`、`shelf-video`）、IPC 通道及 C 源码符号（`SHELF_*` / `shelf_*`）均刻意保留 `shelf` 前缀。

本文档详述 SonaOS 的运行拓扑、启动流程、进程间通信（IPC）协议、持久化配置格式、64 MB 内存工程架构以及源码模块索引。

---

## 1. 运行拓扑与启动流程

Shelf 运行在设备多系统引导钩子（`S20switch`）挂载的极简 chroot 环境中。所有可变二进制文件、资源、应用、配置文件和用户媒体库均存放在 TF 卡上，迭代升级无需刷写内部 NAND 或重建系统固件。

### TF 卡与运行时挂载映射

| TF 卡路径（`.Firmware/shelf/`） | 运行时路径 | 作用 |
| :--- | :--- | :--- |
| `rootfs.squashfs`（约 53 KB） | `/` | 仅包含 `/linuxrc` 引导桩与空挂载点目录的只读根文件系统 |
| `.Firmware/shelf/` | `/opt/shelf` | 绑定挂载为 Shelf 根目录（设备端 `$SHELF_ROOT`） |
| `.Firmware/shelf/data/` | `/usr/data` | 绑定挂载可写持久化目录，保存 Wi-Fi、蓝牙配对、D-Bus、通知与应用数据，避免写入内部 NAND |
| `/dev/mmcblk0p1`（exFAT/vFAT） | `/card` | 挂载整张 TF 卡，供音乐/图片/视频浏览与下次启动标记使用 |
| `tmpfs` | `/tmp`、`/run` | 内存临时文件系统，存放可执行程序副本、Unix Socket、FIFO、状态快照、D-Bus 与 `wpa_supplicant` 运行状态 |

### 启动序列（`stub/linuxrc.c`）

1. **挂载临时文件系统**：分别在 `/tmp`（`mode=1777`）与 `/run`（`mode=0755`）挂载 `tmpfs`，创建 `/run/dbus`、`/run/wpa_supplicant`、`/tmp/dbus`、`/tmp/mnt`，并写入固定的 `/tmp/dbus/machine-id`。
2. **绑定持久化存储**：创建 `/opt/shelf/data/{bluetooth,dbus,wifi}` 并将 `/opt/shelf/data` 绑定挂载至 `/usr/data`；随后将 `/dev/mmcblk0p1` 挂载至 `/card`（依次尝试 `exfat` 与 `vfat`）。
3. **拷贝可执行文件至内存**：由于 TF 卡为 FAT/exFAT 文件系统，无法可靠地就地执行 ELF 程序，`linuxrc` 会将 `/opt/shelf/<bin>` 拷贝到 `/tmp/<bin>` 并赋予 `0755` 权限。
4. **启动后台守护进程**：先启动 `shelf-audiod`，再启动 `shelf-musicd`，日志分别重定向至 `/opt/shelf/<name>.log`。两个守护进程生命周期独立于前台 UI。
5. **拉起前台桌面与崩溃兜底**：拷贝并 `fork`/`exec` 启动 `/tmp/shelf`（日志写入 `/opt/shelf/shelf.log`），主进程通过 `waitpid()` 监控其退出状态。若前台 UI 异常退出，`linuxrc` 会向 `/boot_target.txt` 写入 `stock\n`、`sync()` 并重启回到原厂 HiByOS，防止设备停留在死帧。

### 四进程架构

| 进程 | 二进制 | 生命周期 | 职责范围 |
| :--- | :--- | :--- | :--- |
| **桌面壳层** | `shelf` | 前台进程（`linuxrc` 守护） | LVGL 9.5 界面合成、桌面网格与 Dock、控制中心与通知抽屉、锁屏、拼音输入法、物理按键/电源/电量/Wi-Fi/蓝牙/OTG 管理及全部内置应用 |
| **系统音频服务** | `shelf-audiod` | 常驻守护进程 | 音频输出路由（`internal` TinyALSA 编解码器、`usb_dac`、`bluetooth`）、分通路音量记忆、听力保护上限、全局 DSP/EQ/PEQ/MSEB/音质增强管线、单路 PCM 流仲裁与断开自动暂停 |
| **后台音乐服务** | `shelf-musicd` | 常驻守护进程 | 曲库扫描与缓存（`music.db`）、多格式音频解码、无缝播放、ReplayGain、独立播放队列、带 5 秒淡出的睡眠定时器及后台无阻塞重扫 |
| **视频播放器** | `shelf-video` | 按需前台子进程 | 由 `shelf_video_launch()` 停止 `shelf-musicd` 后拉起；解码 MPEG-1 Program Stream（`libmpeg2` + `dr_mp3`），90° 旋转直写 `/dev/fb0` RGB565，并将音频流以 `app=video` 推给 `shelf-audiod` |

### 系统架构图

```mermaid
flowchart TD
    subgraph Storage["TF 卡 (.Firmware/shelf/ -> /opt/shelf)"]
        CFG["配置文件 (*.cfg, artist_exceptions.txt)"]
        ASSETS["assets/ (ui.ttf, icons/) 与 apps/"]
        MEDIA["music/, Pictures/, Videos/, music.db"]
        DATA["data/ (notify/, notes/, bluetooth/, wifi/)"]
    end

    INIT["stub/linuxrc (chroot 引导桩)"] -->|"拷贝并启动"| AUDIOD["shelf-audiod (系统音频与 DSP)"]
    INIT -->|"拷贝并启动"| MUSICD["shelf-musicd (曲库与解码服务)"]
    INIT -->|"拷贝并监控"| UI["shelf (LVGL 9.5 桌面与内置应用)"]

    UI -->|"按需 fork/exec"| VIDEO["shelf-video (MPEG-1 直写 fb0 播放器)"]

    UI <-->|"Unix Socket: /tmp/shelf-audiod.ctl"| AUDIOD
    AUDIOD -->|"原子快照: .state 与 .eq"| UI

    UI -->|"FIFO: /tmp/shelfd.fifo"| MUSICD
    MUSICD -->|"原子快照: .state, .list, .queue"| UI
    MUSICD -->|"Unix Socket: /tmp/shelf-audiod.pcm (s16le)"| AUDIOD
    VIDEO -->|"Unix Socket: /tmp/shelf-audiod.pcm (s16le)"| AUDIOD
    AUDIOD -.->|"断开自动暂停: pause -> /tmp/shelfd.fifo"| MUSICD

    UI <-->|"直接读写"| ASSETS
    UI <-->|"直接读写"| DATA
    AUDIOD <-->|"audio.cfg, output.cfg"| CFG
    MUSICD <-->|"music.cfg, music.db"| MEDIA

    UI -->|"DIRECT 双缓冲 Pan 翻转"| FB["/dev/fb0 (480x800 RGB565)"]
    VIDEO -->|"直写旋转帧"| FB
    EV["/dev/input/event* (触控与物理按键)"] --> UI
    AUDIOD -->|"TinyALSA / USB 音频 / BlueZ"| HW_AUDIO["内置 DAC / 耳机 / 蓝牙"]
```

---

## 2. 核心 IPC 交互时序

下图展示了曲目起播、设置页实时调节 DSP 参数以及耳机/外设断开触发自动暂停的完整交互链路：

```mermaid
sequenceDiagram
    participant UI as "shelf (桌面与 UI)"
    participant MD as "shelf-musicd"
    participant AD as "shelf-audiod"
    participant HW as "音频输出 / 耳机孔"

    UI->>MD: 写入 "play 3\n" -> /tmp/shelfd.fifo
    MD->>AD: 连接 /tmp/shelf-audiod.pcm ("v1 open rate=44100 channels=2 format=s16le app=music priority=10")
    AD-->>MD: "ok stream=1 period=1024"
    AD->>HW: 打开输出设备 (internal / usb_dac / bluetooth)
    loop 每 1024 帧周期
        MD->>AD: 发送交错 s16le PCM 帧
        AD->>AD: shelf_dsp_process() + 音量/静音增益
        AD->>HW: shelf_aout_write()
    end
    MD-->>UI: 原子更新 /tmp/shelfd.state (每 250 ms)

    Note over UI,AD: 设置页实时调节 DSP
    UI->>AD: "v1 peq band 2 250 3.5 1.2 0\n" -> /tmp/shelf-audiod.ctl
    AD->>AD: shelf_dsp_configure() + 写入 /tmp/shelf-audiod.eq
    AD-->>UI: "ok"
    AD-->>UI: 原子更新 /tmp/shelf-audiod.state (dsp_active=1)

    Note over HW,UI: 耳机 / USB DAC / 蓝牙断开
    HW-->>AD: 检测到输出设备拔出或断开
    AD->>AD: disconnect_seq++, disconnect_reason="headphone"
    alt auto_pause_disconnect == 1 且音乐播放中
        AD->>MD: 写入 "pause\n" -> /tmp/shelfd.fifo
        MD->>MD: 状态切换为 paused
    end
    AD-->>UI: 原子更新 /tmp/shelf-audiod.state (新 disconnect_seq)
    UI->>UI: 捕获 disconnect_seq 变化 -> 弹出 Toast 提示
```

---

## 3. IPC 协议与持久化存储参考

### 3.1 系统音频服务（`shelf-audiod`）

接口定义见 `src/shelf_audioc.h`，服务端实现见 `src/shelf_audiod.c`。

| 路径 | 机制 | 说明 |
| :--- | :--- | :--- |
| `/tmp/shelf-audiod.ctl` | Unix `SOCK_STREAM` | 逐行请求/响应控制通道（`v1 <command>\n` → `ok ...` 或 `err ...`） |
| `/tmp/shelf-audiod.pcm` | Unix `SOCK_STREAM` | 单路 PCM 输入通道：先发握手行 `v1 open rate=<Hz> channels=2 format=s16le app=<id> priority=<int>\n`，随后传输交错 `int16_t` 立体声帧（`PERIOD_FRAMES=1024`）。高优先级或同 `app` 会抢占当前流，否则返回 `err busy`。 |
| `/tmp/shelf-audiod.state` | 原子快照（`.tmp` + `rename`） | 状态变更时立即刷新，常规每 500 ms 刷新一次；由 `shelf_audioc_read_state()` 解析 |
| `/tmp/shelf-audiod.eq` | 原子快照 | 每次 EQ/DSP 参数变更立即写入 `shelf_eq_config_t` 镜像，供设置界面读取 |

#### 控制通道命令（`/tmp/shelf-audiod.ctl`）

所有命令均需带 `v1 ` 前缀：

| 命令 | 参数与范围 | 行为 |
| :--- | :--- | :--- |
| `get_status` | 无 | 返回单行摘要（`version`、`volume`、`muted`、`output`、`usb_dac`、`eq_enabled`、`eq_preset`、`streaming`、`rate`、`source`） |
| `set_volume <0..100>` | 限幅至 `[0, max_volume]` | 设置当前通路音量（`internal` 走硬件编解码器音量，`usb_dac`/`bluetooth` 走对数 dB 曲线软件增益）并标记 `output.cfg` 待落盘 |
| `set_max_volume <50..100>` | 听力保护上限 | 更新 `max_volume`，若当前音量超出新上限则立即回落 |
| `set_boot_volume_limit <0\|20..80>` | `0` 表示关闭 | 限制下次 `shelf-audiod` 启动时的初始音量 |
| `set_auto_pause <0\|1>` | 布尔（默认 `1`） | 控制耳机 / USB DAC / 蓝牙断开时是否自动向 `/tmp/shelfd.fifo` 发送 `pause` |
| `output_disconnected <reason>` | `headphone` \| `usb_dac` \| `bluetooth` | 递增 `disconnect_seq`、记录 `disconnect_reason` 并执行自动暂停（蓝牙同时回落至 `internal`） |
| `set_mute <0\|1>` | 布尔 | 全局静音开关 |
| `set_output <route>` | `internal` \| `usb_dac` \| `bluetooth` | 切换输出通路（自动保存/恢复各通路独立音量；播放中无中断重开设备） |
| `eq <subcmd>` | `on` \| `off` \| `preset <0..7>` \| `band <0..9> <-12..12>` \| `reset` | 10 段 ISO 图形均衡器（`31..16000 Hz`） |
| `tone [mode] <mode>` | `graphic`（`eq`）\| `peq` \| `mseb` | 切换当前主调音模式 |
| `peq <subcmd>` | `on` \| `off` \| `preamp <-12..12>` \| `band <0..9> <freq> <gain> <q> <type>` \| `reset` | 10 段参数均衡器（`type`：`0=峰值`、`1=低架`、`2=高架`） |
| `mseb <subcmd>` | `on` \| `off` \| `<0..9> <-100..100>` \| `reset` | 10 项 MSEB 听感调音控制 |
| `width <on\|off\|0.0..2.0>` | 立体声宽度（`1.0` 为中性） | 中/侧（M/S）声场宽度调节 |
| `crossfeed <on\|off\|0..100\|angle 0\|30\|45\|60\|90>` | 耳机交叉馈送 | 调节交叉馈送强度与虚拟扬声器夹角 |
| `bass <on\|off\|0..100>` | 听感低音 | 低频听感增强 |
| `haas <on\|off\|0..100>` | 哈斯环绕 | 微延时空间环绕增强 |
| `anti <on\|off\|0..100>` | 防听觉疲劳 | 高频柔化防疲劳处理 |
| `fade <on\|off\|0..2000>` | 淡入淡出（ms） | 曲目切换淡入/淡出时长 |
| `stream_abort` | 无 | 立即中断当前 PCM 流，不等待硬件缓冲区播完 |
| `quit` | 无 | 刷盘脏配置并优雅退出 `shelf-audiod` |

#### `/tmp/shelf-audiod.state` 关键字段

`version`、`volume`、`muted`、`output`、`usb_dac`、`usb_dac_name`、`eq_enabled`、`eq_preset`、`tone_mode`、`peq_enabled`、`mseb_enabled`、`crossfeed_enabled`、`crossfeed`、`crossfeed_angle`、`width_enabled`、`width_pct`、`bass_enabled`、`bass_level`、`haas_enabled`、`haas_level`、`anti_enabled`、`anti_level`、`fade_enabled`、`fade_ms`、`streaming`、`source`、`rate`、`max_volume`、`boot_vol_limit`、`auto_pause_disconnect`、`disconnect_seq`、`disconnect_reason`、`dsp_active`、`tone_mode_name`（`off|graphic|peq|mseb`）、`headphone_plugged`（`-1|0|1`）。

---

### 3.2 后台音乐服务（`shelf-musicd`）

接口定义见 `src/shelf_audio.h`，服务端实现见 `src/shelf_music.c`。

| 路径 | 机制 | 说明 |
| :--- | :--- | :--- |
| `/tmp/shelfd.fifo` | 命名管道（`0666`） | 按行接收来自 UI（`shelf_audio_command()`）与 `shelf-audiod` 的控制指令 |
| `/tmp/shelfd.state` | 原子快照 | 变更时与每 250 ms 刷新；由 `shelf_audio_read_state()` 读取 |
| `/tmp/shelfd.list` | 原子 TSV 快照 | 曲库索引表：`path\ttitle\tartist\talbum\tduration_ms\tformat\ttrack\talbum_artist\tdisc\n` |
| `/tmp/shelfd.queue` | 原子索引列表 | 当前生效的播放队列（每行一个全局曲库索引） |
| `/tmp/shelfd.queue.req` | 队列请求暂存文件 | 由 `shelf_audio_write_queue()` 写入后配合 `queue_load` 原子切换队列 |

#### FIFO 控制命令（`/tmp/shelfd.fifo`）

| 命令 | 说明 |
| :--- | :--- |
| `play` / `play <idx>` / `play_path <abs_path>` | 播放当前曲目、指定曲库索引或任意路径音频文件 |
| `toggle` / `pause` / `resume` / `stop` | 播放、暂停、继续、停止 |
| `next` / `prev` | 切至下一曲 / 上一曲（遵循随机与循环模式） |
| `seek <ms>` / `seek_rel <delta_ms>` | 绝对定位或相对快进/快退（支持暂停恢复态预定位） |
| `set_mode <sequential\|repeat_all\|repeat_one\|shuffle>` | 切换播放模式，并按需构建/释放 Fisher–Yates 随机序列 |
| `set_rgain <off\|track\|album>` | 切换 ReplayGain 模式 |
| `queue_load` | 从 `/tmp/shelfd.queue.req` 原子加载新队列 |
| `queue_play <qpos>` / `queue_remove <qpos>` / `queue_clear` | 跳转队列位置、移除单条或清空独立播放队列 |
| `queue_insert_next <lib_idx>` | 在不中断当前播放的前提下，将曲目插入为“下一首播放” |
| `queue_append <lib_idx>` | 将曲目追加到播放队列末尾 |
| `sleep off` | 取消当前睡眠定时 |
| `sleep track [0\|1]` | 当前曲目播完后停止/暂停（参数 `1` 表示触发后关机） |
| `sleep <minutes> [0\|1]` | 设置倒计时睡眠（`1..480` 分钟），结束前 5 秒执行线性软件淡出（`SLEEP_FADE_MS=5000`），到期后暂停并递增 `sleep_fired` 通知 UI 执行关机 |
| `rescan` | 拉起后台 `rescan_thread` 非阻塞重扫曲库，实时更新 `scan_found` 进度，完成后自动重映射当前曲目与播放队列索引 |
| `quit` | 停止解码线程并退出 `shelf-musicd` |

#### `/tmp/shelfd.state` 关键字段

`state`（`stopped|playing|paused`）、`track`、`total`、`scanning`、`scan_found`、`position_ms`、`duration_ms`、`title`、`path`、`artist`、`album`、`track_no`、`error`、`mode`、`rgain`、`queue`、`qpos`、`sleep_mode`（`off|track|timer`）、`sleep_rem`、`sleep_shutdown`、`sleep_fired`。

---

### 3.3 持久化配置与数据文件

所有配置均保存在 `$SHELF_ROOT`（设备端 `/opt/shelf`）下，统一采用 `<file>.tmp` → `fflush()` → `fsync()` → `rename()` 原子写入，防止意外断电损坏 TF 卡配置；音量、均衡器与亮度等高频拖动项均带 `800–1200 ms` 防抖合并写盘。

| 文件 / 目录 | 归属模块 | 格式与核心字段 |
| :--- | :--- | :--- |
| `audio.cfg` | `shelf_eq.c` / `shelf-audiod` | Key=value：`enabled`、`preset`、`band0..9`、`tone_mode`、`peq_enabled`、`peq_preamp`、`peq0..9_{enabled,type,freq,gain,q}`、`mseb_enabled`、`mseb0..9`、`width*`、`crossfeed*`、`bass*`、`haas*`、`anti*`、`fade*` |
| `output.cfg` | `shelf_audiod.c` | Key=value：`output`（`internal\|usb_dac\|bluetooth`）、`vol_internal`、`vol_usb_dac`、`vol_bluetooth`、`max_volume`、`boot_volume_limit`、`auto_pause_disconnect` |
| `music.cfg` | `shelf_music.c` | Key=value：`mode`、`rgain`、`last_path`、`last_start_ms`、`last_pos_ms`（播放期间每 10 秒与指令触发时保存，用于重启续播） |
| `music.db` | `shelf_library.c` | 曲库元数据缓存文件，加速二次启动扫描 |
| `artist.cfg` | `shelf_artist.c` | Key=value：`split_artists`、`split_album_artists`、`separators` 分隔符位掩码（`;`、`/`、`&`、`,`、`feat`、`vs`、`x`、`+`、`with`、`and` 及中文全角符号） |
| `artist_exceptions.txt` | `shelf_artist.c` | 每行一个不拆分的艺人例外名（默认内置 `AC/DC`，最多 64 条，支持 `#` 注释） |
| `music_ui.cfg` | `shelf_music_style.c` | Key=value：`style=apple\|qq\|classic` |
| `keys.cfg` | `shelf_keys.c` | Key=value：`<power\|play\|next\|vol_up\|vol_down>_{tap,double,hold}=<action>`、`screen_off_vol`、`screen_off_play` |
| `power.cfg` | `shelf_power.c` | Key=value：`auto_screen_off_sec`（默认 `60`）、`idle_shutdown_min`（默认 `30`） |
| `display.cfg` | `shelf_power.c` | Key=value：`brightness`（`5..100`，800 ms 防抖落盘） |
| `theme.cfg` | `shelf_theme.c` | Key=value：`preset`（`daylight\|obsidian\|studio\|paper`）、`accent`（`terracotta\|teal\|amber\|indigo\|sage`）及可选十六进制令牌覆写（`canvas`、`surface_card`、`on_surface`、`primary`、`secondary`、`outline*`、`blur_tint_rgb/pct`、`blur_darken_pct`、`is_dark`） |
| `data/notify/` | `shelf_notify.c` | 每条通知一个原子 JSON 文件（`<app_id>__<key>.json` 或 `<app_id>__<ts>-<pid>-<seq>.json`），包含 `app_id`、`key`、`title`、`body`、`priority`（`0..2`）、`timestamp` |
| `data/<app_id>/` | `shelf_storage.c` | 应用私有持久化目录（如 `data/notes/`、`data/bluetooth/`、`data/wifi/`） |

---

## 4. 服务总线、全局边缘手势与 HiBy R1 硬件加固（v3.0）

### 4.1 第一性原理服务总线（`src/shelf_services.h/.c`）

为彻底消除内置应用与 `shelf_ui.c` 之间的循环 `extern` 耦合，`shelf_services` 在启动时通过 `shelf_svc_register_shell()` 注册一次壳层能力，向全系统提供零堆内存服务总线：

- **壳层能力路由**：统一提供 `shelf_svc_toast()`、`shelf_svc_volume_hud()`、`shelf_svc_screen_off()`、`shelf_svc_open_app()`、`shelf_svc_open_settings()` 与 `shelf_svc_take_pending_subpage()`。
- **单槽返回拦截与静态注册表**：集中管理前台返回回调（`shelf_svc_set_back_handler()` / `shelf_svc_dispatch_back()`）、固定容量后台定时槽（`SHELF_SVC_MAX_BG_TICKS = 8`）与实时主题变更监听器（`SHELF_SVC_MAX_THEME_CBS = 16`，零堆内存分配）。
- **单点 `stat()` 缓存 IPC 读取**：`shelf_svc_music_state()` 与 `shelf_svc_audio_state()` 监控 `/tmp/shelfd.state` 与 `/tmp/shelf-audiod.state` 的 `(st_dev, st_ino, st_size, st_mtime)`，文件未变时直接命中缓存，避免多模块重复打开与解析状态文件。

### 4.2 全局 `indev->read_cb` 边缘手势与统一音量 HUD（`src/shelf_ui.c`）

- **指针输入拦截钩子（`pointer_hook_t`）**：在 `lv_indev_t` 的 `read_cb` 层面统一挂钩（最多 `MAX_POINTER_HOOKS = 4`），无需各应用单独接入即可实现系统级手势：
  - **全应用顶部下拉**：在任意内置应用界面内均可直接下拉呼出磨砂控制与通知中心。
  - **防误触底部上滑 Home 条（`EDGE_BOTTOM_DRAG_Y = 770`）**：需满足位移（`HOME_DRAG_COMMIT_DY = -56 px`）或快甩速度（`HOME_DRAG_FLICK_DY = -28 px`、`HOME_DRAG_FLICK_VY = -450 px/s`）方可退出，并内置 **IME 输入法优先守卫**，防止打字时误触退回桌面。
- **常驻单实例全局音量 HUD**：顶部 `312×54` 悬浮胶囊（`y = 52`，`VOL_HUD_HOLD_MS = 1400 ms`），零运行时分配、零常驻定时器，实时展示静音图标、音量进度与护耳 `max_volume` 上限刻度。

### 4.3 HiBy R1 帧缓冲与唤醒专项加固（`src/main_target.c`、`src/shelf_power.c`）

- **冷启动 Pan 复位与双缓冲同步预刷**：`fb_prepare_cold_boot()` 在 LVGL 映射 `/dev/fb0` 前先通过 `FBIOPAN_DISPLAY` 清零引导阶段残留的 `xoffset`/`yoffset`；`shelf_ui_init()` 完成后由 `fb_flush_both_buffers()` 同步重绘前后两页帧缓冲（`pass = 0..1`），杜绝冷启动半黑屏或残余开机图。
- **唤醒先双刷后亮背光**：`shelf_power.c` 中的 `wake_flush_fb_buffers()` 在 `FB_BLANK_UNBLANK` 之后、PWM 背光仍保持 `0` 时同步双刷 `/dev/fb0` 两页，再点亮背光，彻底根治面板上电/DMA 复位导致的半黑帧与旧帧闪现。
- **evdev 唤醒清队列与自适应节拍**：启动与亮屏切换时自动排空陈旧的 `input_event`（`drain_evdev_fd()`），对仍按下的手指通过 `lv_indev_wait_release()` 阻断连带点击；主循环按场景动态切换触控采样与休眠上限：
  - 拖动 / 动画运行中 / 亮屏后 `1.5 s` 提速窗（`WAKE_BOOST_MS = 1500`）：`8 ms` 采样、`2–6 ms` 主循环上限。
  - 亮屏空闲：`16 ms` 采样、`4–16 ms` 主循环上限。
  - 息屏待机：`30 ms` 采样、`5–25 ms` 主循环上限（`20 ms` 物理按键定时器保持即时响应）。

---

## 5. 64 MB 内存工程架构

HiBy R1 总内核可用内存约 55 MB（常态可用约 19 MB），且无独立 GPU。Shelf 的每个核心子系统都围绕“严格内存上限 + 零无效重绘”展开设计。

### 4.1 单映射 `mmap(MADV_RANDOM)` 字体引擎

完整的中日韩 TrueType 字体文件（`assets/fonts/ui.ttf`，约 16 MB）既不能全量读入堆内存，也不能在 8 个字号间重复映射。

- **单份只读共享映射**：`src/shelf_ui.c` 中的 `init_shared_font_mmap()` 通过 `mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0)` 仅映射一次 `ui.ttf`，并立即调用 `madvise(map, size, MADV_RANDOM)`。若省略 `MADV_RANDOM`，随机查表渲染汉字会触发内核 128 KB 顺序预读风暴，迅速挤占页缓存。
- **按字号精调字形缓存上限**：8 个全局字号共享同一块内存映射，通过 `lv_tiny_ttf_create_data_ex(..., LV_FONT_KERNING_NONE, cache_cnt)` 分配差异化的字形缓存槽位：

| 全局字号变量 | 尺寸 | 字形缓存上限 | 主要用途 |
| :--- | :---: | :---: | :--- |
| `g_font_12` | 12 px | 192 | 辅助标签、角标、A–Z 侧边索引条 |
| `g_font_14` | 14 px | 384 | 正文、副标题、曲目元数据 |
| `g_font_18` | 18 px | 224 | 列表主标题、输入框、主按钮 |
| `g_font_24` | 24 px | 96 | 子页面标题、弹窗标题、滚轮选择器 |
| `g_font_30` | 30 px | 64 | 模块标题、A–Z 拖拽气泡字母 |
| `g_font_40` | 40 px | 48 | 指标数字、倒计时读数 |
| `g_font_48` | 48 px | 48 | 一级页面大标题、计算器主显示 |
| `g_font_72` | 72 px | 24 | 锁屏与时钟特大时间显示 |

- **零字距表开销**：由于 `ui.ttf` 不含旧式 `kern` 表，`lv_conf.h` 中将 `LV_TINY_TTF_CACHE_KERNING_CNT` 设为 `0`，省去 8 份空闲字距缓存表。
- **图标符号回退**：`shelf_theme_init()` 为 `g_font_12`..`g_font_24` 挂接 `fallback = &lv_font_montserrat_14`，确保 LVGL 内置 `LV_SYMBOL_*`（如键盘退格/回车符号）渲染正常、不出现方块缺字。

### 4.2 全局静态样式表（`g_shelf_styles`）零重复分配

LVGL 对象级局部样式会为每个控件单独分配属性数组。Shelf 在 `shelf_theme_init()` 中一次性初始化全局静态 `g_shelf_styles`（`shelf_styles_t`），覆盖页面、卡片（`card`、`card_md`、`card_sm`、`card_dark`）、容器、胶囊、按压态、8 种按钮变体、字号层级、输入框与标签芯片；桌面壳层、计算器、图库等专属样式也同样采用 `static lv_style_t` 复用模式。

### 4.3 固定容量虚拟化控件池

所有长列表与网格均不按数据量创建控件树，而是复用固定槽位并随滚动偏移重绑定数据：

| 视图 | 所属模块 | 固定控件池 | 数据承载与缓存上界 |
| :--- | :--- | :--- | :--- |
| 音乐浏览列表（曲库 / 专辑 / 文件夹） | `src/music/music_browse.c` | `10` 个行槽（`MUSIC_ROW_POOL_SIZE`）+ `6` 个分组头（`MUSIC_SEC_POOL_SIZE`） | 任意曲库规模（轻量 `music_vlist_entry_t` 索引数组） |
| 双列艺人专辑网格 | `src/music/music_browse.c`、`src/music/music_cover.c` | `10` 张卡片（`MUSIC_ARTIST_POOL_SIZE`，`5 行 × 2 列`） | 有界 `12` 槽 `128×128` RGB565 LRU 封面缓存（`384 KB`） |
| 音乐播放队列 | `src/music/music_queue.c` | `10` 个行槽（`MUSIC_QUEUE_POOL_SIZE`） | 最高 `2048` 首队列（`MUSIC_QUEUE_MAX_ITEMS`） |
| 文件管理器 | `src/app_files.c` | `12` 个行槽（`FILE_POOL_SLOTS`） | 单目录最高 `256` 项（`FILE_MAX_ENTRIES`） |
| 图库三列瀑布流 | `src/app_gallery.c` | `18` 个缩略图槽（`6 行 × 3 列`，`158×158` px） | 有界 `24` 槽 RGB565 LRU 缓存（`24 × 49,928 B ≈ 1.14 MiB`），最高 `240` 张图片 |

### 4.4 生命周期作用域缓冲与分配器约束

- **杜绝常驻大 `.bss`**：解码位图、专辑封面、模糊背景、曲库副本、目录数组等全部在应用打开时动态申请，并在 `destroy()` 回调中彻底释放（同步调用 `lv_image_cache_drop()` 清除 LVGL 图像缓存引用）。
- **大块瞬态内存直走 `mmap`**：在 glibc 环境下，`shelf_ui_init()` 设置 `mallopt(M_MMAP_THRESHOLD, 128 * 1024)` 与 `M_TRIM_THRESHOLD`，确保整屏截图、模糊和图片解码等瞬态大缓冲区通过 `mmap`/`munmap` 直接归还操作系统，不抬高 `brk` 堆水位。
- **有界解码分配器**：目标端的 `libogg`/`libopusfile` 通过 `compas_opusfile_{malloc,calloc,realloc,free}`（`src/opusfile_alloc.c`）接管堆分配，确保解码器内存行为受控。

### 4.5 脏检查定时刷新（空闲 `0` Flush）

所有周期定时器（`shelf_ui.c` 中的 250 ms `ui_timer_cb`、电量、Wi-Fi/蓝牙状态图标、音乐播放页、时钟、控制中心）都缓存上一帧状态（`g_last_minute`、`g_last_batt_*`、`g_last_wifi_vis`、`g_last_bt_vis` 等），状态未变时跳过一切 LVGL 属性写入。经 `bench` 压测验证，桌面、音乐播放页、抽屉和时钟在静态空闲阶段均保持 **`0` 次显示刷新（idle flush）**。

### 4.6 RGB565 4×4 Bayer 有序抖动管线（`src/shelf_image.c`）

照片与封面解码严格遵循有界内存与色彩平滑管线：

1. **前置探测与防护**：`shelf_image_probe()` 在分配像素缓冲区前先解析文件头，拦截不支持的格式（如渐进式 JPEG、>250 万像素 PNG/BMP、>16384 px 边长），并提取 EXIF 旋转方向（`0x0112`，`1..8`）。
2. **2 的幂预缩放**：Baseline JPEG 借助 TJpgDec 的 `1/1`、`1/2`、`1/4`、`1/8` IDCT 硬件友好预缩放（`JD_USE_SCALE`），将解码峰值压在 `IMG_MAX_JPEG_PIXELS`（150 万像素）以内。
3. **方向感知重采样**：放大或轻度缩小（`< 2×`）采用定点双线性插值；重度缩小（`≥ 2×`）采用抗锯齿盒式均值滤波；透明 PNG 缩略图自动合成在暖石底色（`#EAE7E1`）上。
4. **4×4 Bayer 有序抖动**：`rgb888_to_rgb565_dither()` 在 RGB888 → RGB565 量化前叠加 4×4 Bayer 阈值矩阵（5 位 R/B 使用 `d >> 1`，6 位 G 使用 `d >> 2`），彻底消除天空、肤色与专辑封面上的色阶断层。

### 4.7 `lv_conf.h` 内存与性能预算

| 宏配置 | 设定值 | 工程意图 |
| :--- | :--- | :--- |
| `LV_COLOR_DEPTH` | `16`（RGB565） | 匹配屏幕硬件色深，帧缓冲与位图内存减半 |
| `LV_DEF_REFR_PERIOD` | `16` ms | 解除 LVGL 默认 33 ms 帧率人为上限，提升交互跟手度 |
| `LV_LINUX_FBDEV_RENDER_MODE` | `DIRECT`（`BUFFER_COUNT=2`、`MMAP=1`） | 通过 `FBIOPAN_DISPLAY` 实现双缓冲无撕裂翻页，免去额外拷贝缓冲区 |
| `LV_OBJ_STYLE_CACHE` | `1` | 跳过未设置样式属性的遍历查找 |
| `LV_CACHE_DEF_SIZE` | `1024 * 1024`（1 MiB） | 缓存当前屏幕图标与封面解码结果，避免每帧重复解压 PNG |
| `LV_IMAGE_HEADER_CACHE_DEF_CNT` | `96`（约 4 KiB） | 缓存常用图标尺寸与格式头，减少页面切换时的文件打开开销 |
| `LV_DRAW_LAYER_MAX_MEMORY` | `512 * 1024`（512 KiB） | 限制半透明合成层的瞬态显存占用 |
| `LV_DRAW_SW_CIRCLE_CACHE_SIZE` | `8`（约 1 KiB） | 复用卡片/胶囊圆角的抗锯齿四分之一圆遮罩 |
| `LV_DRAW_SW_SUPPORT_RGB565A8` | `1` | LVGL 9.5 软件缩放/变换 RGB565 封面的必选项，关闭会导致缩放封面异常 |
| `LV_USE_SNAPSHOT` | `1` | 支持单次截屏位图平移，避免双屏动画逐帧重绘完整控件树 |
| `LV_USE_IME_PINYIN` | `1`（6 候选词、内置词库） | 全系统共享中文拼音输入能力 |
| 裁剪未用控件与色彩格式 | `0` | 编译期关闭 20+ 未使用控件（`CHART`、`TABLE`、`CALENDAR`、`TABVIEW` 等）及冗余色彩格式（`L8`、`AL88`、`I1`、`COMPLEX_GRADIENTS`），压缩代码段 `.text` 常驻内存 |

---

## 6. 源码模块目录索引

| 层级 | 核心文件（`src/`） | 职责说明 |
| :--- | :--- | :--- |
| **入口与引导** | `stub/linuxrc.c`、`main_target.c`、`main_preview.c` | 目标机引导桩、R1 fbdev/evdev 加固主循环与自适应节拍、宿主机离线预览与 `bench` 压测入口 |
| **桌面壳层、服务总线与框架** | `shelf.h`、`shelf_ui.c`、`shelf_services.h/.c`、`shelf_apps.c`、`shelf_app_api.h`、`shelf_app_registry.c`、`shelf_external_app.h`、`shelf_storage.c`、`shelf_log.c` | 桌面网格与 Dock、全局 `indev->read_cb` 边缘手势、全局音量 HUD、`stat()` 缓存服务总线、应用注册表、存储与日志 |
| **主题引擎与 UI 套件** | `shelf_theme.h/.c`、`shelf_ui_kit.h/.c`、`shelf_pinyin_lut.inc`、`shelf_icon.h/.c`、`shelf_ime.h/.c`、`shelf_drawer.h/.c`、`shelf_notify.h/.c`、`shelf_notify_ui.h/.c`、`shelf_lockscreen.h/.c`、`shelf_blur.h/.c` | 实时多主题引擎（`theme.cfg`）、全局静态样式、滑动切歌卡/可折叠页头/悬浮读数镜、拼音 A–Z 索引、输入法、自适应磨砂控制中心、通知与锁屏 |
| **音乐套件（`src/music/`）** | `shelf_music_ui.h/.c`、`src/music/{music_internal.h,music_cover.c,music_home.c,music_browse.c,music_wps.c,music_queue.c}` | 主控协调器 + 6 文件领域拆分：12 槽 `384 KB` LRU 封面缓存、杂志风主页、双列艺人网格与详情专辑画廊、暖黑曜石播放页、虚拟化队列 |
| **设置中心（`src/settings/`）** | `app_settings.c`、`src/settings/{settings_internal.h,settings_audio.c,settings_connect.c,settings_system.c}`、`shelf_eq_ui.h/.c`、`shelf_fx_ui.h/.c` | 设置枢纽 + 5 文件领域拆分：音频/DSP/音乐子页、Wi-Fi/蓝牙/OTG 连接页、主题工作室/按键/锁屏/显示/关于页 |
| **日常内置应用** | `app_files.c`、`app_gallery.c`、`shelf_gallery.h/.c`、`app_clock.c`、`shelf_clock.h/.c`、`app_notes.c`、`shelf_notes.h/.c`、`app_calculator.c`、`calculator_engine.h/.c`、`app_video.c` | 文件管理、图库与大图查看、时钟与计时器、记事、计算器、视频播放器入口 |
| **媒体与图像工具** | `shelf_image.h/.c`、`shelf_cover.h/.c`、`shelf_embedded.h/.c`、`shelf_lyrics.h/.c`、`shelf_artist.h/.c`、`shelf_music_style.h/.c`、`shelf_wps.h/.c` | Bayer 抖动图像解码、封面缓存、ID3/FLAC 内嵌封面解析、LRC 歌词、多艺人拆分、音乐界面风格 |
| **系统音频服务** | `shelf_audiod.c`、`shelf_audioc.h/.c`、`shelf_dsp.h/.c`、`shelf_eq.h/.c`、`shelf_aout.h`、`shelf_aout_tinyalsa.c`、`shelf_aout_null.c` | `shelf-audiod` 服务端与客户端、双二阶 EQ/PEQ/MSEB/声场 DSP、TinyALSA 与空输出后端 |
| **音乐服务与解码器** | `shelf_music.c`、`shelf_audio.h/.c`、`shelf_library.h/.c`、`shelf_tags.h/.c`、`shelf_aiff.h/.c`、`vorbis_decoder.h/.c`、`alac_decoder.h/.c`、`mp4_demux.h/.c`、`aac_decoder.h/.c`、`opus_decoder.h/.c`、`opusfile_alloc.h/.c`、`audio_helpers.h`、`decoder_result.h` | `shelf-musicd` 服务端、FIFO/快照客户端、标签与曲库扫描、WAV/FLAC/MP3/AIFF/Vorbis/ALAC/AAC/Opus 解码器 |
| **硬件与连接** | `shelf_keys.h/.c`、`shelf_power.h/.c`、`shelf_battery.h/.c`、`shelf_net.h/.c`、`shelf_wifi.h/.c`、`shelf_bt.h/.c`、`shelf_bt_avrcp.h/.c`、`shelf_otg.h/.c` | Evdev 按键手势与 HOLD 锁、PWM 背光与空闲关机、电量采集、Wi-Fi（`wpa_supplicant`）、BlueZ A2DP/蓝牙 DAC/AVRCP、USB OTG 挂载监测 |
| **视频播放器** | `shelf_video.h`、`shelf_video_launcher.c`、`src/video/shelf_video_main.c`、`src/video/shelf_mpegps.h/.c`、`src/video/shelf_mpeg2_alloc.c` | 进程拉起与防误触遮罩、MPEG-1 PS 解复用、有界 `libmpeg2` 分配器、直写 `/dev/fb0` 播放器 |

---

**关联文档**：[设计系统](DESIGN_SYSTEM.zh-CN.md) · [开发指南](DEVELOPMENT.zh-CN.md)
