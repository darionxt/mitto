"""Tests of how the style generator writes what applies a property to a style, on stand-ins for Blink's properties."""

from collections.abc import Sequence
from types import SimpleNamespace
from typing import Any, cast

import pytest
from style_generator import style_builder_writer
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel


def _property(name: str, **changes: Any) -> SimpleNamespace:
    """A longhand with a length and no function written by hand, but for `changes`."""
    method = "".join(word.capitalize() for word in name.split("-"))
    defaults: dict[str, Any] = {
        "name": SimpleNamespace(original=name),
        "enum_key": f"k{method}",
        "name_for_methods": method,
        "getter": method,
        "setter": f"Set{method}",
        "converter": "ConvertLength",
        "type_name": "Length",
        "wrapper_pointer_name": None,
        "font": False,
        "surrogate_for": None,
        "visited_property_for": None,
        "style_builder_declare": True,
        "style_builder_template": None,
        "style_builder_custom_functions": [],
        "affected_by_zoom": False,
    }
    return SimpleNamespace(**(defaults | changes))


def _write(*properties: SimpleNamespace, unparsed: Sequence[str] = ()) -> tuple[str, dict[str, str]]:
    """The functions that are declared, and the switches by name, with their white space made one space."""
    model = SimpleNamespace(properties=SimpleNamespace(longhands=properties), unparsed_properties=tuple(unparsed))
    files = style_builder_writer.write(cast(StyleModel, model))
    header, source = (" ".join(files[name].split()) for name in style_builder_writer.OUTPUTS)
    _, initial, inherit, value = source.split("void Apply")
    return header, {"initial": initial, "inherit": inherit, "value": value}


def test_a_property_sets_its_field() -> None:
    header, switches = _write(_property("min-width"))

    assert "ApplyInitial" not in header
    assert "case CssPropertyId::kMinWidth: builder.ResetMinWidth(); return;" in switches["initial"]
    assert "case CssPropertyId::kMinWidth: builder.SetMinWidth(parent.MinWidth()); return;" in switches["inherit"]
    assert (
        "case CssPropertyId::kMinWidth: "
        "builder.SetMinWidth(style_builder_converter::ConvertLength(state, value)); return;"
    ) in switches["value"]


def test_a_property_that_may_be_auto_sets_that_by_itself() -> None:
    _, switches = _write(_property("z-index", style_builder_template="auto", converter="ConvertInteger"))

    assert "kZIndex: builder.SetHasAutoZIndex(); return;" in switches["initial"]
    assert (
        "if (parent.HasAutoZIndex()) { builder.SetHasAutoZIndex(); } else { builder.SetZIndex(parent.ZIndex()); }"
    ) in switches["inherit"]
    assert (
        "if (IsAuto(value)) { builder.SetHasAutoZIndex(); } else { "
        "builder.SetZIndex(style_builder_converter::ConvertInteger(state, value)); }"
    ) in switches["value"]


@pytest.mark.parametrize(
    ("converter", "type_name", "call"),
    [
        ("CSSIdentifierValue", "blink::EClear", "ConvertKeyword<blink::EClear>(value)"),
        ("CSSIdentifierValue", "mojom::blink::ScrollBehavior", "ConvertKeyword<ScrollBehavior>(value)"),
        ("CSSPrimitiveValue", "float", "ConvertNumber<float>(state, value)"),
        ("CSSPrimitiveValue", "short", "ConvertNumber<int16_t>(state, value)"),
        ("ConvertString<CSSValueID::kAuto>", "String", "ConvertString<CssValueId::kAuto>(state, value)"),
        ("ConvertFlags<blink::Containment>", "unsigned", "ConvertFlags<Containment>(state, value)"),
    ],
)
def test_a_converter_takes_mittos_names(converter: str, type_name: str, call: str) -> None:
    _, switches = _write(_property("clear", converter=converter, type_name=type_name))

    assert f"builder.SetClear(style_builder_converter::{call});" in switches["value"]


def test_a_property_of_the_font_sets_the_next_fonts_description() -> None:
    _, switches = _write(
        _property("font-weight", font=True, converter="ConvertFontWeight"),
        _property("font-synthesis-style", font=True, converter="CSSIdentifierValue"),
    )

    place = "state.font_builder().Description()"
    assert f"{place}.weight = StyleFontDescription().weight;" in switches["initial"]
    assert f"{place}.weight = parent.GetFontDescription().weight;" in switches["inherit"]
    assert f"{place}.weight = style_builder_converter::ConvertFontWeight(state, value);" in switches["value"]
    assert f"{place}.synthesis_style = style_builder_converter::ConvertFontSynthesis(value);" in switches["value"]


def test_the_initial_style_of_a_font_resets_what_its_value_shows_too() -> None:
    style = _property("font-style", font=True, style_builder_custom_functions=["inherit", "value"])
    _, switches = _write(style)

    assert (
        "case CssPropertyId::kFontStyle: "
        "state.font_builder().Description().style = StyleFontDescription().style; "
        "state.font_builder().Description().style_syntax = StyleFontDescription().style_syntax; return;"
    ) in switches["initial"]


def test_what_blink_writes_by_hand_is_declared_and_called() -> None:
    header, switches = _write(_property("display", style_builder_custom_functions=["inherit", "value"]))

    assert "void ApplyInitialDisplay" not in header
    assert "void ApplyInheritDisplay(StyleResolverState& state);" in header
    assert "void ApplyValueDisplay(StyleResolverState& state, const CssValue& value);" in header
    assert "builder.ResetDisplay();" in switches["initial"]
    assert "style_builder_functions::ApplyInheritDisplay(state);" in switches["inherit"]
    assert "style_builder_functions::ApplyValueDisplay(state, value);" in switches["value"]


def test_a_property_that_the_zoom_affects_inherits_again_at_another_zoom() -> None:
    _, switches = _write(
        _property("min-width", affected_by_zoom=True),
        _property("display", affected_by_zoom=True, style_builder_custom_functions=["inherit"]),
    )

    assert (
        "case CssPropertyId::kMinWidth: if (ApplyParentValueIfZoomChanged(property_id, state)) { return; } "
        "builder.SetMinWidth(parent.MinWidth()); return;"
    ) in switches["inherit"]
    # What Blink writes by hand checks the zoom itself.
    by_hand = "case CssPropertyId::kDisplay: style_builder_functions::ApplyInheritDisplay(state); return;"
    assert by_hand in switches["inherit"]
    assert "ApplyParentValueIfZoomChanged" not in switches["initial"] + switches["value"]


def test_the_family_and_the_size_of_a_font_are_set_by_hand() -> None:
    header, switches = _write(_property("font-size", font=True))

    for kind, switch in switches.items():
        assert f"void Apply{kind.capitalize()}FontSize(StyleResolverState& state" in header
        assert f"style_builder_functions::Apply{kind.capitalize()}FontSize(state" in switch


@pytest.mark.parametrize(
    ("template", "argument", "getter", "part"),
    [
        ("mask_layer", "fill_type", "MaskLayers", "FillLayer::Property::kOrigin"),
        ("mask_box", "modifier_type", "MaskBoxImage", "NinePieceImage::Part::kOrigin"),
    ],
)
def test_a_property_of_a_part_sets_that_part(template: str, argument: str, getter: str, part: str) -> None:
    changes = {"style_builder_template": template, "style_builder_template_args": {argument: "Origin"}}
    _, switches = _write(_property("other", **changes))

    assert f"whole.SetInitial({part}); builder.Set{getter}(std::move(whole));" in switches["initial"]
    assert f"whole.Inherit({part}, parent.{getter}());" in switches["inherit"]
    assert f"whole.SetValue({part}, state, value);" in switches["value"]


def test_a_property_of_animations_sets_its_part_of_their_data() -> None:
    changes = {"style_builder_template": "animation", "style_builder_template_args": {"attribute": "Duration"}}
    _, switches = _write(_property("animation-duration", **changes))

    part = "StyleAnimationData::Part::kDuration"
    for kind, value in (
        ("initial", "nullptr"),
        ("value", f"style_builder_converter::ConvertAnimationPart(state, {part}, value)"),
    ):
        change = f"StyleAnimationData::With(builder.Animations(), {part}, {value})"
        assert f"builder.SetAnimations({change});" in switches[kind]
    inherited = f"InheritedAnimationData(state, builder.Animations(), {part}, parent.Animations())"
    assert f"builder.SetAnimations(style_builder_converter::{inherited});" in switches["inherit"]


def test_a_property_of_counters_sets_their_list() -> None:
    changes = {"style_builder_template": "counter", "style_builder_template_args": {"action": "Reset"}}
    _, switches = _write(_property("counter-reset", **changes))

    assert "builder.ResetCounterResetList();" in switches["initial"]
    assert "builder.SetCounterResetList(parent.CounterResetList());" in switches["inherit"]
    assert "builder.SetCounterResetList(style_builder_converter::ConvertCounters(state, value));" in switches["value"]


@pytest.mark.parametrize(
    "changes",
    [
        {"surrogate_for": "width"},
        {"visited_property_for": "color"},
        {"style_builder_declare": False},
        {"style_builder_template": "empty"},
        {"type_name": "PaintImages", "wrapper_pointer_name": "Member"},
    ],
)
def test_a_property_that_changes_no_style_has_no_case(changes: dict[str, Any]) -> None:
    _, switches = _write(_property("other", **changes))

    assert not any("kOther" in switch for switch in switches.values())


def test_a_property_that_the_runtime_does_not_parse_has_no_case() -> None:
    _, switches = _write(_property("other"), unparsed=["other"])

    assert not any("kOther" in switch for switch in switches.values())


@pytest.mark.parametrize(
    ("property_", "message"),
    [
        (_property("font-new", font=True), "font-new sets a font's property that the generator does not know"),
        (_property("other", style_builder_template="new"), "other: the generator does not know the style builder"),
    ],
)
def test_what_the_generator_cannot_write_is_refused(property_: SimpleNamespace, message: str) -> None:
    with pytest.raises(UnhandledError, match=message):
        _write(property_)
