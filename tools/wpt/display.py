"""What the pages of a recording of Chrome's results saw of the display, which the Machine of a run in Pages claims too,
so that a test that reads the viewport, the pixel ratio or the colour scheme reads the same on both sides."""

import json
from dataclasses import asdict, dataclass
from typing import Any, cast

__all__ = ["Display", "DisplayError", "dumps_display", "loads_display"]


class DisplayError(Exception):
    """A display file cannot be read."""


@dataclass(frozen=True, slots=True)
class Display:
    """The display of the windows that Chrome's results were recorded in, as their pages saw it, in CSS pixels.

    Attributes:
        viewport: The size of a test's viewport, as `innerWidth` and `innerHeight` give it.
        device_pixel_ratio: `devicePixelRatio`.
        color_scheme: "dark" or "light", as `prefers-color-scheme` matches.
        screen: `screen.width` and `screen.height`.
        work_area: `screen.availLeft`, `availTop`, `availWidth` and `availHeight`.
        windows: The version of Windows that Chrome ran on, as Python's `platform.version()` gives it, such as
            "10.0.26300".
    """

    viewport: tuple[int, int]
    device_pixel_ratio: float
    color_scheme: str
    screen: tuple[int, int]
    work_area: tuple[int, int, int, int]
    windows: str


def dumps_display(display: Display) -> str:
    """Write a display as the repository keeps it."""
    return json.dumps(asdict(display), indent=2) + "\n"


def loads_display(text: str) -> Display:
    """Read a display that dumps_display() wrote.

    Raises:
        DisplayError: The text is not such a display.
    """
    try:
        value = cast(dict[str, Any], json.loads(text))
        display = Display(
            viewport=cast(tuple[int, int], _integers(value["viewport"], 2)),
            device_pixel_ratio=float(_number(value["device_pixel_ratio"])),
            color_scheme=_string(value["color_scheme"]),
            screen=cast(tuple[int, int], _integers(value["screen"], 2)),
            work_area=cast(tuple[int, int, int, int], _integers(value["work_area"], 4)),
            windows=_string(value["windows"]),
        )
    except (ValueError, TypeError, KeyError) as error:
        raise DisplayError(f"not a display: {error}") from error
    if display.color_scheme not in ("dark", "light"):
        raise DisplayError(f"not a colour scheme: {display.color_scheme!r}")
    return display


def _integers(value: object, count: int) -> tuple[int, ...]:
    items = cast(list[object], value) if isinstance(value, list) else []
    if len(items) != count or not all(isinstance(item, int) and not isinstance(item, bool) for item in items):
        raise ValueError(f"expected {count} integers, got {value!r}")
    return tuple(cast(list[int], items))


def _number(value: object) -> float:
    if isinstance(value, bool) or not isinstance(value, int | float):
        raise TypeError(f"expected a number, got {value!r}")
    return value


def _string(value: object) -> str:
    if not isinstance(value, str):
        raise TypeError(f"expected a string, got {value!r}")
    return value
