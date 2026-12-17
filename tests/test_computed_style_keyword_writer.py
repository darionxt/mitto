"""Tests of how the style generator maps keywords to the enums of ComputedStyle, on stand-ins for Blink's data."""

from collections.abc import Sequence
from types import SimpleNamespace
from typing import cast

import pytest
from style_generator import computed_style_keyword_writer
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

from tests.computed_style_model import enums_with_aliases, value_keywords


def _property(type_name: str, keywords: str, template: str = "keyword") -> SimpleNamespace:
    return SimpleNamespace(type_name=type_name, keywords=keywords.split(), field_template=template)


def _write(*properties: SimpleNamespace, missing: str = "", known: Sequence[str] = ()) -> tuple[str, str]:
    """The header and the source, with their white space made one space.

    `missing` is a keyword that Blink's data has not, and `known` are enums of `properties` that have aliases.
    """
    others = [_property(name, "none") for name in enums_with_aliases() if name not in known]
    keywords = value_keywords(*(keyword for property_ in properties for keyword in property_.keywords))
    model = SimpleNamespace(
        properties=SimpleNamespace(longhands=[*properties, *others]),
        value_keywords=[keyword for keyword in keywords if keyword.name != missing],
    )
    files = computed_style_keyword_writer.write(cast(StyleModel, model))
    header, source = (" ".join(files[name].split()) for name in computed_style_keyword_writer.OUTPUTS)
    return header, source


def test_a_keyword_gives_the_enumerator_of_its_name() -> None:
    header, source = _write(_property("EClear", "none inline-start"))

    assert "template <> EClear FromKeyword<EClear>(CssValueId keyword);" in header
    assert (
        "EClear FromKeyword<EClear>(CssValueId keyword) { switch (keyword) { "
        "case CssValueId::kNone: return EClear::kNone; "
        "case CssValueId::kInlineStart: return EClear::kInlineStart; "
        "default: NOTREACHED(); } }"
    ) in source


def test_properties_of_one_enum_share_a_function() -> None:
    header, source = _write(_property("EClear", "none left"), _property("EClear", "left right", "multi_keyword"))

    assert header.count("FromKeyword<EClear>") == 1
    assert source.count("return EClear::") == 3
    assert header.count("CssValueId ToKeyword(EClear value);") == 1
    assert source.count("case EClear::") == 3


def test_a_property_of_another_template_has_no_keywords() -> None:
    header, _ = _write(_property("Length", "auto", "external"))

    assert "FromKeyword<Length>" not in header


@pytest.mark.parametrize(
    ("type_name", "keyword", "enumerator"),
    [
        ("EVerticalAlign", "kWebkitBaselineMiddle", "kBaselineMiddle"),
        ("EBorderStyle", "kAuto", "kDotted"),
        ("EDisplay", "kWebkitInlineFlex", "kInlineFlex"),
        ("WritingMode", "kTbRl", "kVerticalRl"),
        ("StyleFontDescription::TextRendering", "kOptimizespeed", "kOptimizeSpeed"),
    ],
)
def test_a_keyword_that_blink_maps_by_hand_gives_what_blink_does(type_name: str, keyword: str, enumerator: str) -> None:
    _, source = _write()

    function = source.split(f"{type_name} FromKeyword<{type_name}>")[1].split("NOTREACHED")[0]
    assert f"case CssValueId::{keyword}: return {type_name}::{enumerator};" in function


def test_an_enumerator_gives_the_keyword_of_its_name() -> None:
    _, source = _write(_property("EClear", "none inline-start"))

    assert (
        "CssValueId ToKeyword(EClear value) { switch (value) { "
        "case EClear::kNone: return CssValueId::kNone; "
        "case EClear::kInlineStart: return CssValueId::kInlineStart; "
        "default: NOTREACHED(); } }"
    ) in source


def test_an_enumerator_never_gives_a_keyword_that_stands_for_another() -> None:
    _, source = _write()

    function = source.split("ToKeyword(EDisplay value)")[1].split("NOTREACHED")[0]
    assert "case EDisplay::kFlex: return CssValueId::kFlex;" in function
    assert "kWebkitFlex" not in function


def test_two_keywords_for_one_enumerator_are_refused() -> None:
    with pytest.raises(UnhandledError, match="both compute to EClear::kInlineStart; add the one"):
        _write(_property("EClear", "inline-start Inline-start"))


def test_an_enum_that_blink_comes_to_list_is_refused() -> None:
    with pytest.raises(UnhandledError, match="Blink's data lists the keywords of EDisplay too"):
        _write(_property("EDisplay", "block"))


def test_a_keyword_that_blink_dropped_is_refused() -> None:
    with pytest.raises(UnhandledError, match=r"EDisplay has the keyword ruby-text, which css_value_keywords\.json5"):
        _write(missing="ruby-text")


def test_an_enum_with_aliases_that_blink_dropped_is_refused() -> None:
    with pytest.raises(UnhandledError, match="no property has the type EBorderStyle, which has aliases"):
        _write(known=["EBorderStyle"])
