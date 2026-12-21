"""How the writers write C++: the names of Blink's enumerators, and the frame of a file."""

from collections.abc import Iterable, Sequence
from typing import Any

__all__ = ["Lines", "feature", "frame_header", "frame_source", "property_id", "string_literal"]

Lines = list[str]

_NOTICE = "// Written by native/css/generate_style.py from Blink's CSS data. Do not edit.\n"


def property_id(property_: Any) -> str:
    """The CssPropertyId of a property or an alias of Blink's model."""
    return f"CssPropertyId::{property_.enum_key}"


def feature(flag: str | None) -> str:
    """The runtime-enabled feature that a property's `runtime_flag` names, as a std::optional's value."""
    return f"RuntimeFeature::k{flag}" if flag else "std::nullopt"


def string_literal(text: str) -> str:
    """A C++ literal of a name, which holds only the characters that CSS's names are made of."""
    if not text.isascii() or '"' in text or "\\" in text:
        raise ValueError(f"{text!r} is not a CSS name")
    return f'"{text}"'


def _includes(includes: Iterable[str]) -> str:
    """The includes, where an empty one is the blank line between two groups."""
    return "".join(f"#include {include}\n" if include else "\n" for include in includes)


def frame_header(guard: str, includes: Iterable[str], body: Sequence[str]) -> str:
    """A header: its notice, include guard, includes and `body` in mitto's namespace."""
    return (
        f"{_NOTICE}\n#ifndef {guard}\n#define {guard}\n\n"
        + _includes(includes)
        + "\nnamespace mitto {\n\n"
        + "\n".join(body)
        + f"\n\n}}  // namespace mitto\n\n#endif  // {guard}\n"
    )


def frame_source(header: str, includes: Iterable[str], body: Sequence[str]) -> str:
    """A source file that includes `header` first, with `body` in mitto's namespace."""
    others = f"{block}\n" if (block := _includes(includes)) else ""
    return (
        f'{_NOTICE}\n#include "{header}"\n\n{others}namespace mitto {{\n\n'
        + "\n".join(body)
        + "\n\n}  // namespace mitto\n"
    )
