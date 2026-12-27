"""Tests of how the style generator writes ComputedStyle's storage, on stand-ins for Blink's model of its fields."""

from collections.abc import Sequence
from types import SimpleNamespace
from typing import Any, cast

import pytest
from style_generator import computed_style_writer
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

from tests.computed_style_model import computed_style, enum, field, field_of_every_type, group


def _write(computed_style: SimpleNamespace) -> dict[str, str]:
    return computed_style_writer.write(cast(StyleModel, SimpleNamespace(computed_style=computed_style)))


def _files(
    fields: Sequence[SimpleNamespace] = (),
    subgroups: Sequence[SimpleNamespace] = (),
    enums: Sequence[SimpleNamespace] = (),
) -> tuple[str, str, str, str]:
    """The enums, the base's header, its source and the builder's header, with their white space made one space."""
    files = _write(computed_style(fields, subgroups, enums))
    constants, header, source, builder = (" ".join(files[name].split()) for name in computed_style_writer.OUTPUTS)
    return constants, header, source, builder


def test_an_enum_of_keywords_is_a_byte_and_says_its_last_value() -> None:
    constants, *_ = _files(enums=[enum("EFloat", ["kNone", "kLeft"])])

    assert "enum class EFloat : uint8_t { kNone, kLeft, kMaxEnumValue = kLeft, };" in constants


@pytest.mark.parametrize(
    ("set_type", "values"),
    [("multi", "kNone = 0, kUnder = 1, kOver = 2,"), ("bitset", "kNone = 1, kUnder = 2, kOver = 4,")],
)
def test_an_enum_whose_keywords_go_together_is_a_set_of_bits(set_type: str, values: str) -> None:
    constants, *_ = _files(enums=[enum("Lines", ["kNone", "kUnder", "kOver"], set_type)])

    assert f"enum class Lines : unsigned {{ {values} }};" in constants
    assert "constexpr Lines operator|(Lines a, Lines b) {" in constants


def test_an_enum_that_a_byte_cannot_hold_is_refused() -> None:
    with pytest.raises(UnhandledError, match="enum EMany has more values than a byte"):
        _files(enums=[enum("EMany", [f"k{index}" for index in range(257)])])


@pytest.mark.parametrize(
    ("item", "getter", "member"),
    [
        (field("order"), "int Order() const { return order_; }", "int order_;"),
        (
            field("width", "Length", "Length::Auto()"),
            "const Length& Width() const { return width_; }",
            "Length width_;",
        ),
        (
            field("quotes", "scoped_refptr<QuotesData>", "nullptr", wrapper_pointer_name="scoped_refptr"),
            "const QuotesData* Quotes() const { return quotes_.get(); }",
            "scoped_refptr<const QuotesData> quotes_;",
        ),
        (
            field("float", "EFloat", "EFloat::kNone", field_template="keyword", size=3),
            "EFloat Float() const { return static_cast<EFloat>(float_); }",
            "unsigned float_ : 3;",
        ),
    ],
)
def test_a_getter_gives_a_field_by_its_type(item: SimpleNamespace, getter: str, member: str) -> None:
    _, header, _, _ = _files([item], enums=[enum("EFloat", ["kNone"])])

    assert getter in header
    assert member in header


def test_a_function_that_blink_writes_by_hand_is_protected_under_its_internal_name() -> None:
    custom = field("z-index", computed_style_custom_functions=["getter", "setter"])
    length = field("gap", "Length", "Length()", computed_style_custom_functions=["setter"])
    _, header, _, builder = _files([custom, length])

    public, protected = header.split(" protected: ")
    assert "ZIndex" not in public
    assert "int ZIndexInternal() const { return z_index_; }" in protected
    public, protected = builder.split(" protected: ")
    assert "void ResetZIndex() { SetZIndexInternal(0); }" in public
    assert "SetZIndexInternal(int value)" not in public
    assert "void SetZIndexInternal(int value) { z_index_ = value; }" in protected
    # A value that is no scalar can be changed in place.
    assert "Length& MutableGapInternal() { return gap_; }" in protected
    assert "MutableZIndexInternal" not in protected


def test_a_child_takes_the_inherited_groups_of_its_parent_and_the_others_of_the_initial_style() -> None:
    _, _, source, _ = _files(
        [field("visibility", is_inherited=True), field("display")],
        [group("text", [field("indent", is_inherited=True)]), group("box", [field("order")])],
    )

    assert (
        "ComputedStyleBase::ComputedStyleBase(const ComputedStyleBase& initial, const ComputedStyleBase& parent) "
        ": text_data_(parent.text_data_), box_data_(initial.box_data_), every-type_data_(initial.every-type_data_), "
        "visibility_(parent.visibility_), display_(initial.display_) {}"
    ) in source


def test_a_child_starts_anew_with_a_field_that_a_new_style_resets() -> None:
    _, _, source, _ = _files(
        [field("child-inherits", "bool", "false", size=1, mutable=True, reset_on_new_style=True), field("display")]
    )

    constructor = source.partition("const ComputedStyleBase& parent) ")[2]
    assert "child_inherits_(static_cast<unsigned>(false)), display_(initial.display_) {}" in constructor


def test_a_child_resets_such_a_field_of_a_group_that_it_takes_over() -> None:
    _, _, source, _ = _files(
        [field("display")],
        [group("misc", [field("order"), field("highlights", "bool", "false", size=1, reset_on_new_style=True)])],
    )

    constructor = source.partition("const ComputedStyleBase& parent) ")[2]
    assert "misc_data_(initial.misc_data_)" in constructor
    assert (
        "{ if (!(misc_data_->highlights_ == static_cast<unsigned>(false))) "
        "{ Own(misc_data_)->highlights_ = static_cast<unsigned>(false); } }"
    ) in constructor


def test_a_setter_copies_the_groups_that_others_hold_and_only_for_another_value() -> None:
    _, _, _, builder = _files(
        [field("display")], [group("box", [field("order")], [group("rare", [field("gap", "Length", "Length()")])])]
    )

    assert "void SetDisplay(int value) { display_ = value; }" in builder
    assert (
        "void SetOrder(int value) { if (!(box_data_->order_ == value)) { Own(box_data_)->order_ = value; } }" in builder
    )
    assert (
        "void SetGap(Length value) { if (!(box_data_->rare_data_->gap_ == value)) "
        "{ Own(Own(box_data_)->rare_data_)->gap_ = std::move(value); } }"
    ) in builder
    assert "void ResetGap() { SetGap(Length()); }" in builder


def test_a_highlight_copies_the_fields_that_come_from_its_element() -> None:
    _, _, _, builder = _files(
        [field("display"), field("line-height", highlight_style_comes_from_originating_element=True)]
    )

    assert (
        "void CopyHighlightPropertiesFrom(const ComputedStyleGetters& style) { SetLineHeight(style.LineHeight()); }"
    ) in builder


def test_the_decorations_around_a_box_are_kept_as_their_lines() -> None:
    _, header, _, builder = _files(
        [
            field(
                "base-text-decoration-data",
                "Member<AppliedTextDecorationVector>",
                "nullptr",
                field_template="pointer",
                wrapper_pointer_name="Member",
            )
        ]
    )

    assert "TextDecorationLine BaseTextDecorationData() const" in header
    assert "void ResetBaseTextDecorationData() { SetBaseTextDecorationData(TextDecorationLine::kNone); }" in builder


def test_a_flag_is_only_raised() -> None:
    _, header, _, builder = _files(
        [field("has-viewport-units", "bool", "false", field_template="monotonic_flag", size=1)]
    )

    assert "bool HasViewportUnits() const { return static_cast<bool>(has_viewport_units_); }" in header
    assert "void SetHasViewportUnits() { has_viewport_units_ = true; }" in builder
    assert "ResetHasViewportUnits" not in builder


def test_the_style_itself_sets_a_mutable_flag() -> None:
    item = field("child-inherits", "bool", "false", field_template="monotonic_flag", size=1, mutable=True)
    _, header, _, builder = _files([item])

    assert "mutable unsigned child_inherits_ : 1;" in header
    assert "void SetChildInherits() const { child_inherits_ = true; }" in header
    assert "ChildInherits" not in builder


def test_the_comparisons_look_at_the_fields_they_name() -> None:
    inherited = [
        field("indent", is_inherited=True, invalidate=["kReshape"]),
        field("color", is_inherited=True, invalidate=["kColor"]),
    ]
    variables = field("variables", is_inherited=True, is_semi_independent_variable=True)
    _, _, source, _ = _files(
        [field("display", invalidate=["kLayout", "kPaint"]), field("seen", custom_compare=True)],
        [group("text", inherited), group("rare", [variables, field("cursor", is_inherited=True)])],
    )

    assert (
        "::InheritedEqual(const ComputedStyleBase& o) const { return "
        "base::ValuesEquivalent(text_data_, o.text_data_) && "
        "(rare_data_ == o.rare_data_ || (rare_data_->cursor_ == o.rare_data_->cursor_)); }"
    ) in source
    assert (
        "::InheritedVariablesEqual(const ComputedStyleBase& o) const { return "
        "(rare_data_ == o.rare_data_ || (rare_data_->variables_ == o.rare_data_->variables_)); }"
    ) in source
    assert (
        "::NonInheritedEqual(const ComputedStyleBase& o) const { return "
        "base::ValuesEquivalent(every-type_data_, o.every-type_data_) && display_ == o.display_; }"
    ) in source
    assert (
        "::LayoutEqual(const ComputedStyleBase& o) const { return "
        "(text_data_ == o.text_data_ || (text_data_->indent_ == o.text_data_->indent_)) && display_ == o.display_; }"
    ) in source


@pytest.mark.parametrize(
    "item",
    [
        field("is-x-inherited", "bool", is_inherited_flag=True),
        field("is-stacking-context", "bool", field_template="derived_flag"),
        field("letter-spacing", "float"),
    ],
)
def test_a_field_that_mitto_has_no_use_for_is_left_out(item: SimpleNamespace) -> None:
    _, header, source, builder = _files(subgroups=[group("extra", [item])])

    for text in (header, source, builder):
        # The group had nothing else, so it goes too.
        assert "extra_data_" not in text
        assert item.name not in text


def test_an_initial_value_that_blink_names_otherwise_becomes_mittos() -> None:
    _, _, source, _ = _files(
        [
            field("name", "AtomicString", "g_null_atom"),
            field("appearance", "CSSValueID", "CSSValueID::kNone", field_template="keyword", size=8),
        ],
        enums=[enum("CSSValueID", ["kNone"])],
    )

    assert "name_(std::nullopt), appearance_(static_cast<unsigned>(CssValueId::kNone)) {}" in source


@pytest.mark.parametrize(
    ("fields", "subgroups", "message"),
    [
        ([field("x", "NewType")], [], "field x: native/style has no type NewType. Port it"),
        ([field("x", field_template="new")], [], "field x: the generator does not know the template new"),
        ([], [group("box", [field("x", mutable=True)])], "field x: the generator handles a mutable field only outside"),
        ([field("x", reset_on_new_style=True, is_inherited=True)], [], "field x: a new style resets it and inherits"),
        ([], [group("box", [field("x"), field("y", is_inherited=True)])], "group box has inherited fields and others"),
    ],
)
def test_what_the_generator_cannot_write_is_refused(
    fields: list[SimpleNamespace], subgroups: list[SimpleNamespace], message: str
) -> None:
    with pytest.raises(UnhandledError, match=message):
        _files(fields, subgroups)


@pytest.mark.parametrize(
    ("missing", "message"),
    [
        ({"type_name": "FillLayer"}, "no field of ComputedStyle has the types FillLayer"),
        ({"property_name": "word-spacing"}, "ComputedStyle has no field for word-spacing"),
    ],
)
def test_a_name_that_blink_no_longer_has_is_refused(missing: dict[str, Any], message: str) -> None:
    ((attribute, name),) = missing.items()
    fields = [item for item in field_of_every_type() if getattr(item, attribute) != name]

    with pytest.raises(UnhandledError, match=message):
        _write(SimpleNamespace(_root_group=group(None, fields), _generated_enums=[]))
