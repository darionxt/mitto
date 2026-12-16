"""Tests of the Runtime's style generator, in native/css, on objects made here in the shape of Blink's model.

These need neither Blink's scripts nor a build. The build runs the generator over the Engine Release's CSS data, and
fails if a json5 file declares a parameter that the generator does not know.
"""

import re
from pathlib import Path
from types import SimpleNamespace
from typing import Any

import pytest
from style_generator import listing, main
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

CSS = Path(__file__).resolve().parents[1] / "native" / "css"


def _name(name: str) -> SimpleNamespace:
    return SimpleNamespace(original=name)


def _property(name: str, **flags: Any) -> SimpleNamespace:
    defaults: dict[str, Any] = {
        "alias_for": None,
        "longhands": [],
        "inherited": False,
        "is_property": True,
        "is_descriptor": False,
        "alternative_of": None,
        "surrogate_for": None,
        "visited_property_for": None,
        "logical_property_group": None,
        "runtime_flag": None,
    }
    return SimpleNamespace(name=_name(name), **(defaults | flags))


def _field(name: str, template: str = "keyword", **flags: bool) -> SimpleNamespace:
    return SimpleNamespace(name=name, field_template=template, **flags)


def _group(name: str | None, fields: list[SimpleNamespace], subgroups: list[SimpleNamespace]) -> SimpleNamespace:
    return SimpleNamespace(name=name, fields=fields, subgroups=subgroups)


def _model() -> StyleModel:
    color = _property("color", inherited=True)
    margin_top = _property("margin-top")
    margin = _property("margin", longhands=[margin_top])
    alias = _property("-webkit-margin-before", alias_for=margin_top)
    root = _group(
        None,
        [_field("color", "external", is_inherited=True)],
        [_group("box", [_field("margin_top", "external")], [])],
    )
    return StyleModel(
        properties=SimpleNamespace(
            properties_including_aliases=[color, margin_top, margin, alias], computable=[color, margin_top]
        ),
        computed_style=SimpleNamespace(_root_group=root),
        value_keywords=(ValueKeyword("inherit", None), ValueKeyword("-internal-auto-base", "UASheet")),
        at_rule_descriptors=(AtRuleDescriptor("font-stretch", "font-width"), AtRuleDescriptor("src", "")),
        media_features=("width",),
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
    text = listing.write(_model())["css_properties_listing.txt"]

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


def _read_model(_files: DataFiles) -> StyleModel:
    return _model()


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

    assert main.main(_arguments(tmp_path, ["css_properties_listing.txt"])) == 0
    written = unchanged.stat().st_mtime_ns
    assert main.main(_arguments(tmp_path, ["css_properties_listing.txt"])) == 0
    assert unchanged.stat().st_mtime_ns == written


def test_the_generator_refuses_outputs_that_gn_does_not_name(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    monkeypatch.setattr(main, "read_model", _read_model)

    assert main.main(_arguments(tmp_path, ["other.txt"])) == 1
    assert "update native/css/BUILD.gn" in capsys.readouterr().err
    assert not list(tmp_path.iterdir())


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
