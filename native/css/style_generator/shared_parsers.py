# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The properties whose own parser in Blink does no more than call a helper, which the generated switches call instead.

Blink has a function for each of them. Those that need more than the call are in mitto's C++, as css_property_parsers.h
declares them, and those whose helper css_properties.json5 names need no entry here.
"""

# Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
# Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

from collections.abc import Iterable, Mapping
from typing import Any

from style_generator.errors import UnhandledError

__all__ = ["SHARED_LONGHAND_PARSERS", "SHARED_SHORTHAND_PARSERS", "check_shared_parsers", "has_own_parser"]

# A longhand that Blink has a parser for which it never calls, as its keyword fast path comes first.
_FAST_PATH_ONLY = frozenset({"appearance"})

# The helpers of css_parsing_utils that take a longhand's value, with the longhands of each.
_LONGHANDS: Mapping[str, tuple[str, ...]] = {
    "ConsumeAutoOrColor": ("-internal-visited-caret-color", "accent-color", "caret-color"),
    "ConsumeLineWidth": (
        "-webkit-text-stroke-width",
        "border-block-end-width",
        "border-block-start-width",
        "border-inline-end-width",
        "border-inline-start-width",
        "outline-width",
    ),
    "ConsumeLogicalMargin": ("margin-block-end", "margin-block-start", "margin-inline-end", "margin-inline-start"),
    "ConsumeLogicalOffset": ("inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start"),
    "ConsumeLogicalPadding": ("padding-block-end", "padding-block-start", "padding-inline-end", "padding-inline-start"),
    "ConsumeMargin": ("margin-bottom", "margin-left", "margin-right", "margin-top"),
    "ConsumeMaxWidthOrHeightMaybeQuirky": ("max-height", "max-width"),
    "ConsumeNonNegativeLength": ("-webkit-border-horizontal-spacing", "-webkit-border-vertical-spacing"),
    "ConsumeOffset": ("bottom", "left", "right", "top"),
    "ConsumePadding": ("padding-bottom", "padding-left", "padding-right", "padding-top"),
    "ConsumeSignedLength": (
        "outline-offset",
        "scroll-margin-block-end",
        "scroll-margin-block-start",
        "scroll-margin-bottom",
        "scroll-margin-inline-end",
        "scroll-margin-inline-start",
        "scroll-margin-left",
        "scroll-margin-right",
        "scroll-margin-top",
    ),
    "ConsumeTextDecorationLine": ("-webkit-text-decorations-in-effect", "text-decoration-line"),
    "ConsumeWidthOrHeight": ("min-block-size", "min-inline-size"),
    "ConsumeWidthOrHeightMaybeQuirky": ("height", "min-height", "min-width", "width"),
}

# The same of css_shorthand_parsing.h, which take a shorthand's value by those of its longhands.
_SHORTHANDS: Mapping[str, tuple[str, ...]] = {
    "ConsumeShorthandGreedilyViaLonghands": (
        "-webkit-text-stroke",
        "border-block-end",
        "border-block-start",
        "border-inline-end",
        "border-inline-start",
        "outline",
        "text-decoration",
        "text-emphasis",
        "text-wrap",
    ),
    "ConsumeShorthandGreedilyWithInitialValues": (
        "border-bottom",
        "border-left",
        "border-right",
        "border-top",
        "flex-flow",
    ),
    "ConsumeShorthandVia2Longhands": (
        "border-block-color",
        "border-block-style",
        "border-block-width",
        "border-inline-color",
        "border-inline-style",
        "border-inline-width",
        "contain-intrinsic-size",
        "corner-block-end-shape",
        "corner-block-start-shape",
        "corner-bottom-shape",
        "corner-inline-end-shape",
        "corner-inline-start-shape",
        "corner-left-shape",
        "corner-right-shape",
        "corner-top-shape",
        "inset-block",
        "inset-inline",
        "interest-delay",
        "margin-block",
        "margin-inline",
        "overflow",
        "overscroll-behavior",
        "padding-block",
        "padding-inline",
        "scroll-margin-block",
        "scroll-margin-inline",
        "scroll-padding-block",
        "scroll-padding-inline",
    ),
    "ConsumeShorthandVia4Longhands": (
        "border-color",
        "border-style",
        "border-width",
        "corner-shape",
        "inset",
        "margin",
        "padding",
        "scroll-margin",
        "scroll-padding",
    ),
}


def _by_property(helpers: Mapping[str, tuple[str, ...]]) -> dict[str, str]:
    return {name: helper for helper, names in helpers.items() for name in names}


SHARED_LONGHAND_PARSERS: Mapping[str, str] = _by_property(_LONGHANDS)
SHARED_SHORTHAND_PARSERS: Mapping[str, str] = _by_property(_SHORTHANDS)


def has_own_parser(property_: Any) -> bool:
    """Whether Blink has code for the property's values that it calls, rather than a keyword fast path alone."""
    if property_.name.original in _FAST_PATH_ONLY:
        return False
    return bool(property_.parse_helper) or bool(
        {"ParseSingleValue", "ParseShorthand"} & set(property_.property_methods)
    )


def check_shared_parsers(properties: Iterable[Any]) -> None:
    """Checks that each property above still has a parser of its own in Blink, which a call to its helper stands for.

    Raises:
        UnhandledError: if Blink has no parser for one any more, or names its helper itself, or has made a longhand of
            a shorthand or the other way around.
    """
    own = [item for item in properties if has_own_parser(item) and not item.parse_helper]
    longhands = {item.name.original for item in own if not item.longhands}
    shorthands = {item.name.original for item in own if item.longhands}
    if unknown := sorted((set(SHARED_LONGHAND_PARSERS) - longhands) | (set(SHARED_SHORTHAND_PARSERS) - shorthands)):
        raise UnhandledError(f"shared_parsers.py names {', '.join(unknown)}, for which Blink has no such parser")
