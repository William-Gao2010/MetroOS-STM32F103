# `.mapp` 自定义软件格式规范（MetroOS v1.0）

`.mapp`（Metro App Package）是为 STM32F103 + 480×800 电容触摸屏设计的轻量级 Metro 风格软件包格式。

## 1. 包头结构（`mapp_package_t`）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `magic` | `uint32_t` | 固定魔数 `0x4D415050`（ASCII `"MAPP"`），加载器启动前校验 |
| `version` | `uint16_t` | 格式版本，`0x0100` 表示 v1.0 |
| `app_id` | `uint16_t` | 全局唯一应用 ID |
| `name` | `const char *` | Metro 磁贴左下角显示名称 |
| `pkg_file` | `const char *` | 软件包文件名（如 `sensors.mapp`） |
| `tile_color` | `uint16_t` | RGB565 格式 Metro 磁贴主题色 |
| `tile_size` | `uint8_t` | 磁贴尺寸：`TILE_1X1`（218×140）或 `TILE_2X1`（448×140） |

## 2. 生命周期接口

- `on_tile_update(x, y, w, h, bg, st)`：桌面动态磁贴（Live Tile）实时内容刷新回调。
- `on_render(st, full)`：应用全屏界面渲染（`full=1` 绘制框架，`full=0` 仅局部增量刷新）。
- `on_touch(x, y, is_drag, st, force_ui, force_report)`：触屏点击与拖拽事件处理（如 `paint.mapp` 实时绘图）。

## 3. 当前已预装的 `.mapp` 软件包

1. `sensors.mapp`（`0x0001`，钴蓝宽磁贴）：实时传感器中心（光照度、MCU 温度、VDDA、IO 状态）。
2. `wave.mapp`（`0x0002`，翡翠绿方磁贴）：实时双曲线示波器与极值统计。
3. `control.mapp`（`0x0003`，活力橙方磁贴）：硬件控制中心（LED1/LED0/触控音效/蜂鸣器/刷新率）。
4. `paint.mapp`（`0x0004`，品红紫宽磁贴）：手指触控画板（5 色画笔 + 一键清屏）。
5. `about.mapp`（`0x0005`，炭灰宽磁贴）：`.mapp` 软件包管理器与系统信息。
