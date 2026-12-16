"""Tests of how the driver of the Recording Cases of input loads the US layout and gives the earlier one back, over a
made-up Windows, so that they run on every system and change no keyboard layout."""

import ctypes
import importlib.util
import sys
from collections.abc import Callable
from types import SimpleNamespace
from typing import Any
from unittest.mock import MagicMock

import pytest

from tools.capture import input_desktop

_US = 0x04090409
_GERMAN = 0x04070407
_FRENCH = 0x040C040C
_FRONT = 7
_TASKBAR = 8
_OWN = 9


class _Windows:
    """A desktop with a window in front and a taskbar that have the German layout, as the module's user32 sees it.

    Attributes:
        session: The layouts that the session has loaded.
        layouts: The layout of each window. One holds for all of them, unless each_its_own.
        front: The window in front, or None.
        focus: Whether a window of the driver gets the focus.
        refuses: The windows that keep the layout they have when they are asked to take another.
        stuck: The windows that keep the US layout once they have it, even when the session no longer does.
        closes: The windows that close when they are asked to take a layout.
        unloads: Whether Windows unloads a layout when it is asked to.
    """

    def __init__(self, *session: int) -> None:
        self.session = list(session)
        self.layouts = {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
        self.each_its_own = False
        self.front: int | None = _FRONT
        self.focus = True
        self.refuses: set[int] = set()
        self.stuck: set[int] = set()
        self.closes: set[int] = set()
        self.unloads = True
        self.now = 0.0
        self.user32 = MagicMock()
        for function in (
            self.get_foreground_window,
            self.get_focus,
            self.set_foreground_window,
            self.create_window_ex_w,
            self.destroy_window,
            self.enum_windows,
            self.peek_message_w,
            self.send_input,
            self.get_window_thread_process_id,
            self.get_keyboard_layout,
            self.get_keyboard_layout_list,
            self.load_keyboard_layout_w,
            self.unload_keyboard_layout,
            self.post_message_w,
            self.system_parameters_info_w,
        ):
            name = "".join(part.title() for part in function.__name__.split("_"))
            getattr(self.user32, name).side_effect = function

    def _take(self, layout: int, window: int) -> None:
        for other in [window] if self.each_its_own else list(self.layouts):
            if other not in self.stuck or self.layouts[other] != _US:
                self.layouts[other] = layout

    def get_foreground_window(self) -> int | None:
        return self.front

    def get_focus(self) -> int | None:
        return self.front if self.focus else None

    def set_foreground_window(self, window: int) -> None:
        if self.focus:
            self.front = window

    def create_window_ex_w(self, *_: object) -> int:
        self.layouts[_OWN] = self.layouts[_FRONT]
        return _OWN

    def destroy_window(self, window: int) -> None:
        del self.layouts[window]
        self.front = _FRONT

    def enum_windows(self, callback: Callable[[int, int], bool], _: int) -> None:
        for window in list(self.layouts):
            callback(window, 0)

    def peek_message_w(self, *_: object) -> int:
        return 0

    def send_input(self, count: int, *_: object) -> int:
        return count

    def get_window_thread_process_id(self, window: int, _: object) -> int:
        return window if window in self.layouts else 0

    def get_keyboard_layout(self, thread: int) -> int:
        # Windows takes 0 for the thread that asks, which is the driver's.
        return self.layouts[thread] if thread else _US

    def get_keyboard_layout_list(self, _: int, handles: Any) -> int:
        handles[: len(self.session)] = self.session
        return len(self.session)

    def load_keyboard_layout_w(self, name: str, _: int) -> int:
        assert (name, self.front) == ("00000409", _OWN)
        if _US not in self.session:
            self.session.append(_US)
        self._take(_US, _OWN)
        return _US

    def unload_keyboard_layout(self, layout: int) -> bool:
        if not self.unloads:
            return False
        self.session.remove(layout)
        # A window whose layout goes takes another one that the session has, which need not be its earlier one.
        for window, current in self.layouts.items():
            if current == layout and window not in self.refuses | self.stuck:
                self.layouts[window] = self.session[0]
        return True

    def post_message_w(self, window: int, _: int, __: int, layout: int) -> None:
        if window in self.closes:
            del self.layouts[window]
        elif window not in self.refuses:
            self._take(layout, window)

    def system_parameters_info_w(self, _: int, __: int, value: Any, ___: int) -> bool:
        value._obj.value = self.each_its_own
        return True

    def sleep(self, seconds: float) -> None:
        self.now += seconds


@pytest.fixture
def desktop_on(monkeypatch: pytest.MonkeyPatch) -> Callable[[_Windows], Any]:
    """Return what gives the driver's desktop on a made-up Windows."""

    def load(windows: _Windows) -> Any:
        none = MagicMock()
        none.ImmGetDefaultIMEWnd.return_value = None
        assert input_desktop.__file__ is not None
        spec = importlib.util.spec_from_file_location("made_up_desktop", input_desktop.__file__)
        assert spec is not None
        assert spec.loader is not None
        module: Any = importlib.util.module_from_spec(spec)

        def windows_error(code: int) -> OSError:
            return OSError(code, "refused")

        def library(name: str, **_: bool) -> MagicMock:
            return windows.user32 if name == "user32" else none

        monkeypatch.setattr(ctypes, "WinDLL", library, raising=False)
        monkeypatch.setattr(ctypes, "WINFUNCTYPE", ctypes.CFUNCTYPE, raising=False)
        monkeypatch.setattr(ctypes, "get_last_error", lambda: 5, raising=False)
        monkeypatch.setattr(ctypes, "WinError", windows_error, raising=False)
        monkeypatch.setitem(sys.modules, "winreg", MagicMock())
        with monkeypatch.context() as patch:
            patch.setattr(sys, "platform", "win32")
            spec.loader.exec_module(module)
        module.time = SimpleNamespace(sleep=windows.sleep, perf_counter=lambda: windows.now)
        return module.WindowsDesktop()

    return load


@pytest.mark.parametrize("session", [(_GERMAN,), (_GERMAN, _US), (_US, _GERMAN), (0x040C040C, _GERMAN)])
def test_every_window_has_the_us_layout_while_it_is_loaded_and_the_earlier_one_after(
    desktop_on: Callable[[_Windows], Any], session: tuple[int, ...]
) -> None:
    windows = _Windows(*session)
    desktop = desktop_on(windows)

    desktop.load_us_layout()
    assert desktop.has_us_layout(_FRONT)
    assert desktop.use_us_layout(_FRONT)
    desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
    assert windows.session == list(session)
    assert not desktop.use_us_layout(_FRONT)


def test_a_desktop_that_had_the_us_layout_keeps_it(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_US, _GERMAN)
    windows.layouts = {_FRONT: _US, _TASKBAR: _US}
    desktop = desktop_on(windows)

    desktop.load_us_layout()
    desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _US, _TASKBAR: _US}
    assert windows.session == [_US, _GERMAN]


def test_a_window_that_loses_its_layout_on_a_desktop_that_had_the_us_one_is_an_error(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_US, _GERMAN)
    windows.layouts = {_FRONT: _US, _TASKBAR: _GERMAN}
    windows.refuses = {_TASKBAR}
    desktop = desktop_on(windows)
    desktop.load_us_layout()

    with pytest.raises(OSError, match=r"^1 of the desktop's windows did not take"):
        desktop.unload_us_layout()


def test_the_us_layout_goes_again_if_its_loading_is_interrupted(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_GERMAN)
    desktop = desktop_on(windows)
    desktop.typing_state = MagicMock(side_effect=["before", KeyboardInterrupt, "given back"])

    with pytest.raises(KeyboardInterrupt):
        desktop.load_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
    assert windows.session == [_GERMAN]


def test_nothing_is_given_back_if_nothing_was_loaded(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_GERMAN)
    windows.layouts[_FRONT] = _US
    desktop = desktop_on(windows)
    with pytest.raises(RuntimeError):
        desktop.load_us_layout()

    desktop.unload_us_layout()

    windows.user32.CreateWindowExW.assert_not_called()
    windows.user32.PostMessageW.assert_not_called()


def test_windows_with_a_layout_each_keep_theirs(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_GERMAN)
    windows.each_its_own = True
    desktop = desktop_on(windows)

    desktop.load_us_layout()
    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
    desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
    assert windows.session == [_GERMAN]


def test_nothing_is_loaded_without_the_focus(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_GERMAN)
    windows.focus = False

    with pytest.raises(RuntimeError, match="did not get the keyboard focus"):
        desktop_on(windows).load_us_layout()

    windows.user32.LoadKeyboardLayoutW.assert_not_called()
    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}


def test_nothing_is_loaded_if_no_window_says_which_layout_to_give_back(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_GERMAN)
    windows.front = None

    with pytest.raises(RuntimeError, match="which layout to give back"):
        desktop_on(windows).load_us_layout()

    windows.user32.LoadKeyboardLayoutW.assert_not_called()


def test_nothing_is_loaded_if_the_window_in_front_has_a_layout_that_the_session_does_not(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_GERMAN)
    windows.layouts[_FRONT] = _US

    with pytest.raises(RuntimeError, match="a layout that the session does not"):
        desktop_on(windows).load_us_layout()

    windows.user32.LoadKeyboardLayoutW.assert_not_called()


def test_a_window_that_takes_no_layout_when_asked_gets_its_earlier_one_with_the_others(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_GERMAN)
    windows.refuses = {_TASKBAR}
    desktop = desktop_on(windows)

    desktop.load_us_layout()
    desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}


def test_a_window_that_closes_meanwhile_has_no_layout_to_take(desktop_on: Callable[[_Windows], Any]) -> None:
    windows = _Windows(_GERMAN)
    windows.stuck = windows.closes = {_TASKBAR}
    desktop = desktop_on(windows)

    desktop.load_us_layout()
    desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN}


@pytest.mark.parametrize("window", [_FRONT, _TASKBAR])
def test_a_window_that_keeps_the_us_layout_is_an_error(desktop_on: Callable[[_Windows], Any], window: int) -> None:
    windows = _Windows(_GERMAN)
    windows.stuck = {window}
    desktop = desktop_on(windows)
    desktop.load_us_layout()

    with pytest.raises(OSError, match=r"^1 of the desktop's windows did not take"):
        desktop.unload_us_layout()

    assert windows.session == [_GERMAN]


def test_a_window_that_loses_its_earlier_layout_to_another_one_is_an_error(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_GERMAN, _FRENCH)
    windows.layouts[_TASKBAR] = _FRENCH
    desktop = desktop_on(windows)
    desktop.load_us_layout()

    with pytest.raises(OSError, match=r"^1 of the desktop's windows did not take"):
        desktop.unload_us_layout()


def test_the_windows_get_their_earlier_layout_also_if_the_us_one_stays_loaded(
    desktop_on: Callable[[_Windows], Any],
) -> None:
    windows = _Windows(_GERMAN)
    windows.unloads = False
    desktop = desktop_on(windows)
    desktop.load_us_layout()

    with pytest.raises(OSError, match="refused"):
        desktop.unload_us_layout()

    assert windows.layouts == {_FRONT: _GERMAN, _TASKBAR: _GERMAN}
