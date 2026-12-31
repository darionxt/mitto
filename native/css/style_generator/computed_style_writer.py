# Copyright 2016 The Chromium Authors
# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.
#
# This file is part of the theme implementation for form controls in WebCore.
#
# Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
#
# This library is free software; you can redistribute it and/or
# modify it under the terms of the GNU Library General Public
# License as published by the Free Software Foundation; either
# version 2 of the License, or (at your option) any later version.
#
# This library is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# Library General Public License for more details.
#
# You should have received a copy of the GNU Library General Public License
# along with this library; see the file COPYING.LIB.  If not, write to
# the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
# Boston, MA 02110-1301, USA.

"""ComputedStyle's storage: the enums of its keywords, a class that holds every field and reads it, and one that also
sets them, as Blink lays the fields out in groups that styles share until one of them changes."""

# Upstream: third_party/blink/renderer/build/scripts/core/style/make_computed_style_base.py
# Upstream: third_party/blink/renderer/build/scripts/core/style/templates/computed_style_base_constants.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/style/templates/computed_style_base.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/style/templates/computed_style_base.cc.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/style/templates/computed_style_initial_values.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/templates/fields/field.tmpl
# Upstream: third_party/blink/renderer/build/scripts/templates/fields/group.tmpl
# Upstream: third_party/blink/renderer/core/layout/layout_theme.h

import dataclasses
from collections.abc import Callable, Collection, Iterator, Mapping
from typing import Any

from style_generator.cpp import Lines, frame_header, frame_source
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["LEFT_OUT", "OUTPUTS", "TYPES", "WITHOUT_PORT", "FieldType", "write"]

OUTPUTS: tuple[str, ...] = (
    "computed_style_base_constants.h",
    "computed_style_base.h",
    "computed_style_base.cc",
    "computed_style_builder_base.h",
)

_CONSTANTS = "mitto/style/computed_style_constants.h"


@dataclasses.dataclass(frozen=True)
class FieldType:
    """What a field of one of Blink's types has in mitto.

    Attributes:
        name: the C++ type.
        header: the header that has it, or None for one of C++'s own.
        is_scalar: whether a getter gives it by value.
    """

    name: str
    header: str | None = _CONSTANTS
    is_scalar: bool = False


def _of(header: str, *names: str) -> dict[str, FieldType]:
    return {name: FieldType(name, header) for name in names}


def _scalars(*names: str) -> dict[str, FieldType]:
    return {name: FieldType(name, is_scalar=True) for name in names}


# The types of Blink's fields that native/style has, by Blink's name, without the pointer that wraps some. Types that
# the generated enums declare are not here.
TYPES: Mapping[str, FieldType] = {
    "bool": FieldType("bool", None, is_scalar=True),
    "float": FieldType("float", None, is_scalar=True),
    "int": FieldType("int", None, is_scalar=True),
    "short": FieldType("int16_t", None, is_scalar=True),
    "uint16_t": FieldType("uint16_t", None, is_scalar=True),
    "unsigned": FieldType("unsigned", None, is_scalar=True),
    "unsigned short": FieldType("uint16_t", None, is_scalar=True),
    # What values show of the decorations that a box gets from those around it: their lines.
    "AppliedTextDecorationVector": FieldType("TextDecorationLine", is_scalar=True),
    # A name or a string that a style may lack.
    "AtomicString": FieldType("std::optional<std::u16string>", None),
    "Vector<AtomicString>": FieldType("std::vector<std::u16string>", None),
    "gfx::Size": FieldType("gfx::Size", "ui/gfx/geometry/size.h"),
    "gfx::SizeF": FieldType("gfx::SizeF", "ui/gfx/geometry/size_f.h"),
    "mojom::blink::ScrollBehavior": FieldType("ScrollBehavior", is_scalar=True),
    **_scalars(
        "AppearanceValue",
        "BlendMode",
        "EBaselineShiftType",
        "EPaintOrder",
        "GridAutoFlow",
        "HangingPunctuation",
        "ImageAnimationEnum",
        "LineCap",
        "LineJoin",
        "PageOrientation",
        "PageSizeType",
        "PositionVisibility",
        "PseudoId",
        "RespectImageOrientationEnum",
        "TextDecorationSkipSpaces",
        "TextDirection",
        "TextEmphasisPosition",
        "TextIndentFlags",
        "TextJustify",
        "TextUnderlinePosition",
        "TouchAction",
        "UnicodeBidi",
        "WhiteSpaceCollapse",
        "WindRule",
        "WritingMode",
    ),
    "CSSAnimationData": FieldType("StyleAnimationData", "mitto/style/style_animation_data.h"),
    "CSSTransitionData": FieldType("StyleAnimationData", "mitto/style/style_animation_data.h"),
    "Font": FieldType("StyleFont", "mitto/style/style_font.h"),
    # What only painting, scrolling or view transitions would take apart, which a style holds as its computed value.
    **dict.fromkeys(
        (
            "BasicShape",
            "ClipPathOperation",
            "CounterPropertyList",
            "OffsetPathOperation",
            "SVGDashArray",
            "ScrollMarkerGroup",
            "StyleBorderShape",
            "StylePath",
            "StyleSVGResource",
        ),
        FieldType("CssValue", "mitto/css/css_value.h"),
    ),
    "FillLayer": FieldType("FillLayers", "mitto/style/fill_layers.h"),
    "SVGPaint": FieldType("SvgPaint", "mitto/style/style_paint_types.h"),
    "ScopedCSSNameList": FieldType("StyleNameList", "mitto/style/style_anchor_types.h"),
    "StyleViewTransitionName": FieldType("StyleViewTransitionName", "mitto/style/style_anchor_types.h"),
    **dict.fromkeys(
        ("StyleAnchorScope", "StyleTimelineScope", "StyleTriggerScope"),
        FieldType("StyleNameScope", "mitto/style/style_anchor_types.h"),
    ),
    # In seconds, where there is one.
    "StyleInterestDelay": FieldType("std::optional<double>", None),
    **dict.fromkeys(
        ("StylePositionAnchor", "StyleViewTransitionGroup"),
        FieldType("StyleKeywordOrName", "mitto/style/style_anchor_types.h"),
    ),
    "UnzoomedLength": FieldType("Length", "mitto/style/length.h"),
    **dict.fromkeys(
        ("RotateTransformOperation", "ScaleTransformOperation", "TranslateTransformOperation"),
        FieldType("SharedTransformOperation", "mitto/style/transform_operations.h"),
    ),
    "Vector<TimelineAxis>": FieldType("std::vector<TimelineAxis>"),
    "Vector<TimelineInset>": FieldType("std::vector<TimelineInset>", "mitto/style/style_scroll_types.h"),
    "cc::ScrollSnapAlign": FieldType("ScrollSnapAlign", "mitto/style/style_scroll_types.h"),
    "cc::ScrollSnapType": FieldType("ScrollSnapType", "mitto/style/style_scroll_types.h"),
    "std::optional<Length>": FieldType("std::optional<Length>", "mitto/style/length.h"),
    "std::optional<PhysicalOffset>": FieldType("std::optional<PhysicalOffset>", "mitto/geometry/physical_offset.h"),
    "std::optional<blink::PositionAreaOffsets>": FieldType(
        "std::optional<mitto::PositionAreaOffsets>", "mitto/style/style_anchor_types.h"
    ),
    "std::optional<StyleOverflowClipMargin>": FieldType(
        "std::optional<StyleOverflowClipMargin>", "mitto/style/style_box_types.h"
    ),
    **_of("mitto/style/content_data.h", "ContentData"),
    **_of("mitto/style/gap_data_list.h", "GapDataList<EBorderStyle>", "GapDataList<StyleColor>", "GapDataList<int>"),
    **_of("mitto/style/length.h", "Length"),
    **_of("mitto/style/length_types.h", "LengthBox", "LengthPoint", "LengthSize"),
    **_of("mitto/style/list_style_type_data.h", "ListStyleTypeData"),
    **_of("mitto/style/nine_piece_image.h", "NinePieceImage"),
    **_of("mitto/style/quotes_data.h", "QuotesData"),
    **_of("mitto/style/shadow_list.h", "ShadowList"),
    **_of(
        "mitto/style/style_alignment_data.h",
        "StyleContentAlignmentData",
        "StyleFlexWrapData",
        "StyleSelfAlignmentData",
    ),
    **_of("mitto/style/style_anchor_types.h", "PositionArea", "PositionTryFallbacks"),
    **_of("mitto/style/style_box_types.h", "StyleAspectRatio", "StyleIntrinsicLength", "Superellipse"),
    **_of("mitto/style/style_color_types.h", "StyleAutoColor", "StyleCaretColor", "StyleScrollbarColor"),
    **_of("mitto/style/style_color.h", "StyleColor"),
    **_of(
        "mitto/style/style_grid_types.h",
        "ComputedGridTemplateAreas",
        "ComputedGridTrackList",
        "GridPosition",
        "GridTrackList",
    ),
    **_of("mitto/style/style_image.h", "StyleImage"),
    **_of("mitto/style/style_initial_data.h", "StyleInitialData"),
    **_of(
        "mitto/style/style_paint_types.h",
        "CursorList",
        "DynamicRangeLimit",
        "FilterOperations",
        "ShapeValue",
        "StyleOffsetRotation",
        "StyleReflection",
        "TransformOrigin",
    ),
    **_of(
        "mitto/style/style_text_types.h",
        "StyleHyphenateLimitChars",
        "StyleInitialLetter",
        "TabSize",
        "TextBoxEdge",
        "TextDecorationInset",
        "TextDecorationThickness",
        "TextFit",
        "TextOverflowData",
        "TextSizeAdjust",
    ),
    **_of("mitto/style/style_variables.h", "StyleInheritedVariables", "StyleNonInheritedVariables"),
    **_of("mitto/style/style_will_change_data.h", "StyleWillChangeData"),
    **_of("mitto/style/transform_operations.h", "TransformOperations"),
}

# Blink's types that native/style has no port of: a field of one is left out of ComputedStyle. To port one, write it,
# and move it to TYPES.
WITHOUT_PORT: frozenset[str] = frozenset(
    {
        # Parameters for SVG images, which are off, and what only painting needs.
        "LinkParameterList",
        "PaintImages",
        # What only properties take that are off.
        "FlowTolerance",
        "GridLanesDirection",
        "MaxLinesData",
        # Counters, highlights, and what Blink keeps in a style for its own bookkeeping.
        "CounterDirectiveMap",
        "GCedHeapHashSet<WeakMember<StyleRule>>",
        "HashSet<AtomicString>",
        "StyleAnimatedSources",
        "StyleBaseData",
        "StyleHighlightData",
        "StyleUAShadowHostData",
        "Vector<String>",
    }
)

# The properties whose fields mitto leaves out, whatever their types.
LEFT_OUT: frozenset[str] = frozenset(
    {
        # The font of a style holds their values, and nothing in Blink uses their fields either.
        "letter-spacing",
        "word-spacing",
        # A color of visited links, which a Page has none of.
        "-internal-forced-visited-color",
    }
)

# Initial values that Blink writes with what mitto has another name for. Every other one is the same in mitto, but for
# the names that _default() replaces.
_DEFAULTS: Mapping[str, str] = {
    "AtomicString()": "std::nullopt",
    "g_null_atom": "std::nullopt",
    "ComputedStyleInitialValues::InitialColumnRuleWidth()": "GapDataList<int>(3)",
    "ComputedStyleInitialValues::InitialRowRuleWidth()": "GapDataList<int>(3)",
    "ComputedStyleInitialValues::InitialTextEmphasisPosition()": "TextEmphasisPosition::kOverRight",
    "DynamicRangeLimit(cc::PaintFlags::DynamicRangeLimit::kHigh)": "DynamicRangeLimit()",
    "EmptyTransformOperations()": "TransformOperations()",
    "FillLayer(EFillLayerType::kBackground, true)": "FillLayers(FillLayers::Type::kBackground)",
    "FillLayer(EFillLayerType::kMask, true)": "FillLayers(FillLayers::Type::kMask)",
    "GapDataList<EBorderStyle>::DefaultGapStyleDataList()": "GapDataList<EBorderStyle>(EBorderStyle::kNone)",
    "GapDataList<StyleColor>::DefaultGapColorDataList()": "GapDataList<StyleColor>(StyleColor::CurrentColor())",
    "ListStyleTypeData::CreateCounterStyle(keywords::kDisc, nullptr)": (
        'ListStyleTypeData::CreateCounterStyle(u"disc", StyleTreeId())'
    ),
    "MakeGarbageCollected<Font>()": "StyleFont::Initial()",
    "NinePieceImage()": "NinePieceImage(NinePieceImage::Type::kBorder)",
    "NinePieceImage::MaskDefaults()": "NinePieceImage(NinePieceImage::Type::kMask)",
    "RULE_NONZERO": "WindRule::kNonZero",
    "SVGPaint()": "SvgPaint()",
    "SVGPaint(Color::kBlack)": "SvgPaint::Black()",
    "SVGPaint::CreateInitial()": "SvgPaint()",
    "SVGPaint::CreateInitialBlack()": "SvgPaint::Black()",
    "StyleColor(CSSValueID::kCanvas)": "StyleColor(Color::kWhite, CssValueId::kCanvas)",
    "StyleColor(CSSValueID::kCanvastext)": "StyleColor(Color::kBlack, CssValueId::kCanvastext)",
    "StyleColor(LayoutTheme::GetTheme().TapHighlightColor())": "StyleColor(Color::FromRGBA32(0x2e000000))",
    "StyleAnchorScope()": "StyleNameScope()",
    "StyleInterestDelay()": "std::nullopt",
    "StyleOffsetRotation(0, OffsetRotationType::kAuto)": "StyleOffsetRotation()",
    "StylePositionAnchor::Initial()": "StyleKeywordOrName(CssValueId::kNormal)",
    "StyleTimelineScope()": "StyleNameScope()",
    "StyleTriggerScope()": "StyleNameScope()",
    "StyleViewTransitionGroup::Normal()": "StyleKeywordOrName(CssValueId::kNormal)",
    "TransformOrigin(Length::Percent(50.0), Length::Percent(50.0), 0)": "TransformOrigin()",
    "UnzoomedLength(Length::Fixed(1))": "Length::Fixed(1)",
    "Vector<AtomicString, 0>()": "std::vector<std::u16string>()",
    "Vector<AtomicString>()": "std::vector<std::u16string>()",
    "Vector<TimelineAxis>()": "std::vector<TimelineAxis>()",
    "Vector<TimelineInset>()": "std::vector<TimelineInset>()",
    "cc::ScrollSnapAlign()": "ScrollSnapAlign()",
    "cc::ScrollSnapType()": "ScrollSnapType()",
}

_KEYWORD_TEMPLATES = frozenset({"keyword", "keyword_custom", "multi_keyword", "bitset_keyword"})
_VALUE_TEMPLATES = _KEYWORD_TEMPLATES | {"primitive", "external", "pointer"}


@dataclasses.dataclass(frozen=True)
class _Field:
    """A field of ComputedStyle, with what mitto's classes hold and say of it.

    Attributes:
        blink: Blink's Field, from core/style/computed_style_fields.py.
        type: its type in mitto.
        default: its initial value, as C++.
        path: where it is, from a style: its groups and its member.
        is_shared: whether the style holds it by a pointer that styles share.
    """

    blink: Any
    type: FieldType
    default: str
    path: str
    is_shared: bool

    @property
    def bits(self) -> int | None:
        return self.blink.size

    @property
    def is_flag(self) -> bool:
        """Whether a style only ever raises it."""
        return self.blink.field_template == "monotonic_flag"

    @property
    def storage(self) -> str:
        """The declaration of its member."""
        if self.bits:
            mutable = "mutable " if self.blink.mutable else ""
            return f"{mutable}unsigned {self.blink.name} : {self.bits};"
        return f"{self.held_type} {self.blink.name};"

    @property
    def held_type(self) -> str:
        return f"scoped_refptr<const {self.type.name}>" if self.is_shared else self.type.name

    @property
    def given_type(self) -> str:
        """The type that its getter gives."""
        if self.is_shared:
            return f"const {self.type.name}*"
        return self.type.name if self.bits or self.type.is_scalar else f"const {self.type.name}&"

    def stored(self, value: str) -> str:
        """A value as its member holds it."""
        return f"static_cast<unsigned>({value})" if self.bits else value

    def is_custom(self, function: str) -> bool:
        """Whether Blink writes the "getter" or the "setter" by hand, over one that the generator writes."""
        return function in self.blink.computed_style_custom_functions


@dataclasses.dataclass(frozen=True)
class _Group:
    """A group of fields that styles share, or the root, which has what each style holds itself.

    Attributes:
        type_name: its class, such as "StyleBoxData".
        member: the member of its parent that holds it, such as "box_data_".
        path: that member, from a style.
        is_root: whether it is the style.
    """

    type_name: str
    member: str
    path: str
    fields: tuple[_Field, ...]
    subgroups: tuple["_Group", ...]
    is_root: bool = False

    def all_fields(self) -> Iterator[_Field]:
        for subgroup in self.subgroups:
            yield from subgroup.all_fields()
        yield from self.fields

    def all_subgroups(self) -> Iterator["_Group"]:
        """Every group under it, each after its own."""
        for subgroup in self.subgroups:
            yield from subgroup.all_subgroups()
            yield subgroup


def _default(field: Any, type_: FieldType) -> str:
    """A field's initial value, which Blink's data writes as C++."""
    written = str(field.default_value)
    if written == "nullptr" and type_.is_scalar:
        return f"{type_.name}::kNone"
    if written in _DEFAULTS:
        return _DEFAULTS[written]
    return written.replace("CSSValueID::", "CssValueId::").replace("mojom::blink::", "")


def _type(field: Any, enums: Collection[str]) -> tuple[FieldType, bool] | None:
    """A field's type in mitto, and whether styles share its value; None for one that WITHOUT_PORT names.

    Raises:
        UnhandledError: if neither TYPES nor WITHOUT_PORT has the type.
    """
    name = str(field.type_name)
    wrapper = field.wrapper_pointer_name
    if wrapper:
        name = name.removeprefix(f"{wrapper}<").removesuffix(">") if name.startswith(f"{wrapper}<") else name
    if name in WITHOUT_PORT:
        return None
    if name in TYPES:
        return TYPES[name], bool(wrapper) and not TYPES[name].is_scalar
    if name in enums:
        return FieldType(name, "mitto/css/computed_style_base_constants.h", is_scalar=True), False
    raise UnhandledError(
        f"field {field.property_name}: native/style has no type {name}. Port it and add it to TYPES in "
        "native/css/style_generator/computed_style_writer.py, or to WITHOUT_PORT to leave its fields out"
    )


def _field(field: Any, path: str, enums: Collection[str]) -> _Field | None:
    """mitto's view of a field, or None for one that ComputedStyle leaves out: a field without a type in mitto, one of
    LEFT_OUT, the flags of Blink's fast path for a change that only inherited values have, and what Blink derives for
    its painting."""
    if field.is_inherited_flag or field.field_template == "derived_flag" or str(field.property_name) in LEFT_OUT:
        return None
    if field.field_template not in {*_VALUE_TEMPLATES, "monotonic_flag"}:
        raise UnhandledError(
            f"field {field.property_name}: the generator does not know the template {field.field_template}"
        )
    if field.field_template == "monotonic_flag":
        found: tuple[FieldType, bool] | None = TYPES["bool"], False
    else:
        found = _type(field, enums)
    if found is None:
        return None
    if field.mutable and path:
        raise UnhandledError(
            f"field {field.property_name}: the generator handles a mutable field only outside of a group"
        )
    if field.reset_on_new_style and field.is_inherited:
        raise UnhandledError(f"field {field.property_name}: a new style resets it and inherits it")
    type_, is_shared = found
    return _Field(field, type_, _default(field, type_), f"{path}{field.name}", is_shared)


def _group(group: Any, path: str, enums: Collection[str]) -> _Group | None:
    """mitto's view of a group, or None for one whose fields are all left out."""
    member = group.member_name if group.name else ""
    own_path = f"{path}{member}"
    inner = f"{own_path}->" if group.name else ""
    fields = tuple(field for item in group.fields if (field := _field(item, inner, enums)))
    subgroups = tuple(subgroup for item in group.subgroups if (subgroup := _group(item, inner, enums)))
    if not fields and not subgroups:
        return None
    result = _Group(group.type_name, member, own_path, fields, subgroups, is_root=not group.name)
    if group.name and len({bool(field.blink.is_inherited) for field in result.all_fields()}) > 1:
        raise UnhandledError(f"group {group.name} has inherited fields and others, which Blink's own generator refuses")
    return result


def _constants(enums: list[Any]) -> str:
    body: Lines = []
    for enum in enums:
        is_set = enum.set_type is not None
        if not is_set and len(enum.values) > 256:
            raise UnhandledError(f"enum {enum.type_name} has more values than a byte")
        body += [f"enum class {enum.type_name} : {'unsigned' if is_set else 'uint8_t'} {{"]
        for index, value in enumerate(enum.values):
            if enum.set_type == "multi":
                body.append(f"  {value} = {1 << (index - 1) if index else 0},")
            elif enum.set_type == "bitset":
                body.append(f"  {value} = {1 << index},")
            else:
                body.append(f"  {value},")
        if not is_set:
            body.append(f"  kMaxEnumValue = {enum.values[-1]},")
        body.append("};")
        if is_set:
            name = enum.type_name
            for operator in "|&^":
                body += [
                    f"constexpr {name} operator{operator}({name} a, {name} b) {{",
                    f"  return static_cast<{name}>(static_cast<unsigned>(a) {operator}",
                    "                            static_cast<unsigned>(b));",
                    "}",
                ]
            body += [f"constexpr {name}& operator|=({name}& a, {name} b) {{", "  return a = a | b;", "}"]
        body.append("")
    return frame_header("MITTO_CSS_COMPUTED_STYLE_BASE_CONSTANTS_H_", ["<stdint.h>"], body[:-1])


# Between two conditions of a `return` statement.
_AND = " &&\n         "


def _comparison(group: _Group, is_compared: Callable[[_Field], bool]) -> Lines:
    """The conditions under which the compared fields of two styles, this one and `o`, are equal. Styles that share a
    group need no look into it."""
    conditions: Lines = []
    for subgroup in group.subgroups:
        fields = list(subgroup.all_fields())
        compared = [field for field in fields if is_compared(field)]
        if not compared:
            continue
        mine, other = subgroup.path, f"o.{subgroup.path}"
        if len(compared) == len(fields):
            conditions.append(f"base::ValuesEquivalent({mine}, {other})")
        else:
            inner = _AND.join(_comparison(subgroup, is_compared))
            conditions.append(f"({mine} == {other} || ({inner}))")
    for field in group.fields:
        if is_compared(field):
            conditions.append(_is_equal(field, field.path, f"o.{field.path}"))
    return conditions


def _is_equal(field: _Field, mine: str, other: str) -> str:
    return f"base::ValuesEquivalent({mine}, {other})" if field.is_shared else f"{mine} == {other}"


def _initializers(values: list[tuple[str, str]]) -> Lines:
    """A constructor's list of initializers, which ends its first line."""
    lines = [f"{'    : ' if not index else '      '}{member}({value})," for index, (member, value) in enumerate(values)]
    lines[-1] = lines[-1].removesuffix(",")
    return lines


def _group_declaration(group: _Group) -> Lines:
    return [
        f"  struct {group.type_name} : public base::RefCounted<{group.type_name}> {{",
        f"    {group.type_name}();",
        f"    {group.type_name}(const {group.type_name}&);",
        f"    {group.type_name}& operator=(const {group.type_name}&) = delete;",
        "",
        f"    bool operator==(const {group.type_name}& o) const;",
        "",
        *(f"    scoped_refptr<{subgroup.type_name}> {subgroup.member};" for subgroup in group.subgroups),
        *(f"    {field.storage}" for field in group.fields),
        "",
        "   private:",
        f"    friend class base::RefCounted<{group.type_name}>;",
        f"    ~{group.type_name}();",
        "  };",
        "",
    ]


def _group_definition(group: _Group) -> Lines:
    name = f"ComputedStyleBase::{group.type_name}"
    initial = [
        *((subgroup.member, f"base::MakeRefCounted<{subgroup.type_name}>()") for subgroup in group.subgroups),
        *((field.blink.name, field.stored(field.default)) for field in group.fields),
    ]
    members = [member for member, _ in initial]
    equal = [
        *(f"base::ValuesEquivalent({subgroup.member}, o.{subgroup.member})" for subgroup in group.subgroups),
        *(
            _is_equal(field, field.blink.name, f"o.{field.blink.name}")
            for field in group.fields
            if not field.blink.custom_compare
        ),
    ]
    return [
        f"{name}::{group.type_name}()",
        *_initializers(initial),
        "{}",
        "",
        "// A copy of its own, whose count of references starts again.",
        f"{name}::{group.type_name}(const {group.type_name}& other)",
        *_initializers(
            [(f"base::RefCounted<{group.type_name}>", ""), *((member, f"other.{member}") for member in members)]
        ),
        "{}",
        "",
        f"{name}::~{group.type_name}() = default;",
        "",
        f"bool {name}::operator==(const {group.type_name}& o) const {{",
        f"  return {_AND.join(equal)};",
        "}",
        "",
    ]


# The comparisons of two styles that ComputedStyleBase has, and the fields that each compares.
_COMPARISONS: tuple[tuple[str, str, Callable[[_Field], bool]], ...] = (
    (
        "InheritedEqual",
        "Whether what children inherit is equal, but for custom properties.",
        lambda field: field.blink.is_inherited and not field.blink.is_semi_independent_variable,
    ),
    (
        "InheritedVariablesEqual",
        "Whether the custom properties that children inherit are equal.",
        lambda field: field.blink.is_inherited and field.blink.is_semi_independent_variable,
    ),
    (
        "NonInheritedEqual",
        "Whether what children do not inherit is equal.",
        lambda field: not field.blink.is_inherited,
    ),
    (
        "LayoutEqual",
        "Whether no field differs for which Blink always lays a box out again.",
        lambda field: not {"kLayout", "kReshape"}.isdisjoint(field.blink.invalidate),
    ),
)


def _getter(field: _Field) -> Lines:
    name = field.blink.internal_getter_method_name if field.is_custom("getter") else field.blink.getter_method_name
    value = field.path
    if field.is_shared:
        value = f"{value}.get()"
    elif field.bits:
        value = f"static_cast<{field.type.name}>({value})"
    lines = [f"  {field.given_type} {name}() const {{ return {value}; }}"]
    if field.blink.mutable:
        lines.append(f"  void {field.blink.setter_method_name}() const {{ {field.path} = true; }}")
    return lines


def _sorted(root: _Group) -> list[_Field]:
    return sorted(root.all_fields(), key=lambda field: field.blink.name)


def _headers(fields: list[_Field]) -> list[str]:
    return sorted({f'"{field.type.header}"' for field in fields if field.type.header})


def _base_header(root: _Group) -> str:
    fields = _sorted(root)
    public = [line for field in fields if not field.is_custom("getter") for line in _getter(field)]
    protected = [line for field in fields if field.is_custom("getter") for line in _getter(field)]
    body: Lines = [
        "class ComputedStyleBuilderBase;",
        "",
        "// What ComputedStyle and its builder hold, and what reads it. A style holds",
        "// groups of fields, which it shares with the styles it comes from: a child that",
        "// changes no inherited value has its parent's.",
        "class ComputedStyleBase {",
        " public:",
    ]
    for name, comment, _ in _COMPARISONS:
        body += [f"  // {comment}", f"  bool {name}(const ComputedStyleBase& o) const;"]
    body += [
        "",
        *public,
        "",
        " protected:",
        "  // The initial style, where every field has its initial value.",
        "  ComputedStyleBase();",
        "  // A style with the inherited values of `parent` and the others of `initial`.",
        "  ComputedStyleBase(const ComputedStyleBase& initial,",
        "                    const ComputedStyleBase& parent);",
        "  ComputedStyleBase(const ComputedStyleBase&);",
        "  ComputedStyleBase& operator=(const ComputedStyleBase&) = delete;",
        "  ~ComputedStyleBase();",
        "",
        *protected,
        "",
        "  // A group to write to, which nothing else holds.",
        "  template <typename Group>",
        "  static Group* Own(scoped_refptr<Group>& group) {",
        "    if (!group->HasOneRef()) {",
        "      group = base::MakeRefCounted<Group>(*group);",
        "    }",
        "    return group.get();",
        "  }",
        "",
        " private:",
        "  friend class ComputedStyleBuilderBase;",
        "",
    ]
    for group in root.all_subgroups():
        body += _group_declaration(group)
    body += [
        *(f"  scoped_refptr<{group.type_name}> {group.member};" for group in root.subgroups),
        *(f"  {field.storage}" for field in root.fields),
        "};",
    ]
    return frame_header(
        "MITTO_CSS_COMPUTED_STYLE_BASE_H_",
        [
            "<stdint.h>",
            "",
            "<optional>",
            "<string>",
            "<vector>",
            "",
            '"base/memory/ref_counted.h"',
            '"base/memory/scoped_refptr.h"',
            *sorted({*_headers(fields), '"mitto/css/computed_style_base_constants.h"'}),
        ],
        body,
    )


def _source_of_new_style(field: _Field) -> str:
    """Where a style with a parent takes a field from that it holds itself."""
    if field.blink.reset_on_new_style:
        return field.stored(field.default)
    return f"{'parent' if field.blink.is_inherited else 'initial'}.{field.blink.name}"


def _resets_in_groups(root: _Group) -> Lines:
    """The fields that a style with a parent does not take over with the group that holds them."""
    return [
        line
        for group in root.subgroups
        for field in sorted(group.all_fields(), key=lambda field: field.blink.name)
        if field.blink.reset_on_new_style
        for line in (
            f"  if (!({_is_equal(field, field.path, field.stored(field.default))})) {{",
            f"    {_owned(field.path)} = {field.stored(field.default)};",
            "  }",
        )
    ]


def _base_source(root: _Group) -> str:
    body: Lines = []
    for group in root.all_subgroups():
        body += _group_definition(group)
    resets = _resets_in_groups(root)
    initial = [
        *((group.member, f"base::MakeRefCounted<{group.type_name}>()") for group in root.subgroups),
        *((field.blink.name, field.stored(field.default)) for field in root.fields),
    ]
    inherited = [
        *(
            (group.member, f"{'parent' if next(group.all_fields()).blink.is_inherited else 'initial'}.{group.member}")
            for group in root.subgroups
        ),
        *((field.blink.name, _source_of_new_style(field)) for field in root.fields),
    ]
    body += [
        "ComputedStyleBase::ComputedStyleBase()",
        *_initializers(initial),
        "{}",
        "",
        "ComputedStyleBase::ComputedStyleBase(const ComputedStyleBase& initial,",
        "                                     const ComputedStyleBase& parent)",
        *_initializers(inherited),
        *(["{", *resets, "}"] if resets else ["{}"]),
        "",
        "ComputedStyleBase::ComputedStyleBase(const ComputedStyleBase&) = default;",
        "",
        "ComputedStyleBase::~ComputedStyleBase() = default;",
    ]
    for name, _, is_compared in _COMPARISONS:
        conditions = _comparison(root, lambda field, test=is_compared: test(field) and not field.blink.custom_compare)
        body += [
            "",
            f"bool ComputedStyleBase::{name}(const ComputedStyleBase& o) const {{",
            f"  return {_AND.join(conditions)};",
            "}",
        ]
    return frame_source(
        "mitto/css/computed_style_base.h",
        ['"base/memory/values_equivalent.h"', '"mitto/css/color.h"', '"mitto/css/css_value_id.h"'],
        body,
    )


def _setter_name(field: _Field) -> str:
    """The setter that the generator writes."""
    return str(field.blink.internal_setter_method_name if field.is_custom("setter") else field.blink.setter_method_name)


def _setters(field: _Field) -> tuple[Lines, Lines]:
    """A field's public functions in the builder, and its protected ones."""
    if field.blink.mutable:
        # Its setter is the style's, for the styles of children to call.
        return [], []
    place = _owned(field.path)
    if field.is_flag:
        setter = [f"  void {field.blink.setter_method_name}() {{"]
        if "->" in field.path:
            setter += [f"    if (!{field.path}) {{", f"      {place} = true;", "    }"]
        else:
            setter.append(f"    {place} = true;")
        return [*setter, "  }"], []
    is_custom = field.is_custom("setter")
    name = _setter_name(field)
    is_scalar = field.bits or field.type.is_scalar
    value = field.stored("value") if is_scalar else "value"
    assignment = f"{place} = {value if is_scalar else 'std::move(value)'};"
    setter = [f"  void {name}({field.held_type} value) {{"]
    if "->" in field.path:
        setter += [f"    if (!({_is_equal(field, field.path, value)})) {{", f"      {assignment}", "    }"]
    else:
        setter.append(f"    {assignment}")
    setter.append("  }")
    public = [f"  void {field.blink.resetter_method_name}() {{ {name}({field.default}); }}"]
    protected: Lines = []
    (protected if field.is_custom("setter") else public).extend(setter)
    if is_custom and not is_scalar and not field.is_shared:
        protected.append(f"  {field.held_type}& {field.blink.internal_mutable_method_name}() {{ return {place}; }}")
    return public, protected


def _owned(path: str) -> str:
    """A member to write to, whose groups are the builder's own."""
    *groups, member = path.split("->")
    place = ""
    for group in groups:
        place = f"Own({place}{group})->"
    return f"{place}{member}"


def _builder_header(root: _Group) -> str:
    public: Lines = []
    protected: Lines = []
    for field in _sorted(root):
        mine, hidden = _setters(field)
        public += mine
        protected += hidden
    of_originating_element = [
        field for field in _sorted(root) if field.blink.highlight_style_comes_from_originating_element
    ]
    body: Lines = [
        "// What sets the fields of a style that is being built. A group is shared until",
        "// one of its fields changes, and copied then.",
        "class ComputedStyleBuilderBase : public ComputedStyleGetters {",
        " public:",
        *public,
        "",
        "  // What a highlight, such as ::selection, takes from its element's style, where",
        "  // it takes all else from the same highlight of the element's parent.",
        "  void CopyHighlightPropertiesFrom(const ComputedStyleGetters& style) {",
        *(f"    {_setter_name(field)}(style.{field.blink.getter_method_name}());" for field in of_originating_element),
        "  }",
        "",
        " protected:",
        "  using ComputedStyleGetters::ComputedStyleGetters;",
        "  explicit ComputedStyleBuilderBase(const ComputedStyleGetters& style)",
        "      : ComputedStyleGetters(style) {}",
        "",
        *protected,
        "};",
    ]
    return frame_header(
        "MITTO_CSS_COMPUTED_STYLE_BUILDER_BASE_H_",
        [
            "<utility>",
            "",
            '"base/memory/scoped_refptr.h"',
            '"base/memory/values_equivalent.h"',
            '"mitto/css/color.h"',
            '"mitto/css/css_value_id.h"',
            '"mitto/style/computed_style_getters.h"',
        ],
        body,
    )


def _check_types(root: Any) -> None:
    """Refuses a type that TYPES or WITHOUT_PORT names and no field has, and a property of LEFT_OUT without a field."""
    if missing := LEFT_OUT - {str(field.property_name) for field in root.all_fields}:
        raise UnhandledError(f"ComputedStyle has no field for {', '.join(sorted(missing))}")
    known = {*TYPES, *WITHOUT_PORT}
    for field in root.all_fields:
        name = str(field.type_name)
        wrapper = f"{field.wrapper_pointer_name}<"
        known.discard(name.removeprefix(wrapper).removesuffix(">") if name.startswith(wrapper) else name)
    if known:
        raise UnhandledError(f"no field of ComputedStyle has the types {', '.join(sorted(known))}")


def write(model: StyleModel) -> dict[str, str]:
    """The enums, and the headers and the sources of the two classes, by file name."""
    enums: list[Any] = model.computed_style._generated_enums
    blink_root: Any = model.computed_style._root_group
    root = _group(blink_root, "", {enum.type_name for enum in enums})
    if root is None:
        raise UnhandledError("ComputedStyle has no field")
    _check_types(blink_root)
    return dict(
        zip(
            OUTPUTS,
            (_constants(enums), _base_header(root), _base_source(root), _builder_header(root)),
            strict=True,
        )
    )
