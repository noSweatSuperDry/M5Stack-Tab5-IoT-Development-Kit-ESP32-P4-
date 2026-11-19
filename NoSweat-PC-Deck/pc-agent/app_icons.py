"""App icons for the Tab5 tiles: extracted from .exe/.dll/.ico files or loaded from images,
converted to LVGL's RGB565A8 layout (RGB565 little-endian plane, then an 8-bit alpha plane)."""
import ctypes
import glob
import os
from ctypes import byref, wintypes

from PIL import Image

ICON_SIZE = 128  # pixels; the firmware accepts up to 128 x 128

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32
shell32 = ctypes.windll.shell32


class ICONINFO(ctypes.Structure):
    _fields_ = [("fIcon", wintypes.BOOL), ("xHotspot", wintypes.DWORD), ("yHotspot", wintypes.DWORD),
                ("hbmMask", wintypes.HBITMAP), ("hbmColor", wintypes.HBITMAP)]


class BITMAP(ctypes.Structure):
    _fields_ = [("bmType", wintypes.LONG), ("bmWidth", wintypes.LONG), ("bmHeight", wintypes.LONG),
                ("bmWidthBytes", wintypes.LONG), ("bmPlanes", wintypes.WORD), ("bmBitsPixel", wintypes.WORD),
                ("bmBits", ctypes.c_void_p)]


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [("biSize", wintypes.DWORD), ("biWidth", wintypes.LONG), ("biHeight", wintypes.LONG),
                ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
                ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", wintypes.LONG),
                ("biYPelsPerMeter", wintypes.LONG), ("biClrUsed", wintypes.DWORD),
                ("biClrImportant", wintypes.DWORD)]


shell32.SHDefExtractIconW.argtypes = [wintypes.LPCWSTR, ctypes.c_int, wintypes.UINT,
                                      ctypes.POINTER(wintypes.HICON), ctypes.POINTER(wintypes.HICON),
                                      wintypes.UINT]
user32.GetIconInfo.argtypes = [wintypes.HICON, ctypes.POINTER(ICONINFO)]
user32.DestroyIcon.argtypes = [wintypes.HICON]
gdi32.GetObjectW.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p]
gdi32.GetDIBits.argtypes = [wintypes.HDC, wintypes.HBITMAP, wintypes.UINT, wintypes.UINT, ctypes.c_void_p,
                            ctypes.c_void_p, wintypes.UINT]
gdi32.DeleteObject.argtypes = [wintypes.HANDLE]
user32.GetDC.argtypes = [wintypes.HWND]
user32.GetDC.restype = wintypes.HDC
user32.ReleaseDC.argtypes = [wintypes.HWND, wintypes.HDC]


def _bitmap_bgra(hdc, hbitmap, width, height):
    header = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    buffer = ctypes.create_string_buffer(width * height * 4)
    if not gdi32.GetDIBits(hdc, hbitmap, 0, height, buffer, byref(header), 0):
        raise OSError("GetDIBits failed")
    return buffer.raw


def icon_from_file(path, size=ICON_SIZE):
    """Largest-quality icon of an .exe/.dll/.ico, rendered by Windows at `size` pixels."""
    hicon = wintypes.HICON()
    if shell32.SHDefExtractIconW(path, 0, 0, byref(hicon), None, size) != 0 or not hicon:
        raise OSError(f"no icon in {path}")
    info = ICONINFO()
    try:
        if not user32.GetIconInfo(hicon, byref(info)):
            raise OSError("GetIconInfo failed")
        bm = BITMAP()
        gdi32.GetObjectW(info.hbmColor, ctypes.sizeof(BITMAP), byref(bm))
        width, height = bm.bmWidth, bm.bmHeight
        hdc = user32.GetDC(None)
        try:
            pixels = bytearray(_bitmap_bgra(hdc, info.hbmColor, width, height))
            if not any(pixels[3::4]):
                # Old-style icon without alpha: build alpha from the AND mask (white = transparent).
                mask = _bitmap_bgra(hdc, info.hbmMask, width, height)
                pixels[3::4] = bytes(0 if m else 255 for m in mask[0::4])
        finally:
            user32.ReleaseDC(None, hdc)
        image = Image.frombuffer("RGBA", (width, height), bytes(pixels), "raw", "BGRA", 0, 1)
    finally:
        if info.hbmColor:
            gdi32.DeleteObject(info.hbmColor)
        if info.hbmMask:
            gdi32.DeleteObject(info.hbmMask)
        user32.DestroyIcon(hicon)
    return image


def resolve_icon_source(app, command):
    """Path to take the icon from: the app's "icon" setting (env vars and wildcards allowed),
    otherwise the program it starts."""
    source = app.get("icon")
    if source:
        matches = sorted(glob.glob(os.path.expandvars(source)))
        return matches[-1] if matches else None  # newest versioned folder sorts last (app-1.0.x)
    if command and "://" not in command[0] and os.path.exists(command[0]):
        return command[0]
    return None


def load_icon(path, size=ICON_SIZE):
    ext = os.path.splitext(path)[1].lower()
    if ext in (".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp"):
        image = Image.open(path).convert("RGBA")
    else:
        image = icon_from_file(path, size)
    if image.size != (size, size):
        image.thumbnail((size, size), Image.LANCZOS)
        canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        canvas.paste(image, ((size - image.width) // 2, (size - image.height) // 2))
        image = canvas
    return image


def to_rgb565a8(image):
    """LVGL LV_COLOR_FORMAT_RGB565A8: w*h little-endian RGB565 values, then w*h alpha bytes."""
    rgba = image.convert("RGBA").tobytes()
    color = bytearray(len(rgba) // 2)
    alpha = rgba[3::4]
    for i in range(0, len(rgba) // 4):
        r, g, b = rgba[4 * i], rgba[4 * i + 1], rgba[4 * i + 2]
        value = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        color[2 * i] = value & 0xFF
        color[2 * i + 1] = value >> 8
    return bytes(color) + bytes(alpha)
