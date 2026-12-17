# Copyright 2017 The Chromium Authors
# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The computed value of each longhand as CSSOM shows it: the switch that makes a CSS value of a property's part of a
style, and the declarations of the functions for what no single part gives."""

# Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

from collections.abc import Mapping
from typing import Any

from style_generator.cpp import Lines, frame_header, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel
from style_generator.style_builder_writer import (
    ANIMATION_DATA,
    FONT_MEMBERS,
    PARTS,
    animation_part,
    counter_list,
    is_applied,
)

__all__ = ["BY_HAND", "CONVERSIONS", "OUTPUTS", "WITHOUT_VALUE", "write"]

OUTPUTS: tuple[str, ...] = ("computed_value_functions.h", "computed_value_table.cc")

# The function of native/style/computed_value_conversion.h that makes a value of what a property's getter gives, for the
# properties where the type of that does not say it. Any other property takes the ValueOf() of its type.
CONVERSIONS: Mapping[str, str] = {
    "-webkit-border-horizontal-spacing": "PixelValue",
    "-webkit-border-vertical-spacing": "PixelValue",
    "-webkit-text-stroke-width": "PixelValue",
    "column-height": "PixelValue",
    "column-width": "PixelValue",
    "contain": "ContainmentValue",
    "container-name": "SpaceSeparatedNames",
    "container-type": "ContainerTypeValue",
    "font-optical-sizing": "AutoOrNone",
    "font-stretch": "PercentageValue",
    "font-synthesis-small-caps": "AutoOrNone",
    "font-synthesis-style": "AutoOrNone",
    "font-synthesis-weight": "AutoOrNone",
    "interest-delay-end": "TimeOrNormal",
    "interest-delay-start": "TimeOrNormal",
    "outline-offset": "PixelValue",
    "outline-width": "PixelValue",
    "page": "NameOrAuto",
    "scroll-margin-bottom": "PixelValue",
    "scroll-margin-left": "PixelValue",
    "scroll-margin-right": "PixelValue",
    "scroll-margin-top": "PixelValue",
    "scrollbar-gutter": "ScrollbarGutterValue",
    "view-transition-class": "SpaceSeparatedNames",
}

# The properties whose value is made of more than one part of the style, or of one by a rule of its own.
BY_HAND: frozenset[str] = frozenset(
    {
        "-webkit-line-clamp",
        "-webkit-ruby-position",
        "-webkit-text-combine",
        "-webkit-text-decorations-in-effect",
        "-webkit-text-orientation",
        "animation-duration",
        "app-region",
        "baseline-shift",
        "border-bottom-width",
        "border-left-width",
        "border-right-width",
        "border-top-width",
        "box-shadow",
        "color",
        "color-scheme",
        "cursor",
        "display",
        "float",
        "font-family",
        "font-language-override",
        "font-size",
        "font-style",
        "letter-spacing",
        "line-height",
        "margin-trim",
        "min-height",
        "min-width",
        "outline-style",
        "overlay",
        "perspective",
        "position",
        "stroke-width",
        "text-emphasis-style",
        "text-indent",
        "text-shadow",
        "transform",
        "vertical-align",
        "window-drag",
        "word-spacing",
        "z-index",
    }
)

# The properties that Blink has no computed value for.
WITHOUT_VALUE: frozenset[str] = frozenset(
    {
        "-internal-align-content-block",
        "-internal-empty-line-height",
        "-webkit-perspective-origin-x",
        "-webkit-perspective-origin-y",
        "-webkit-transform-origin-x",
        "-webkit-transform-origin-y",
        "-webkit-transform-origin-z",
        "page-margin-safety",
        "page-orientation",
        "size",
    }
)

_PARAMETERS = "const ComputedStyle& style, CssValuePhase phase"


def _part_expression(property_: Any) -> str:
    """The call for one part of a style's layers or border image."""
    getter, class_, enum, argument = PARTS[property_.style_builder_template]
    part = f"{enum}::k{property_.style_builder_template_args[argument]}"
    if class_ == "NinePieceImage":
        return f"style.{getter}().PartValue({part}, style)"
    return f"computed_value_conversion::LayersValue(style.{getter}(), {part}, style)"


def _expression(name: str, property_: Any) -> str:
    if property_.style_builder_template in PARTS:
        return _part_expression(property_)
    if property_.style_builder_template in ANIMATION_DATA:
        getter = ANIMATION_DATA[property_.style_builder_template]
        return f"computed_value_conversion::AnimationPartValue(style.{getter}(), {animation_part(property_)})"
    if property_.font:
        if name not in FONT_MEMBERS:
            raise UnhandledError(
                f"{name} shows a font's property that the generator does not know; add it to FONT_MEMBERS in "
                "native/css/style_generator/style_builder_writer.py, or to BY_HAND in computed_value_writer.py"
            )
        place = f"style.GetFontDescription().{FONT_MEMBERS[name][0]}"
    elif property_.style_builder_template == "counter":
        place = f"style.{counter_list(property_)}()"
    else:
        place = f"style.{property_.getter}()"
    return f"computed_value_conversion::{CONVERSIONS.get(name, 'ValueOf')}({place}, style)"


def _statements(name: str, property_: Any) -> Lines:
    if name in BY_HAND:
        return [f"return computed_value_functions::ValueOf{property_.enum_key[1:]}(style, phase);"]
    statement = f"return {_expression(name, property_)};"
    if property_.style_builder_template == "auto":
        return [
            f"if (style.HasAuto{property_.name_for_methods}()) {{",
            "  return computed_value_conversion::AutoValue();",
            "}",
            statement,
        ]
    return [statement]


def _has_value(property_: Any) -> bool:
    """Whether the switch has a case for a longhand that is parsed.

    A side of the flow's directions has none, as it has the value of another property on each element.
    """
    if property_.name.original in WITHOUT_VALUE:
        return False
    if property_.name.original in BY_HAND:
        return True
    if surrogate_for := property_.surrogate_for:
        return not property_.logical_property_group and is_applied(surrogate_for)
    return is_applied(property_)


def write(model: StyleModel) -> dict[str, str]:
    """The declarations of the functions written by hand, and the switch, by file name."""
    unparsed = set(model.unparsed_properties)
    declarations: Lines = []
    cases: Lines = []
    for property_ in model.properties.longhands:
        name = property_.name.original
        if name in unparsed or not _has_value(property_):
            continue
        source = property_
        if property_.surrogate_for and name not in BY_HAND:
            source = property_.surrogate_for
        if name in BY_HAND:
            function = f"ValueOf{property_.enum_key[1:]}"
            declarations.append(f"scoped_refptr<const CssValue> {function}({_PARAMETERS});")
        cases += [
            f"    case {property_id(property_)}:",
            *(f"      {line}" for line in _statements(source.name.original, source)),
        ]
    _check_names(model)
    header = frame_header(
        "MITTO_CSS_COMPUTED_VALUE_FUNCTIONS_H_",
        ('"base/memory/scoped_refptr.h"', '"mitto/css/css_value.h"', '"mitto/style/computed_value.h"'),
        [
            "class ComputedStyle;",
            "",
            "// The values that native/css/style_generator/computed_value_writer.py says are",
            "// written by hand.",
            "namespace computed_value_functions {",
            "",
            *declarations,
            "",
            "}  // namespace computed_value_functions",
        ],
    )
    source_file = frame_source(
        "mitto/style/computed_value_table.h",
        (
            '"mitto/css/computed_value_functions.h"',
            '"mitto/style/computed_style.h"',
            '"mitto/style/computed_value_conversion.h"',
            '"mitto/style/computed_value_layout.h"',
            '"mitto/style/computed_value_paint.h"',
            '"mitto/style/nine_piece_image.h"',
            '"mitto/style/style_font.h"',
        ),
        [
            f"scoped_refptr<const CssValue> LonghandValue(CssPropertyId property_id, {_PARAMETERS}) {{",
            "  switch (property_id) {",
            *cases,
            "    default:",
            "      return nullptr;",
            "  }",
            "}",
        ],
    )
    return dict(zip(OUTPUTS, (header, source_file), strict=True))


def _check_names(model: StyleModel) -> None:
    """Refuses a name of this file that Blink has no longhand for."""
    known = {property_.name.original for property_ in model.properties.longhands}
    for listed, names in (("CONVERSIONS", CONVERSIONS), ("BY_HAND", BY_HAND), ("WITHOUT_VALUE", WITHOUT_VALUE)):
        if unknown := sorted(set(names) - known):
            raise UnhandledError(
                f"{listed} of computed_value_writer.py names {', '.join(unknown)}, no longhand of Blink"
            )
