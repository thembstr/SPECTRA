"""Optional Linux check of the real Desktop window, shortcuts and menu.

Run python3 tests/DesktopSmoke.py 'path/to/SPECTRA Desktop' [output-directory].
Needs Xvfb, xwininfo, libXtst, libX11 and Pillow with XCB support. Owns a
private display. Leave loopback slot C idle. No file or audio device opens.
"""
import argparse
import ctypes as c
import os
import re
import select
import subprocess
import time
from contextlib import contextmanager
from pathlib import Path

from PIL import ImageChops, ImageGrab


@contextmanager
def running(*args, **kwargs):
    with subprocess.Popen(args, **kwargs) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()


# Keep X identifiers pointer-sized on 64-bit Linux.
X = c.CDLL("libX11.so.6")
test = c.CDLL("libXtst.so.6")
X.XOpenDisplay.restype = c.c_void_p
X.XStringToKeysym.restype = X.XInternAtom.restype = c.c_ulong


class CloseRequest(c.Structure):
    _fields_ = [("type", c.c_int), ("serial", c.c_ulong), ("send_event", c.c_int),
                ("display", c.c_void_p), ("window", c.c_ulong), ("message_type", c.c_ulong),
                ("format", c.c_int), ("data", c.c_long * 5)]


def difference(a, b):
    """Number of visibly changed pixels (ignore low level noise)."""
    return sum(ImageChops.difference(a, b).convert("L").histogram()[16:])


class Desktop:
    def __init__(self, display, output):
        self.display, self.output = display, output
        self.d = c.c_void_p(X.XOpenDisplay(display.encode()))
        if not self.d:
            raise RuntimeError("Could not connect to test display")
        # A bare Xvfb has no window manager to create these before JUCE starts.
        self.protocols = X.XInternAtom(self.d, b"WM_PROTOCOLS", 0)
        self.delete = X.XInternAtom(self.d, b"WM_DELETE_WINDOW", 0)
        for atom in (b"WM_STATE", b"WM_TAKE_FOCUS", b"_NET_WM_STATE", b"_NET_WM_STATE_HIDDEN",
                     b"_NET_WM_WINDOW_TYPE", b"_NET_WM_WINDOW_TYPE_NORMAL"):
            X.XInternAtom(self.d, atom, 0)

    def attach(self, app):
        self.app = app
        self.capture("startup", lambda w, h: w >= 245 and h >= 110)
        X.XSetInputFocus(self.d, self.window, 2, 0)
        X.XSync(self.d, 0)

    def key(self, name):
        code = X.XKeysymToKeycode(self.d, X.XStringToKeysym(name.encode()))
        if not code:
            raise RuntimeError(f"No keycode for {name}")
        for pressed in (1, 0):
            test.XTestFakeKeyEvent(self.d, code, pressed, 0)
        X.XSync(self.d, 0)

    def click(self, x, y, count=1):
        test.XTestFakeMotionEvent(self.d, 0, x, y, 0)
        for _ in range(count):
            for pressed in (1, 0):
                test.XTestFakeButtonEvent(self.d, 1, pressed, 20)
        test.XTestFakeMotionEvent(self.d, 0, 0, 0, 20)
        X.XSync(self.d, 0)

    def capture(self, label, size, check=lambda image: True, full=False):
        deadline = time.monotonic() + 7
        while time.monotonic() < deadline:
            time.sleep(.08)
            if self.app.poll() is not None:
                raise RuntimeError(f"Desktop exited during {label} ({self.app.returncode})")
            tree = subprocess.check_output(["xwininfo", "-display", self.display, "-root", "-children"],
                                           text=True)
            match = re.search(r'(0x[\da-f]+) "SPECTRA Desktop".*? (\d+)x(\d+)\+(-?\d+)\+(-?\d+)', tree)
            if not match:
                continue
            w, h, x, y = map(int, match.groups()[1:])
            if not size(w, h):
                continue
            self.window = c.c_ulong(int(match[1], 16))
            self.bounds = x, y, w, h
            image = ImageGrab.grab(xdisplay=self.display)
            if not full:
                image = image.crop((x, y, x + w, y + h))
            if sum(image.convert("L").histogram()[65:]) < 80 or not check(image):
                continue
            if label != "startup":
                print(f"PASS {label} ({w}x{h} at {x},{y})")
                if self.output:
                    image.save(self.output / f"{label}.png")
            return image
        raise RuntimeError(f"Timed out checking {label}\n{tree}")

    def close(self):
        request = CloseRequest(type=33, display=self.d, window=self.window, format=32)
        request.message_type = self.protocols
        request.data[0] = self.delete
        X.XSendEvent(self.d, self.window, 0, 0, c.byref(request))
        X.XSync(self.d, 0)
        if self.app.wait(timeout=5):
            raise RuntimeError(f"Desktop close failed ({self.app.returncode})")


def exercise(ui):
    strip = lambda w, h: w >= 1500 and h < 240
    portrait = lambda w, h: 16 * w == 9 * h and h > 900
    landscape = lambda w, h: w > 1000 and abs(w - h * 16 / 9) < 16
    original = ui.capture("strip", strip)
    initial = ui.bounds
    x, y, w, h = initial

    ui.key("space")
    held = ui.capture("hold", strip, lambda im: difference(original, im) > 100)
    ui.key("space")
    ui.capture("resume", strip, lambda im: difference(held, im) > 100 and difference(original, im) < 100)
    ui.key("v")
    ui.capture("vectorscope", strip, lambda im: difference(original, im) > 150)
    ui.key("v")
    ui.capture("restore-orbit", strip, lambda im: difference(original, im) < 100)

    # Double-click the first plot, cycle one instrument, then restore the strip.
    ui.click(x + w // 14, y + h // 2, count=2)
    focus = ui.capture("focus", strip, lambda im: difference(original, im) > 2000)
    ui.key("Right")
    ui.capture("next-module", strip, lambda im: difference(focus, im) > 1000)
    ui.key("Escape")
    ui.capture("restore-workspace", strip, lambda im: difference(original, im) < 100)

    # A strip menu must visibly extend above the window, including on a bare X server.
    for method in ("click", "keyboard"):
        if method == "click":
            ui.click(x + w - 40, y + 23)
        else:
            ui.key("comma")
        above = lambda image: image.crop((0, 0, 1600, y)).convert("L").getextrema()[1]
        ui.capture(f"settings-{method}", strip, lambda im: above(im) > 100, full=True)
        ui.key("Escape")
        ui.capture(f"dismiss-{method}", strip, lambda im: above(im) == 0, full=True)

    ui.key("o")
    ui.capture("orbit", landscape)
    ui.key("Escape")
    ui.capture("back-to-strip", strip)
    ui.key("p")
    phone = ui.capture("phone", portrait)
    ui.key("o")
    ui.capture("phone-orbit", portrait, lambda im: difference(phone, im) > 1000)
    ui.key("Escape")
    ui.capture("phone-meters", portrait, lambda im: difference(phone, im) < 100)
    ui.key("Escape")
    ui.capture("restore-strip", strip)
    if ui.bounds != initial:
        raise RuntimeError("Phone view did not restore the original window position")

    for width, height in ((245, 110), (740, 190), (1100, 300)):
        X.XMoveResizeWindow(ui.d, ui.window, 30, 30, width, height)
        X.XSync(ui.d, 0)
        ui.capture(f"resize-{width}", lambda w, h: (w, h) == (width, height))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with running("Xvfb", "-displayfd", "1", "-screen", "0", "1600x1000x24", "-dpi", "96",
                 "-nolisten", "tcp", "-noreset", stdout=subprocess.PIPE, text=True) as xvfb:
        if not select.select([xvfb.stdout], [], [], 10)[0]:
            raise RuntimeError("Xvfb failed to start")
        display = f":{int(xvfb.stdout.readline())}"
        ui = Desktop(display, args.output)
        for layout in ("strip", "studio", "column"):
            with running(args.program.resolve(), "--fresh", "--software", "--link", "3", f"--{layout}",
                         env=dict(os.environ, DISPLAY=display)) as app:
                ui.attach(app)
                if layout == "strip":
                    exercise(ui)
                elif layout == "studio":
                    ui.capture(layout, lambda w, h: w >= 1200 and h >= 450)
                else:
                    ui.capture(layout, lambda w, h: w < 400 and h >= 900)
                ui.close()
                print(f"PASS {layout} clean exit")
        X.XCloseDisplay(ui.d)


if __name__ == "__main__":
    main()
