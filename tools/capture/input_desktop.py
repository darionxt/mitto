"""Windows' desktop, as the driver of the Recording Cases of input uses it: SendInput, Chrome's windows, and a US keyboard
layout that the driver loads for the typing cases, for the whole desktop, and unloads after them.

Only the coordinates of SendInput are on every system; the rest is Windows'. tools/capture/input_driver.py says what the
driver does with them.
"""

import math
import sys

__all__ = ["absolute"]


def absolute(pixel: int, size: int) -> int:
    """The coordinate of SendInput's absolute moves, from 0 to 65535 across the screen, that lands on a pixel.

    Windows takes the pixel that holds the coordinate's place on the screen, so the middle of the pixel lands on it.
    """
    return min(65535, math.floor((pixel + 0.5) * 65536 / size))


if sys.platform == "win32":
    import contextlib
    import ctypes
    import logging
    import time
    import winreg
    from collections.abc import Generator
    from ctypes import wintypes
    from types import TracebackType
    from typing import Final, Self

    from tools.capture.input_gestures import KEYS, Button

    __all__ += ["WindowsDesktop"]

    _user32 = ctypes.WinDLL("user32", use_last_error=True)
    _kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    _winmm = ctypes.WinDLL("winmm")
    _imm32 = ctypes.WinDLL("imm32")
    _imm32.ImmGetDefaultIMEWnd.argtypes = [wintypes.HWND]
    _imm32.ImmGetDefaultIMEWnd.restype = wintypes.HWND
    _user32.LoadKeyboardLayoutW.restype = ctypes.c_void_p
    _user32.GetKeyboardLayout.restype = ctypes.c_void_p
    _user32.UnloadKeyboardLayout.argtypes = [ctypes.c_void_p]
    _user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    _user32.SendMessageTimeoutW.argtypes = [
        wintypes.HWND,
        wintypes.UINT,
        wintypes.WPARAM,
        wintypes.LPARAM,
        wintypes.UINT,
        wintypes.UINT,
        ctypes.POINTER(ctypes.c_size_t),
    ]
    _user32.SendMessageTimeoutW.restype = ctypes.c_ssize_t
    _user32.GetForegroundWindow.restype = wintypes.HWND
    _user32.GetFocus.restype = wintypes.HWND
    _user32.SetFocus.argtypes = [wintypes.HWND]
    _user32.DestroyWindow.argtypes = [wintypes.HWND]
    _user32.CreateWindowExW.restype = wintypes.HWND
    _user32.PeekMessageW.argtypes = [
        ctypes.POINTER(wintypes.MSG),
        wintypes.HWND,
        wintypes.UINT,
        wintypes.UINT,
        wintypes.UINT,
    ]
    _user32.DispatchMessageW.argtypes = [ctypes.POINTER(wintypes.MSG)]
    _user32.DispatchMessageW.restype = ctypes.c_ssize_t
    _WindowsCallback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    class _MouseInput(ctypes.Structure):
        _fields_ = (
            ("dx", wintypes.LONG),
            ("dy", wintypes.LONG),
            ("mouseData", wintypes.DWORD),
            ("dwFlags", wintypes.DWORD),
            ("time", wintypes.DWORD),
            ("dwExtraInfo", ctypes.c_size_t),
        )

    class _KeyboardInput(ctypes.Structure):
        _fields_ = (
            ("wVk", wintypes.WORD),
            ("wScan", wintypes.WORD),
            ("dwFlags", wintypes.DWORD),
            ("time", wintypes.DWORD),
            ("dwExtraInfo", ctypes.c_size_t),
        )

    class _HardwareInput(ctypes.Structure):
        _fields_ = (("uMsg", wintypes.DWORD), ("wParamL", wintypes.WORD), ("wParamH", wintypes.WORD))

    class _Union(ctypes.Union):
        _fields_ = (("mi", _MouseInput), ("ki", _KeyboardInput), ("hi", _HardwareInput))

    class _Input(ctypes.Structure):
        _fields_ = (("type", wintypes.DWORD), ("u", _Union))

    _user32.SendInput.argtypes = [wintypes.UINT, ctypes.POINTER(_Input), ctypes.c_int]

    _MOUSE: Final = 0
    _KEYBOARD: Final = 1
    _MOVE_ABSOLUTE: Final = 0x8001
    _WHEEL: Final = 0x0800
    _WHEEL_DELTA: Final = 120
    _BUTTONS: Final = {Button.LEFT: (0x0002, 0x0004), Button.RIGHT: (0x0008, 0x0010), Button.MIDDLE: (0x0020, 0x0040)}
    _EXTENDED: Final = 0x0001
    _KEY_UP: Final = 0x0002
    _SCAN_CODE: Final = 0x0008
    _ALT_SCAN_CODE: Final = 0x38
    _WM_CLOSE: Final = 0x0010
    _WM_INPUTLANGCHANGEREQUEST: Final = 0x0050
    _WM_IME_CONTROL: Final = 0x0283
    _IMC_GETOPENSTATUS: Final = 0x0005
    _SMTO_ABORTIFHUNG: Final = 0x0002
    _SW_RESTORE: Final = 9
    _PM_REMOVE: Final = 1
    _KLF_ACTIVATE: Final = 1
    _WS_POPUP_VISIBLE: Final = 0x90000000
    _WS_EX_TOOL_TOPMOST: Final = 0x00000088
    _PER_MONITOR_AWARE_V2: Final = -4
    _HIGHEST_PRIORITY: Final = 2
    _US_LAYOUT: Final = 0x04090409
    _CHROME_WINDOW_CLASS: Final = "Chrome_WidgetWin_1"
    _SM_CXDOUBLECLK: Final = 36
    _SM_CYDOUBLECLK: Final = 37
    _SM_CXDRAG: Final = 68
    _SM_CYDRAG: Final = 69
    _UNSCALED_DPI: Final = 96
    _SPI_GETKEYBOARDSPEED: Final = 0x000A
    _SPI_GETKEYBOARDDELAY: Final = 0x0016
    _SPI_GETWHEELSCROLLLINES: Final = 0x0068
    _SPI_GETTHREADLOCALINPUTSETTINGS: Final = 0x104E
    # Where the user's keyboard layouts and input languages are set. The driver only reads them, to see that they are
    # as they were.
    _LAYOUT_SETTINGS: Final = (
        r"Keyboard Layout\Preload",
        r"Keyboard Layout\Substitutes",
        r"Control Panel\International\User Profile",
    )

    def _send(*inputs: _Input) -> None:
        array = (_Input * len(inputs))(*inputs)
        if _user32.SendInput(len(inputs), array, ctypes.sizeof(_Input)) != len(inputs):
            raise ctypes.WinError(ctypes.get_last_error())

    def _mouse(flags: int, dx: int = 0, dy: int = 0, data: int = 0) -> None:
        item = _Input(type=_MOUSE)
        item.u.mi.dx = dx
        item.u.mi.dy = dy
        item.u.mi.mouseData = data & 0xFFFFFFFF
        item.u.mi.dwFlags = flags
        _send(item)

    def _scan(scan: int, down: bool) -> None:
        item = _Input(type=_KEYBOARD)
        item.u.ki.wScan = scan & 0xFF
        item.u.ki.dwFlags = _SCAN_CODE | (_EXTENDED if scan > 0xFF else 0) | (0 if down else _KEY_UP)
        _send(item)

    def _layout_of(window: int) -> int:
        """The keyboard layout of a window's thread, or 0 if the window has gone."""
        thread = _user32.GetWindowThreadProcessId(window, None)
        # GetKeyboardLayout takes 0 for this process's own thread.
        return (_user32.GetKeyboardLayout(thread) or 0) & 0xFFFFFFFF if thread else 0

    def _visible_windows() -> list[int]:
        """The visible top-level windows of the desktop, from the one in front to the one behind all others."""
        found: list[int] = []

        def callback(window: int, _: int) -> bool:
            if _user32.IsWindowVisible(window):
                found.append(window)
            return True

        _user32.EnumWindows(_WindowsCallback(callback), 0)
        return found

    def _class_of(window: int) -> str:
        name = ctypes.create_unicode_buffer(256)
        _user32.GetClassNameW(window, name, 256)
        return name.value

    def _dispatch() -> None:
        """Handle the messages of this thread's windows, which no loop of its own does."""
        message = wintypes.MSG()
        while _user32.PeekMessageW(ctypes.byref(message), None, 0, 0, _PM_REMOVE):
            _user32.DispatchMessageW(ctypes.byref(message))

    def _switch(window: int, layout: int, seconds: float) -> bool:
        """Ask a window to take a layout that the session has, and say whether it took it in that time."""
        # A layout's handle is as wide as a pointer, with the sign of its 32 bits.
        _user32.PostMessageW(window, _WM_INPUTLANGCHANGEREQUEST, 0, ctypes.c_int32(layout).value)
        deadline = time.perf_counter() + seconds
        while True:
            _dispatch()
            if _layout_of(window) == layout:
                return True
            if time.perf_counter() > deadline:
                return False
            time.sleep(0.01)

    def _front_window() -> int:
        """The window in front, or 0 if none comes to the front within two seconds, as after one that closed."""
        deadline = time.perf_counter() + 2.0
        while not (window := _user32.GetForegroundWindow()) and time.perf_counter() < deadline:
            time.sleep(0.01)
        return window or 0

    def _bring_to_front(window: int) -> bool:
        if _user32.GetForegroundWindow() != window:
            # Alt down and up lets this process move the foreground, and goes to the window in front now.
            _scan(_ALT_SCAN_CODE, True)
            _scan(_ALT_SCAN_CODE, False)
            _user32.ShowWindow(window, _SW_RESTORE)
            _user32.SetForegroundWindow(window)
            time.sleep(0.3)
        return _user32.GetForegroundWindow() == window

    @contextlib.contextmanager
    def _own_window() -> Generator[tuple[int, bool]]:
        """A small window of this process in front of the others, and whether it has the keyboard focus."""
        window = _user32.CreateWindowExW(
            _WS_EX_TOOL_TOPMOST, "Static", "mitto input", _WS_POPUP_VISIBLE, 0, 0, 160, 40, None, None, None, None
        )
        if not window:
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            _bring_to_front(window)
            _user32.SetFocus(window)
            _dispatch()
            yield window, _user32.GetForegroundWindow() == window and _user32.GetFocus() == window
        finally:
            _user32.DestroyWindow(window)
            _dispatch()

    def _system_parameter(action: int) -> int:
        value = wintypes.UINT()
        if not _user32.SystemParametersInfoW(action, 0, ctypes.byref(value), 0):
            raise ctypes.WinError(ctypes.get_last_error())
        return value.value

    def _input_method_open(window: int) -> bool | None:
        """Whether an input method is open on a window, or None if the window has none or it does not answer."""
        opened = ctypes.c_size_t(0)
        method = _imm32.ImmGetDefaultIMEWnd(window)
        answered = method and _user32.SendMessageTimeoutW(
            method, _WM_IME_CONTROL, _IMC_GETOPENSTATUS, 0, _SMTO_ABORTIFHUNG, 50, ctypes.byref(opened)
        )
        return bool(opened.value) if answered else None

    def _registry_values(path: str) -> list[tuple[str, object, int]] | None:
        try:
            key = winreg.OpenKey(winreg.HKEY_CURRENT_USER, path)
        except FileNotFoundError:
            return None
        values: list[tuple[str, object, int]] = []
        with key:
            index = 0
            while True:
                try:
                    values.append(winreg.EnumValue(key, index))
                except OSError:
                    break
                index += 1
        return sorted(values, key=lambda value: value[0])

    class WindowsDesktop:
        """The desktop of whoever is logged in, from a process on it: a mouse, a keyboard and Chrome's windows.

        As a context, it makes the process see the screen's own pixels, sleep to the millisecond and run before others.
        """

        def __init__(self) -> None:
            self._us_layout = 0
            self._loaded = 0
            self._earlier_layout = 0
            self._earlier_layouts: dict[int, int] = {}

        def __enter__(self) -> Self:
            _user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(_PER_MONITOR_AWARE_V2))
            _winmm.timeBeginPeriod(1)
            _kernel32.SetThreadPriority(_kernel32.GetCurrentThread(), _HIGHEST_PRIORITY)
            return self

        def __exit__(
            self, kind: type[BaseException] | None, error: BaseException | None, traceback: TracebackType | None
        ) -> None:
            _winmm.timeEndPeriod(1)

        def screen(self) -> tuple[int, int]:
            return _user32.GetSystemMetrics(0), _user32.GetSystemMetrics(1)

        def move(self, x: int, y: int) -> None:
            width, height = self.screen()
            _mouse(_MOVE_ABSOLUTE, absolute(x, width), absolute(y, height))

        def check_aim(self) -> None:
            """Check that a move lands on the pixel it aims at, across the screen.

            Raises:
                RuntimeError: One landed elsewhere.
            """
            width, height = self.screen()
            for x, y in ((0, 0), (width - 1, height - 1), (width // 3, height // 2), (width - 2, 1), (1, height - 2)):
                self.move(x, y)
                time.sleep(0.02)
                point = wintypes.POINT()
                _user32.GetCursorPos(ctypes.byref(point))
                if (point.x, point.y) != (x, y):
                    raise RuntimeError(f"a move to {x}, {y} landed on {point.x}, {point.y}")

        def press(self, button: Button, down: bool) -> None:
            _mouse(_BUTTONS[button][0 if down else 1])

        def wheel(self, notches: int) -> None:
            # A notch down turns the wheel towards the user, which Windows gives as a negative delta.
            _mouse(_WHEEL, data=-_WHEEL_DELTA * notches)

        def key(self, name: str, down: bool) -> None:
            _scan(KEYS[name].scan, down)

        def windows_of(self, process_id: int) -> list[tuple[int, str, str]]:
            """The visible top-level windows of a process, with their titles and classes."""
            found: list[tuple[int, str, str]] = []

            def callback(window: int, _: int) -> bool:
                owner = wintypes.DWORD()
                _user32.GetWindowThreadProcessId(window, ctypes.byref(owner))
                if owner.value == process_id and _user32.IsWindowVisible(window):
                    title = ctypes.create_unicode_buffer(512)
                    _user32.GetWindowTextW(window, title, 512)
                    found.append((window, title.value, _class_of(window)))
                return True

            _user32.EnumWindows(_WindowsCallback(callback), 0)
            return found

        def window_of(self, process_id: int, title: str) -> int | None:
            return next((window for window, text, _ in self.windows_of(process_id) if text.startswith(title)), None)

        def foreground(self, window: int) -> bool:
            return _bring_to_front(window)

        def close(self, process_id: int) -> None:
            for window, _, name in self.windows_of(process_id):
                if name == _CHROME_WINDOW_CLASS:
                    _user32.PostMessageW(window, _WM_CLOSE, 0, 0)

        def layouts(self) -> list[int]:
            """The keyboard layouts that the session has loaded."""
            handles = (ctypes.c_void_p * 64)()
            count = _user32.GetKeyboardLayoutList(64, handles)
            return sorted((handles[index] or 0) & 0xFFFFFFFF for index in range(count))

        def input_settings(self) -> dict[str, int]:
            """Windows' settings of the mouse and the keyboard that a page's events follow, sizes at 100%."""
            return {
                "double_click_ms": _user32.GetDoubleClickTime(),
                "double_click_width": _user32.GetSystemMetricsForDpi(_SM_CXDOUBLECLK, _UNSCALED_DPI),
                "double_click_height": _user32.GetSystemMetricsForDpi(_SM_CYDOUBLECLK, _UNSCALED_DPI),
                "drag_width": _user32.GetSystemMetricsForDpi(_SM_CXDRAG, _UNSCALED_DPI),
                "drag_height": _user32.GetSystemMetricsForDpi(_SM_CYDRAG, _UNSCALED_DPI),
                "wheel_lines": _system_parameter(_SPI_GETWHEELSCROLLLINES),
                "keyboard_delay": _system_parameter(_SPI_GETKEYBOARDDELAY),
                "keyboard_speed": _system_parameter(_SPI_GETKEYBOARDSPEED),
            }

        def settings(self) -> dict[str, object]:
            """The session's keyboard layouts and the user's settings of them, to compare, never to write anywhere."""
            return {"layouts": self.layouts(), **{path: _registry_values(path) for path in _LAYOUT_SETTINGS}}

        def load_us_layout(self) -> None:
            """Load the US layout, unless the session has it already, and make it the one that windows take.

            Since Windows 8, LoadKeyboardLayout loads a layout for every window, and only for a process whose window has
            the keyboard focus, so this opens one of its own for as long as it takes. The windows say first which
            layouts to give back, since every one has the US layout once it is loaded. If this is interrupted after that,
            it unloads the layout again, as no caller knows that it is there.

            Raises:
                RuntimeError: No window is in front, the one there has a layout that the session does not have, or this
                    process's own did not get the focus, so nothing was loaded.
                OSError: Windows did not load it.
            """
            session = self.layouts()
            had = _US_LAYOUT in session
            front = _front_window()
            if not front:
                raise RuntimeError("no window in front says which layout to give back, so none was loaded")
            self._earlier_layout = _layout_of(front)
            if self._earlier_layout not in session:
                # As after a recording that gave the earlier layout back to the session, but not to this window.
                raise RuntimeError("the window in front has a layout that the session does not, so none was loaded")
            self._earlier_layouts = {window: _layout_of(window) for window in _visible_windows()}
            try:
                self._load_with_the_focus(had)
            except BaseException:
                self.unload_us_layout()
                raise

        def _load_with_the_focus(self, had: bool) -> None:
            with _own_window() as (window, focused):
                if not focused:
                    raise RuntimeError(
                        "the driver's own window did not get the keyboard focus, so no layout was loaded"
                    )
                logging.info("Before the US layout: %s", self.typing_state(window))
                handle = _user32.LoadKeyboardLayoutW("00000409", _KLF_ACTIVATE)
                if not handle:
                    raise ctypes.WinError(ctypes.get_last_error())
                self._us_layout = handle
                self._loaded = 0 if had else handle
                _switch(window, _US_LAYOUT, 1.0)
                logging.info("With the US layout: %s", self.typing_state(window))

        def use_us_layout(self, window: int, seconds: float = 2.0) -> bool:
            """Switch a window to the US layout, and say whether it took it in that time."""
            return bool(self._us_layout) and _switch(window, _US_LAYOUT, seconds)

        def has_us_layout(self, window: int) -> bool:
            return _layout_of(window) == _US_LAYOUT

        def composes(self, window: int) -> bool:
            """Whether an input method is open on a window, which takes the keys first whatever the layout is."""
            return _input_method_open(window) is True

        def typing_state(self, window: int) -> str:
            """What would take a window's typing now, for the driver's log, which stays on the machine: the window's
            keyboard layout, and whether an input method is open on it."""
            method = {True: "open", False: "closed", None: "not known"}[_input_method_open(window)]
            return f"layout {_layout_of(window):08x}, input method {method}"

        def unload_us_layout(self) -> None:
            """Unload the US layout, if this process loaded it, give the windows back their earlier layouts, and check that
            every visible one has its own.

            Chrome's window is closed by now. A window can keep a layout that the session no longer has, so giving the
            earlier ones back comes last, also if the unloading failed. If the user has each window keep a layout of its
            own, the others never left theirs. Nothing is given back if load_us_layout() stopped before it changed any.

            Raises:
                OSError: Windows did not unload it, or a window did not take its earlier layout back.
            """
            shared = not _system_parameter(_SPI_GETTHREADLOCALINPUTSETTINGS)
            switched = shared and bool(self._us_layout)
            unloaded = not self._loaded or _user32.UnloadKeyboardLayout(self._loaded)
            error = None if unloaded else ctypes.WinError(ctypes.get_last_error())
            self._loaded = self._us_layout = 0
            kept = self._give_back() if switched else 0
            if error:
                raise error
            if kept:
                raise OSError(f"{kept} of the desktop's windows did not take the earlier layout back")

        def _give_back(self) -> int:
            """Give each visible window the layout that it had before the US one, or that the one in front had if it is
            new, and return how many do not have it at the end.

            A window of this process takes the earlier layout for the others, as one took the US layout for them. The
            window that then comes to the front again takes it too, also one that takes none when it is asked, as the
            taskbar. The others are asked. Each is looked at once all have been, since one that is asked for a layout
            can change what another has.
            """
            with _own_window() as (window, _):
                _switch(window, self._earlier_layout, 1.0)
                logging.info("With the earlier layout: %s", self.typing_state(window))
            earlier = {window: self._earlier_layouts.get(window, self._earlier_layout) for window in _visible_windows()}
            # One that has gone meanwhile has no layout.
            for window, layout in earlier.items():
                if _layout_of(window) not in (0, layout):
                    _switch(window, layout, 1.0)
            kept = 0
            for window, layout in earlier.items():
                if (now := _layout_of(window)) not in (0, layout):
                    kept += 1
                    logging.info("%s has layout %08x, not %08x", _class_of(window), now, layout)
            return kept
