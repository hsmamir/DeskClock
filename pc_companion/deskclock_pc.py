#!/usr/bin/env python3
"""
deskclock_pc.py - the computer side of the DeskClock "PC page".

It runs on the computer the clock is plugged into with a USB cable, reads the computer's CPU / RAM / GPU / disk /
network data once a second and sends it to the clock over the cable (protocol: include/pc_link.h in the firmware).
While the data keeps arriving the clock shows a PC page; when you pull the cable or close this program, the page
disappears again.

Works on Linux (Ubuntu) and Windows. Needs:   pip install psutil pyserial        (see requirements.txt)
Optional:                                      pip install nvidia-ml-py            (NVIDIA graphics card data)

    python deskclock_pc.py                 find the clock's USB port by itself and keep it connected
    python deskclock_pc.py --list          list the serial ports and which one would be used
    python deskclock_pc.py --port COM5     use this port (Linux: --port /dev/ttyUSB0)
    python deskclock_pc.py --dry-run       print the packets instead of sending them (to see what is measured)
    python deskclock_pc.py --verbose       also print the clock's own log lines

Nothing is sent anywhere except over the cable to the clock.
"""
import argparse
import getpass
import os
import re
import socket
import subprocess
import sys
import threading
import time

try:
    import psutil
except ImportError:  # pragma: no cover
    sys.exit("This program needs psutil:  pip install psutil pyserial")
try:
    import serial
    import serial.tools.list_ports
except ImportError:  # pragma: no cover
    serial = None

VERSION = "1.1"
IS_WIN = sys.platform.startswith("win")
IS_LINUX = sys.platform.startswith("linux")
# USB-serial chips on ESP32 boards: CP210x, CH34x, FTDI, PL2303, Espressif's own USB
USB_VIDS = {0x10C4, 0x1A86, 0x0403, 0x067B, 0x303A}
MAX_LINE = 480  # bytes per packet line (the clock's buffer is 700)


# --log FILE: the messages also go to this file (useful without a console)
LOG_PATH = None


def log(*a):
    line = " ".join([time.strftime("%H:%M:%S")] + [str(x) for x in a])
    if LOG_PATH:
        try:
            with open(LOG_PATH, "a", encoding="utf-8") as f:
                f.write(line + "\n")
        except Exception:
            pass
    if sys.stdout is None:  # pythonw has no console
        return
    try:
        print(line, flush=True)
    except Exception:
        pass


# ----------------------------------------------------------------------------------------------------------------
#  Protocol
# ----------------------------------------------------------------------------------------------------------------
def clean(v, max_bytes=None):
    """Text for a field: no | = * or control characters; cut to max_bytes without breaking a UTF-8 character."""
    s = str(v)
    s = re.sub(r"[|=*\x00-\x1f\x7f]", " ", s).strip()
    if max_bytes is not None:
        b = s.encode("utf-8")
        if len(b) > max_bytes:
            s = b[:max_bytes].decode("utf-8", "ignore")
    return s


def checksum(body):
    x = 0
    for c in body.encode("utf-8"):
        x ^= c
    return "%02X" % x


def make_lines(kind, fields):
    """fields: dict key -> value (None = leave out). Returns one or more packet lines (bytes), each <= MAX_LINE."""
    items = ["%s=%s" % (k, v) for k, v in fields.items() if v is not None]
    lines, cur = [], []
    head = "PC|%s" % kind

    def flush():
        if cur:
            body = head + "|" + "|".join(cur)
            lines.append(
                ("@" + body + "*" + checksum(body) + "\n").encode("utf-8"))

    size = len(head) + 6
    for it in items:
        n = len(it.encode("utf-8")) + 1
        if cur and size + n > MAX_LINE:
            flush()
            cur = []
            size = len(head) + 6
        cur.append(it)
        size += n
    flush()
    return lines


def ival(x):
    """An int field; None/negative/NaN = no data (-1)."""
    try:
        if x is None:
            return -1
        x = int(round(float(x)))
        return x if x >= 0 else -1
    except (TypeError, ValueError, OverflowError):
        return -1


# ----------------------------------------------------------------------------------------------------------------
#  Measuring
# ----------------------------------------------------------------------------------------------------------------
def short_cpu_name(name):
    n = re.sub(r"\((R|TM|tm|r)\)", "", name)
    n = re.sub(r"\s*@.*$", "", n)
    n = re.sub(r"\b(CPU|Processor|with Radeon.*|with .*Graphics)\b",
               "", n, flags=re.I)
    n = re.sub(r"\s+", " ", n).strip()
    return n


def cpu_name():
    try:
        if IS_LINUX:
            with open("/proc/cpuinfo", encoding="utf-8", errors="ignore") as f:
                for line in f:
                    if line.lower().startswith(("model name", "hardware")):
                        return short_cpu_name(line.split(":", 1)[1].strip())
        elif IS_WIN:
            import winreg
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as k:
                return short_cpu_name(winreg.QueryValueEx(k, "ProcessorNameString")[0])
    except Exception:
        pass
    import platform
    return short_cpu_name(platform.processor() or "")


def os_name():
    try:
        if IS_LINUX:
            with open("/etc/os-release", encoding="utf-8") as f:
                for line in f:
                    if line.startswith("PRETTY_NAME="):
                        return line.split("=", 1)[1].strip().strip('"')
        if IS_WIN:
            build = sys.getwindowsversion().build
            return "Windows 11" if build >= 22000 else "Windows 10" if build >= 10240 else "Windows"
    except Exception:
        pass
    import platform
    return "%s %s" % (platform.system(), platform.release())


VIRTUAL_NIC = ("lo", "docker", "veth", "br-", "virbr", "vmnet",
               "vboxnet", "tun", "tap", "zt", "wg", "tailscale", "ham")
VIRTUAL_NIC_WIN = ("loopback", "vethernet", "vmware", "virtualbox", "isatap", "teredo", "bluetooth", "wsl", "hyper-v",
                   "docker", "tap-", "tailscale", "zerotier", "wireguard")


def real_nic(name):
    n = name.lower()
    if IS_WIN:
        return not any(x in n for x in VIRTUAL_NIC_WIN)
    return not n.startswith(VIRTUAL_NIC)


def default_route_dev():
    """The interface of the default route (Linux), else None."""
    try:
        best = None
        with open("/proc/net/route") as f:
            next(f)
            for line in f:
                p = line.split()
                if p[1] == "00000000" and int(p[3], 16) & 2:
                    metric = int(p[6])
                    if best is None or metric < best[0]:
                        best = (metric, p[0])
        return best[1] if best else None
    except Exception:
        return None


def local_ip():
    s = None
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        # no packet is sent: it only picks the interface
        s.connect(("8.8.8.8", 80))
        return s.getsockname()[0]
    except Exception:
        return ""
    finally:
        if s:
            s.close()


def run(cmd, timeout=3):
    try:
        kw = {}
        if IS_WIN:
            kw["creationflags"] = 0x08000000  # CREATE_NO_WINDOW
        out = subprocess.run(cmd, capture_output=True,
                             text=True, timeout=timeout, errors="replace", **kw)
        return out.stdout
    except Exception:
        return ""


def split_nm(line):
    """nmcli -t escapes ':' inside a value as '\\:'"""
    return [p.replace("\\:", ":").replace("\\\\", "\\") for p in re.split(r"(?<!\\):", line)]


def net_info():
    """(name, type) of the connection in use: type W = wifi, E = ethernet, O = other, '' = unknown."""
    if IS_LINUX:
        dev = default_route_dev()
        if not dev:
            return "", ""
        out = run(["nmcli", "-t", "-f", "NAME,TYPE,DEVICE",
                  "connection", "show", "--active"])
        for line in out.splitlines():
            p = split_nm(line)
            if len(p) >= 3 and p[2] == dev:
                t = "W" if "wireless" in p[1] else "E" if "ethernet" in p[1] else "O"
                return p[0], t
        t = "W" if dev.startswith("wl") else "E" if dev.startswith(
            ("en", "eth")) else "O"
        return dev, t
    if IS_WIN:
        out = run(["netsh", "wlan", "show", "interfaces"])
        m = re.search(r"^\s*SSID\s*:\s*(.+?)\s*$", out, re.M)
        if m:
            return m.group(1), "W"
        try:
            stats = psutil.net_if_stats()
            for name, st in stats.items():
                if st.isup and real_nic(name) and name.lower().startswith(("ethernet", "local area")):
                    return name, "E"
        except Exception:
            pass
    return "", ""


def list_drives():
    seen, out = set(), []
    skip_fs = {"squashfs", "tmpfs", "devtmpfs", "overlay",
               "efivarfs", "ramfs", "iso9660", "udf", "proc", "sysfs"}
    try:
        parts = psutil.disk_partitions(all=False)
    except Exception:
        return ""
    for p in parts:
        if p.fstype in skip_fs or p.fstype == "":
            continue
        if IS_LINUX and (p.device.startswith("/dev/loop") or p.mountpoint.startswith(("/snap", "/var/lib", "/boot", "/run", "/sys", "/proc", "/dev"))):
            continue
        if IS_WIN and "cdrom" in p.opts:
            continue
        if p.device in seen:
            continue
        seen.add(p.device)
        try:
            u = psutil.disk_usage(p.mountpoint)
        except Exception:
            continue
        gb = 1024 ** 3
        if u.total < gb:
            continue
        if IS_WIN:
            name = p.device.rstrip("\\")
        else:
            name = "/" if p.mountpoint == "/" else os.path.basename(
                p.mountpoint.rstrip("/")) or p.mountpoint
        name = re.sub(r"[,;|=*]", "_", name)[:9]
        out.append((0 if p.mountpoint in ("/", "C:\\") else 1,
                   name, round(u.total / gb), round(u.used / gb)))
    out.sort(key=lambda r: (r[0], r[1]))
    return ";".join("%s,%d,%d" % (n, t, us) for _, n, t, us in out[:4])


def linux_temps():
    """(cpu C, fan rpm, ssd C) from the kernel's sensors; -1 where there is none."""
    cpu = fan = ssd = None
    try:
        temps = psutil.sensors_temperatures()
    except Exception:
        temps = {}
    for chip in ("coretemp", "k10temp", "zenpower", "cpu_thermal", "cpu-thermal", "acpitz"):
        if chip in temps and temps[chip]:
            pick = None
            for e in temps[chip]:
                if e.label in ("Package id 0", "Tctl", "Tdie", "CPU"):
                    pick = e
                    break
            cpu = (pick or temps[chip][0]).current
            break
    if "nvme" in temps and temps["nvme"]:
        pick = next(
            (e for e in temps["nvme"] if e.label == "Composite"), temps["nvme"][0])
        ssd = pick.current
    try:
        fans = psutil.sensors_fans()
    except Exception:
        fans = {}
    best = None
    for chip, lst in fans.items():
        for e in lst:
            if e.current and (best is None or "cpu" in (e.label or "").lower() or e.current > best):
                best = e.current
    fan = best
    return cpu, fan, ssd


class Nvidia:
    """NVIDIA graphics card via NVML (pip install nvidia-ml-py); silently absent without it."""

    def __init__(self):
        self.ok = False
        try:
            import pynvml
            pynvml.nvmlInit()
            self.nv = pynvml
            self.h = pynvml.nvmlDeviceGetHandleByIndex(0)
            n = pynvml.nvmlDeviceGetName(self.h)
            self.name = n.decode() if isinstance(n, bytes) else str(n)
            self.ok = True
        except Exception:
            pass

    def read(self):
        if not self.ok:
            return {}
        nv, h, out = self.nv, self.h, {}

        def tryf(key, fn):
            try:
                out[key] = fn()
            except Exception:
                pass

        tryf("gpu", lambda: ival(nv.nvmlDeviceGetUtilizationRates(h).gpu))

        def mem():
            m = nv.nvmlDeviceGetMemoryInfo(h)
            out["vu"] = ival(m.used / 1048576)
            out["vt"] = ival(m.total / 1048576)

        try:
            mem()
        except Exception:
            pass
        tryf("gt", lambda: ival(
            nv.nvmlDeviceGetTemperature(h, nv.NVML_TEMPERATURE_GPU)))
        tryf("gfp", lambda: ival(nv.nvmlDeviceGetFanSpeed(h)))
        tryf("gw", lambda: ival(nv.nvmlDeviceGetPowerUsage(h) / 1000.0))
        tryf("gf", lambda: ival(nv.nvmlDeviceGetClockInfo(h, nv.NVML_CLOCK_GRAPHICS)))
        return out


class Ping(threading.Thread):
    """Round-trip time in ms to a well-known server (TCP connect: no root / admin needed), every 2 seconds."""

    def __init__(self):
        super().__init__(daemon=True)
        self.ms = -1

    def run(self):
        while True:
            best = -1
            for host, port in (("1.1.1.1", 443), ("8.8.8.8", 53)):
                t0 = time.perf_counter()
                try:
                    with socket.create_connection((host, port), timeout=1.0):
                        best = int((time.perf_counter() - t0) * 1000)
                    break
                except Exception:
                    continue
            self.ms = best
            time.sleep(2.0)


# ----------------------------------------------------------------------------------------------------------------
#  Hardware sensors: LibreHardwareMonitor (Windows), RAPL power and AMD / Intel graphics cards (Linux), Windows
#  graphics counters
# ----------------------------------------------------------------------------------------------------------------
SENSOR_KINDS = {"temperature", "fan", "power", "load", "clock", "data", "smalldata", "control", "throughput", "voltage",
                "current", "frequency", "flow", "level", "factor", "timespan", "energy", "noise"}


def parse_value(s):
    """'45,5 °C' -> (45.5, '°C'); '' -> (None, '')  (the decimal comma of other languages works too)"""
    m = re.match(r"\s*([-+]?\d+(?:[.,]\d+)?)\s*(.*)$", str(s or ""))
    if not m:
        return None, ""
    return float(m.group(1).replace(",", ".")), m.group(2).strip()


def mb_value(s):
    """'8.0 GB' / '1234.5 MB' -> megabytes"""
    v, unit = parse_value(s)
    if v is None:
        return None
    unit = unit.upper()
    if unit.startswith("GB"):
        return v * 1024.0
    if unit.startswith("KB"):
        return v / 1024.0
    return v


class LibreHardwareMonitor:
    """
    Temperatures, fans, power and the graphics card from LibreHardwareMonitor (Windows). Start LibreHardwareMonitor
    as administrator and switch on  Options -> Remote Web Server -> Run  (port 8085): this program reads the page
    http://127.0.0.1:8085/data.json from it. Without it these values stay empty ("-" on the clock).
    """

    def __init__(self, url):
        self.url = url
        self.next_try = 0.0
        self.connected = False

    def fetch(self):
        import json
        import urllib.request
        with urllib.request.urlopen(self.url, timeout=0.8) as r:
            return json.loads(r.read().decode("utf-8", "replace"))

    def read(self):
        """{'cpu': {...}, 'gpu': {...}, 'gpun': name} or None when LibreHardwareMonitor is not running."""
        now = time.monotonic()
        if now < self.next_try:
            return None
        try:
            tree = self.fetch()
        except Exception:
            self.connected = False
            self.next_try = now + 10.0  # not running: do not ask every two seconds
            return None
        self.connected = True
        try:
            return self.parse(tree)
        except Exception:
            return None

    @staticmethod
    def flatten(tree):
        """All sensors of the tree as dicts: hw (cpu / gpu / drive ...), group (one piece of hardware), kind, text, value."""
        out = []

        def walk(node, chain):
            sid = node.get("SensorId")
            if sid:
                parts = sid.strip("/").split("/")
                kind = str(node.get("Type") or "").lower()
                if not kind:
                    kind = next(
                        (p.lower() for p in parts[1:] if p.lower() in SENSOR_KINDS), "")
                out.append({"hw": parts[0].lower(), "group": "/".join(parts[:-2]).lower(), "kind": kind,
                            "text": str(node.get("Text") or ""), "value": node.get("Value"),
                            "hwname": str(chain[-2].get("Text") or "") if len(chain) >= 2 else ""})
            for c in node.get("Children") or []:
                walk(c, chain + [node])

        walk(tree, [])
        return out

    @staticmethod
    def parse(tree):
        sens = LibreHardwareMonitor.flatten(tree)

        def v(s):
            return parse_value(s["value"])[0]

        def have(lst):
            return [s for s in lst if v(s) is not None]

        def pick(lst, needles):
            for n in needles:
                for s in lst:
                    if n in s["text"].lower():
                        return s
            return None

        def is_gpu(s):
            return s["hw"].startswith("gpu") or s["hw"] in ("nvidiagpu", "atigpu")

        cpu_res, gpu_res = {}, {}
        cpu = [s for s in sens if s["hw"] in ("intelcpu", "amdcpu")]

        temps = have([s for s in cpu if s["kind"] == "temperature"])
        if temps:
            s = pick(temps, ["package", "tctl", "tdie", "core max", "average"])
            cpu_res["ct"] = ival(v(s) if s else max(v(t) for t in temps))
        powers = have([s for s in cpu if s["kind"] == "power"])
        if powers:
            cpu_res["cw"] = ival(
                v(pick(powers, ["package", "cpu"]) or powers[0]))
        clocks = have([s for s in cpu if s["kind"] == "clock" and s["text"].lower(
        ).startswith(("cpu core", "core #"))])
        if clocks:
            cpu_res["cf"] = ival(sum(v(c) for c in clocks) / len(clocks))
        fans = [s for s in have(
            [s for s in sens if s["kind"] == "fan" and not is_gpu(s)]) if v(s) > 0]
        if fans:
            cpu_res["cfan"] = ival(v(pick(fans, ["cpu"])) if pick(
                fans, ["cpu"]) else max(v(f) for f in fans))
        ssd = have([s for s in sens if s["hw"] in (
            "nvme", "hdd", "ssd") and s["kind"] == "temperature"])
        if ssd:
            cpu_res["dt"] = ival(max(v(s) for s in ssd))

        # the graphics card: a real one (NVIDIA / AMD) before the one inside the processor
        groups = {}
        for s in sens:
            if is_gpu(s):
                groups.setdefault(s["group"], []).append(s)
        name = ""
        if groups:
            def rank(g):
                return 0 if any(k in g for k in ("nvidia", "amd", "ati")) else 1

            gname = sorted(groups, key=rank)[0]
            g = groups[gname]
            name = g[0]["hwname"]

            def kind(k):
                return have([s for s in g if s["kind"] == k])

            loads = kind("load")
            s = pick(loads, ["gpu core"]) or (loads[0] if loads else None)
            if s:
                gpu_res["gpu"] = ival(v(s))
            tmp = kind("temperature")
            s = pick(tmp, ["gpu core"]) or (tmp[0] if tmp else None)
            if s:
                gpu_res["gt"] = ival(v(s))
            fn = kind("fan")
            if fn:
                gpu_res["gfan"] = ival(v(fn[0]))
            ctl = pick(kind("control"), ["fan"])
            if ctl:
                gpu_res["gfp"] = ival(v(ctl))
            pw = kind("power")
            s = pick(pw, ["package", "power"]) or (pw[0] if pw else None)
            if s:
                gpu_res["gw"] = ival(v(s))
            clk = kind("clock")
            s = pick(clk, ["gpu core"]) or (clk[0] if clk else None)
            if s:
                gpu_res["gf"] = ival(v(s))
            mem = [s for s in g if s["kind"] in ("smalldata", "data")]
            used = pick(mem, ["gpu memory used", "d3d dedicated memory used"])
            total = pick(mem, ["gpu memory total",
                         "d3d dedicated memory total"])
            if used and mb_value(used["value"]) is not None:
                gpu_res["vu"] = ival(mb_value(used["value"]))
            if total and mb_value(total["value"]) is not None:
                gpu_res["vt"] = ival(mb_value(total["value"]))
        return {"cpu": cpu_res, "gpu": gpu_res, "gpun": name}


class Rapl:
    """CPU power in watts from the processor's energy counter (Linux, Intel / AMD 'RAPL'). Recent kernels let only root
    read it: see README_PC.md for the one-line permission that lets the program read it as a normal user."""

    def __init__(self, base="/sys/class/powercap"):
        import glob
        self.zones = [d for d in sorted(glob.glob(os.path.join(base, "intel-rapl:*"))) if d.count(":") == 1
                      and os.path.exists(os.path.join(d, "energy_uj"))]
        self.last = {}
        self.denied = False

    def watts(self, now=None):
        if not self.zones or self.denied:
            return None
        now = time.monotonic() if now is None else now
        total, got = 0.0, False
        for z in self.zones:
            try:
                with open(os.path.join(z, "energy_uj")) as f:
                    e = int(f.read())
                try:
                    with open(os.path.join(z, "max_energy_range_uj")) as f:
                        rng = int(f.read())
                except Exception:
                    rng = 2 ** 63
            except PermissionError:
                self.denied = True
                return None
            except Exception:
                continue
            prev = self.last.get(z)
            self.last[z] = (e, now)
            if prev and now > prev[1]:
                total += ((e - prev[0]) % rng) / 1e6 / (now - prev[1])
                got = True
        return total if got else None


def _read(path):
    try:
        with open(path) as f:
            return f.read().strip()
    except Exception:
        return None


def _read_int(path):
    s = _read(path)
    try:
        return int(s, 0) if s is not None else None
    except ValueError:
        return None


def pci_model(slot):
    """Model name of a PCI device from lspci ('Radeon RX 6600'), '' when unknown."""
    import shlex
    out = run(["lspci", "-mm", "-s", slot], timeout=2)
    try:
        f = shlex.split(out.strip().splitlines()[0])
        model = f[3]
    except Exception:
        return ""
    m = re.search(r"\[([^\]]+)\]\s*$", model)
    return m.group(1) if m else model


def linux_gpu(base="/sys/class/drm", want_names=True):
    """
    The graphics card of a Linux machine: an AMD card gives load, video memory, temperature, fan, power and clock through
    the kernel (no extra software). An Intel card gives only its clock (its load needs root: intel_gpu_top). Returns
    (fields dict, name) of the best card, or ({}, '').
    """
    import glob
    best = None
    for card in sorted(glob.glob(os.path.join(base, "card*"))):
        if not re.fullmatch(r"card\d+", os.path.basename(card)):
            continue
        dev = os.path.join(card, "device")
        vendor = _read(os.path.join(dev, "vendor"))
        if vendor not in ("0x1002", "0x8086"):
            continue
        vram = _read_int(os.path.join(dev, "mem_info_vram_total")) or 0
        score = (1 if vendor == "0x1002" else 0, vram)
        if best is None or score > best[0]:
            best = (score, card, dev, vendor)
    if best is None:
        return {}, ""
    _, card, dev, vendor = best
    f = {}
    if vendor == "0x1002":
        busy = _read_int(os.path.join(dev, "gpu_busy_percent"))
        if busy is not None:
            f["gpu"] = ival(busy)
        used, total = _read_int(os.path.join(dev, "mem_info_vram_used")), _read_int(
            os.path.join(dev, "mem_info_vram_total"))
        if used is not None and total:
            f["vu"], f["vt"] = ival(used / 1048576), ival(total / 1048576)
        hw = sorted(glob.glob(os.path.join(dev, "hwmon", "hwmon*")))
        if hw:
            h = hw[0]
            t = _read_int(os.path.join(h, "temp1_input"))
            if t is not None:
                f["gt"] = ival(t / 1000.0)
            fan = _read_int(os.path.join(h, "fan1_input"))
            if fan is not None:
                f["gfan"] = ival(fan)
            pwm, pwm_max = _read_int(os.path.join(h, "pwm1")), _read_int(
                os.path.join(h, "pwm1_max")) or 255
            if pwm is not None:
                f["gfp"] = ival(pwm * 100.0 / pwm_max)
            p = _read_int(os.path.join(h, "power1_average"))
            if p is None:
                p = _read_int(os.path.join(h, "power1_input"))
            if p is not None:
                f["gw"] = ival(p / 1e6)
            fr = _read_int(os.path.join(h, "freq1_input"))
            if fr is not None:
                f["gf"] = ival(fr / 1e6)
    else:  # Intel: the clock only
        for p in (os.path.join(card, "gt_cur_freq_mhz"), os.path.join(card, "gt", "gt0", "rps_cur_freq_mhz"),
                  os.path.join(dev, "tile0", "gt0", "freq0", "cur_freq")):
            mhz = _read_int(p)
            if mhz is not None:
                f["gf"] = ival(mhz)
                break
    name = ""
    if want_names:
        name = pci_model(os.path.basename(os.path.realpath(dev))) or (
            "AMD graphics" if vendor == "0x1002" else "Intel graphics")
    return f, name


def parse_typeperf(text):
    """typeperf's CSV output -> [(counter name, value as text), ...] of its one data row."""
    import csv
    import io
    rows = [r for r in csv.reader(io.StringIO(text)) if r]
    for i, r in enumerate(rows):
        if r[0].startswith("(PDH-CSV"):
            for d in rows[i + 1:]:
                if len(d) == len(r):
                    return list(zip(r[1:], d[1:]))
            return []
    return []


def windows_gpu_counters():
    """
    A graphics card without NVIDIA's NVML and without LibreHardwareMonitor (Windows): the load and used video memory from
    Windows' own performance counters (what Task Manager shows), the name / size from the registry. Best effort.
    """
    from collections import defaultdict
    f, name = {}, ""
    util = parse_typeperf(run(
        ["typeperf", r"\GPU Engine(*)\Utilization Percentage", "-sc", "1"], timeout=8))
    mem = parse_typeperf(run(
        ["typeperf", r"\GPU Adapter Memory(*)\Dedicated Usage", "-sc", "1"], timeout=8))
    engines, used = defaultdict(float), {}
    for cname, val in util:
        m = re.search(
            r"luid_(0x[0-9a-fA-F]+_0x[0-9a-fA-F]+)_phys_\d+_eng_\d+_engtype_(\w+)", cname)
        try:
            if m:
                engines[(m.group(1), m.group(2).lower())] += float(val)
        except ValueError:
            pass
    load = defaultdict(float)
    for (luid, _), x in engines.items():  # the busiest kind of engine of an adapter is its load
        load[luid] = max(load[luid], x)
    for cname, val in mem:
        m = re.search(r"luid_(0x[0-9a-fA-F]+_0x[0-9a-fA-F]+)_phys", cname)
        try:
            if m:
                used[m.group(1)] = float(val)
        except ValueError:
            pass
    luids = set(load) | set(used)
    if luids:
        # the card with the most video memory in use
        pick = max(luids, key=lambda k: (used.get(k, 0.0), load.get(k, 0.0)))
        f["gpu"] = ival(min(100.0, load.get(pick, 0.0)))
        if pick in used:
            f["vu"] = ival(used[pick] / 1048576)
    try:
        import winreg
        key = r"SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}"
        best = (-1, "")
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as k:
            i = 0
            while True:
                try:
                    sub = winreg.EnumKey(k, i)
                except OSError:
                    break
                i += 1
                try:
                    with winreg.OpenKey(k, sub) as s:
                        desc = winreg.QueryValueEx(s, "DriverDesc")[0]
                        size = winreg.QueryValueEx(
                            s, "HardwareInformation.qwMemorySize")[0]
                        if isinstance(size, bytes):
                            size = int.from_bytes(size[:8], "little")
                        if size > best[0]:
                            best = (size, desc)
                except OSError:
                    continue
        if best[0] > 0:
            f["vt"] = ival(best[0] / 1048576)
            name = best[1]
    except Exception:
        pass
    return f, name


class Collector:
    """Everything that is measured. fast() is called every second; slow_jobs() run in a worker thread."""

    def __init__(self, args):
        self.args = args
        self.ncpu = psutil.cpu_count() or 1
        # the first reading is meaningless: this primes it
        psutil.cpu_percent(None, percpu=True)
        self.last_net = self.net_total()
        self.last_disk = self.disk_total()
        self.last_t = time.monotonic()
        time.sleep(0.5)  # so that the first real reading covers some time
        self.nv = Nvidia() if not args.no_gpu else None
        self.lhm = LibreHardwareMonitor(args.lhm_url) if IS_WIN else None
        self.rapl = Rapl() if IS_LINUX else None
        # the latest LibreHardwareMonitor reading (job_temps); job_gpu uses its graphics card part
        self.lhm_last = None
        self.gpu_name = ""
        self.said = set()  # messages that were printed once already
        self.ping = Ping()
        self.ping.start()
        self.out = []  # packets (kind, dict) produced by the worker threads
        self.lock = threading.Lock()
        self.due = {}  # job name -> next time (monotonic)
        self.stop = False
        # two workers: quick sensors, and the ones that start programs / wait for the system (a slow one must not hold up the rest)
        light = [("temps", 2.0, self.job_temps), ("drives", 5.0,
                                                  self.job_drives), ("battery", 5.0, self.job_battery)]
        heavy = [("procs", 3.0, self.job_procs), ("gpu", 3.0, self.job_gpu),
                 ("net", 10.0, self.job_net), ("info", 15.0, self.job_info)]
        for jobs in (light, heavy):
            threading.Thread(target=self.work, args=(
                jobs,), daemon=True).start()

    # ---- helpers ----
    @staticmethod
    def net_total():
        rx = tx = 0
        try:
            stats = psutil.net_if_stats()
            for name, c in psutil.net_io_counters(pernic=True).items():
                if real_nic(name) and stats.get(name) is not None and stats[name].isup:
                    rx += c.bytes_recv
                    tx += c.bytes_sent
        except Exception:
            pass
        return rx, tx

    @staticmethod
    def disk_total():
        try:
            c = psutil.disk_io_counters()
            return (c.read_bytes, c.write_bytes) if c else (0, 0)
        except Exception:
            return (0, 0)

    def resend_all(self):
        """A new connection: everything is sent again at once."""
        with self.lock:
            self.due.clear()

    # ---- once a second ----
    def fast(self):
        now = time.monotonic()
        dt = max(0.2, now - self.last_t)
        self.last_t = now
        cores = psutil.cpu_percent(None, percpu=True)
        total = sum(cores) / len(cores) if cores else 0
        vm = psutil.virtual_memory()
        used_mb = (vm.total - vm.available) / 1048576
        f = {"cpu": ival(total), "cc": ",".join(str(ival(c)) for c in cores[:32]) or None,
             "ram": ival(vm.percent), "ru": ival(used_mb), "rt": ival(vm.total / 1048576)}
        try:
            sw = psutil.swap_memory()
            if sw.total > 0:
                f.update(swp=ival(sw.percent), su=ival(
                    sw.used / 1048576), st=ival(sw.total / 1048576))
            else:
                f.update(swp=-1, su=-1, st=0)
        except Exception:
            pass
        rx, tx = self.net_total()
        f["rx"] = ival((rx - self.last_net[0]) / dt / 1024)
        f["tx"] = ival((tx - self.last_net[1]) / dt / 1024)
        self.last_net = (rx, tx)
        dr, dw = self.disk_total()
        f["dr"] = ival((dr - self.last_disk[0]) / dt / 1024)
        f["dw"] = ival((dw - self.last_disk[1]) / dt / 1024)
        self.last_disk = (dr, dw)
        f["up"] = int(time.time() - psutil.boot_time())
        f["ping"] = self.ping.ms
        return [("S", f)]

    def take_slow(self):
        with self.lock:
            out, self.out = self.out, []
        return out

    # ---- slower things, in the worker thread ----
    def say(self, key, msg):
        """A message that is printed once."""
        if key not in self.said:
            self.said.add(key)
            log(msg)

    def work(self, jobs):
        while not self.stop:
            now = time.monotonic()
            for name, every, fn in jobs:
                with self.lock:
                    due = self.due.get(name, 0.0)
                if now >= due:
                    try:
                        res = fn()
                    except Exception as e:  # a failing sensor must never stop the others
                        res = None
                        if self.args.verbose:
                            log("sensor '%s' failed: %s" % (name, e))
                    with self.lock:
                        self.due[name] = time.monotonic() + every
                        if res:
                            self.out.append(res)
            time.sleep(0.25)

    def job_temps(self):
        f = {}
        if IS_LINUX:
            cpu, fan, ssd = linux_temps()
            f.update(ct=ival(cpu), cfan=ival(fan), dt=ival(ssd))
            if self.rapl:
                w = self.rapl.watts()
                if w is not None:
                    f["cw"] = ival(w)
                elif self.rapl.denied:
                    self.say(
                        "rapl", "CPU power: the kernel lets only root read it (see README_PC.md, 'CPU power on Linux')")
        try:
            fr = psutil.cpu_freq()
            f["cf"] = ival(fr.current) if fr else -1
        except Exception:
            pass
        if self.lhm:
            r = self.lhm.read()
            if r:
                if self.lhm_last is None:
                    self.say(
                        "lhm", "LibreHardwareMonitor found: temperatures, fans and power are on")
                self.lhm_last = r
            elif not self.lhm.connected:
                self.lhm_last = None
                self.say(
                    "nolhm", "LibreHardwareMonitor is not running (or its web server is off): no temperatures / fans / power - see README_PC.md")
            if self.lhm_last:
                f.update(self.lhm_last["cpu"])
        return ("S", f)

    def job_gpu(self):
        if self.args.no_gpu:
            return None
        f, name, src = {}, "", ""
        if self.nv and self.nv.ok:
            f, name, src = self.nv.read(), self.nv.name, "NVIDIA"
        elif IS_LINUX:
            f, name = linux_gpu()
            src = "AMD" if "gw" in f or "gt" in f or "vt" in f else "Intel"
        elif IS_WIN:
            if self.lhm_last and self.lhm_last["gpu"]:
                f, name, src = dict(
                    self.lhm_last["gpu"]), self.lhm_last["gpun"], "LibreHardwareMonitor"
            else:
                f, name = windows_gpu_counters()
                src = "Windows counters"
        if IS_WIN and self.lhm_last and src != "LibreHardwareMonitor":  # what the other source does not know
            for k, v in self.lhm_last["gpu"].items():
                f.setdefault(k, v)
        if name and name != self.gpu_name:
            self.gpu_name = name
            with self.lock:
                # send the card's name to the clock now, not at the next round
                self.due["info"] = 0.0
        if f:
            self.say("gpu", "graphics card: %s (%s)" %
                     (self.gpu_name or "?", src))
        return ("G", f) if f else None

    _proc_cache_init = False

    def job_procs(self):
        # programs grouped by name (all Chrome processes together), CPU as the percentage of the whole machine
        cpu, mem, names = {}, {}, 0
        for p in psutil.process_iter(["name"]):
            try:
                nm = p.info["name"] or "?"
                if IS_WIN and (nm == "System Idle Process" or p.pid == 0):
                    continue
                names += 1
                c = p.cpu_percent(None) / self.ncpu
                m = p.memory_percent()
                cpu[nm] = cpu.get(nm, 0.0) + c
                mem[nm] = mem.get(nm, 0.0) + m
            except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess):
                continue
        if not self._proc_cache_init:  # the first reading of every process is 0: wait for the next round
            self._proc_cache_init = True
            return None

        def top(d):
            rows = sorted(d.items(), key=lambda kv: -kv[1])[:3]
            return ";".join("%s,%d" % (re.sub(r"[,;|=*]", "_", clean(n, 15)), min(100, ival(v))) for n, v in rows)

        return ("P", {"tc": top(cpu), "tm": top(mem), "procs": len(psutil.pids())})

    def job_drives(self):
        return ("D", {"dk": list_drives()})

    def job_battery(self):
        try:
            b = psutil.sensors_battery()
        except Exception:
            b = None
        if b is None:
            return ("S", {"bat": -1, "chg": -1})
        return ("S", {"bat": ival(b.percent), "chg": 1 if b.power_plugged else 0})

    def job_net(self):
        name, kind = net_info()
        return ("N", {"nn": clean(name, 23), "nt": kind or "-", "ip": clean(local_ip(), 15)})

    def job_info(self):
        f = {"host": clean(socket.gethostname(), 23), "os": clean(os_name(), 27), "user": clean(getpass.getuser(), 19),
             "cpun": clean(cpu_name(), 27)}
        if self.gpu_name:
            f["gpun"] = clean(self.gpu_name, 27)
        return ("I", f)


# ----------------------------------------------------------------------------------------------------------------
#  The serial link
# ----------------------------------------------------------------------------------------------------------------
def candidate_ports():
    """The USB serial ports that look like a clock, best guess first."""
    if serial is None:
        return []
    ports = list(serial.tools.list_ports.comports())
    good = [p for p in ports if p.vid in USB_VIDS]
    if not good and IS_LINUX:
        good = [p for p in ports if p.device.startswith(
            ("/dev/ttyUSB", "/dev/ttyACM"))]
    good.sort(key=lambda p: (p.vid not in USB_VIDS, p.device))
    return good


def list_ports_cmd():
    if serial is None:
        print("pyserial is not installed:  pip install pyserial")
        return
    ports = list(serial.tools.list_ports.comports())
    if not ports:
        print("No serial ports found.")
    best = candidate_ports()
    for p in ports:
        mark = "  <-- would be used" if best and p.device == best[0].device else ""
        vid = "%04X:%04X" % (p.vid, p.pid) if p.vid else "----:----"
        print("%-14s %s  %s%s" % (p.device, vid, p.description, mark))


class Link:
    def __init__(self, port, baud, verbose):
        self.ser = None
        self.port = port
        self.baud = baud
        self.verbose = verbose
        self.buf = b""
        self.acked = False

    def open(self):
        s = serial.Serial()
        s.port = self.port
        s.baudrate = self.baud
        s.timeout = 0
        s.write_timeout = 2
        s.dtr = False  # do not reset the board when the port is opened
        s.rts = False
        if IS_LINUX:
            s.exclusive = True
        s.open()
        self.ser = s
        self.acked = False

    def close(self):
        try:
            if self.ser:
                self.ser.close()
        except Exception:
            pass
        self.ser = None

    def send(self, kind, fields):
        for line in make_lines(kind, fields):
            self.ser.write(line)

    def pump(self):
        """Read what the clock sent. Returns True when it said hello."""
        got = False
        data = self.ser.read(4096)
        if not data:
            return False
        self.buf += data
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            text = line.decode("utf-8", "replace").strip()
            if text.startswith("@DC|HI"):
                got = True
            elif self.verbose and text:
                log("clock:", text)
        if len(self.buf) > 8192:
            self.buf = b""
        return got


def session(link, col, args):
    col.resend_all()
    next_t = time.monotonic()
    first = True
    while True:
        now = time.monotonic()
        if link.pump() and not link.acked:
            link.acked = True
            log("the clock answered: PC page is on")
        if now >= next_t:
            next_t += 1.0
            if next_t < now:
                next_t = now + 1.0
            for kind, f in col.fast() + col.take_slow():
                link.send(kind, f)
            if first:
                first = False
        time.sleep(0.05)


def dry_run(col, seconds):
    col.resend_all()
    t_end = time.monotonic() + seconds
    while time.monotonic() < t_end:
        for kind, f in col.fast() + col.take_slow():
            for line in make_lines(kind, f):
                sys.stdout.write(line.decode("utf-8"))
        sys.stdout.flush()
        time.sleep(1.0)


def main():
    ap = argparse.ArgumentParser(
        description="Sends this computer's data to the DeskClock over USB")
    ap.add_argument(
        "--port", help="serial port of the clock (default: find it)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--list", action="store_true",
                    help="list the serial ports and exit")
    ap.add_argument("--dry-run", type=int, nargs="?", const=5, metavar="SECONDS",
                    help="print the packets for a few seconds, send nothing")
    ap.add_argument("--no-gpu", action="store_true",
                    help="do not read the graphics card")
    ap.add_argument("--lhm-url", default="http://127.0.0.1:8085/data.json",
                    help="LibreHardwareMonitor's web server (Windows)")
    ap.add_argument("--verbose", action="store_true")
    ap.add_argument("--log", metavar="FILE",
                    help="also write the messages to this file")
    ap.add_argument("--version", action="version",
                    version="deskclock_pc " + VERSION)
    args = ap.parse_args()
    global LOG_PATH
    LOG_PATH = args.log

    if args.list:
        list_ports_cmd()
        return
    col = Collector(args)
    if args.dry_run:
        dry_run(col, args.dry_run)
        return
    if serial is None:
        sys.exit("This program needs pyserial:  pip install pyserial")

    log("deskclock_pc %s - looking for the clock's USB port ..." % VERSION)
    warned = None
    while True:
        port = args.port or (
            candidate_ports()[0].device if candidate_ports() else None)
        if not port:
            if warned != "none":
                log("no clock found (plug it in with a USB data cable) - waiting")
                warned = "none"
            time.sleep(2)
            continue
        link = Link(port, args.baud, args.verbose)
        try:
            link.open()
        except Exception as e:
            msg = str(e)
            if warned != msg:
                log("cannot open %s: %s" % (port, msg))
                if IS_LINUX and "ermission" in msg:
                    log("  -> add yourself to the 'dialout' group:  sudo usermod -aG dialout $USER   (then log out and in)")
                warned = msg
            time.sleep(3)
            continue
        warned = None
        log("sending to the clock on", port)
        try:
            session(link, col, args)
        except (OSError, getattr(serial, "SerialException", OSError)) as e:
            log("lost the clock (%s) - waiting for it again" % e)
        finally:
            link.close()
        time.sleep(2)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
