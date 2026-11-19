"""NoSweat PC Deck agent: links the Tab5 (USB-C, USB-Serial/JTAG) to this Windows PC.

- Sends local time, Windows master volume and weather (Open-Meteo) to the Tab5.
- Applies volume / mute changes made on the Tab5.
- Launches the apps configured in config.json when their tile is tapped.

Protocol: newline-delimited JSON, each line prefixed with "@@". Other lines (firmware logs) are ignored.
Run with pythonw for a tray icon, or `python deck_agent.py --console` to see the log in a terminal.
"""
import argparse
import base64
import ctypes
import json
import logging
import logging.handlers
import os
import queue
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
from datetime import date
from pathlib import Path

import serial
import serial.tools.list_ports

import app_icons

HERE = Path(__file__).resolve().parent
CONFIG_PATH = HERE / "config.json"
LOG_PATH = HERE / "agent.log"
ESPRESSIF_USB = (0x303A, 0x1001)  # ESP32-P4 USB-Serial/JTAG
USER_AGENT = "NoSweatPCDeck/1.0"

DEFAULT_CONFIG = {
    "port": "auto",
    "clock_24h": True,
    "weather": {
        "city": "Helsinki",
        "latitude": None,
        "longitude": None,
        "units": "metric",
        "refresh_minutes": 15,
    },
    "apps": [
        {"name": "Discord", "color": "#5865F2",
         "command": ["%LOCALAPPDATA%\\Discord\\Update.exe", "--processStart", "Discord.exe"],
         "icon": "%LOCALAPPDATA%\\Discord\\app-*\\Discord.exe"},
        {"name": "Chrome", "color": "#1A73E8",
         "command": ["%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe"]},
        {"name": "Steam", "color": "#2A475E",
         "command": ["%ProgramFiles(x86)%\\Steam\\steam.exe"]},
        {"name": "EA app", "color": "#F0465A",
         "command": ["%ProgramFiles%\\Electronic Arts\\EA Desktop\\EA Desktop\\EALauncher.exe"]},
    ],
}
MAX_APPS = 6
ICON_CHUNK = 2400  # raw bytes per message; the Tab5 reads lines of up to 4 KB

log = logging.getLogger("deck")


# ---------------------------------------------------------------- configuration
def load_config():
    if not CONFIG_PATH.exists():
        CONFIG_PATH.write_text(json.dumps(DEFAULT_CONFIG, indent=2), encoding="utf-8")
        log.info("Wrote default settings to %s", CONFIG_PATH)
    try:
        user = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        log.error("config.json unreadable (%s); using defaults", exc)
        user = {}
    config = json.loads(json.dumps(DEFAULT_CONFIG))
    for key, value in user.items():
        if isinstance(value, dict) and isinstance(config.get(key), dict):
            config[key].update(value)
        else:
            config[key] = value
    config["apps"] = list(config.get("apps") or [])[:MAX_APPS]
    return config


# ---------------------------------------------------------------- apps
def app_command(app):
    command = app.get("command") or []
    if isinstance(command, str):
        command = [command]
    return [os.path.expandvars(part) for part in command]


def app_available(app):
    command = app_command(app)
    if not command:
        return False
    target = command[0]
    return "://" in target or os.path.exists(target)


def launch(app):
    command = app_command(app)
    if not command:
        return False, "No command set"
    target = command[0]
    try:
        if "://" in target or len(command) == 1:
            if "://" not in target and not os.path.exists(target):
                return False, "Not found on PC"
            os.startfile(target)  # same as double-clicking: also handles URLs and shortcuts
        else:
            if not os.path.exists(target):
                return False, "Not found on PC"
            flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
            subprocess.Popen(command, cwd=os.path.dirname(target) or None, creationflags=flags,
                             close_fds=True, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL)
        return True, "Opened"
    except OSError as exc:
        log.warning("Launching %s failed: %s", app.get("name"), exc)
        return False, "Could not open"


# ---------------------------------------------------------------- weather
def http_json(url):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=15) as response:
        return json.loads(response.read().decode("utf-8"))


def resolve_location(weather):
    lat, lon = weather.get("latitude"), weather.get("longitude")
    city = (weather.get("city") or "").strip()
    if lat is not None and lon is not None:
        return float(lat), float(lon), city or f"{lat:.2f}, {lon:.2f}"
    if not city:
        raise ValueError("Set weather.city or latitude/longitude in config.json")
    url = "https://geocoding-api.open-meteo.com/v1/search?" + urllib.parse.urlencode(
        {"name": city, "count": 1, "language": "en", "format": "json"})
    results = http_json(url).get("results") or []
    if not results:
        raise ValueError(f"City not found: {city}")
    hit = results[0]
    return hit["latitude"], hit["longitude"], hit.get("name", city)


def fetch_weather(weather):
    lat, lon, place = resolve_location(weather)
    imperial = str(weather.get("units", "metric")).lower() == "imperial"
    params = {
        "latitude": lat, "longitude": lon, "timezone": "auto", "forecast_days": 4,
        "current": "temperature_2m,apparent_temperature,relative_humidity_2m,is_day,weather_code,wind_speed_10m",
        "daily": "weather_code,temperature_2m_max,temperature_2m_min",
        "temperature_unit": "fahrenheit" if imperial else "celsius",
        "wind_speed_unit": "mph" if imperial else "kmh",
    }
    data = http_json("https://api.open-meteo.com/v1/forecast?" + urllib.parse.urlencode(params))
    cur, daily = data["current"], data["daily"]
    days = []
    for i in range(1, min(4, len(daily["time"]))):
        days.append({
            "name": date.fromisoformat(daily["time"][i]).strftime("%a"),
            "code": daily["weather_code"][i],
            "hi": daily["temperature_2m_max"][i],
            "lo": daily["temperature_2m_min"][i],
        })
    return {
        "t": "wx", "place": place, "unit": "F" if imperial else "C", "wind_unit": "mph" if imperial else "km/h",
        "temp": cur["temperature_2m"], "feels": cur["apparent_temperature"],
        "humidity": cur["relative_humidity_2m"], "wind": cur["wind_speed_10m"],
        "code": cur["weather_code"], "day": bool(cur["is_day"]),
        "hi": daily["temperature_2m_max"][0], "lo": daily["temperature_2m_min"][0], "days": days,
    }


class WeatherWorker(threading.Thread):
    def __init__(self, agent):
        super().__init__(daemon=True, name="weather")
        self.agent = agent
        self.wake = threading.Event()

    def run(self):
        while not self.agent.stopping.is_set():
            config = self.agent.config["weather"]
            try:
                msg = fetch_weather(config)
                self.agent.set_weather(msg)
                log.info("Weather: %s %.1f°%s code %s", msg["place"], msg["temp"], msg["unit"], msg["code"])
                wait = max(5, int(config.get("refresh_minutes", 15))) * 60
            except Exception as exc:  # network down, bad city, ...
                log.warning("Weather fetch failed: %s", exc)
                self.agent.weather_error = str(exc)
                wait = 120
            self.wake.wait(wait)
            self.wake.clear()


# ---------------------------------------------------------------- serial link
def find_port(config):
    wanted = str(config.get("port", "auto"))
    if wanted.lower() != "auto":
        return wanted
    for port in serial.tools.list_ports.comports():
        if (port.vid, port.pid) == ESPRESSIF_USB:
            return port.device
    return None


class Agent:
    def __init__(self):
        self.config = load_config()
        self.stopping = threading.Event()
        self.serial = None
        self.port = None
        self.rx = b""
        self.weather_msg = None
        self.weather_dirty = False
        self.weather_error = ""
        self.lock = threading.Lock()
        self.status_listeners = []
        self.status = "Starting"
        self.device_seen = False
        self.last_rx = 0.0
        self.commands = queue.Queue()
        self.icon_cache = {}

    # ---- status for the tray
    def set_status(self, text):
        if text != self.status:
            self.status = text
            log.info("Status: %s", text)
            for listener in self.status_listeners:
                listener()

    @property
    def device_online(self):
        return self.serial is not None and time.monotonic() - self.last_rx < 8

    def set_weather(self, msg):
        with self.lock:
            self.weather_msg = msg
            self.weather_dirty = True
            self.weather_error = ""

    def reload(self):
        self.commands.put(("reload", None))

    # ---- serial helpers
    def send(self, msg):
        if not self.serial:
            return
        line = "@@" + json.dumps(msg, separators=(",", ":")) + "\n"
        try:
            self.serial.write(line.encode("utf-8"))
        except (serial.SerialException, OSError) as exc:
            log.warning("Write failed: %s", exc)
            self.close()

    def open(self, port):
        ser = serial.Serial()
        ser.port = port
        ser.baudrate = 115200
        ser.timeout = 0
        ser.write_timeout = 2
        # Keep DTR/RTS released: on the USB-Serial/JTAG port toggling them resets the ESP32-P4.
        ser.dtr = False
        ser.rts = False
        ser.open()
        self.serial, self.port, self.rx = ser, port, b""
        self.last_rx = 0.0
        log.info("Opened %s", port)

    def close(self):
        if self.serial:
            try:
                self.serial.close()
            except Exception:
                pass
        self.serial = None

    def send_time(self):
        now = time.time()
        offset = time.localtime(now).tm_gmtoff or 0
        self.send({"t": "time", "local": int(now + offset), "h24": bool(self.config.get("clock_24h", True))})

    def send_apps(self):
        apps = [{"name": str(a.get("name", "App"))[:23], "color": a.get("color", "#3A4656"), "ok": app_available(a)}
                for a in self.config["apps"]]
        self.send({"t": "apps", "list": apps})
        self.send_icons()

    def icon_bytes(self, app):
        """RGB565A8 icon for an app tile, or None. Cached by source file and its modification time."""
        try:
            source = app_icons.resolve_icon_source(app, app_command(app))
            if not source:
                return None
            key = (source, os.path.getmtime(source))
            if key not in self.icon_cache:
                self.icon_cache[key] = app_icons.to_rgb565a8(app_icons.load_icon(source))
            return self.icon_cache[key]
        except Exception as exc:
            log.warning("No icon for %s: %s", app.get("name"), exc)
            return None

    def send_icons(self):
        size = app_icons.ICON_SIZE
        for index, app in enumerate(self.config["apps"]):
            data = self.icon_bytes(app)
            if not data:
                self.send({"t": "icon", "i": index, "n": 0})  # the tile keeps its letter
                continue
            for offset in range(0, len(data), ICON_CHUNK):
                chunk = base64.b64encode(data[offset:offset + ICON_CHUNK]).decode("ascii")
                self.send({"t": "icon", "i": index, "w": size, "h": size, "n": len(data), "off": offset,
                           "d": chunk})
                if self.serial is None:
                    return

    def send_volume(self, volume):
        try:
            level, muted = volume.get()
        except Exception as exc:
            log.warning("Reading volume failed: %s", exc)
            return None
        self.send({"t": "vol", "level": level, "mute": muted})
        return level, muted

    def send_all(self, volume):
        self.send_time()
        self.send_apps()
        with self.lock:
            weather = self.weather_msg
        if weather:
            self.send(weather)
        return self.send_volume(volume)

    # ---- messages from the Tab5
    def handle(self, msg, volume):
        kind = msg.get("t")
        if kind == "hello":
            log.info("Tab5 firmware %s says hello", msg.get("fw"))
            self.device_seen = True
            return "resync"
        if kind == "setvol":
            volume.set_level(msg.get("level", 0))
        elif kind == "mute":
            volume.set_mute(bool(msg.get("on")))
        elif kind == "launch":
            index = int(msg.get("i", -1))
            apps = self.config["apps"]
            if 0 <= index < len(apps):
                ok, text = launch(apps[index])
                log.info("Launch %s: %s", apps[index].get("name"), text)
            else:
                ok, text = False, "Unknown app"
            self.send({"t": "launch", "i": index, "ok": ok, "msg": text})
        return None

    def read_lines(self):
        try:
            waiting = self.serial.in_waiting
            data = self.serial.read(waiting or 1)
        except (serial.SerialException, OSError) as exc:
            log.warning("Port lost: %s", exc)
            self.close()
            return []
        if not data:
            return []
        self.rx += data
        lines = []
        while b"\n" in self.rx:
            raw, self.rx = self.rx.split(b"\n", 1)
            text = raw.decode("utf-8", "replace").strip()
            at = text.find("@@")
            if at < 0:
                continue  # firmware log line
            try:
                lines.append(json.loads(text[at + 2:]))
            except ValueError:
                continue
        if len(self.rx) > 65536:
            self.rx = b""
        return lines

    # ---- main loop (own thread; owns COM / Core Audio)
    def run(self):
        import comtypes
        from win_volume import MasterVolume

        comtypes.CoInitialize()
        volume = MasterVolume()
        weather = WeatherWorker(self)
        weather.start()
        last_try = last_ping = last_time = last_poll = last_device = 0.0
        last_volume = None
        while not self.stopping.is_set():
            now = time.monotonic()
            while not self.commands.empty():
                cmd, _ = self.commands.get_nowait()
                if cmd == "reload":
                    self.config = load_config()
                    weather.wake.set()
                    if self.serial:
                        last_volume = self.send_all(volume)
            if self.serial is None:
                if now - last_try > 2:
                    last_try = now
                    port = find_port(self.config)
                    if not port:
                        self.set_status("Tab5 not found (USB cable?)")
                    else:
                        try:
                            self.open(port)
                            last_volume = self.send_all(volume)
                            last_ping = last_time = now
                        except (serial.SerialException, OSError) as exc:
                            self.close()
                            self.set_status(f"{port} busy (flash tool or monitor open?)")
                            log.debug("Open failed: %s", exc)
                time.sleep(0.1)
                continue

            for msg in self.read_lines():
                self.last_rx = time.monotonic()
                try:
                    if self.handle(msg, volume) == "resync":
                        last_volume = self.send_all(volume)
                    elif msg.get("t") in ("setvol", "mute"):
                        last_volume = self.send_volume(volume)
                except Exception as exc:
                    log.warning("Handling %s failed: %s", msg, exc)
            if self.serial is None:
                continue

            if now - last_ping >= 2:
                last_ping = now
                self.send({"t": "ping"})
            if now - last_time >= 30:
                last_time = now
                self.send_time()
            if now - last_device >= 5:
                # Follow default-device changes (headphones plugged in, etc.).
                last_device = now
                try:
                    volume.refresh()
                except Exception as exc:
                    log.debug("Audio device refresh failed: %s", exc)
            if now - last_poll >= 0.25:
                last_poll = now
                try:
                    current = volume.get()
                    if current != last_volume:
                        last_volume = current
                        self.send({"t": "vol", "level": current[0], "mute": current[1]})
                except Exception as exc:
                    log.debug("Volume poll failed: %s", exc)
            with self.lock:
                pending = self.weather_msg if self.weather_dirty else None
                self.weather_dirty = False
            if pending:
                self.send(pending)

            self.set_status(f"Connected to Tab5 on {self.port}" if self.device_online
                            else f"{self.port} open, waiting for Tab5 firmware")
            time.sleep(0.03)
        self.close()


# ---------------------------------------------------------------- tray
def tray_image(color):
    from PIL import Image, ImageDraw

    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((4, 10, 60, 54), radius=10, fill=(17, 26, 36, 255), outline=color, width=4)
    d.rectangle((14, 20, 34, 44), fill=color)
    d.rectangle((40, 20, 50, 44), fill=color)
    return img


def run_tray(agent):
    import pystray

    green, amber = (63, 216, 212, 255), (242, 184, 75, 255)

    def on_open_settings(icon, item):
        os.startfile(str(CONFIG_PATH))

    def on_reload(icon, item):
        agent.reload()

    def on_open_log(icon, item):
        if LOG_PATH.exists():
            os.startfile(str(LOG_PATH))

    def on_quit(icon, item):
        agent.stopping.set()
        icon.stop()

    menu = pystray.Menu(
        pystray.MenuItem(lambda item: agent.status, None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Edit settings (config.json)", on_open_settings),
        pystray.MenuItem("Reload settings", on_reload),
        pystray.MenuItem("Open log", on_open_log),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Quit (frees the COM port for flashing)", on_quit),
    )
    icon = pystray.Icon("nosweat_pc_deck", tray_image(amber), "NoSweat PC Deck", menu)

    def refresh():
        icon.icon = tray_image(green if agent.status.startswith("Connected") else amber)
        icon.title = "NoSweat PC Deck: " + agent.status
        icon.update_menu()

    agent.status_listeners.append(refresh)
    icon.run()


def single_instance():
    kernel32 = ctypes.windll.kernel32
    handle = kernel32.CreateMutexW(None, False, "Local\\NoSweatPCDeckAgent")
    if kernel32.GetLastError() == 183:  # ERROR_ALREADY_EXISTS
        return None
    return handle


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--console", action="store_true", help="no tray icon; log to this terminal")
    args = parser.parse_args()

    handlers = [logging.handlers.RotatingFileHandler(LOG_PATH, maxBytes=1_000_000, backupCount=1, encoding="utf-8")]
    if args.console or sys.stdout:
        handlers.append(logging.StreamHandler(sys.stdout))
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s", handlers=handlers)

    mutex = single_instance()
    if mutex is None:
        log.info("Another PC Deck agent is already running")
        return
    agent = Agent()
    worker = threading.Thread(target=agent.run, name="link", daemon=True)
    worker.start()
    if args.console:
        try:
            while worker.is_alive():
                worker.join(0.5)
        except KeyboardInterrupt:
            agent.stopping.set()
    else:
        run_tray(agent)
    agent.stopping.set()
    worker.join(3)


if __name__ == "__main__":
    main()
