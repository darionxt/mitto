"""Tests of the Runtime's style generator, in native/css, on objects made here in the shape of Blink's model.

These need neither Blink's scripts nor a build. The build runs the generator over the Engine Release's CSS data, and
fails if a json5 file declares a parameter that the generator does not know.
"""

import re
from dataclasses import replace
from pathlib import Path
from types import SimpleNamespace
from typing import Any

import pytest
from style_generator import (
    keyword_writer,
    listing,
    main,
    parse_writer,
    property_writer,
    shorthand_writer,
    typed_om_writer,
)
from style_generator.computed_value_writer import BY_HAND, CONVERSIONS, WITHOUT_VALUE
from style_generator.errors import UnhandledError
from style_generator.model import (
    KNOWN_PARAMETERS,
    AtRuleDescriptor,
    DataFiles,
    StyleModel,
    ValueKeyword,
    check_names,
    keyword_mode,
)
from style_generator.shared_parsers import SHARED_LONGHAND_PARSERS, SHARED_SHORTHAND_PARSERS, check_shared_parsers

from tests.computed_style_model import computed_style, enums_with_aliases, value_keywords

CSS = Path(__file__).resolve().parents[1] / "native" / "css"


class _Name:
    """A name of Blink's model, which spells itself in the styles of code."""

    def __init__(self, original: str) -> None:
        self.original = original

    def to_upper_camel_case(self) -> str:
        return "".join(word.capitalize() for word in self.original.split("-") if word)

    def to_lower_camel_case(self) -> str:
        upper = self.to_upper_camel_case()
        return upper[:1].lower() + upper[1:]


def _property(name: str, **flags: Any) -> SimpleNamespace:
    defaults: dict[str, Any] = {
        "enum_key": f"k{_Name(name).to_upper_camel_case()}",
        "alias_for": None,
        "longhands": [],
        "inherited": False,
        "is_property": True,
        "is_descriptor": False,
        "is_logical": False,
        "alternative_of": None,
        "surrogate_for": None,
        "visited_property_for": None,
        "logical_property_group": None,
        "runtime_flag": None,
        "separator": None,
        "overlapping": False,
        "legacy_overlapping": False,
        "percentages_depend_on_used_value": None,
        "parse_helper": None,
        "property_methods": [],
        "field_template": None,
        "style_builder_declare": False,
        "style_builder_template": None,
        "typedom_types": [],
        "typedom_keywords": [],
        "typedom_custom_ident": False,
        "keywords": [],
    }
    property_ = SimpleNamespace(name=_Name(name), **(defaults | flags))
    property_.ultimate_property = flags.get("ultimate_property", property_)
    return property_


def _field(name: str, template: str = "keyword", **flags: bool) -> SimpleNamespace:
    return SimpleNamespace(name=name, field_template=template, **flags)


def _group(name: str | None, fields: list[SimpleNamespace], subgroups: list[SimpleNamespace]) -> SimpleNamespace:
    return SimpleNamespace(name=name, fields=fields, subgroups=subgroups)


def _properties(longhands: list[SimpleNamespace], shorthands: list[SimpleNamespace]) -> SimpleNamespace:
    """Blink's CSSProperties of these, whose IDs go from 2 on."""
    alias = _property("-webkit-margin-before", alias_for=longhands[-1].name.original)
    everything = [*longhands, *shorthands, alias]
    for value, property_ in enumerate(everything, 2):
        property_.enum_value = value
    alias.aliased_enum_value = longhands[-1].enum_value
    return SimpleNamespace(
        properties_including_aliases=everything,
        computable=longhands,
        longhands=longhands,
        shorthands=shorthands,
        gperf_properties=everything,
        first_property_id=2,
        last_property_id=alias.enum_value - 1,
        last_unresolved_property_id=alias.enum_value,
        last_high_priority_property_id=longhands[0].enum_key,
        get_property={property_.name.original: property_ for property_ in everything}.__getitem__,
    )


def _model(
    longhands: list[SimpleNamespace] | None = None,
    shorthands: list[SimpleNamespace] | None = None,
    unparsed_properties: tuple[str, ...] = (),
    at_rule_descriptors: tuple[AtRuleDescriptor, ...] = (),
) -> StyleModel:
    root = _group(
        None,
        [_field("color", "external", is_inherited=True)],
        [_group("box", [_field("margin_top", "external")], [])],
    )
    return StyleModel(
        properties=_properties(
            longhands or [_property("color", inherited=True), _property("margin-top")],
            shorthands or [_property("margin", longhands=["margin-top"])],
        ),
        computed_style=SimpleNamespace(_root_group=root),
        value_keywords=(
            ValueKeyword("inherit", None, "kInherit"),
            ValueKeyword("-internal-auto-base", "UASheet", "kInternalAutoBase"),
            ValueKeyword("-webkit-text", "QuirksOrUASheet", "kWebkitText"),
        ),
        at_rule_descriptors=at_rule_descriptors,
        media_features=("width",),
        unparsed_properties=unparsed_properties,
    )


@pytest.mark.parametrize(
    ("flags", "line"),
    [
        ({}, "x: longhand"),
        ({"inherited": True}, "x: longhand, inherited"),
        ({"alias_for": "y"}, "x: alias of y"),
        ({"longhands": [_property("y"), "z"]}, "x: shorthand of y z"),
        ({"is_property": False, "is_descriptor": True}, "x: longhand, descriptor only"),
        ({"is_descriptor": True}, "x: longhand, descriptor too"),
        ({"alternative_of": "y"}, "x: longhand, alternative of y"),
        ({"surrogate_for": "y"}, "x: longhand, surrogate for y"),
        ({"visited_property_for": "y"}, "x: longhand, visited of y"),
        (
            {"logical_property_group": {"name": "margin", "is_logical": True}},
            "x: longhand, logical group margin resolver",
        ),
        ({"logical_property_group": {"name": "margin"}}, "x: longhand, logical group margin"),
        ({"runtime_flag": "CSSFeature"}, "x: longhand, behind CSSFeature"),
    ],
)
def test_a_property_is_listed_with_what_it_is_and_its_flags(flags: dict[str, Any], line: str) -> None:
    assert listing.describe_property(_property("x", **flags)) == line


def test_a_field_without_flags_of_inheritance_is_listed_with_its_template_alone() -> None:
    # Blink's flags of inheritance are fields that have no is_independent of their own.
    assert listing.describe_field(_field("x", "primitive")) == "x: primitive"
    assert (
        listing.describe_field(_field("x", is_inherited=True, is_independent=True))
        == "x: keyword, inherited, independent"
    )


def test_the_listing_has_its_sections_in_order() -> None:
    model = _model(at_rule_descriptors=(AtRuleDescriptor("font-stretch", "font-width"), AtRuleDescriptor("src", "")))
    text = listing.write(model)["css_properties_listing.txt"]

    assert text == (
        "# Properties and aliases, in the order of their IDs\n"
        "color: longhand, inherited\n"
        "margin-top: longhand\n"
        "margin: shorthand of margin-top\n"
        "-webkit-margin-before: alias of margin-top\n"
        "# getComputedStyle(), in its order\n"
        "color\n"
        "margin-top\n"
        "# ComputedStyle's fields, by group\n"
        "/ color: external, inherited\n"
        "/box margin_top: external\n"
        "# Value keywords, in the order of their IDs\n"
        "inherit\n"
        "-internal-auto-base: UASheet\n"
        "-webkit-text: QuirksOrUASheet\n"
        "# Descriptors of at-rules\n"
        "font-stretch\n"
        "font-width: alias of font-stretch\n"
        "src\n"
        "# Media features\n"
        "width\n"
    )


@pytest.mark.parametrize(
    ("name", "written", "mode"),
    [
        ("inherit", None, None),
        ("-internal-auto-base", None, "UASheet"),
        ("-webkit-activelink", "QuirksOrUASheet", "QuirksOrUASheet"),
    ],
)
def test_only_the_user_agent_sheets_may_use_an_internal_keyword(
    name: str, written: str | None, mode: str | None
) -> None:
    assert keyword_mode(name, written) == mode


@pytest.mark.parametrize(("name", "written"), [("-internal-auto-base", "QuirksOrUASheet"), ("inherit", "UASheet")])
def test_a_keywords_mode_that_blinks_script_refuses_is_refused(name: str, written: str) -> None:
    with pytest.raises(UnhandledError, match=name):
        keyword_mode(name, written)


def test_a_descriptor_goes_by_each_of_its_names_and_the_id_of_its_property() -> None:
    longhands = [_property("font-stretch"), _property("color")]
    descriptors = (AtRuleDescriptor("font-stretch", "font-width"), AtRuleDescriptor("color", ""))

    table = property_writer.write(_model(longhands, at_rule_descriptors=descriptors))["css_property_table.cc"]

    assert (
        "constexpr CssPropertyNameEntry kDescriptorNames[] = {\n"
        '    {"color", CssPropertyId::kColor},\n'
        '    {"font-stretch", CssPropertyId::kFontStretch},\n'
        '    {"font-width", CssPropertyId::kFontStretch},\n'
        "};\n"
    ) in table


def test_a_descriptor_with_no_property_of_its_name_is_refused() -> None:
    with pytest.raises(UnhandledError, match=r"descriptor src: css_properties\.json5 has no property of the name"):
        property_writer.write(_model(at_rule_descriptors=(AtRuleDescriptor("src", ""),)))


def test_a_file_with_the_parameters_the_generator_knows_passes() -> None:
    check_names(Path("x.json5"), "parameters", ["a", "b"], ["b", "a"])


def test_a_file_with_a_parameter_the_generator_does_not_know_is_refused() -> None:
    with pytest.raises(UnhandledError, match=r"x\.json5 declares parameters that the generator does not know: c\."):
        check_names(Path("x.json5"), "parameters", ["a", "b", "c"], ["a", "b"])


def test_a_file_that_no_longer_declares_a_parameter_is_refused() -> None:
    with pytest.raises(UnhandledError, match="no longer declares parameters that the generator knows: b"):
        check_names(Path("x.json5"), "parameters", ["a"], ["a", "b"])


def test_every_data_file_has_its_known_parameters() -> None:
    assert set(KNOWN_PARAMETERS) == set(DataFiles.__dataclass_fields__) - {"runtime_enabled_features"}


def _writer(outputs: tuple[str, ...], written: dict[str, str]) -> Any:
    def write(_model: StyleModel) -> dict[str, str]:
        return written

    return SimpleNamespace(OUTPUTS=outputs, write=write)


def _read_model(_files: DataFiles, unparsed_properties: tuple[str, ...] = ()) -> StyleModel:
    enums = [
        _property(f"enum-{index}", field_template="keyword", type_name=type_name, keywords=["none"])
        for index, type_name in enumerate(enums_with_aliases())
    ]
    # The generator refuses the name of a property that Blink dropped.
    known = {*BY_HAND, *CONVERSIONS, *WITHOUT_VALUE} - {"color"}
    longhands = [
        _property("color", inherited=True),
        _property("margin-top"),
        *enums,
        *map(_property, sorted(known)),
    ]
    return replace(
        _model(longhands, unparsed_properties=unparsed_properties),
        computed_style=computed_style(),
        value_keywords=value_keywords(),
    )


def _outputs() -> list[str]:
    return [output for writer in main.WRITERS for output in writer.OUTPUTS]


def test_the_files_of_every_writer_are_written() -> None:
    files = main.write_files(_model(), (_writer(("a",), {"a": "1"}), _writer(("b",), {"b": "2"})))

    assert files == {"a": "1", "b": "2"}


def test_a_writer_that_writes_other_files_than_it_says_is_refused() -> None:
    with pytest.raises(UnhandledError, match=r"says it writes \['a'\] and writes \['b'\]"):
        main.write_files(_model(), (_writer(("a",), {"b": "1"}),))


def test_two_writers_of_one_file_are_refused() -> None:
    with pytest.raises(UnhandledError, match="two writers write a"):
        main.write_files(_model(), (_writer(("a",), {"a": "1"}), _writer(("a",), {"a": "2"})))


def _arguments(output_dir: Path, outputs: list[str]) -> list[str]:
    arguments: list[str] = []
    for field in DataFiles.__dataclass_fields__:
        arguments += [f"--{field.replace('_', '-')}", f"{field}.json5"]
    arguments += ["--output-dir", str(output_dir)]
    for output in outputs:
        arguments += ["--output", output]
    return arguments


def test_the_generator_writes_only_the_files_whose_content_changes(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setattr(main, "read_model", _read_model)
    unchanged = tmp_path / "css_properties_listing.txt"

    assert main.main(_arguments(tmp_path, _outputs())) == 0
    written = unchanged.stat().st_mtime_ns
    assert main.main(_arguments(tmp_path, _outputs())) == 0
    assert unchanged.stat().st_mtime_ns == written


def test_the_generator_refuses_outputs_that_gn_does_not_name(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    monkeypatch.setattr(main, "read_model", _read_model)

    assert main.main(_arguments(tmp_path, ["other.txt"])) == 1
    assert "update native/css/BUILD.gn" in capsys.readouterr().err
    assert not list(tmp_path.iterdir())


def test_a_response_file_names_the_properties_that_are_not_parsed(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    # GN writes the names into a response file, on one line.
    monkeypatch.setattr(main, "read_model", _read_model)
    response_file = tmp_path / "unparsed.rsp"
    response_file.write_text("--unparsed-property=-webkit-x --unparsed-property=color", encoding="utf-8")

    assert main.main([*_arguments(tmp_path, _outputs()), f"@{response_file}"]) == 1
    assert "names -webkit-x, color, for which Blink has no parser" in capsys.readouterr().err


def test_a_property_has_the_flags_of_its_parameters() -> None:
    property_ = _property("x", inherited=True, is_border=True, legacy_overlapping=True, is_logical=True)

    assert property_writer.property_flags(property_) == [
        "kProperty",
        "kInherited",
        "kLegacyOverlapping",
        "kBorder",
        "kOverlapping",
        "kLonghand",
        "kSurrogate",
    ]
    # A keyframe can set no such property: one that says how elements animate, or an internal one.
    animation = _property("x", effective_is_animation_affecting=True)
    assert "kAnimationAffecting" in property_writer.property_flags(animation)


@pytest.mark.parametrize(
    ("depend", "flag"),
    [(None, None), (True, "kPercentagesDependOnUsedValue"), (False, "kPercentagesDoNotDependOnUsedValue")],
)
def test_a_property_says_what_its_percentages_depend_on_only_if_it_knows(depend: bool | None, flag: str | None) -> None:
    flags = property_writer.property_flags(_property("x", percentages_depend_on_used_value=depend))

    assert [flag for flag in flags if flag.startswith("kPercentages")] == ([flag] if flag else [])


def test_the_ids_of_the_properties_are_blinks() -> None:
    header = property_writer.write(_model())["css_property_id.h"]

    assert "  kColor = 2,\n  kMarginTop = 3,\n  kMargin = 4,\n  kWebkitMarginBefore = 5,\n};" in header
    assert "kFirstCssPropertyId = 2;" in header
    assert "kLastCssPropertyId = 4;" in header
    assert "kLastUnresolvedCssPropertyId = 5;" in header


def test_the_table_of_the_properties_holds_what_is_not_the_default() -> None:
    group = {"name": _Name("margin"), "resolver_name": _Name("block-start")}
    longhands = [
        _property("color"),
        _property("margin-top", separator=",", runtime_flag="CSSFeature", logical_property_group=group),
    ]
    table = property_writer.write(_model(longhands))["css_property_table.cc"]

    assert (
        "    {\n"
        "        .id = CssPropertyId::kMarginTop,\n"
        '        .name = "margin-top",\n'
        '        .js_name = "marginTop",\n'
        "        .flags = CssProperty::kProperty | CssProperty::kLonghand,\n"
        "        .separator = ',',\n"
        "        .feature = RuntimeFeature::kCSSFeature,\n"
        "        .logical_group = CssLogicalGroup::kMargin,\n"
        "        .logical_resolver = CssLogicalResolver::kBlockStart,\n"
        "    },\n"
    ) in table
    assert "        .aliased = static_cast<CssPropertyId>(3),\n" in table


def test_a_property_whose_id_leaves_a_gap_is_refused() -> None:
    model = _model()
    model.properties.properties_including_aliases[-1].enum_value = 9

    with pytest.raises(UnhandledError, match="property -webkit-margin-before: its ID 9 leaves a gap"):
        property_writer.write(model)


def test_a_separator_that_css_does_not_know_is_refused() -> None:
    with pytest.raises(UnhandledError, match="property x: unknown separator ';'"):
        property_writer.write(_model([_property("x", separator=";"), _property("margin-top")]))


def _keywords(*keywords: ValueKeyword) -> dict[str, str]:
    model = _model()
    return keyword_writer.write(replace(model, value_keywords=keywords))


def test_the_value_keywords_keep_their_order_and_are_looked_up_by_name() -> None:
    files = _keywords(
        ValueKeyword("inherit", None, "kInherit"),
        ValueKeyword("ActiveText", "", "kActivetext"),
        ValueKeyword("-internal-x", "UASheet", "kInternalX"),
        ValueKeyword("-webkit-text", "QuirksOrUASheet", "kWebkitText"),
    )

    assert "  kInherit = 1,\n  kActivetext = 2,\n  kInternalX = 3,\n  kWebkitText = 4,\n};" in files["css_value_id.h"]
    source = files["css_value_id.cc"]
    assert (
        '    {"-internal-x", CssValueId::kInternalX},\n'
        '    {"-webkit-text", CssValueId::kWebkitText},\n'
        '    {"activetext", CssValueId::kActivetext},\n'
        '    {"inherit", CssValueId::kInherit},\n'
    ) in source
    assert "constexpr size_t kLongestName = 12;" in source
    assert (
        "    case CssValueId::kInternalX:\n      return IsUaSheetBehavior(mode);\n"
        "    case CssValueId::kWebkitText:\n"
        "      return IsUaSheetBehavior(mode) || IsQuirksModeBehavior(mode);\n"
        "    default:\n      return true;\n"
    ) in source


@pytest.mark.parametrize(
    ("keywords", "message"),
    [
        ((ValueKeyword("x", "Other", "kX"),), "does not handle the mode Other"),
        ((ValueKeyword("a", None, "kA"), ValueKeyword("A", None, "kA2")), "two keywords have this name"),
    ],
)
def test_a_value_keyword_that_the_generator_does_not_know_is_refused(
    keywords: tuple[ValueKeyword, ...], message: str
) -> None:
    with pytest.raises(UnhandledError, match=message):
        _keywords(*keywords)


def test_a_shorthand_has_a_list_of_longhands_for_each_set_of_features() -> None:
    longhands = [_property("a"), _property("b", runtime_flag="CSSFeature")]
    table = shorthand_writer.write(_model(longhands, [_property("s", longhands=["a", "b"])]))[
        "style_property_shorthand_table.cc"
    ]

    assert "kSLonghands0[] = {CssPropertyId::kA};" in table
    assert "kSLonghands1[] = {CssPropertyId::kA, CssPropertyId::kB};" in table
    assert "kSExpansions[] = {kSLonghands0, kSLonghands1};" in table
    assert "kSFeatures[] = {RuntimeFeature::kCSSFeature};" in table


def test_the_shorthands_of_a_longhand_are_in_the_preferred_order() -> None:
    # More longhands first, then a name without a hyphen, then -webkit- ones, then by name.
    names = [("-webkit-t", 1), ("b", 1), ("-epub-t", 1), ("a", 1), ("z", 2)]
    shorthands = [_property(name, longhands=["x"] * count) for name, count in names]

    assert [item.name.original for item in sorted(shorthands, key=shorthand_writer.preferred_order)] == [
        "z",
        "a",
        "b",
        "-webkit-t",
        "-epub-t",
    ]


def _parsers(unparsed_properties: tuple[str, ...] = ()) -> dict[str, str]:
    longhands = [
        _property("clip", property_methods=["ParseSingleValue"]),
        _property("color", parse_helper="ConsumeColor", runtime_flag="CSSFeature"),
        _property("float"),
        _property("margin-top", property_methods=["ParseSingleValue"]),
    ]
    shorthands = [
        _property("border", longhands=["clip"], property_methods=["ParseShorthand"], runtime_flag="CSSFeature"),
        _property("margin", longhands=["margin-top"], property_methods=["ParseShorthand"], runtime_flag="CSSFeature"),
    ]
    return parse_writer.write(_model(longhands, shorthands, unparsed_properties))


def test_each_property_with_a_parser_is_called_by_its_id() -> None:
    files = _parsers()
    header, table = files["css_property_parsers.h"], files["css_property_parsing_table.cc"]

    assert "scoped_refptr<const CssValue> ParseClip(" in header
    assert "bool ParseBorder(bool important," in header
    # One helper parses every color and another each margin, and the keyword fast path all of `float`.
    assert "ParseColor" not in header
    assert "ParseMargin" not in header
    assert "Float" not in header + table
    assert (
        "    case CssPropertyId::kClip:\n"
        "      return css_property_parsers::ParseClip(stream, context, local_context);\n"
        "    case CssPropertyId::kColor:\n"
        "      return css_parsing_utils::ConsumeColor(stream, context, local_context);\n"
        "    case CssPropertyId::kMarginTop:\n"
        "      return css_parsing_utils::ConsumeMargin(stream, context, local_context);\n"
        "    default:\n"
        "      return nullptr;\n"
    ) in table
    assert (
        "    case CssPropertyId::kBorder:\n"
        "      return css_property_parsers::ParseBorder(important, stream, context, local_context, properties);\n"
        "    case CssPropertyId::kMargin:\n"
        "      return css_parsing_utils::ConsumeShorthandVia4Longhands("
    ) in table


def test_a_property_that_is_left_out_has_no_parser() -> None:
    files = _parsers(("border", "color", "margin"))

    assert "ParseBorder(" not in files["css_property_parsers.h"]
    assert "ParseClip(" in files["css_property_parsers.h"]
    table = files["css_property_parsing_table.cc"]
    assert not re.search(r"k(Border|Color|Margin)\b", table)
    assert "kMarginTop" in table


@pytest.mark.parametrize(
    ("unparsed", "message"),
    [
        (("color", "color"), "properties.gni names color twice"),
        (("float",), "properties.gni names float, for which Blink has no parser of its own"),
        (("gone",), "properties.gni names gone, for which Blink has no parser of its own"),
        (("clip", "color"), "properties.gni names clip, which is behind no feature"),
    ],
)
def test_a_property_that_cannot_be_left_out_is_refused(unparsed: tuple[str, ...], message: str) -> None:
    with pytest.raises(UnhandledError, match=message):
        _parsers(unparsed)


def _typed_om_table(*properties: SimpleNamespace) -> str:
    return typed_om_writer.write(_model(list(properties)))["css_typed_om_table.cc"]


def test_the_types_and_keywords_of_the_typed_om_are_listed_by_property() -> None:
    table = _typed_om_table(
        _property("color", typedom_types=["Keyword"], keywords=["inherit"]),
        _property("margin-top", typedom_types=["Length", "Keyword"], typedom_keywords=["-webkit-text"], keywords=["x"]),
        _property("margin-left", typedom_types=["Length", "Keyword"], keywords=["-webkit-text"]),
        _property("width"),
    )

    assert (
        "    case CssPropertyId::kMarginTop:\n"
        "    case CssPropertyId::kMarginLeft:\n"
        "      return {CssTypedOmType::kLength, CssTypedOmType::kKeyword};\n"
        "    default:\n      return {};\n"
    ) in table
    assert "constexpr CssValueId kKeywords1[] = {\n    CssValueId::kWebkitText,\n};" in table
    assert (
        "    case CssPropertyId::kMarginTop:\n    case CssPropertyId::kMarginLeft:\n      return kKeywords1;\n"
    ) in table
    assert "kWidth" not in table


def test_a_property_that_takes_any_identifier_is_listed() -> None:
    table = _typed_om_table(
        _property("color"), _property("page", typedom_types=["Keyword"], typedom_custom_ident=True, keywords=[])
    )

    custom_idents = table[table.index("bool TakesCustomIdentInTypedOm") :]
    assert "    case CssPropertyId::kPage:\n      return true;\n    default:\n      return false;\n" in custom_idents
    assert "kColor" not in custom_idents


@pytest.mark.parametrize(
    ("flags", "message"),
    [
        ({"typedom_types": ["Resolution"]}, "property x: unknown Typed OM type Resolution"),
        ({"typedom_types": ["Keyword"], "keywords": ["other"]}, "property x: unknown keyword other"),
    ],
)
def test_what_the_typed_om_does_not_know_is_refused(flags: dict[str, Any], message: str) -> None:
    with pytest.raises(UnhandledError, match=message):
        _typed_om_table(_property("x", **flags))


def _shared_parser_properties() -> list[SimpleNamespace]:
    longhands = [_property(name, property_methods=["ParseSingleValue"]) for name in SHARED_LONGHAND_PARSERS]
    shorthands = [
        _property(name, longhands=["x"], property_methods=["ParseShorthand"]) for name in SHARED_SHORTHAND_PARSERS
    ]
    return longhands + shorthands


def test_each_shared_parser_stands_for_one_of_blinks() -> None:
    check_shared_parsers(_shared_parser_properties())


@pytest.mark.parametrize(
    ("name", "changes"),
    [
        ("margin-top", {"property_methods": []}),
        ("margin-top", {"parse_helper": "ConsumeMargin"}),
        ("margin-top", {"longhands": ["x"]}),
        ("margin", {"longhands": []}),
    ],
)
def test_a_shared_parser_that_blink_no_longer_has_is_refused(name: str, changes: dict[str, Any]) -> None:
    properties = _shared_parser_properties()
    vars(next(item for item in properties if item.name.original == name)).update(changes)

    with pytest.raises(UnhandledError, match=f"shared_parsers.py names {name}, for which Blink has no such parser"):
        check_shared_parsers(properties)


def test_the_keyword_fast_path_lists_the_same_properties_twice() -> None:
    # One switch says which properties the fast path handles, and the other which keywords each of them takes.
    source = (CSS / "css_parser_fast_paths.cc").read_text(encoding="utf-8")

    def cases(function: str) -> list[str]:
        body = source[source.index(f"\nbool {function}(") :]
        return re.findall(r"^ +case (CssPropertyId::k\w+):", body[: body.index("\n}\n")], re.MULTILINE)

    handled = cases("IsHandledByKeywordFastPath")
    assert len(handled) == len(set(handled))
    assert sorted(cases("IsValidKeywordPropertyAndValue")) == sorted(handled)


def test_gn_passes_every_data_file_in_the_order_of_the_model() -> None:
    # native/css/BUILD.gn names each file with the flag that the generator's command line takes for it.
    build = (CSS / "BUILD.gn").read_text(encoding="utf-8")
    flags = re.findall(r'^\s+"([a-z-]+)",\n\s+"\$_blink/', build, re.MULTILINE)

    assert flags == [field.replace("_", "-") for field in DataFiles.__dataclass_fields__]


def test_the_pydeps_name_every_module_of_the_generator() -> None:
    # GN writes the tables again when a file that the .pydeps names changes.
    path = CSS / "generate_style.pydeps"
    lines = [line for line in path.read_text(encoding="utf-8").splitlines() if not line.startswith("#")]
    named = {(path.parent / line).resolve() for line in lines if not line.startswith("../../")}
    modules = {module.resolve() for module in (CSS / "style_generator").glob("*.py")}

    assert modules | {(CSS / "generate_style.py").resolve()} <= named
