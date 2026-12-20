# Copyright 2017 The Chromium Authors
# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""How each property sets its part of a style: the switches that give it its initial value, its parent's or that of a
declaration, and the declarations of the functions for what Blink writes by hand."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/css_properties.cc.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/style_builder_functions.tmpl

import dataclasses
from collections.abc import Mapping
from typing import Any

from style_generator.computed_style_writer import LEFT_OUT, WITHOUT_PORT
from style_generator.cpp import Lines, frame_header, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["FONT_MEMBERS", "NOT_APPLIED", "OUTPUTS", "PARTS", "counter_list", "is_applied", "write"]

OUTPUTS: tuple[str, ...] = ("style_builder_functions.h", "style_builder_table.cc")

# The properties that the Runtime parses and that change no style yet, for want of their converter. To apply one, write
# the converter, or the functions that style_builder_functions.h then declares, and remove it here. One whose value has
# no type in native/style at all is not here: computed_style_writer's WITHOUT_PORT says so.
NOT_APPLIED: frozenset[str] = frozenset(
    {
        # Their converters are not written yet.
        "-internal-align-content-block",
        "align-content",
        "align-items",
        "align-self",
        "column-gap",
        "column-rule-inset-cap-end",
        "column-rule-inset-cap-start",
        "column-rule-inset-junction-end",
        "column-rule-inset-junction-start",
        "container-name",
        "container-type",
        "grid-auto-flow",
        "justify-content",
        "justify-items",
        "justify-self",
        "page",
        "position-visibility",
        "row-gap",
        "row-rule-inset-cap-end",
        "row-rule-inset-cap-start",
        "row-rule-inset-junction-end",
        "row-rule-inset-junction-start",
        "scrollbar-gutter",
        # Blink applies it with functions that it writes by hand, which are not written yet.
        "size",
        # The keywords of their flags have no conversion yet: computed_style_keyword_writer does not list them.
        "contain",
        "touch-action",
    }
)

# Blink's templates for values that native/style has no type of.
_TEMPLATES_WITHOUT_PORT = frozenset({"animation", "transition"})

# The getter of what each template sets one part of, its class, the enum of its parts and the template's argument that
# names the part.
PARTS: Mapping[str, tuple[str, str, str, str]] = {
    "background_layer": ("BackgroundLayers", "FillLayers", "FillLayer::Property", "fill_type"),
    "border_image": ("BorderImage", "NinePieceImage", "NinePieceImage::Part", "modifier_type"),
    "mask_box": ("MaskBoxImage", "NinePieceImage", "NinePieceImage::Part", "modifier_type"),
    "mask_layer": ("MaskLayers", "FillLayers", "FillLayer::Property", "fill_type"),
}

# The member of StyleFontDescription that each property of the font sets, with the converter of its keywords where
# Blink has none but for the enum.
FONT_MEMBERS: Mapping[str, tuple[str, str]] = {
    "-webkit-font-smoothing": ("smoothing", "ConvertKeyword<StyleFontDescription::Smoothing>"),
    "-webkit-locale": ("locale", ""),
    "font-feature-settings": ("feature_settings", ""),
    "font-kerning": ("kerning", ""),
    "font-language-override": ("language_override", ""),
    "font-optical-sizing": ("optical_sizing", ""),
    "font-palette": ("palette", ""),
    "font-size-adjust": ("size_adjust", ""),
    "font-stretch": ("stretch", ""),
    "font-style": ("style", ""),
    "font-synthesis-small-caps": ("synthesis_small_caps", "ConvertFontSynthesis"),
    "font-synthesis-style": ("synthesis_style", "ConvertFontSynthesis"),
    "font-synthesis-weight": ("synthesis_weight", "ConvertFontSynthesis"),
    "font-variant-alternates": ("variant_alternates", ""),
    "font-variant-caps": ("variant_caps", ""),
    "font-variant-east-asian": ("variant_east_asian", ""),
    "font-variant-emoji": ("variant_emoji", ""),
    "font-variant-ligatures": ("variant_ligatures", ""),
    "font-variant-numeric": ("variant_numeric", ""),
    "font-variant-position": ("variant_position", ""),
    "font-variation-settings": ("variation_settings", ""),
    "font-weight": ("weight", ""),
    "text-rendering": ("text_rendering", "ConvertKeyword<StyleFontDescription::TextRendering>"),
    "text-spacing-trim": ("text_spacing_trim", "ConvertKeyword<StyleFontDescription::TextSpacingTrim>"),
}

# The properties that more than their own field depends on, which FontBuilder sets.
_BY_FONT_BUILDER = frozenset({"font-family", "font-size", "letter-spacing", "word-spacing"})

_KINDS = ("initial", "inherit", "value")

# What inheriting a property that the zoom affects starts with, as Blink's StandardizedBrowserZoom, which Chrome 157
# ships, has it: where the element's zoom is not its parent's, the parent's computed value applied again.
_ZOOM_CHECK: Lines = ["if (ApplyParentValueIfZoomChanged(property_id, state)) {", "  return;", "}"]

_PARAMETERS = "StyleResolverState& state"
_VALUE_PARAMETERS = f"{_PARAMETERS}, const CssValue& value"


@dataclasses.dataclass(frozen=True)
class _Application:
    """The statements that apply a property, by kind."""

    initial: Lines
    inherit: Lines
    value: Lines


def _converter(property_: Any) -> str:
    """The call that makes of a value what the property's setter takes."""
    converter = str(property_.converter)
    if converter == "CSSIdentifierValue":
        name = f"ConvertKeyword<{str(property_.type_name).replace('mojom::blink::', '')}>"
        return f"style_builder_converter::{name}(value)"
    if converter == "CSSPrimitiveValue":
        name = f"ConvertNumber<{_cpp_type(str(property_.type_name))}>"
    else:
        base, _, argument = converter.partition("<")
        argument = argument.removesuffix(">").replace("blink::", "").replace("CSSValueID::", "CssValueId::")
        name = f"{base}<{_cpp_type(argument)}>" if argument else base
    return f"style_builder_converter::{name}(state, value)"


def _cpp_type(name: str) -> str:
    return {"short": "int16_t"}.get(name, name)


def _font_application(name: str, property_: Any) -> _Application:
    if name not in FONT_MEMBERS:
        raise UnhandledError(
            f"{name} sets a font's property that the generator does not know; add it to FONT_MEMBERS in "
            "native/css/style_generator/style_builder_writer.py"
        )
    member, converter = FONT_MEMBERS[name]
    place = f"state.font_builder().Description().{member}"
    converted = f"style_builder_converter::{converter}(value)" if converter else _converter(property_)
    return _Application(
        initial=[f"{place} = StyleFontDescription().{member};"],
        inherit=[f"{place} = parent.GetFontDescription().{member};"],
        value=[f"{place} = {converted};"],
    )


def _part_application(property_: Any) -> _Application:
    getter, class_, enum, argument = PARTS[property_.style_builder_template]
    part = f"{enum}::k{property_.style_builder_template_args[argument]}"

    def change(call: str) -> Lines:
        return [
            "{",
            f"  {class_} whole = builder.{getter}();",
            f"  whole.{call};",
            f"  builder.Set{getter}(std::move(whole));",
            "}",
        ]

    return _Application(
        initial=change(f"SetInitial({part})"),
        inherit=change(f"Inherit({part}, parent.{getter}())"),
        value=change(f"SetValue({part}, state, value)"),
    )


def counter_list(property_: Any) -> str:
    """The style's field that a property of counters sets."""
    return f"Counter{property_.style_builder_template_args['action']}List"


def _application(name: str, property_: Any) -> _Application:
    if property_.style_builder_template in PARTS:
        return _part_application(property_)
    method = property_.name_for_methods
    setter = property_.setter
    inherited = f"builder.{setter}(parent.{property_.getter}());"
    if property_.style_builder_template == "auto":
        auto_setter = f"builder.SetHasAuto{method}();"
        return _Application(
            initial=[auto_setter],
            inherit=[f"if (parent.HasAuto{method}()) {{", f"  {auto_setter}", "} else {", f"  {inherited}", "}"],
            value=[
                "if (IsAuto(value)) {",
                f"  {auto_setter}",
                "} else {",
                f"  builder.{setter}({_converter(property_)});",
                "}",
            ],
        )
    if property_.style_builder_template == "counter":
        field = counter_list(property_)
        return _Application(
            initial=[f"builder.Reset{field}();"],
            inherit=[f"builder.Set{field}(parent.{field}());"],
            value=[f"builder.Set{field}(style_builder_converter::ConvertCounters(state, value));"],
        )
    if property_.style_builder_template not in {None, "color"}:
        raise UnhandledError(
            f"{name}: the generator does not know the style builder template {property_.style_builder_template}"
        )
    return _Application(
        initial=[f"builder.Reset{method}();"],
        inherit=[inherited],
        value=[f"builder.{setter}({_converter(property_)});"],
    )


def is_applied(property_: Any) -> bool:
    """Whether a longhand that the Runtime parses changes the style itself.

    A surrogate does so as the property it stands for, and no link ever counts as visited.
    """
    name = property_.name.original
    template = property_.style_builder_template
    if not property_.style_builder_declare or property_.surrogate_for or property_.visited_property_for:
        return False
    if template == "empty" or template in _TEMPLATES_WITHOUT_PORT or name in NOT_APPLIED:
        return False
    if name in LEFT_OUT and name not in _BY_FONT_BUILDER:
        return False
    wrapper = f"{property_.wrapper_pointer_name}<"
    type_name = str(property_.type_name)
    if type_name.startswith(wrapper):
        type_name = type_name.removeprefix(wrapper).removesuffix(">")
    return type_name not in WITHOUT_PORT


def _check_not_applied(properties: list[Any], unparsed: set[str]) -> None:
    known = {property_.name.original for property_ in properties if property_.style_builder_declare}
    if unknown := sorted(NOT_APPLIED - known):
        raise UnhandledError(f"NOT_APPLIED names {', '.join(unknown)}, which Blink has no style builder for")
    if needless := sorted(NOT_APPLIED & unparsed):
        raise UnhandledError(f"NOT_APPLIED names {', '.join(needless)}, whose values the Runtime does not parse")


def _switch(name: str, parameters: str, unused: str, cases: Lines) -> Lines:
    return [
        f"void {name}(CssPropertyId property_id, {parameters}) {{",
        *(f"  {line}" for line in unused.splitlines()),
        "  switch (property_id) {",
        *cases,
        "    default:",
        "      return;",
        "  }",
        "}",
    ]


def write(model: StyleModel) -> dict[str, str]:
    """The declarations of the functions written by hand, and the switches, by file name."""
    longhands: list[Any] = model.properties.longhands
    unparsed = set(model.unparsed_properties)
    _check_not_applied(longhands, unparsed)
    declarations: Lines = []
    cases: dict[str, Lines] = {kind: [] for kind in _KINDS}
    for property_ in longhands:
        name = property_.name.original
        if name in unparsed or not is_applied(property_):
            continue
        if name in _BY_FONT_BUILDER:
            by_hand = set(_KINDS)
            application = _Application([], [], [])
        else:
            by_hand = set(property_.style_builder_custom_functions)
            application = _font_application(name, property_) if property_.font else _application(name, property_)
        for kind in _KINDS:
            statements: Lines = getattr(application, kind)
            if kind in by_hand:
                function = f"Apply{kind.capitalize()}{property_.enum_key[1:]}"
                declarations.append(f"void {function}({_VALUE_PARAMETERS if kind == 'value' else _PARAMETERS});")
                arguments = "state, value" if kind == "value" else "state"
                statements = [f"style_builder_functions::{function}({arguments});"]
            elif kind == "inherit" and property_.affected_by_zoom:
                statements = [*_ZOOM_CHECK, *statements]
            cases[kind] += [
                f"    case {property_id(property_)}:",
                *(f"      {line}" for line in statements),
                "      return;",
            ]
    header = frame_header(
        "MITTO_CSS_STYLE_BUILDER_FUNCTIONS_H_",
        [],
        [
            "class CssValue;",
            "class StyleResolverState;",
            "",
            "// What applies the properties whose values set more than a field, or none by the",
            "// same rule as others.",
            "namespace style_builder_functions {",
            "",
            *declarations,
            "",
            "}  // namespace style_builder_functions",
        ],
    )
    builder = "ComputedStyleBuilder& builder = state.builder();"
    parent = "const ComputedStyle& parent = state.parent_style();"
    source = frame_source(
        "mitto/style/style_builder_table.h",
        (
            '"mitto/css/css_identifier_value.h"',
            '"mitto/css/style_builder_functions.h"',
            '"mitto/style/computed_style.h"',
            '"mitto/style/fill_layers.h"',
            '"mitto/style/nine_piece_image.h"',
            '"mitto/style/style_builder.h"',
            '"mitto/style/style_builder_converter.h"',
            '"mitto/style/style_builder_paint_converter.h"',
            '"mitto/style/style_font.h"',
            '"mitto/style/style_resolver_state.h"',
        ),
        [
            "namespace {",
            "",
            "bool IsAuto(const CssValue& value) {",
            "  const auto* keyword = DynamicTo<CssIdentifierValue>(&value);",
            "  return keyword && keyword->value_id() == CssValueId::kAuto;",
            "}",
            "",
            "}  // namespace",
            "",
            *_switch("ApplyInitial", _PARAMETERS, builder, cases["initial"]),
            "",
            *_switch("ApplyInherit", _PARAMETERS, f"{builder}\n{parent}", cases["inherit"]),
            "",
            *_switch("ApplyValue", _VALUE_PARAMETERS, builder, cases["value"]),
        ],
    )
    return dict(zip(OUTPUTS, (header, source), strict=True))
