"""Tests of how the style generator writes the computed value of a property, on stand-ins for Blink's properties."""

from collections.abc import Sequence
from types import SimpleNamespace
from typing import Any, cast

import pytest
from style_generator import computed_value_writer
from style_generator.computed_value_writer import BY_HAND, CONVERSIONS, WITHOUT_VALUE
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel


def _property(name: str, **changes: Any) -> SimpleNamespace:
    """A longhand with a length and no rule of its own, but for `changes`."""
    method = "".join(word.capitalize() for word in name.split("-"))
    defaults: dict[str, Any] = {
        "name": SimpleNamespace(original=name),
        "enum_key": f"k{method}",
        "name_for_methods": method,
        "getter": method,
        "type_name": "Length",
        "wrapper_pointer_name": None,
        "font": False,
        "surrogate_for": None,
        "logical_property_group": None,
        "visited_property_for": None,
        "style_builder_declare": True,
        "style_builder_template": None,
    }
    return SimpleNamespace(**(defaults | changes))


def _write(*properties: SimpleNamespace, unparsed: Sequence[str] = (), missing: str = "") -> tuple[str, str]:
    """The functions that are declared, and the switch, with their white space made one space.

    The conversions come without their namespace. The Runtime parses none of the names that the writer knows but those
    of `properties`. `missing` is one that Blink has no property for.
    """
    written = {property_.name.original for property_ in properties}
    others = {*BY_HAND, *CONVERSIONS, *WITHOUT_VALUE} - written - {missing}
    model = SimpleNamespace(
        properties=SimpleNamespace(longhands=[*properties, *map(_property, sorted(others))]),
        unparsed_properties=(*others, *unparsed),
    )
    files = computed_value_writer.write(cast(StyleModel, model))
    header, source = (" ".join(files[name].split()) for name in computed_value_writer.OUTPUTS)
    return header, source.replace("computed_value_conversion::", "")


def test_a_property_shows_its_field() -> None:
    header, source = _write(_property("max-width"))

    assert "ValueOfMaxWidth" not in header
    assert "case CssPropertyId::kMaxWidth: return ValueOf(style.MaxWidth(), style);" in source


def test_a_property_that_may_be_auto_shows_that() -> None:
    _, source = _write(_property("clip", style_builder_template="auto"))

    assert (
        "case CssPropertyId::kClip: if (style.HasAutoClip()) { return AutoValue(); } "
        "return ValueOf(style.Clip(), style);"
    ) in source


def test_a_property_whose_type_does_not_say_its_unit_names_its_conversion() -> None:
    _, source = _write(_property("outline-width"))

    assert "case CssPropertyId::kOutlineWidth: return PixelValue(style.OutlineWidth(), style);" in source


def test_a_property_of_the_font_shows_the_fonts_member() -> None:
    _, source = _write(_property("font-weight", font=True), _property("font-stretch", font=True))

    assert "kFontWeight: return ValueOf(style.GetFontDescription().weight, style);" in source
    assert "kFontStretch: return PercentageValue(style.GetFontDescription().stretch, style);" in source


def test_a_property_of_the_font_that_no_one_knows_is_refused() -> None:
    with pytest.raises(UnhandledError, match="font-color shows a font's property that the generator does not know"):
        _write(_property("font-color", font=True))


def test_what_is_written_by_hand_is_declared_and_called() -> None:
    header, source = _write(_property("display"))

    assert ("scoped_refptr<const CssValue> ValueOfDisplay(const ComputedStyle& style, CssValuePhase phase);") in header
    assert "case CssPropertyId::kDisplay: return computed_value_functions::ValueOfDisplay(style, phase);" in source


def test_a_legacy_name_shows_the_property_it_stands_for() -> None:
    _, source = _write(_property("-webkit-line-break", surrogate_for=_property("line-break")))

    assert "case CssPropertyId::kWebkitLineBreak: return ValueOf(style.LineBreak(), style);" in source


@pytest.mark.parametrize(
    ("name", "changes"),
    [
        ("inline-size", {"surrogate_for": _property("width"), "logical_property_group": {"name": "size"}}),
        ("other", {"visited_property_for": "color"}),
        ("page-orientation", {}),
    ],
)
def test_a_property_without_a_value_of_its_own_has_no_case(name: str, changes: dict[str, Any]) -> None:
    _, source = _write(_property(name, **changes))

    assert "case " not in source


@pytest.mark.parametrize(
    ("name", "changes", "value"),
    [
        (
            "background-size",
            {"style_builder_template": "background_layer", "style_builder_template_args": {"fill_type": "Size"}},
            "LayersValue(style.BackgroundLayers(), FillLayer::Property::kSize, style)",
        ),
        (
            "border-image-slice",
            {"style_builder_template": "border_image", "style_builder_template_args": {"modifier_type": "Slice"}},
            "style.BorderImage().PartValue(NinePieceImage::Part::kSlice, style)",
        ),
        (
            "transition-duration",
            {"style_builder_template": "transition", "style_builder_template_args": {"attribute": "Duration"}},
            "AnimationPartValue(style.Transitions(), StyleAnimationData::Part::kTransitionDuration)",
        ),
    ],
)
def test_a_property_of_a_part_shows_that_part(name: str, changes: dict[str, Any], value: str) -> None:
    _, source = _write(_property(name, **changes))

    assert f"return {value};" in source


def test_a_property_that_the_runtime_does_not_parse_has_no_case() -> None:
    _, source = _write(_property("other"), unparsed=["other"])

    assert "case " not in source


@pytest.mark.parametrize(
    ("listed", "name"),
    [("CONVERSIONS", "outline-width"), ("BY_HAND", "display"), ("WITHOUT_VALUE", "page-orientation")],
)
def test_a_name_that_blink_dropped_is_refused(listed: str, name: str) -> None:
    with pytest.raises(
        UnhandledError, match=f"{listed} of computed_value_writer.py names {name}, no longhand of Blink"
    ):
        _write(missing=name)
