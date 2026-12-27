#!/usr/bin/env python3
"""
Generate crisp 1:1 native bitmap fonts (no blocky 3x/4x scaling!) using Windows GDI:
- 8x16 ASCII (0x20..0x7E)
- 16x16 Chinese glyphs (exact needed set for MetroOS)
Output: d:\stm32\sensor_monitor\firmware\src\font_cn.h
"""
import ctypes
from ctypes import wintypes

gdi32 = ctypes.windll.gdi32
user32 = ctypes.windll.user32

# Needed Chinese characters for MetroOS UI
CN_CHARS = (
    "系统监视器传感器波形控制画板应用包开始菜单返回提示音"
    "光照强度芯片温度供电电压硬件状态运行中已安装清空重置"
    "绿灯心跳闪烁关闭开启静音刷新率毫秒点击打开桌面板载"
    "内存闪存进程正常待机触摸坐标欢迎使用主页退出蜂鸣"
    "闹钟设置文件管理器计算器小时分钟开关停止响铃清除预览"
    "大小目录配置当前时间目标定时触发校准关于版本字节"
)
# Deduplicate preserving order
seen = set()
UNIQUE_CN = []
for ch in CN_CHARS:
    if ch not in seen:
        seen.add(ch)
        UNIQUE_CN.append(ch)


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD),
        ("biWidth", wintypes.LONG),
        ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD),
        ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD),
        ("biXPelsPerMeter", wintypes.LONG),
        ("biYPelsPerMeter", wintypes.LONG),
        ("biClrUsed", wintypes.DWORD),
        ("biClrImportant", wintypes.DWORD),
    ]


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", wintypes.DWORD * 3)]


def render_glyph(ch: str, w: int, h: int, font_name: str, font_h: int, weight: int = 400) -> list[int]:
    hdc = gdi32.CreateCompatibleDC(0)
    bmi = BITMAPINFO()
    bmi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.bmiHeader.biWidth = w
    bmi.bmiHeader.biHeight = -h  # top-down
    bmi.bmiHeader.biPlanes = 1
    bmi.bmiHeader.biBitCount = 32
    bmi.bmiHeader.biCompression = 0

    bits = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(hdc, ctypes.byref(bmi), 0, ctypes.byref(bits), 0, 0)
    old_bmp = gdi32.SelectObject(hdc, hbmp)

    # Clear black
    buf_size = w * h * 4
    ctypes.memset(bits, 0, buf_size)

    # Non-antialiased crisp bitmap font
    hfont = gdi32.CreateFontW(
        -font_h, 0, 0, 0, weight, 0, 0, 0,
        134,  # GB2312_CHARSET
        0, 0, 3,  # NONANTIALIASED_QUALITY
        0, font_name,
    )
    old_font = gdi32.SelectObject(hdc, hfont)
    gdi32.SetTextColor(hdc, 0x00FFFFFF)
    gdi32.SetBkMode(hdc, 1)  # TRANSPARENT

    rect = wintypes.RECT(0, 0, w, h)
    # DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX
    user32.DrawTextW(hdc, ch, 1, ctypes.byref(rect), 0x00000825)

    raw = (ctypes.c_ubyte * buf_size).from_address(bits.value)
    out = []
    bytes_per_row = (w + 7) // 8
    for y in range(h):
        for bx in range(bytes_per_row):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w:
                    idx = (y * w + x) * 4
                    if raw[idx] > 128 or raw[idx + 1] > 128 or raw[idx + 2] > 128:
                        b |= (0x80 >> bit)
            out.append(b)

    gdi32.SelectObject(hdc, old_font)
    gdi32.DeleteObject(hfont)
    gdi32.SelectObject(hdc, old_bmp)
    gdi32.DeleteObject(hbmp)
    gdi32.DeleteDC(hdc)
    return out


def main():
    out_path = r"d:\stm32\sensor_monitor\firmware\src\font_cn.h"
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("#ifndef FONT_CN_H\n#define FONT_CN_H\n#include <stdint.h>\n\n")

        # 1. Crisp 8x16 ASCII (Consolas / Segoe UI style)
        f.write("/* Crisp 8x16 native ASCII font (0x20..0x7E) */\n")
        f.write("static const uint8_t g_font8x16[95][16] = {\n")
        for code in range(0x20, 0x7F):
            g = render_glyph(chr(code), 8, 16, "Consolas", 15, 400)
            hexs = ",".join(f"0x{b:02X}" for b in g)
            f.write(f"    {{{hexs}}}, /* 0x{code:02X} */\n")
        f.write("};\n\n")

        # 2. Crisp 16x16 Chinese glyphs (SimSun 16px = razor-sharp 1:1 bitmap!)
        f.write("typedef struct { uint32_t utf8; uint8_t data[32]; } cn_glyph16_t;\n\n")
        f.write(f"static const cn_glyph16_t g_cn16[{len(UNIQUE_CN)}] = {{\n")
        for ch in UNIQUE_CN:
            u = ch.encode("utf-8")
            key = (u[0] << 16) | (u[1] << 8) | u[2]
            g = render_glyph(ch, 16, 16, "SimSun", 16, 400)
            hexs = ",".join(f"0x{b:02X}" for b in g)
            f.write(f"    {{ 0x{key:06X}UL, {{{hexs}}} }}, /* {ch} */\n")
        f.write("};\n")
        f.write(f"#define CN16_COUNT {len(UNIQUE_CN)}\n\n")
        f.write("#endif\n")

    print(f"Generated {out_path} with 95 ASCII + {len(UNIQUE_CN)} Chinese 16x16 glyphs!")


if __name__ == "__main__":
    main()
