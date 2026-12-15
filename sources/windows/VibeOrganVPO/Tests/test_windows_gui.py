"""Exercise the installed Win32 GUI on an interactive Windows desktop.

Run with Python as a test driver. The VPO process uses a Windows-only PATH.
"""
import argparse
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

WINDOW_CLASS = "VibeOrganVPOWindow"
TAB_COUNT = 6


def wait_for(predicate, description, timeout=15):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = predicate()
        if result:
            return result
        time.sleep(0.05)
    raise RuntimeError(f"Timed out waiting for {description}")


class Desktop:
    def __init__(self):
        api = self.api = ctypes.WinDLL("user32")
        api.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
        api.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
        api.FindWindowW.restype = wintypes.HWND
        api.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
        api.GetDpiForWindow.argtypes = [wintypes.HWND]
        api.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
        api.GetClientRect.argtypes = api.GetWindowRect.argtypes
        api.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
        api.FindWindowExW.argtypes = [wintypes.HWND, wintypes.HWND, wintypes.LPCWSTR, wintypes.LPCWSTR]
        api.FindWindowExW.restype = wintypes.HWND
        api.SetWindowPos.argtypes = [wintypes.HWND, wintypes.HWND, ctypes.c_int, ctypes.c_int,
                                     ctypes.c_int, ctypes.c_int, wintypes.UINT]
        api.SendMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
        api.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
        api.IsWindowVisible.argtypes = [wintypes.HWND]
        api.SendMessageW.restype = ctypes.c_ssize_t

    def window(self, process):
        def find():
            if process.poll() is not None:
                raise RuntimeError(f"VPO exited early with status {process.returncode}")
            hwnd = self.api.FindWindowW(WINDOW_CLASS, None)
            owner = wintypes.DWORD()
            if hwnd:
                self.api.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            return hwnd if owner.value == process.pid else None
        return wait_for(find, "the VPO window")

    def title(self, hwnd):
        value = ctypes.create_unicode_buffer(512)
        self.api.GetWindowTextW(hwnd, value, len(value))
        return value.value

    def resize(self, hwnd, width, height):
        assert self.api.SetWindowPos(hwnd, 0, 10, 10, width, height, 0x40)
        window, client = wintypes.RECT(), wintypes.RECT()
        assert self.api.GetWindowRect(hwnd, ctypes.byref(window))
        assert self.api.GetClientRect(hwnd, ctypes.byref(client))
        assert (window.right - window.left, window.bottom - window.top) == (width, height)
        self.scale = min(self.api.GetDpiForWindow(hwnd) / 96, client.right / 720,
                         client.bottom / 518)
        self.width = client.right / self.scale
        self.height = client.bottom / self.scale - 38

    def click(self, hwnd, x, y):
        point = round(x * self.scale) | (round(y * self.scale) << 16)
        self.api.SendMessageW(hwnd, 0x0201, 1, point)
        self.api.SendMessageW(hwnd, 0x0202, 0, point)

    def edits(self, hwnd):
        result = []
        child = None
        while child := self.api.FindWindowExW(hwnd, child, "EDIT", None):
            result.append(child)
        return result

    def labelled(self, hwnd, label):
        """Return the native form field that follows the STATIC label with this text."""
        def find():
            child = None
            found = False
            name = ctypes.create_unicode_buffer(64)
            while child := self.api.FindWindowExW(hwnd, child, None, None):
                self.api.GetClassNameW(child, name, 64)
                if found and name.value == "Edit":
                    return child
                found = name.value == "Static" and self.read(child) == label
            return None
        return wait_for(find, f"the form field {label}")

    def visible(self, field):
        return bool(self.api.IsWindowVisible(field))

    def read(self, field):
        count = self.api.SendMessageW(field, 0x000E, 0, 0)
        value = ctypes.create_unicode_buffer(count + 1)
        self.api.SendMessageW(field, 0x000D, count + 1, ctypes.addressof(value))
        return value.value

    def write(self, field, value):
        buffer = ctypes.create_unicode_buffer(value)
        assert self.api.SendMessageW(field, 0x000C, 0, ctypes.addressof(buffer))

    def tab(self, hwnd, index, fields):
        previous = set(self.edits(hwnd))
        self.click(hwnd, 7 + (index + 0.5) * (self.width - 14) / TAB_COUNT, self.height + 18)
        if previous:
            wait_for(lambda: not previous & set(self.edits(hwnd)),
                     f"tab {index} to replace the previous fields")
        if fields == 0:
            wait_for(lambda: not self.edits(hwnd), f"tab {index} to clear its edit fields")
            return []
        # Native forms add fields once their document arrives: wait for at least this many.
        return wait_for(
            lambda: (edits if len(edits := self.edits(hwnd)) >= fields and
                     self.read(edits[0]) else None), f"tab {index} and its settings")

    def close(self, hwnd, process):
        self.api.SendMessageW(hwnd, 0x0010, 0, 0)
        assert process.wait(30) == 0


def verify(app, fixture, session):
    desktop = Desktop()
    env = dict(os.environ, PATH=str(Path(os.environ["SystemRoot"]) / "System32"))

    def launch(*args):
        return subprocess.Popen([app, *args, "--session", session], cwd=session.parent, env=env)

    def saved():
        return json.loads(session.read_text(encoding="utf-8")) if session.exists() else {}

    process = launch(fixture)
    try:
        hwnd = desktop.window(process)
        wait_for(lambda: "French Symphonic" in desktop.title(hwnd), "the authored organ name")
        # WM_GETICON may fall back to the class icon.
        desktop.api.GetClassLongPtrW.argtypes = [wintypes.HWND, ctypes.c_int]
        desktop.api.GetClassLongPtrW.restype = ctypes.c_size_t
        assert desktop.api.GetClassLongPtrW(hwnd, -14), "Missing VibeOrgan icon"
        desktop.resize(hwnd, 800, 600)
        desktop.tab(hwnd, 1, 2)
        desktop.tab(hwnd, 2, 1)
        fields = desktop.tab(hwnd, 3, 8)
        wall = desktop.labelled(hwnd, "Wall absorb.")
        assert not desktop.visible(fields[6]), "The room JSON editor is hidden by default"
        desktop.write(fields[1], "512")
        desktop.write(fields[4], "-24")
        desktop.write(wall, "0.22")
        desktop.click(hwnd, 68, desktop.height - 44)
        audio = wait_for(lambda: data if (data := saved()).get("gain_db") == -24 else None,
                         "applied audio preferences")
        assert audio["audio"]["buffer_frames"] == 512
        assert audio["acoustics"]["room"]["wall_absorption"] == 0.22
        # "Edit as JSON" shows the raw document with the same values, and returns.
        desktop.click(hwnd, 194, desktop.height - 44)
        editor = wait_for(lambda: (e[6] if len(e := desktop.edits(hwnd)) == 7 and
                                   desktop.visible(e[6]) else None), "the room JSON editor")
        assert json.loads(desktop.read(editor))["wall_absorption"] == 0.22
        desktop.click(hwnd, 194, desktop.height - 44)
        wait_for(lambda: len(desktop.edits(hwnd)) > 7, "the room form")

        fields = desktop.tab(hwnd, 4, 4)
        gain = desktop.labelled(hwnd, "Gain (dB)")
        desktop.write(fields[0], "415")
        desktop.write(fields[1], "2")
        desktop.write(gain, "-1")
        desktop.click(hwnd, 68, desktop.height - 44)
        organ = wait_for(lambda: data if (data := saved()).get("tuning", {}).get("a4") == 415
                         else None, "applied organ preferences")
        assert organ["console"]["transpose"] == 2
        assert organ["acoustics"]["zones"][0]["gain_db"] == -1

        desktop.tab(hwnd, 5, 0)
        desktop.resize(hwnd, 1280, 800)
        desktop.tab(hwnd, 0, 0)
        desktop.close(hwnd, process)
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(10)

    process = launch()
    try:
        hwnd = desktop.window(process)
        wait_for(lambda: "French Symphonic" in desktop.title(hwnd), "the restored organ")
        desktop.resize(hwnd, 800, 600)
        fields = desktop.tab(hwnd, 4, 4)
        assert float(desktop.read(fields[0])) == 415
        assert desktop.read(fields[1]) == "2"
        desktop.close(hwnd, process)
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("fixture", type=Path, help="French Symphonic example organ")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vpo-desktop-", dir=args.app.resolve().parent) as temp:
        verify(args.app.resolve(), args.fixture.resolve(), Path(temp) / "smoke.vpo.json")
    print("PASS: Win32 icon, six tabs, resize, native room and zone forms, JSON toggle, "
          "session restore, isolated PATH")


if __name__ == "__main__":
    main()
