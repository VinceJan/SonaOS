[← 返回 README](../README.zh-CN.md) · [English](DESIGN_SYSTEM.md) | **简体中文**

# SonaOS 设计系统 — 触感声学材质（Tactile Acoustic Material）

**Tactile Acoustic Material** 是 SonaOS v3 可实时热切换的设计语言（`src/shelf_theme.h` + `src/shelf_ui_kit.h`），将博朗（Braun）工业仪器的清晰秩序与 Material 3 Expressive 的温润质感相结合，专门针对 **480×800、16 位 RGB565、无独立 GPU** 的便携触控硬件打磨。

---

## 1. 设计理念

1. **实时可切换的声学表面**：全部 `SHELF_COL_*` 令牌均通过单一静态活跃调色板（`shelf_theme_active()`）动态解析，支持在 **声学暖白（Acoustic Daylight）**、**暗夜黑曜（Obsidian Night）**、**墨玉青黛（Deep Studio）** 与 **羊皮纸（Warm Paper）** 四套预设、五种强调色及 `/opt/shelf/theme.cfg` 自定义色表间 **零堆内存实时热切**。
2. **克制的深色沉浸（Warm Obsidian）**：暖曜石深色（`SHELF_DARK_*`，`#141312`）始终锚定在媒体沉浸场景——音乐正在播放页（WPS）、全屏看图器与 EXIF 信息浮层、以及锁屏界面，使封面与照片在任意全局主题下都自然浮现、无眩光干扰。
3. **无阴影的物理层次**：在无 GPU 的 MIPS32 处理器上，软件高斯阴影既消耗帧时间又容易在 RGB565 上产生色带。层级关系完全依靠阶梯式表面明度、`1 px` 精细描边、克制的圆角（`16–28 px`）以及触感微反馈（`+2 px` 按压下沉与外环）来建立。
4. **单手掌机人机工程**：交互控件默认满足 `48 px` 触控热区（`SHELF_TOUCH_MIN`，底线 `44 px`），遵守全应用边缘手势安全区与 IME 输入法优先防误触规则，并通过避指悬浮读数镜确保 3 英寸小屏精确调参不遮挡视线。

---

## 2. 色彩令牌表（`src/shelf_theme.h`）

### 2.1 日光工作室浅色调色板

#### 表面与中性色

| 令牌宏 | 色值（Hex） | 用途说明 |
| :--- | :--- | :--- |
| `SHELF_COL_CANVAS` | `#F8F7F4` | 暖雪花石膏（Warm Alabaster）默认页面画布 |
| `SHELF_COL_WALLPAPER_BASE` | `#EFECE6` | 桌面暖石（Warm Stone）背景底色 |
| `SHELF_COL_WALLPAPER_RING` | `#E4DFD6` | 建筑感声学装饰环 |
| `SHELF_COL_SURFACE_CARD` | `#FFFFFF` | 抬升陶瓷白卡片、Dock 底座、计算器数字键帽 |
| `SHELF_COL_SURFACE_LOW` | `#F2F0EC` | 分段控件底槽、内嵌圆形图标底、浅色卡片按压态 |
| `SHELF_COL_SURFACE_CONTAINER` | `#EAE7E1` | 搜索框、弹窗取消按钮、输入法底盘、禁用态滑块轨道 |
| `SHELF_COL_SURFACE_HIGH` | `#DFDBD3` | 柔和容器按压态、滑块/开关关闭态轨道 |
| `SHELF_COL_SCRIM` | `#141312` | 弹窗与底部抽屉半透明遮罩（`opa = 145`） |

#### 文字墨色、描边与高对比胶囊

| 令牌宏 | 色值（Hex） | 用途说明 |
| :--- | :--- | :--- |
| `SHELF_COL_ON_SURFACE` | `#181715` | 暖曜石主文字墨色 |
| `SHELF_COL_ON_SURFACE_VARIANT` | `#57534E` | 暖岩灰次要文本与图标 |
| `SHELF_COL_ON_SURFACE_MUTED` | `#87827A` | 占位提示、时间戳、说明文字、禁用标签 |
| `SHELF_COL_OUTLINE` | `#CBC6BC` | 线框按钮、未激活页码点、关闭态开关边框 |
| `SHELF_COL_OUTLINE_SUBTLE` | `#E5E1D9` | `1 px` 精致卡片外框与列表分隔线 |
| `SHELF_COL_INK_PILL` | `#1E1D1B` | 高对比激活标签胶囊、全局 Toast、深色主按钮 |
| `SHELF_COL_ON_INK_PILL` | `#F8F7F4` | `SHELF_COL_INK_PILL` 上的前景色 |

#### 品牌强调色、语义色与预混不透明选中行底色

| 令牌宏 | 色值（Hex） | 用途说明 |
| :--- | :--- | :--- |
| `SHELF_COL_PRIMARY` | `#C84B31` | **声学赤陶（Acoustic Terracotta）** 主强调色 |
| `SHELF_COL_PRIMARY_PRESSED` | `#A83B24` | 主按钮按压态 |
| `SHELF_COL_ON_PRIMARY` | `#FFFFFF` | 主色上的前景文字/图标 |
| `SHELF_COL_PRIMARY_CONTAINER` | `#FCEAE5` | 激活底部导航胶囊、选中标签芯片、柔和主按钮 |
| `SHELF_COL_ON_PRIMARY_CONTAINER` | `#6E2112` | 主色容器上的前景色 |
| `SHELF_COL_SECONDARY` | `#2A7B6F` | **声学青绿（Acoustic Teal）**（Wi-Fi / 蓝牙 / USB DAC / 次要操作） |
| `SHELF_COL_ON_SECONDARY` | `#FFFFFF` | 次强调色上的前景色 |
| `SHELF_COL_SECONDARY_CONTAINER` | `#E2F2EF` | 次强调色柔和容器 |
| `SHELF_COL_ON_SECONDARY_CONT` | `#13443D` | 次强调色容器上的前景色 |
| `SHELF_COL_SUCCESS` / `_CONTAINER` | `#237A57` / `#E2F3EC` | 成功状态与徽章 |
| `SHELF_COL_WARNING` / `_CONTAINER` | `#B96B12` / `#FDF0DF` | 警示与音量上限提示 |
| `SHELF_COL_ERROR` / `_CONTAINER` / `ON_ERROR_CONTAINER` | `#C62828` / `#FDE8E8` / `#7A1616` | 删除等危险操作与错误提示 |
| `SHELF_COL_ROW_SEL_WARM` | `#FDF2EE` | 预混不透明赤陶选中行底色（`LV_OPA_COVER`） |
| `SHELF_COL_ROW_SEL_TEAL` | `#ECF6F4` | 预混不透明青绿选中行底色（`LV_OPA_COVER`） |
| `SHELF_COL_ROW_SEL_STONE` | `#F1EFEA` | 预混不透明暖石选中行底色（`LV_OPA_COVER`） |

#### 分类柔和配色对（设置图标徽章与文件类型徽章）

| 分类 | 前景宏与色值 | 背景宏与色值 |
| :--- | :--- | :--- |
| 音频（Audio） | `SHELF_COL_CAT_AUDIO_FG` `#C84B31` | `SHELF_COL_CAT_AUDIO_BG` `#FCEAE5` |
| 音乐（Music） | `SHELF_COL_CAT_MUSIC_FG` `#C23B58` | `SHELF_COL_CAT_MUSIC_BG` `#FCE7EC` |
| 连接（Connect） | `SHELF_COL_CAT_CONNECT_FG` `#2A7B6F` | `SHELF_COL_CAT_CONNECT_BG` `#E2F2EF` |
| 系统（System） | `SHELF_COL_CAT_SYSTEM_FG` `#4A5568` | `SHELF_COL_CAT_SYSTEM_BG` `#EAEFF5` |
| 文件（Files） | `SHELF_COL_CAT_FILES_FG` `#B47418` | `SHELF_COL_CAT_FILES_BG` `#FAF0DE` |
| 媒体（Media） | `SHELF_COL_CAT_MEDIA_FG` `#B8522E` | `SHELF_COL_CAT_MEDIA_BG` `#FAEBE5` |

---

### 2.2 暖曜石沉浸深色调色板

| 令牌宏 | 色值（Hex） | 用途说明 |
| :--- | :--- | :--- |
| `SHELF_DARK_CANVAS` | `#141312` | 纯净暖曜石底面（零色带） |
| `SHELF_DARK_SURFACE_LOW` | `#1D1B19` | 深色卡片、歌词面板、EXIF 信息底部抽屉 |
| `SHELF_DARK_SURFACE` | `#272522` | 深色按钮、播控键 |
| `SHELF_DARK_SURFACE_HIGH` | `#35322E` | 深色按压态、深色滑块底槽 |
| `SHELF_DARK_ON_SURFACE` | `#F5F3EF` | 暖象牙白主文字与图标 |
| `SHELF_DARK_ON_VARIANT` | `#ABA59C` | 次要深色元数据 |
| `SHELF_DARK_ON_MUTED` | `#736E67` | 非当前行歌词、弱化提示 |
| `SHELF_DARK_OUTLINE` | `#3A3632` | `1 px` 深色细描边与分隔线 |
| `SHELF_DARK_PRIMARY` | `#E86348` | 深底高亮赤陶强调色 |
| `SHELF_DARK_PRIMARY_CONTAINER` | `#3D231C` | 深色柔和激活胶囊 |
| `HOME_INDICATOR_DARK`（`shelf_ui.c`） | `#F5F3EE` | 深色沉浸界面上的底部 Home 指示条 |

运行时保留 `g_shelf_palette_light` 与 `g_shelf_palette_dark` 作为基准参考表，而实际渲染统一读取 `shelf_theme_active()`（所有 `SHELF_COL_*` 宏均展开为 `shelf_theme_active()->...`）；如需生成无透明通道的预混色，可调用 `shelf_color_mix_hex(fg, bg, fg_pct)`。

### 2.3 实时多主题引擎：4 预设、5 强调色与 `theme.cfg`（v3.0）

| 预设（`preset=`） | 名称 | 明暗 | 页面画布 | 卡片表面 | 主文字墨色 | 抽屉磨砂着色 |
| :--- | :--- | :---: | :--- | :--- | :--- | :--- |
| `daylight` | 声学暖白 | 日间 | `#F8F7F4` | `#FFFFFF` | `#181715` | `#F5F3EE`（`76%`，压暗 `0%`） |
| `obsidian` | 暗夜黑曜 | 暗夜 | `#121110` | `#1C1A18` | `#F4F1EB` | `#141312`（`68%`，压暗 `30%`） |
| `studio` | 墨玉青黛 | 暗夜 | `#0F1619` | `#172226` | `#ECF2F4` | `#0F1619`（`70%`，压暗 `28%`） |
| `paper` | 羊皮纸 | 日间 | `#F4EDE0` | `#FBF7EF` | `#241E16` | `#EFE7D8`（`76%`，压暗 `0%`） |

**5 种精选强调色（`accent=`）**：`terracotta` 陶土红（浅 `#C84B31` / 深 `#E8684C`）、`teal` 青黛绿（`#2A7B6F` / `#42A899`）、`amber` 琥珀金（`#B87314` / `#E39C38`）、`indigo` 黛青蓝（`#3E5C9A` / `#6B8FD6`）、`sage` 鼠尾草（`#4A7C59` / `#6EA87F`）。

**TF 卡自定义覆写（`/opt/shelf/theme.cfg`）**：支持按需覆写 `preset`、`accent`、`is_dark`、`canvas`、`wallpaper_base`、`wallpaper_ring`、`surface_card`、`surface_low`、`surface_container`、`surface_high`、`on_surface`、`on_surface_variant`、`on_surface_muted`、`primary`、`secondary`、`outline`、`outline_subtle`、`blur_tint_rgb`、`blur_tint_pct`、`blur_darken_pct`。调用 `shelf_theme_apply()` 后引擎自动派生容器色与不透明选中行底色，原地重绑全局 `g_shelf_styles`（零堆内存分配），递增 `shelf_theme_generation()` 并通过 `shelf_svc_notify_theme_changed()` 广播全系统视图刷新。

---

## 3. 字号体系、间距网格与安全区

### 3.1 八级字号体系

全部字号共享 `assets/fonts/ui.ttf` 的单份只读 `mmap` 映射（`g_font_12`..`g_font_72`），并在 `src/shelf_theme.h` 中配置逐级回退链：

| 语义宏 | 对应字体 | 字号 | 共享样式（`g_shelf_styles`） | 典型使用场景 |
| :--- | :--- | :---: | :--- | :--- |
| `SHELF_FONT_HERO` | `g_font_72` | 72 px | — | 锁屏与时钟特大时间 |
| `SHELF_FONT_DISPLAY` | `g_font_48` | 48 px | `txt_display` | 一级页面大标题（`y=52`）、计算器主结果 |
| `SHELF_FONT_METRIC` | `g_font_40` | 40 px | — | 核心数值读数、秒表/计时器 |
| `SHELF_FONT_TITLE_LG` | `g_font_30` | 30 px | `txt_title_lg` | 分区标题、A–Z 拖拽气泡字母 |
| `SHELF_FONT_TITLE_MD` | `g_font_24` | 24 px | `txt_title_md` | 子页标题、弹窗与抽屉标题、滚轮文字 |
| `SHELF_FONT_BODY_LG` | `g_font_18` | 18 px | `txt_body_lg` / `txt_dark_primary` | 列表主标题、搜索输入、主按钮文字 |
| `SHELF_FONT_BODY` | `g_font_14` | 14 px | `txt_body` / `txt_variant` / `txt_dark_muted` | 常规正文、副标题、右侧数值、标签芯片 |
| `SHELF_FONT_CAPTION` | `g_font_12` | 12 px | `txt_caption` | 徽章、底部导航文案、时间戳、A–Z 索引条 |

### 3.2 间距、圆角与栅格常量

| 类别 | 宏常量 | 数值 |
| :--- | :--- | :--- |
| **4/8 px 间距阶梯** | `SHELF_SPACE_{XXS,XS,SM,MD,LG,XL,XXL}` | `4`、`8`、`12`、`16`、`20`、`24`、`32` px |
| **视口与内容区** | `SHELF_W`、`SHELF_H`、`SHELF_MARGIN_X`、`SHELF_CONTENT_W` | `480`、`800`、`20`、`440` px |
| **触控尺寸** | `SHELF_TOUCH_MIN` | `48` px（最小不低于 `44` px） |
| **圆角阶梯** | `SHELF_RAD_{XS,SM,MD,LG,XL,XXL,PILL}` | `8`、`12`、`16`、`20`、`24`、`28`、`9999` px |
| **标题栏锚点** | `SHELF_HDR_LARGE_TITLE_Y`、`SHELF_HDR_SUB_Y`、`SHELF_HDR_SUB_CONTENT_Y` | `52`、`36`、`116` px（带副标题时 `124` px） |

### 3.3 480×800 视口安全区划分

```mermaid
flowchart TD
    Z1["y = 0..44 | 状态栏 (SHELF_STATUS_BAR_H=44) — 顶部下拉手势热区 y < 36 (EDGE_TOP_MAX_Y)"]
    Z2["y = 36..116 | 页面标题区 (一级页大标题 y=52 / 子页返回键 y=36，正文起始 y=116)"]
    Z3["y = 116..670 | 应用主内容区 (x = 20..460, SHELF_CONTENT_W = 440；输入弹窗 y = 112..336 避开 438px 输入法)"]
    Z4["y = 674..750 | 可选悬浮底部导航胶囊 (x=16, w=448, h=76, r=38) — 交互内容底线 y <= 754 (SHELF_HOME_SAFE_Y)"]
    Z5["y = 756..800 | 系统 Home 条触控带 (SHELF_HOME_HIT_Y=756，视觉指示条 y=784，底部上滑手势区 y > 748)"]

    Z1 --> Z2 --> Z3 --> Z4 --> Z5
```

> **红线约定**：应用内任何可点击控件底部均不得越过 `y = 754`（`SHELF_HOME_SAFE_Y`）。`y = 756..800` 归属系统 Home 指示条（`EDGE_BOTTOM_DRAG_Y = 770` 且内置 IME 优先防误触），`y < 36`（`EDGE_TOP_MAX_Y`）通过全局 `indev->read_cb` 钩子支持在所有应用内下拉控制中心，`y = 52..106` 为单实例全局音量 HUD（`312×54`）悬浮区。

---

## 4. RGB565 硬件工艺红线

HiBy R1 屏幕为纯软件渲染的 16 位 RGB565（红 5 位、绿 6 位、蓝 5 位）面板，以下五条工艺规范对所有 UI 代码具有强制约束力：

1. **禁止纵向渐变（`LV_GRAD_DIR_NONE`）**：在暖石、暖曜石等低饱和中性色上使用纵向渐变，5/6 位色深会出现肉眼可见的台阶状色带。一律使用纯色表面（`#EFECE6`、`#F8F7F4`、`#141312`）配合 `1 px` 细描边。
2. **卡片内选中行必须用预混不透明色（`LV_OPA_COVER`）**：在开启 `clip_corner = true` 的圆角陶瓷卡片（`r = 24`）内部，若为选中行设置半透明背景，LVGL 的 RGB565 圆角裁切合成器会在 `y = 24` 处留下一条明显的横缝。务必使用 `LV_OPA_COVER` 搭配预混色令牌 `SHELF_COL_ROW_SEL_WARM`（`#FDF2EE`）、`SHELF_COL_ROW_SEL_TEAL`（`#ECF6F4`）、`SHELF_COL_ROW_SEL_STONE`（`#F1EFEA`），或通过 `shelf_color_mix_hex()` 预混。
3. **照片与封面强制走 4×4 Bayer 有序抖动**：所有 JPEG/PNG/BMP 图像统一经 `shelf_image_decode_fit()` / `shelf_image_decode_cover()`（`src/shelf_image.c`）解码，在 RGB888 → RGB565 量化前叠加 4×4 Bayer 抖动矩阵（`rgb888_to_rgb565_dither()`），消除天空、肤色与渐变封面色块断层。
4. **必须保持 `LV_DRAW_SW_SUPPORT_RGB565A8 = 1`**：`lv_conf.h` 中严禁关闭该宏。LVGL 9.5 软件渲染器在对 RGB565 专辑封面执行缩放/变换时依赖 `RGB565A8` 内部路径，关闭会导致封面空白或花屏。
5. **全系统零投影阴影（`shadow_width = 0`）**：`shelf_theme.c` 所有表面样式均显式清零 `shadow_width` 与 `outline_width`，以 `1 px` `SHELF_COL_OUTLINE_SUBTLE`（浅底）和 `SHELF_DARK_OUTLINE`（深底）界定边界，既利落又省 CPU。

---

## 5. `shelf_ui_kit.h` 组件套件与编码范式

新建或重构页面时，优先组合 `src/shelf_ui_kit.h` 控件与 `g_shelf_styles` 全局静态样式，避免逐个手写局部样式。

### 5.1 基础图元与标准页头

| 接口 | 说明 |
| :--- | :--- |
| `shelf_ui_apply_page(parent, dark)` / `shelf_ui_page_create(parent, dark)` | 应用 `page_light`（`#F8F7F4`）或 `page_dark`（`#141312`）并关闭页面滚动 |
| `shelf_ui_box(parent, x, y, w, h)` | 零样式干净容器（透明背景、零内边距、零边框、不可滚动） |
| `shelf_ui_label(parent, text, font, color)` | 指定字号与十六进制颜色的非可点击标签 |
| `shelf_ui_divider(parent, x, y, w, dark)` | 复用 `divider_light` / `divider_dark` 的 `1 px` 分隔线 |
| `shelf_ui_icon(parent, name, x, y, size, color)` | 加载 `assets/icons/<name>.png`（48 px 白色 PNG），自动缩放至 `size` 并着色 |
| `shelf_ui_scroll_col(parent, x, y, w, h)` | 隐藏滚动条、零内边距的纵向滚动列 |
| `shelf_ui_header_large(...)` | 一级页面 `48 px` 大标题（`y=52`）+ 可选副标题与右上角操作按钮 |
| `shelf_ui_header_sub(...)` | 子页面 `48×48` 圆形返回键（`y=36`）+ `24 px` 标题 + 可选副标题 |
| `shelf_ui_home_indicator(...)` | 底部 Home 触控区（`y=756..800`）+ 居中指示条（`y=784`） |

### 5.2 导航、卡片与列表行

| 接口 / 结构 | 说明 |
| :--- | :--- |
| `shelf_ui_seg_tabs_create()` / `shelf_ui_seg_tabs_set_active()` | 最多 5 项分段标签栏，带 `160 ms` 平滑滑动高亮胶囊（`dark_pill=true` 为墨黑胶囊，`false` 为陶瓷白） |
| `shelf_ui_bottom_nav_create()` / `shelf_ui_bottom_nav_set_active()` | 悬浮陶瓷底栏（`x=16, y=674..750, w=448, h=76, r=38`，最多 4 项，避让 `y=756` Home 区） |
| `shelf_ui_card_group(parent, y, h)` / `shelf_ui_card_create(parent, x, y, w, h)` | 陶瓷白分组卡片（`r=24`、`1 px` `#E5E1D9` 细框、`clip_corner=true`） |
| `shelf_ui_list_row(...)` | 标准列表行：可选 `40×40` 柔和圆形图标徽章、主副标题、右对齐数值、右箭头、按压态及缩进分隔线 |
| `shelf_ui_section_header(parent, y, w, text)` | 赤陶色字母/分组标题 + 右延细分隔线 |
| `shelf_ui_empty_state(parent, y, icon, title, hint)` | 居中 `72×72` 圆形图标徽章 + 标题 + 折行提示 |

### 5.3 交互控件

- **触感开关（`shelf_switch_t`）**：`shelf_ui_switch_create()` 构建 `56×48` 触控区 + `52×30` 圆角轨道 + `22×22` 滑块；在点击回调中调用 `shelf_ui_switch_set(&sw, new_val, true)` 触发 `120 ms` 滑动动画。
- **八种按钮变体（`shelf_ui_button`）**：`SHELF_BTN_FILLED`、`SHELF_BTN_TONAL`、`SHELF_BTN_SECONDARY`、`SHELF_BTN_OUTLINED`、`SHELF_BTN_DESTRUCTIVE`、`SHELF_BTN_ICON_CIRCLE`、`SHELF_BTN_ICON_TONAL`、`SHELF_BTN_ICON_DARK`；自动适配纯图标、纯文字与图标+文字居中布局。
- **标签芯片与统一禁用态**：`shelf_ui_chip()` + `shelf_ui_chip_set_selected()`。调用 `shelf_ui_set_disabled(obj, true)` 可递归为容器、滑块（同步灰化轨道/指示条/旋钮）、文本和图标应用 `LV_STATE_DISABLED`，传 `false` 后无损恢复原色。
- **四种滑块变体（`shelf_slider_kind_t`）**：
  - `SHELF_SLIDER_PRECISION`：`8 px` 精细横轨 + `24 px` 白色带 `3 px` 强调环旋钮（通过 `ext_click_area` 扩大纵向点击区）。
  - `SHELF_SLIDER_BIPOLAR`：以 `0` 为中心的对称双向横滑块（`LV_SLIDER_MODE_SYMMETRICAL`）。
  - `SHELF_SLIDER_PILL`：`52 px` 粗胶囊滑块（控制中心亮度/音量专用，无独立圆钮）。
  - `SHELF_SLIDER_VERTICAL_EQ`：`6 px` 竖向录音棚推子 + 双向填充 + `24×12` 实心推子帽。
  - 双向滑块推荐配合 `shelf_ui_slider_snap_zero(v, threshold)` 实现中心零点吸附（如 ±1 dB 或 ±5 MSEB 零点挡位）。
- **带清除键的搜索栏（`shelf_ui_search_bar`）**：`440×52` 圆角胶囊输入框（`r=26`），自动绑定 `shelf_ime_attach()`，左侧搜索图标，有输入时右侧自动显示 `36×36` 清除按钮（`ext_click_area=4` → 实际 `44×44` 点击区）。
- **徽章与滚轮**：`shelf_ui_badge(parent, text, bg, fg)` 与 `shelf_ui_style_roller(roller)`。

### 5.4 A–Z / `#` 与中文拼音快滑索引条（`shelf_index_bar_t`）

- `shelf_ui_index_bar_create()` 在屏幕右侧（`x = 444..480`，宽 `36 px`）构建 `A`–`Z` + `#` 快滑条，拖动时左侧浮现 `64×64` 赤陶色大号字母气泡。
- `shelf_ui_index_bar_set_mask()` 通过 27 位掩码（`bit 0='A'..bit 25='Z'`, `bit 26='#'`）将空分组字母淡化。
- `shelf_pinyin_initial(const char * utf8)` 零堆内存分类首字母，覆盖 ASCII、拉丁重音字母、全角字母以及 `U+4E00..U+9FA5` 常用汉字拼音首字母（静态查表 `src/shelf_pinyin_lut.inc`）。

### 5.5 弹窗、底部抽屉与动效时长

- `shelf_ui_confirm_dialog()`：在 `g_shelf_styles.scrim`（`opa 145`）上居中展示 `392×224` 陶瓷白卡片，取消键固定使用暖石底（`SHELF_BTN_SECONDARY`）确保边界清晰，确认键支持 `FILLED` 或 `DESTRUCTIVE`。
- `shelf_ui_input_dialog()`：锚定在视口上半区（`y = 112`，高 `224 px`），确保输入框与确认/取消键完全避开 `438 px` 拼音软键盘。
- `shelf_ui_bottom_sheet()`：全宽顶部 `28 px` 圆角抽屉（支持浅色/暖曜石深色），内置拖动手柄、标题/副标题、关闭按钮及 `shelf_anim_sheet_enter()` 滑入动画。
- **动效节奏与曲线常量**：`SHELF_ANIM_MICRO_MS`（`120 ms` 开关/悬浮镜淡入淡出）、`SHELF_ANIM_TAB_MS` / `SHELF_ANIM_COLLAPSE_MS`（`160 ms`）、`SHELF_ANIM_SLIDE_MS`（`180 ms` 方向标签滑动与 Push/Pop）、`SHELF_ANIM_SHEET_MS`（`210 ms` 抽屉/弹窗/输入法）、`SHELF_ANIM_SPRING_MS` / `SHELF_ANIM_ZOOM_MS`（`240 ms` Q 弹回弹与应用缩放）。内置 4 种曲线（`shelf_anim_curve_t`）：`SHELF_CURVE_EASE_OUT`、`SHELF_CURVE_EASE_IN_OUT`、`SHELF_CURVE_SPRING`（约 8% 过冲）与 `SHELF_CURVE_SPRING_SOFT`（约 4% 柔和贝塞尔回落）。

### 5.6 v3.0 触感动效、可折叠页头、滑动切歌卡与悬浮读数镜

- **方向滑动与 Push/Pop**：`shelf_anim_page_slide()`、`shelf_anim_push_in()` 与 `shelf_anim_pop_out()` 仅通过 `translate_x`（默认 `120 px` 紧凑位移）完成入场，彻底避开高开销的全屏半透明合成层；`shelf_anim_slider_to()` 驱动均衡器一键电动平滑复位。
- **可折叠悬浮页头（`shelf_collapsible_header_t`）**：`shelf_ui_collapsible_init()` 联动滚动列表、大标题与悬浮搜索/面包屑栏，随滚动平滑收起标题、钉住顶部不透明挡板与 `1 px` 细线，并提供点顶回滚；内置整数脏检查（`last_offset`），钉住后继续滚动零额外开销。
- **交互式滑动切歌卡（`shelf_swipe_deck_t`）**：`shelf_ui_swipe_deck_attach()` 提供纯整数阻尼橡皮筋（`shelf_motion_rubber_band()`）与方向锁轴（`shelf_motion_lock_axis()`），在音乐主卡、迷你播放条、播放页（WPS）、控制中心播控卡与锁屏中横向拖拽即可露出背后磨砂玻璃下一曲/上一曲预显（`SHELF_SWIPE_STYLE_GLASS_LIGHT` / `GLASS_DARK` / `DISMISS`）。
- **避指悬浮读数与键帽放大镜（`shelf_drag_bubble_t`）**：`shelf_ui_drag_bubble_init()` 统一渲染参数胶囊（`SHELF_BUBBLE_VALUE`：GEQ/PEQ/MSEB dB、播放页进度时间、音量/亮度）与 `48×56` 陶瓷键帽弹窗（`SHELF_BUBBLE_KEYCAP`：3 寸小屏输入法按键放大），稳定锚定在手指上方。
- **触感微反馈**：`shelf_ui_add_tactile()` 为控件附加零分配按压态（`SHELF_TACTILE_NUDGE`、`SHELF_TACTILE_ICON_RING`、`SHELF_TACTILE_PULSE_LIGHT`、`SHELF_TACTILE_PULSE_DARK`）。

### 5.7 标准组件编写示例

```c
#include "shelf_ui_kit.h"

static shelf_switch_t g_sw;
static lv_obj_t * g_gain_slider;

static void on_gain_changed(lv_event_t * e)
{
    lv_obj_t * s = lv_event_get_target_obj(e);
    int32_t v = shelf_ui_slider_snap_zero(lv_slider_get_value(s), 1);
    if (v != lv_slider_get_value(s)) lv_slider_set_value(s, v, LV_ANIM_OFF);
    /* 应用增益值 v */
}

static void on_toggle(lv_event_t * e)
{
    (void) e;
    bool next = !shelf_ui_switch_get(&g_sw);
    shelf_ui_switch_set(&g_sw, next, true);
    shelf_ui_set_disabled(g_gain_slider, !next);
}

static void build_settings_card(lv_obj_t * parent)
{
    shelf_ui_apply_page(parent, false);
    shelf_ui_header_sub(parent, "均衡器", "10 段图形均衡", on_back_cb, NULL);

    lv_obj_t * card = shelf_ui_card_group(parent, SHELF_HDR_SUB_CONTENT_Y + 8, 152);
    shelf_ui_list_row(card, 0, 72, false,
                      "graphic_eq", SHELF_COL_CAT_AUDIO_BG, SHELF_COL_CAT_AUDIO_FG,
                      "启用均衡", "开启后实时生效", NULL, false, NULL, NULL);
    shelf_ui_switch_create(&g_sw, card, SHELF_CONTENT_W - 72, 12,
                           true, SHELF_COL_PRIMARY, on_toggle, NULL);

    g_gain_slider = shelf_ui_slider(card, 20, 88, SHELF_CONTENT_W - 40, 48,
                                    SHELF_SLIDER_BIPOLAR, -12, 12, 0,
                                    SHELF_COL_PRIMARY, on_gain_changed, NULL);
}
```

---

**关联文档**：[系统架构](ARCHITECTURE.zh-CN.md) · [开发指南](DEVELOPMENT.zh-CN.md)
