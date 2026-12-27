#!/usr/bin/env python3
"""
MetroOS Studio v2.0 - STM32F103 Sensor Monitor & Dev Workbench
Matches MetroOS v1.3 on ATK STM32F103 Elite V2 (COM4, 115200 8N1).
Features:
- Metro flat dark UI with live tiles (Light, Temp, VDDA, Board IO)
- Tabbed workflow: Live Oscilloscope / Remote Control & Dev / Markdown Log & Console
- One-click CLI Build & Flash (auto-disconnect & auto-reconnect)
- One-click STM32CubeIDE launch
- Live Markdown (.md) session logging with custom note insertion
- Shortcuts: F5 (Build & Flash), Space (Pause/Resume chart), Ctrl+L (Open MD log)
"""
import datetime
import json
import os
import queue
import subprocess
import threading
import tkinter as tk
from tkinter import ttk, messagebox

import serial
import serial.tools.list_ports

ROOT_DIR = r"d:\stm32\sensor_monitor"
FW_DIR = os.path.join(ROOT_DIR, "firmware")
LOG_DIR = os.path.join(ROOT_DIR, "logs")
BUILD_FLASH_SCRIPT = os.path.join(ROOT_DIR, "tools", "build_and_flash.ps1")
CUBEIDE_EXE = r"C:\ST\STM32CubeIDE_1.13.1\STM32CubeIDE\stm32cubeide.exe"

# Microsoft Metro Palette
C_BG       = "#000000"
C_PANEL    = "#141414"
C_CARD     = "#1F1F1F"
C_BORDER   = "#333333"
C_BLUE     = "#0078D7"
C_TEAL     = "#008272"
C_GREEN    = "#107C10"
C_ORANGE   = "#D83B01"
C_PURPLE   = "#881798"
C_RED      = "#E81123"
C_YELLOW   = "#FFB900"
C_CYAN     = "#00B7C3"
C_TEXT     = "#FFFFFF"
C_MUTED    = "#A6A6A6"


class MetroStudioGUI:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("MetroOS Studio v2.0 - STM32F103 上位机")
        self.root.geometry("1120x760")
        self.root.minsize(960, 640)
        self.root.configure(bg=C_BG)

        os.makedirs(LOG_DIR, exist_ok=True)
        ts = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
        self.md_log_path = os.path.join(LOG_DIR, f"sensor_log_{ts}.md")
        self._init_md_log()

        self.ser = None
        self.running = False
        self.paused = False
        self.log_enabled = tk.BooleanVar(value=True)
        self.rx_queue: queue.Queue = queue.Queue()

        self.light_hist = []
        self.temp_hist = []
        self.sample_count = 0
        self.l_min, self.l_max = 100, 0
        self.t_min, self.t_max = 999.0, -999.0
        self.last_led1 = 0

        self._build_ui()
        self._bind_shortcuts()
        self._refresh_ports()

        self.root.after(80, self._poll_queue)
        self.root.after(250, self.connect_serial)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

    def _init_md_log(self) -> None:
        now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        with open(self.md_log_path, "w", encoding="utf-8") as f:
            f.write("# MetroOS STM32F103 传感器检测日志\n\n")
            f.write(f"- **启动时间**: {now}\n")
            f.write("- **开发板**: 正点原子 精英 STM32F103 V2 (`STM32F103ZET6 @ 72MHz`)\n")
            f.write("- **上位机**: MetroOS Studio v2.0\n\n")
            f.write("## 实时采集记录\n\n")
            f.write("| 时间 | 运行时长(ms) | 光照(%) | 光敏ADC | 芯片温度(°C) | VDDA(mV) | IR | K0 | K1 | UP | LED1 | 备注 |\n")
            f.write("| --- | ---: | ---: | ---: | ---: | ---: | :---: | :---: | :---: | :---: | :---: | --- |\n")

    def _append_md_row(self, d: dict, note: str = "") -> None:
        if not self.log_enabled.get():
            return
        t = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
        row = (
            f"| {t} | {d.get('uptime_ms', 0)} | {d.get('light_pct', 0)} | "
            f"{d.get('light_adc', 0)} | {d.get('temp_c', 0)} | {d.get('vdda_mv', 0)} | "
            f"{d.get('ir', 0)} | {d.get('key0', 0)} | {d.get('key1', 0)} | "
            f"{d.get('keyup', 0)} | {d.get('led1', 0)} | {note} |\n"
        )
        with open(self.md_log_path, "a", encoding="utf-8") as f:
            f.write(row)

    def _build_ui(self) -> None:
        style = ttk.Style()
        style.theme_use("clam")
        style.configure("TNotebook", background=C_BG, borderwidth=0)
        style.configure("TNotebook.Tab", background=C_CARD, foreground=C_MUTED,
                        padding=(16, 8), font=("Microsoft YaHei UI", 10, "bold"))
        style.map("TNotebook.Tab",
                  background=[("selected", C_BLUE)],
                  foreground=[("selected", C_TEXT)])

        # 1. Top Command Bar
        top = tk.Frame(self.root, bg=C_PANEL, height=54)
        top.pack(fill=tk.X)
        top.pack_propagate(False)

        tk.Label(top, text="MetroOS Studio", bg=C_PANEL, fg=C_TEXT,
                 font=("Segoe UI", 15, "bold")).pack(side=tk.LEFT, padx=(16, 6))
        tk.Label(top, text="STM32F103 上位机", bg=C_PANEL, fg=C_CYAN,
                 font=("Microsoft YaHei UI", 10)).pack(side=tk.LEFT)

        right = tk.Frame(top, bg=C_PANEL)
        right.pack(side=tk.RIGHT, padx=12)

        self.conn_dot = tk.Label(right, text="●", bg=C_PANEL, fg=C_RED, font=("Segoe UI", 12))
        self.conn_dot.pack(side=tk.LEFT, padx=(0, 4))

        self.port_var = tk.StringVar(value="COM4")
        self.port_cb = ttk.Combobox(right, textvariable=self.port_var, width=8, state="readonly")
        self.port_cb.pack(side=tk.LEFT, padx=4)

        self._btn(right, "刷新", self._refresh_ports, C_CARD, padx=8).pack(side=tk.LEFT, padx=2)
        self.btn_conn = self._btn(right, "连接", self.toggle_serial, C_GREEN, padx=12)
        self.btn_conn.pack(side=tk.LEFT, padx=4)
        self._btn(right, "编译并烧录 (F5)", lambda: self.run_cli_build(False), C_BLUE, padx=12).pack(side=tk.LEFT, padx=4)
        self._btn(right, "STM32CubeIDE", self.open_cubeide, C_PURPLE, padx=12).pack(side=tk.LEFT, padx=4)

        # 2. Metro Live Tiles Strip
        tiles = tk.Frame(self.root, bg=C_BG, pady=10, padx=12)
        tiles.pack(fill=tk.X)
        for i in range(4):
            tiles.columnconfigure(i, weight=1, uniform="tile")

        self.v_light, self.s_light = self._tile(tiles, 0, C_BLUE,   "光照强度 (PF8 / ADC3)", "-- %", "ADC: ---- / 4095")
        self.v_temp,  self.s_temp  = self._tile(tiles, 1, C_TEAL,   "MCU 内部温度",           "--.- °C", "MIN -- / MAX --")
        self.v_vdda,  self.s_vdda  = self._tile(tiles, 2, C_GREEN,  "供电参考电压 VDDA",      "---- mV", "采样次数: 0")
        self.v_io,    self.s_io    = self._tile(tiles, 3, C_ORANGE, "硬件状态 & 远程灯控",     "待机",    "IR:0 K0:0 K1:0 UP:0")

        # 3. Main Tabbed Workspace
        nb = ttk.Notebook(self.root)
        nb.pack(fill=tk.BOTH, expand=True, padx=12, pady=(0, 8))

        self._build_tab_chart(nb)
        self._build_tab_ctrl(nb)
        self._build_tab_log(nb)

        # 4. Bottom Status Bar
        bot = tk.Frame(self.root, bg=C_PANEL, height=28)
        bot.pack(fill=tk.X, side=tk.BOTTOM)
        bot.pack_propagate(False)
        self.status_var = tk.StringVar(value=f"就绪  |  日志: {os.path.basename(self.md_log_path)}  |  快捷键: F5 编译烧录  Space 暂停波形  Ctrl+L 打开日志")
        tk.Label(bot, textvariable=self.status_var, bg=C_PANEL, fg=C_MUTED,
                 font=("Microsoft YaHei UI", 9)).pack(side=tk.LEFT, padx=12)

    def _btn(self, parent, text, cmd, bg, fg=C_TEXT, padx=10, pady=4, font_size=9):
        return tk.Button(parent, text=text, command=cmd, bg=bg, fg=fg,
                         activebackground=C_CARD, activeforeground=C_TEXT,
                         relief=tk.FLAT, cursor="hand2", padx=padx, pady=pady,
                         font=("Microsoft YaHei UI", font_size, "bold"))

    def _tile(self, parent, col, color, title, val, sub):
        f = tk.Frame(parent, bg=color, padx=14, pady=10)
        f.grid(row=0, column=col, sticky="nsew", padx=5)
        tk.Label(f, text=title, bg=color, fg="#E5E5E5", font=("Microsoft YaHei UI", 9)).pack(anchor=tk.W)
        v = tk.Label(f, text=val, bg=color, fg=C_TEXT, font=("Consolas", 22, "bold"))
        v.pack(anchor=tk.W, pady=(4, 2))
        s = tk.Label(f, text=sub, bg=color, fg="#FFF3B0", font=("Microsoft YaHei UI", 9))
        s.pack(anchor=tk.W)
        return v, s

    def _build_tab_chart(self, nb: ttk.Notebook) -> None:
        tab = tk.Frame(nb, bg=C_PANEL, padx=12, pady=10)
        nb.add(tab, text=" 实时示波器 ")

        bar = tk.Frame(tab, bg=C_PANEL)
        bar.pack(fill=tk.X, pady=(0, 8))
        tk.Label(bar, text="黄线: 光照度 (0-100%)    青线: 芯片温度 (0-80°C)",
                 bg=C_PANEL, fg=C_MUTED, font=("Microsoft YaHei UI", 9)).pack(side=tk.LEFT)

        self.btn_pause = self._btn(bar, "暂停波形 (Space)", self.toggle_pause, C_CARD)
        self.btn_pause.pack(side=tk.RIGHT, padx=4)
        self._btn(bar, "清空曲线", self.clear_chart, C_ORANGE).pack(side=tk.RIGHT, padx=4)

        self.canvas = tk.Canvas(tab, bg=C_BG, highlightthickness=1, highlightbackground=C_BORDER)
        self.canvas.pack(fill=tk.BOTH, expand=True)

    def _build_tab_ctrl(self, nb: ttk.Notebook) -> None:
        tab = tk.Frame(nb, bg=C_PANEL, padx=16, pady=16)
        nb.add(tab, text=" 远程控制 & 开发工具 ")

        tk.Label(tab, text="板载硬件远程控制", bg=C_PANEL, fg=C_TEXT,
                 font=("Microsoft YaHei UI", 11, "bold")).pack(anchor=tk.W, pady=(0, 8))
        row1 = tk.Frame(tab, bg=C_PANEL)
        row1.pack(fill=tk.X, pady=(0, 18))
        self.btn_led1 = self._btn(row1, "切换绿灯 LED1", lambda: self.send_cmd("1"), C_GREEN, padx=22, pady=14, font_size=10)
        self.btn_led1.pack(side=tk.LEFT, padx=(0, 12))
        self._btn(row1, "蜂鸣器测试 (BEEP)", lambda: self.send_cmd("b"), C_ORANGE, padx=18, pady=12, font_size=10).pack(side=tk.LEFT, padx=(0, 10))
        self._btn(row1, "同步电脑时间", self.sync_pc_time, C_BLUE, padx=18, pady=12, font_size=10).pack(side=tk.LEFT, padx=(0, 10))
        self._btn(row1, "立即采样 (?)", lambda: self.send_cmd("?"), C_TEAL, padx=18, pady=12, font_size=10).pack(side=tk.LEFT)

        tk.Label(tab, text="远程切换开发板 MetroOS 应用 (.mapp)", bg=C_PANEL, fg=C_TEXT,
                 font=("Microsoft YaHei UI", 11, "bold")).pack(anchor=tk.W, pady=(0, 8))
        row_apps = tk.Frame(tab, bg=C_PANEL)
        row_apps.pack(fill=tk.X, pady=(0, 18))
        apps = [
            ("系统监视器", "A0", C_BLUE), ("传感器", "A1", C_TEAL),
            ("实时波形", "A2", C_GREEN), ("闹钟", "A3", C_ORANGE),
            ("计算器", "A4", C_PURPLE), ("文件管理", "A5", C_BLUE),
            ("设置", "A6", C_CARD), ("触控画板", "A7", C_TEAL),
        ]
        for name, code, col in apps:
            self._btn(row_apps, name, lambda c=code: self.send_cmd(c), col, padx=10, pady=10, font_size=9).pack(side=tk.LEFT, padx=(0, 6))

        tk.Label(tab, text="命令行编译 / 烧录 / IDE 联动", bg=C_PANEL, fg=C_TEXT,
                 font=("Microsoft YaHei UI", 11, "bold")).pack(anchor=tk.W, pady=(0, 8))
        row2 = tk.Frame(tab, bg=C_PANEL)
        row2.pack(fill=tk.X, pady=(0, 18))
        self._btn(row2, "一键编译并烧录 (F5)", lambda: self.run_cli_build(False), C_BLUE, padx=22, pady=14, font_size=10).pack(side=tk.LEFT, padx=(0, 12))
        self._btn(row2, "仅编译检查 (Make)", lambda: self.run_cli_build(True), C_CARD, padx=22, pady=14, font_size=10).pack(side=tk.LEFT, padx=(0, 12))
        self._btn(row2, "打开 STM32CubeIDE", self.open_cubeide, C_PURPLE, padx=22, pady=14, font_size=10).pack(side=tk.LEFT)

        tk.Label(tab, text="当前固件工程路径: " + FW_DIR, bg=C_PANEL, fg=C_MUTED,
                 font=("Consolas", 9)).pack(anchor=tk.W, pady=(8, 0))

    def _build_tab_log(self, nb: ttk.Notebook) -> None:
        tab = tk.Frame(nb, bg=C_PANEL, padx=12, pady=10)
        nb.add(tab, text=" Markdown 日志 & 终端 ")

        bar = tk.Frame(tab, bg=C_PANEL)
        bar.pack(fill=tk.X, pady=(0, 8))

        tk.Checkbutton(bar, text="自动记录 MD 日志", variable=self.log_enabled,
                       bg=C_PANEL, fg=C_TEXT, selectcolor=C_CARD,
                       activebackground=C_PANEL, activeforeground=C_TEXT,
                       font=("Microsoft YaHei UI", 9)).pack(side=tk.LEFT, padx=(0, 12))

        self.note_var = tk.StringVar()
        tk.Entry(bar, textvariable=self.note_var, bg=C_CARD, fg=C_TEXT, insertbackground=C_TEXT,
                 relief=tk.FLAT, width=28, font=("Microsoft YaHei UI", 9)).pack(side=tk.LEFT, padx=4, ipady=4)
        self._btn(bar, "插入 MD 备注", self.insert_md_note, C_TEAL).pack(side=tk.LEFT, padx=4)

        self._btn(bar, "打开日志目录", lambda: os.startfile(LOG_DIR), C_CARD).pack(side=tk.RIGHT, padx=4)
        self._btn(bar, "打开当前 MD 日志 (Ctrl+L)", self.open_md_log, C_BLUE).pack(side=tk.RIGHT, padx=4)

        self.console = tk.Text(tab, bg=C_BG, fg="#D4D4D4", font=("Consolas", 9),
                               relief=tk.FLAT, insertbackground=C_TEXT)
        self.console.pack(fill=tk.BOTH, expand=True)

    def _bind_shortcuts(self) -> None:
        self.root.bind("<F5>", lambda e: self.run_cli_build(False))
        self.root.bind("<space>", lambda e: self.toggle_pause() if not isinstance(self.root.focus_get(), tk.Entry) else None)
        self.root.bind("<Control-l>", lambda e: self.open_md_log())

    def _refresh_ports(self) -> None:
        ports = [p.device for p in serial.tools.list_ports.comports()]
        if not ports:
            ports = ["COM8", "COM4"]
        self.port_cb["values"] = ports
        for pref in ("COM8", "COM4"):
            if pref in ports:
                self.port_var.set(pref)
                return
        self.port_var.set(ports[0])

    def log_msg(self, msg: str) -> None:
        t = datetime.datetime.now().strftime("%H:%M:%S")
        self.console.insert(tk.END, f"[{t}] {msg}\n")
        self.console.see(tk.END)

    def insert_md_note(self) -> None:
        txt = self.note_var.get().strip()
        if not txt:
            return
        t = datetime.datetime.now().strftime("%H:%M:%S")
        with open(self.md_log_path, "a", encoding="utf-8") as f:
            f.write(f"| {t} | - | - | - | - | - | - | - | - | - | - | **{txt}** |\n")
        self.log_msg(f"已写入 MD 备注: {txt}")
        self.note_var.set("")

    def toggle_pause(self) -> None:
        self.paused = not self.paused
        self.btn_pause.config(text="继续波形 (Space)" if self.paused else "暂停波形 (Space)",
                              bg=C_GREEN if self.paused else C_CARD)

    def clear_chart(self) -> None:
        self.light_hist.clear()
        self.temp_hist.clear()
        self.l_min, self.l_max = 100, 0
        self.t_min, self.t_max = 999.0, -999.0
        self.canvas.delete("all")

    def toggle_serial(self) -> None:
        if self.running:
            self.disconnect_serial()
        else:
            self.connect_serial()

    def connect_serial(self) -> None:
        if self.running:
            return
        port = self.port_var.get()
        try:
            self.ser = serial.Serial(port, 115200, timeout=0.2)
            self.ser.rts = False
            self.ser.dtr = True
            self.running = True
            self.conn_dot.config(fg=C_GREEN)
            self.btn_conn.config(text="断开", bg=C_RED)
            self.status_var.set(f"已连接 {port} @ 115200  |  日志: {os.path.basename(self.md_log_path)}")
            self.log_msg(f"串口已连接: {port} @ 115200 8N1")
            threading.Thread(target=self._reader_loop, daemon=True).start()
            self.root.after(400, self.sync_pc_time)
        except Exception as e:
            self.conn_dot.config(fg=C_RED)
            self.log_msg(f"连接 {port} 失败: {e}")

    def disconnect_serial(self) -> None:
        self.running = False
        if self.ser and self.ser.is_open:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None
        self.conn_dot.config(fg=C_RED)
        self.btn_conn.config(text="连接", bg=C_GREEN)
        self.status_var.set("串口已断开")

    def _reader_loop(self) -> None:
        while self.running and self.ser and self.ser.is_open:
            try:
                line = self.ser.readline()
                if line:
                    self.rx_queue.put(line.decode("utf-8", errors="ignore").strip())
            except Exception as e:
                self.rx_queue.put(f"__ERR__:{e}")
                break

    def _poll_queue(self) -> None:
        try:
            while True:
                line = self.rx_queue.get_nowait()
                if line.startswith("__ERR__:"):
                    self.log_msg(f"串口异常: {line[8:]}")
                    self.disconnect_serial()
                elif line.startswith("{") and line.endswith("}"):
                    try:
                        d = json.loads(line)
                        if "light_pct" in d:
                            self._on_telemetry(d)
                        else:
                            self.log_msg(f"设备启动事件: {line}")
                    except json.JSONDecodeError:
                        self.log_msg(line)
                elif line:
                    self.log_msg(line)
        except queue.Empty:
            pass
        self.root.after(80, self._poll_queue)

    def _on_telemetry(self, d: dict) -> None:
        self.sample_count += 1
        lp = int(d.get("light_pct", 0))
        la = int(d.get("light_adc", 0))
        tc = float(d.get("temp_c", 0.0))
        vd = int(d.get("vdda_mv", 0))
        ir, k0, k1, ku = d.get("ir", 0), d.get("key0", 0), d.get("key1", 0), d.get("keyup", 0)
        led1 = int(d.get("led1", 0))

        self.l_min = min(self.l_min, lp)
        self.l_max = max(self.l_max, lp)
        self.t_min = min(self.t_min, tc)
        self.t_max = max(self.t_max, tc)

        self.v_light.config(text=f"{lp} %")
        self.s_light.config(text=f"ADC: {la} / 4095  ({self.l_min}-{self.l_max}%)")
        self.v_temp.config(text=f"{tc:.1f} °C")
        self.s_temp.config(text=f"MIN {self.t_min:.1f} / MAX {self.t_max:.1f} °C")
        self.v_vdda.config(text=f"{vd} mV")
        self.s_vdda.config(text=f"已采集 #{self.sample_count} 次")

        flags = [n for n, v in [("红外", ir), ("KEY0", k0), ("KEY1", k1), ("UP", ku)] if v]
        self.v_io.config(text=" / ".join(flags) if flags else ("LED1: 开" if led1 else "正常待机"))
        self.s_io.config(text=f"IR:{ir} K0:{k0} K1:{k1} UP:{ku} LED1:{led1}")

        if led1 != self.last_led1:
            self.last_led1 = led1
            self.btn_led1.config(text="绿灯 LED1: 开 (点击关闭)" if led1 else "绿灯 LED1: 关 (点击开启)")

        self._append_md_row(d)

        if not self.paused:
            self.light_hist.append(lp)
            self.temp_hist.append(tc)
            if len(self.light_hist) > 100:
                self.light_hist.pop(0)
                self.temp_hist.pop(0)
            self._draw_chart()

    def _draw_chart(self) -> None:
        c = self.canvas
        c.delete("all")
        w = max(c.winfo_width(), 500)
        h = max(c.winfo_height(), 220)
        pad_l, pad_r, pad_t, pad_b = 44, 16, 16, 22

        for i in range(5):
            y = pad_t + i * (h - pad_t - pad_b) / 4
            c.create_line(pad_l, y, w - pad_r, y, fill="#222222", dash=(3, 3))
            pct_lbl = int(100 - i * 25)
            c.create_text(pad_l - 8, y, text=f"{pct_lbl}%", fill=C_MUTED, anchor=tk.E, font=("Consolas", 8))

        n = len(self.light_hist)
        if n < 2:
            return
        dx = (w - pad_l - pad_r) / max(n - 1, 1)
        pts_l, pts_t = [], []
        for i in range(n):
            x = pad_l + i * dx
            yl = h - pad_b - (max(0, min(100, self.light_hist[i])) / 100.0) * (h - pad_t - pad_b)
            yt = h - pad_b - (max(0, min(80, self.temp_hist[i])) / 80.0) * (h - pad_t - pad_b)
            pts_l.extend([x, yl])
            pts_t.extend([x, yt])

        c.create_line(*pts_l, fill=C_YELLOW, width=2, smooth=True)
        c.create_line(*pts_t, fill=C_CYAN, width=2, smooth=True)

    def send_cmd(self, ch: str) -> None:
        if self.ser and self.ser.is_open:
            self.ser.write(ch.encode("ascii"))
            self.log_msg(f"发送指令: '{ch}'")
        else:
            self.log_msg("串口未连接，无法发送指令")

    def sync_pc_time(self) -> None:
        now = datetime.datetime.now().strftime("%H%M%S")
        self.send_cmd("T" + now)
        self.log_msg(f"已同步电脑精确时间到开发板: {now[:2]}:{now[2:4]}:{now[4:]}")

    def run_cli_build(self, build_only: bool) -> None:
        port = self.port_var.get()
        if not build_only:
            self.disconnect_serial()
        mode = "仅编译" if build_only else f"编译并烧录到 {port}"
        self.status_var.set(f"正在执行: {mode}...")
        self.log_msg(f"=== 开始{mode} ===")

        def worker():
            cmd = ["powershell", "-ExecutionPolicy", "Bypass", "-File", BUILD_FLASH_SCRIPT, "-Port", port]
            if build_only:
                cmd.append("-BuildOnly")
            try:
                proc = subprocess.run(cmd, capture_output=True, text=True)
                out = (proc.stdout or "") + (proc.stderr or "")
                for ln in out.splitlines():
                    self.root.after(0, self.log_msg, ln)
                if proc.returncode == 0:
                    self.root.after(0, self.status_var.set, f"{mode}成功！")
                    if not build_only:
                        self.root.after(300, self.connect_serial)
                else:
                    self.root.after(0, self.status_var.set, f"{mode}失败，请查看终端日志")
            except Exception as e:
                self.root.after(0, self.log_msg, f"执行异常: {e}")

        threading.Thread(target=worker, daemon=True).start()

    def open_cubeide(self) -> None:
        if not os.path.exists(CUBEIDE_EXE):
            messagebox.showerror("错误", f"未找到 STM32CubeIDE:\n{CUBEIDE_EXE}")
            return
        self.log_msg(f"调用 STM32CubeIDE 打开工程: {FW_DIR}")
        subprocess.Popen([CUBEIDE_EXE, "-data", FW_DIR])

    def open_md_log(self) -> None:
        if os.path.exists(self.md_log_path):
            os.startfile(self.md_log_path)

    def _on_close(self) -> None:
        self.disconnect_serial()
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    app = MetroStudioGUI(root)
    root.mainloop()
