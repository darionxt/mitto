# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""How each property's value parses: the functions that parse one property, and the switches that call them."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/css_properties.cc.tmpl

from collections.abc import Iterable
from typing import Any

from style_generator.cpp import Lines, frame_header, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel
from style_generator.shared_parsers import SHARED_LONGHAND_PARSERS, SHARED_SHORTHAND_PARSERS, has_own_parser

__all__ = ["OUTPUTS", "known_gaps", "write"]

OUTPUTS: tuple[str, ...] = ("css_property_parsers.h", "css_property_parsing_table.cc")

_SINGLE_VALUE = (
    "scoped_refptr<const CssValue> {name}(\n"
    "    CssTokenStream& stream,\n"
    "    const CssParserContext& context,\n"
    "    CssParserLocalContext& local_context)"
)
_SHORTHAND = (
    "bool {name}(bool important,\n"
    "    CssTokenStream& stream,\n"
    "    const CssParserContext& context,\n"
    "    CssParserLocalContext& local_context,\n"
    "    std::vector<CssPropertyValue>& properties)"
)
_INCLUDES = (
    "<vector>",
    "",
    '"base/memory/scoped_refptr.h"',
    '"mitto/css/css_parser_context.h"',
    '"mitto/css/css_parser_local_context.h"',
    '"mitto/css/css_property_value.h"',
    '"mitto/css/css_token_stream.h"',
    '"mitto/css/css_value.h"',
)


def known_gaps(properties: Iterable[Any], unparsed: Iterable[str]) -> set[str]:
    """The names in `unparsed`, checked against the properties that have code to port.

    Raises:
        UnhandledError: if a name is there twice, or names nothing that Blink has code for.
    """
    names = list(unparsed)
    gaps = set(names)
    if len(gaps) != len(names):
        twice = sorted({name for name in names if names.count(name) > 1})
        raise UnhandledError(f"properties.gni names {', '.join(twice)} twice")
    parsed = {property_.name.original for property_ in properties if has_own_parser(property_)}
    if unknown := sorted(gaps - parsed):
        raise UnhandledError(f"properties.gni names {', '.join(unknown)}, for which Blink has no parser of its own")
    return gaps


def _unparsed_lines(properties: Iterable[Any], gaps: set[str]) -> Lines:
    cases = [f"    case {property_id(item)}:" for item in properties if item.name.original in gaps]
    if not cases:
        return ["bool IsPropertyUnparsed(CssPropertyId) {", "  return false;", "}"]
    return [
        "bool IsPropertyUnparsed(CssPropertyId property_id) {",
        "  switch (property_id) {",
        *cases,
        "      return true;",
        "    default:",
        "      return false;",
        "  }",
        "}",
    ]


def write(model: StyleModel) -> dict[str, str]:
    """The declarations of the parsers, and the switches, by file name."""
    properties = [item for item in model.properties.properties_including_aliases if not item.alias_for]
    gaps = known_gaps(properties, model.unparsed_properties)
    declarations: Lines = []
    single_values: Lines = []
    shorthands: Lines = []
    for property_ in properties:
        if not has_own_parser(property_) or property_.name.original in gaps:
            continue
        case = f"    case {property_id(property_)}:"
        function = f"Parse{property_.enum_key[1:]}"
        name = property_.name.original
        if property_.longhands:
            if helper := SHARED_SHORTHAND_PARSERS.get(name):
                arguments = f"{property_id(property_)}, important, context, stream, properties"
                shorthands += [case, f"      return css_parsing_utils::{helper}({arguments});"]
                continue
            declarations.append(f"{_SHORTHAND.format(name=function)};")
            arguments = "important, stream, context, local_context, properties"
            shorthands += [case, f"      return css_property_parsers::{function}({arguments});"]
            continue
        if helper := property_.parse_helper or SHARED_LONGHAND_PARSERS.get(name):
            function = f"css_parsing_utils::{helper}"
        else:
            declarations.append(f"{_SINGLE_VALUE.format(name=function)};")
            function = f"css_property_parsers::{function}"
        single_values += [case, f"      return {function}(stream, context, local_context);"]
    header = frame_header(
        "MITTO_CSS_CSS_PROPERTY_PARSERS_H_",
        _INCLUDES,
        [
            "// The parser of each property that Blink has one for, in mitto's own code, but for",
            "// the Known Gaps that properties.gni names.",
            "namespace css_property_parsers {",
            "",
            *declarations,
            "",
            "}  // namespace css_property_parsers",
        ],
    )
    source = frame_source(
        "mitto/css/css_property_parsing.h",
        (
            '"mitto/css/css_background_parsing.h"',
            '"mitto/css/css_box_parsing.h"',
            '"mitto/css/css_color_parsing.h"',
            '"mitto/css/css_font_parsing.h"',
            '"mitto/css/css_grid_parsing.h"',
            '"mitto/css/css_image_parsing.h"',
            '"mitto/css/css_layout_parsing.h"',
            '"mitto/css/css_parsing_utils.h"',
            '"mitto/css/css_property_parsers.h"',
            '"mitto/css/css_shape_parsing.h"',
            '"mitto/css/css_shorthand_parsing.h"',
            '"mitto/css/css_text_parsing.h"',
            '"mitto/css/css_transform_parsing.h"',
        ),
        [
            f"{_SINGLE_VALUE.format(name='ParseSingleValue').replace('(', '(CssPropertyId property_id,', 1)} {{",
            "  switch (property_id) {",
            *single_values,
            "    default:",
            "      return nullptr;",
            "  }",
            "}",
            "",
            f"{_SHORTHAND.format(name='ParseShorthand').replace('(', '(CssPropertyId property_id, ', 1)} {{",
            "  switch (property_id) {",
            *shorthands,
            "    default:",
            "      return false;",
            "  }",
            "}",
            "",
            *_unparsed_lines(properties, gaps),
        ],
    )
    return {"css_property_parsers.h": header, "css_property_parsing_table.cc": source}
