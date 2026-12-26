# Copyright 2019 The Chromium Authors
# Copyright 2016 The Chromium Authors
# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The properties: their IDs in Blink's order, and what native/css/css_property.h holds of each one."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_css_property_names.py
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/css_property_names.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/css_properties.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/css_properties.cc.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/parser/templates/at_rule_descriptors.cc.tmpl
# Upstream: third_party/blink/renderer/core/css/properties/longhands/variable.h

from typing import Any

from style_generator.cpp import Lines, feature, frame_header, frame_source, property_id, string_literal
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["OUTPUTS", "property_flags", "write"]

OUTPUTS: tuple[str, ...] = ("css_property_id.h", "css_property_table.cc")

# The flags of css_property.h that a property's parameter of the same meaning sets.
_FLAGS = {
    "interpolable": "kInterpolable",
    "is_descriptor": "kDescriptor",
    "compositable": "kCompositable",
    "is_property": "kProperty",
    "inherited": "kInherited",
    "independent": "kIndependent",
    "visited": "kVisited",
    "is_internal": "kInternal",
    "is_animation_property": "kAnimation",
    "effective_is_animation_affecting": "kAnimationAffecting",
    "affected_by_all": "kAffectedByAll",
    "supports_incremental_style": "kSupportsIncrementalStyle",
    "idempotent": "kIdempotent",
    "accepts_numeric_literal": "kAcceptsNumericLiteral",
    "legacy_overlapping": "kLegacyOverlapping",
    "valid_for_first_letter": "kValidForFirstLetter",
    "valid_for_first_line": "kValidForFirstLine",
    "valid_for_cue": "kValidForCue",
    "valid_for_marker": "kValidForMarker",
    "valid_for_keyframe": "kValidForKeyframe",
    "valid_for_position_try": "kValidForPositionTry",
    "valid_for_page_context": "kValidForPageContext",
    "valid_for_permission_element": "kValidForPermissionElement",
    "valid_for_permission_icon": "kValidForPermissionIcon",
    "valid_for_visited": "kValidForVisited",
    "font": "kAffectsFont",
    "is_background": "kBackground",
    "is_border": "kBorder",
    "is_border_radius": "kBorderRadius",
    "is_highlight_colors": "kHighlightColors",
    "is_visited_highlight_colors": "kVisitedHighlightColors",
    "valid_for_highlight": "kValidForHighlight",
    "layout_dependent": "kLayoutDependent",
    "includes_currentcolor": "kIncludesCurrentColor",
    "tracks_animated_source": "kTracksAnimatedSource",
}

# The separators of a property's list of values that Blink knows.
_SEPARATORS = frozenset({",", " "})


def property_flags(property_: Any) -> list[str]:
    """The flags of css_property.h that a property has, in the order of _FLAGS."""
    flags = [flag for attribute, flag in _FLAGS.items() if getattr(property_, attribute, False)]
    if property_.overlapping or property_.legacy_overlapping:
        flags.append("kOverlapping")
    flags.append("kShorthand" if property_.longhands else "kLonghand")
    if property_.surrogate_for or property_.is_logical:
        flags.append("kSurrogate")
    if property_.percentages_depend_on_used_value is True:
        flags.append("kPercentagesDependOnUsedValue")
    elif property_.percentages_depend_on_used_value is False:
        flags.append("kPercentagesDoNotDependOnUsedValue")
    return flags


def _other(property_: Any, attribute: str) -> str:
    """The ID of the property that another one's `attribute` links to, or kInvalid."""
    other = getattr(property_, attribute, None)
    return property_id(other) if other else "CssPropertyId::kInvalid"


def _entry(property_: Any) -> Lines:
    """A property's or alias's entry of the table."""
    exposed = property_.ultimate_property.name
    if property_.separator and property_.separator not in _SEPARATORS:
        raise UnhandledError(f"property {property_.name.original}: unknown separator {property_.separator!r}")
    fields = {
        "id": property_id(property_),
        "name": string_literal(exposed.original),
        "js_name": string_literal(exposed.to_lower_camel_case()),
        "flags": " | ".join(f"CssProperty::{flag}" for flag in property_flags(property_)),
    }
    if property_.separator:
        fields["separator"] = f"'{property_.separator}'"
    if property_.alias_for:
        fields["aliased"] = f"static_cast<CssPropertyId>({property_.aliased_enum_value})"
    if property_.runtime_flag:
        fields["feature"] = feature(property_.runtime_flag)
    for field, attribute in (
        ("alternative", "alternative"),
        ("visited", "visited_property"),
        ("unvisited", "unvisited_property"),
        ("surrogate_for", "surrogate_for"),
    ):
        if getattr(property_, attribute, None):
            fields[field] = _other(property_, attribute)
    if group := property_.logical_property_group:
        fields["logical_group"] = f"CssLogicalGroup::k{group['name'].to_upper_camel_case()}"
        fields["logical_resolver"] = f"CssLogicalResolver::k{group['resolver_name'].to_upper_camel_case()}"
    # Designated initializers come in the order of css_property.h's members.
    order = (
        "id",
        "name",
        "js_name",
        "flags",
        "separator",
        "aliased",
        "alternative",
        "visited",
        "unvisited",
        "surrogate_for",
        "feature",
        "logical_group",
        "logical_resolver",
    )
    return ["    {", *(f"        .{name} = {fields[name]}," for name in order if name in fields), "    },"]


def _enumeration(name: str, underlying: str, enumerators: list[str]) -> Lines:
    return [f"enum class {name} : {underlying} {{", *(f"  {item}," for item in enumerators), "};", ""]


def _header(model: StyleModel) -> str:
    properties = model.properties
    everything = sorted(properties.properties_including_aliases, key=lambda property_: property_.enum_value)
    groups: dict[str, None] = {}
    resolvers: dict[str, None] = {}
    for property_ in everything:
        if group := property_.logical_property_group:
            groups.setdefault(f"k{group['name'].to_upper_camel_case()}")
            resolvers.setdefault(f"k{group['resolver_name'].to_upper_camel_case()}")
    body: Lines = [
        "// A property, or an alias of one, with the value of Blink's CSSPropertyID.",
        *_enumeration(
            "CssPropertyId",
            "uint16_t",
            [
                "kInvalid = 0",
                "kVariable = 1",
                *(f"{property_.enum_key} = {property_.enum_value}" for property_ in everything),
            ],
        ),
        f"inline constexpr int kFirstCssPropertyId = {properties.first_property_id};",
        "// The last property that is not an alias.",
        f"inline constexpr int kLastCssPropertyId = {properties.last_property_id};",
        f"inline constexpr int kLastUnresolvedCssPropertyId = {properties.last_unresolved_property_id};",
        "inline constexpr CssPropertyId kLastHighPriorityCssProperty =",
        f"    CssPropertyId::{properties.last_high_priority_property_id};",
        "// The length of the longest name that CssPropertyNames() has.",
        "inline constexpr size_t kMaxCssPropertyNameLength =",
        f"    {max(len(item.name.original) for item in properties.gperf_properties)};",
        "",
        "// The groups of properties that a logical and a physical property share, such as",
        "// margin-inline-start and margin-left, and the side that each one sets.",
        *_enumeration("CssLogicalGroup", "uint8_t", ["kNone", *groups]),
        *_enumeration("CssLogicalResolver", "uint8_t", ["kNone", *resolvers]),
    ]
    return frame_header("MITTO_CSS_CSS_PROPERTY_ID_H_", ["<stddef.h>", "<stdint.h>"], body[:-1])


def _descriptors(model: StyleModel) -> Lines:
    """The entry of each descriptor of an at-rule, and of its other name, with the property of the same name."""
    properties = {property_.name.original: property_ for property_ in model.properties.properties_including_aliases}
    entries: dict[str, str] = {}
    for descriptor in model.at_rule_descriptors:
        if descriptor.name not in properties:
            raise UnhandledError(f"descriptor {descriptor.name}: css_properties.json5 has no property of the name")
        for name in filter(None, (descriptor.name, descriptor.alias)):
            entries[name] = property_id(properties[descriptor.name])
    return [f"    {{{string_literal(name)}, {entry}}}," for name, entry in sorted(entries.items())]


def _source(model: StyleModel) -> str:
    properties = model.properties
    everything = sorted(properties.properties_including_aliases, key=lambda property_: property_.enum_value)
    for index, property_ in enumerate(everything):
        if property_.enum_value != properties.first_property_id + index:
            raise UnhandledError(f"property {property_.name.original}: its ID {property_.enum_value} leaves a gap")
    body: Lines = [
        "namespace {",
        "",
        "using bindings::RuntimeFeature;",
        "",
        "constexpr CssProperty kProperties[] = {",
        '    {.id = CssPropertyId::kInvalid, .name = "", .js_name = ""},',
        "    {",
        "        .id = CssPropertyId::kVariable,",
        '        .name = "variable",',
        '        .js_name = "variable",',
        "        .flags = CssProperty::kProperty | CssProperty::kLonghand | CssProperty::kInterpolable |",
        "                 CssProperty::kValidForFirstLetter | CssProperty::kValidForFirstLine |",
        "                 CssProperty::kValidForMarker | CssProperty::kValidForHighlight,",
        "    },",
    ]
    for property_ in everything:
        body += _entry(property_)
    body += [
        "};",
        "static_assert(std::size(kProperties) == kLastUnresolvedCssPropertyId + 1);",
        "",
        "// By name, without those that stand in for another one.",
        "constexpr CssPropertyNameEntry kNames[] = {",
    ]
    named = sorted(properties.gperf_properties, key=lambda property_: property_.name.original)
    body += [f"    {{{string_literal(item.name.original)}, {property_id(item)}}}," for item in named]
    body += ["};", "", "constexpr CssPropertyNameEntry kDescriptorNames[] = {", *_descriptors(model)]
    body += ["};", "", "constexpr CssPropertyId kComputable[] = {"]
    body += [f"    {property_id(property_)}," for property_ in properties.computable]
    body += [
        "};",
        "",
        "}  // namespace",
        "",
        "base::span<const CssProperty> CssPropertyTable() {",
        "  return kProperties;",
        "}",
        "",
        "base::span<const CssPropertyNameEntry> CssPropertyNames() {",
        "  return kNames;",
        "}",
        "",
        "base::span<const CssPropertyNameEntry> CssDescriptorNames() {",
        "  return kDescriptorNames;",
        "}",
        "",
        "base::span<const CssPropertyId> ComputableCssProperties() {",
        "  return kComputable;",
        "}",
    ]
    return frame_source("mitto/css/css_property.h", ["<iterator>"], body)


def write(model: StyleModel) -> dict[str, str]:
    """The header of the IDs and the table of the properties, by file name."""
    return {OUTPUTS[0]: _header(model), OUTPUTS[1]: _source(model)}
