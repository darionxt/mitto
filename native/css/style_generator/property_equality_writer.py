# Copyright 2014 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Whether two styles have the same value for a longhand: the switch that a transition goes by to tell what changed."""

# Upstream: third_party/blink/renderer/core/css/css_property_equality.cc

from collections.abc import Mapping
from typing import Any

from style_generator.cpp import Lines, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel
from style_generator.style_builder_writer import (
    ANIMATION_DATA,
    FONT_MEMBERS,
    PARTS,
    counter_list,
    is_applied,
)

__all__ = ["ALWAYS_EQUAL", "BY_COMPUTED_VALUE", "GETTERS", "OUTPUTS", "write"]

OUTPUTS: tuple[str, ...] = ("css_property_equality_table.cc",)

# What to compare of the two styles for the properties that have more than one part of them, or one that is not theirs
# alone.
GETTERS: Mapping[str, tuple[str, ...]] = {
    "-webkit-perspective-origin-x": ("PerspectiveOrigin().X()",),
    "-webkit-perspective-origin-y": ("PerspectiveOrigin().Y()",),
    "-webkit-text-orientation": ("GetTextOrientation()",),
    "-webkit-transform-origin-x": ("GetTransformOrigin().x",),
    "-webkit-transform-origin-y": ("GetTransformOrigin().y",),
    "-webkit-transform-origin-z": ("GetTransformOrigin().z",),
    "app-region": ("DraggableRegionMode()",),
    "border-bottom-width": ("SpecifiedBorderBottomWidth()",),
    "border-left-width": ("SpecifiedBorderLeftWidth()",),
    "border-right-width": ("SpecifiedBorderRightWidth()",),
    "border-top-width": ("SpecifiedBorderTopWidth()",),
    "content": ("Content()",),
    "float": ("Floating()",),
    "font-family": ("GetFontDescription().families", "GetFontDescription().generic_family"),
    "font-size": ("GetFontDescription().specified_size",),
    "letter-spacing": ("GetFontDescription().letter_spacing",),
    "position": ("GetPosition()",),
    "size": ("GetPageSizeType()", "PageSize()"),
    "text-emphasis-style": ("GetTextEmphasisFill()", "GetTextEmphasisMark()", "TextEmphasisCustomMark()"),
    "text-indent": ("TextIndent()", "GetTextIndentFlags()"),
    "vertical-align": ("VerticalAlign()", "GetVerticalAlignLength()"),
    "window-drag": ("DraggableRegionMode()",),
    "word-spacing": ("GetFontDescription().word_spacing",),
    "z-index": ("HasAutoZIndex()", "ZIndex()"),
}

# The properties that count as another value once CSSOM shows another.
BY_COMPUTED_VALUE: frozenset[str] = frozenset({"font-style"})

# The properties that Blink never sees a change of.
ALWAYS_EQUAL: frozenset[str] = frozenset(
    {
        "-webkit-border-image",
        "-webkit-box-align",
        "-webkit-box-decoration-break",
        "-webkit-box-direction",
        "-webkit-box-flex",
        "-webkit-box-ordinal-group",
        "-webkit-box-orient",
        "-webkit-box-pack",
        "-webkit-box-reflect",
        "-webkit-line-break",
        "-webkit-mask-box-image-repeat",
        "-webkit-rtl-ordering",
        "-webkit-ruby-position",
        "-webkit-tap-highlight-color",
        "-webkit-text-combine",
        "-webkit-text-decorations-in-effect",
        "-webkit-text-security",
        "-webkit-user-drag",
        "-webkit-user-modify",
    }
)


def _condition(name: str, property_: Any) -> str:
    """What is true for two styles, a and b, with the same value of the property."""
    if name in BY_COMPUTED_VALUE:
        return f"HaveSameComputedValue({property_id(property_)}, a, b)"
    if getters := GETTERS.get(name):
        return " && ".join(f"IsSame(a.{getter}, b.{getter})" for getter in getters)
    if part := PARTS.get(property_.style_builder_template):
        getter, class_, enum, argument = part
        if class_ == "FillLayers":
            member = f"{enum}::k{property_.style_builder_template_args[argument]}"
            return f"HaveSameLayers(a.{getter}(), b.{getter}(), {member})"
        return f"IsSame(a.{getter}(), b.{getter}()) || HaveSameComputedValue({property_id(property_)}, a, b)"
    if property_.font:
        if name not in FONT_MEMBERS:
            raise UnhandledError(
                f"{name} is a font's property that the generator does not know; add it to FONT_MEMBERS in "
                "native/css/style_generator/style_builder_writer.py, or to GETTERS in property_equality_writer.py"
            )
        place = f"GetFontDescription().{FONT_MEMBERS[name][0]}"
    elif property_.style_builder_template == "counter":
        place = f"{counter_list(property_)}()"
    else:
        place = f"{property_.getter}()"
    return f"IsSame(a.{place}, b.{place})"


def _is_compared(property_: Any) -> bool:
    """Whether a longhand that is parsed can go over from one value to another by itself.

    No animation changes a property that says which animations there are.
    """
    name = property_.name.original
    if name in ALWAYS_EQUAL or property_.style_builder_template in ANIMATION_DATA:
        return False
    return name in GETTERS or is_applied(property_)


def write(model: StyleModel) -> dict[str, str]:
    """The switch, by file name."""
    unparsed = set(model.unparsed_properties)
    cases: Lines = []
    for property_ in model.properties.longhands:
        name = property_.name.original
        if name not in unparsed and _is_compared(property_):
            cases += [f"    case {property_id(property_)}:", f"      return {_condition(name, property_)};"]
    _check_names(model)
    source_file = frame_source(
        "mitto/style/css_property_equality.h",
        (
            '"mitto/style/computed_style.h"',
            '"mitto/style/fill_layers.h"',
            '"mitto/style/nine_piece_image.h"',
            '"mitto/style/style_font.h"',
        ),
        [
            "namespace css_property_equality {",
            "",
            "bool LonghandsEqual(CssPropertyId property_id,",
            "                    const ComputedStyle& a,",
            "                    const ComputedStyle& b) {",
            "  switch (property_id) {",
            *cases,
            "    default:",
            "      return true;",
            "  }",
            "}",
            "",
            "}  // namespace css_property_equality",
        ],
    )
    return dict(zip(OUTPUTS, (source_file,), strict=True))


def _check_names(model: StyleModel) -> None:
    """Refuses a name of this file that Blink has no longhand for."""
    known = {property_.name.original for property_ in model.properties.longhands}
    for listed, names in (
        ("GETTERS", GETTERS),
        ("BY_COMPUTED_VALUE", BY_COMPUTED_VALUE),
        ("ALWAYS_EQUAL", ALWAYS_EQUAL),
    ):
        if unknown := sorted(set(names) - known):
            raise UnhandledError(
                f"{listed} of property_equality_writer.py names {', '.join(unknown)}, no longhand of Blink"
            )
