# Copyright 2016 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Which values the Typed OM takes for each property: the types, the keywords and whether any identifier will do."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_cssom_types.py
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/cssom_types.cc.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/cssom_keywords.cc.tmpl

from collections.abc import Iterable, Mapping
from typing import Any

from style_generator.cpp import Lines, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["OUTPUTS", "write"]

OUTPUTS: tuple[str, ...] = ("css_typed_om_table.cc",)

# The types of css_properties.json5 that css_typed_om.h's CssTypedOmType has.
_TYPES = frozenset(
    {"Angle", "Flex", "Image", "Keyword", "Length", "Number", "Percentage", "Position", "Time", "Transform"}
)


def _types(property_: Any) -> tuple[str, ...]:
    """The types of a property, in the order of css_properties.json5."""
    types = tuple(property_.typedom_types)
    if unknown := sorted(set(types) - _TYPES):
        raise UnhandledError(f"property {property_.name.original}: unknown Typed OM type {', '.join(unknown)}")
    return types


def _keywords(property_: Any, enum_keys: Mapping[str, str]) -> tuple[str, ...]:
    """The enumerators of the keywords that a property takes, or () for one that takes none."""
    if "Keyword" not in property_.typedom_types:
        return ()
    names = property_.typedom_keywords or property_.keywords
    if unknown := [name for name in names if name not in enum_keys]:
        raise UnhandledError(f"property {property_.name.original}: unknown keyword {', '.join(unknown)}")
    return tuple(f"CssValueId::{enum_keys[name]}" for name in names)


def _switch(cases: Mapping[str, list[str]], default: str) -> Lines:
    """The body of a switch over the property: the properties of each statement, by the statement."""
    lines: Lines = ["  switch (property_id) {"]
    for statement, properties in cases.items():
        lines += [f"    case {property_}:" for property_ in properties]
        lines.append(f"      {statement}")
    return [*lines, "    default:", f"      {default}", "  }", "}"]


def _custom_idents(properties: Iterable[Any]) -> Lines:
    cases = [property_id(property_) for property_ in properties if property_.typedom_custom_ident]
    return [
        "bool TakesCustomIdentInTypedOm(CssPropertyId property_id) {",
        *_switch({"return true;": cases} if cases else {}, "return false;"),
    ]


def write(model: StyleModel) -> dict[str, str]:
    """The tables of what css_typed_om.h declares, by file name."""
    properties = list(model.properties.longhands)
    enum_keys = {keyword.name: keyword.enum_key for keyword in model.value_keywords}
    types: dict[str, list[str]] = {}
    lists: dict[tuple[str, ...], list[str]] = {}
    for property_ in properties:
        if names := _types(property_):
            members = ", ".join(f"CssTypedOmType::k{name}" for name in names)
            types.setdefault(f"return {{{members}}};", []).append(property_id(property_))
        if keywords := _keywords(property_, enum_keys):
            lists.setdefault(keywords, []).append(property_id(property_))
    tables: Lines = []
    spans: dict[str, list[str]] = {}
    for index, (keywords, users) in enumerate(lists.items()):
        tables += [f"constexpr CssValueId kKeywords{index}[] = {{", *(f"    {keyword}," for keyword in keywords), "};"]
        spans[f"return kKeywords{index};"] = users
    body = [
        "namespace {",
        "",
        "// The keywords of a property, or of several that take the same.",
        *tables,
        "",
        "}  // namespace",
        "",
        "CssTypedOmTypes TypedOmTypesOf(CssPropertyId property_id) {",
        *_switch(types, "return {};"),
        "",
        "base::span<const CssValueId> TypedOmKeywordsOf(CssPropertyId property_id) {",
        *_switch(spans, "return {};"),
        "",
        *_custom_idents(properties),
    ]
    return {OUTPUTS[0]: frame_source("mitto/css/css_typed_om.h", [], body)}
