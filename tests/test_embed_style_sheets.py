"""native/style/embed_style_sheets.py, which puts Chrome's user agent style sheets into the Page program."""

import base64
from pathlib import Path

import pytest

from native.style import embed_style_sheets
from native.style.embed_style_sheets import StyleSheetError


@pytest.mark.parametrize(
    ("file_name", "name"),
    [
        ("html.css", "kHtmlSheet"),
        ("json-document.css", "kJsonDocumentSheet"),
        ("input_multiple_fields.css", "kInputMultipleFieldsSheet"),
    ],
)
def test_a_constant_is_named_after_its_file(file_name: str, name: str) -> None:
    assert embed_style_sheets.constant_name(file_name) == name


def test_icons_become_data_urls() -> None:
    icons = {"a.svg": b"<svg/>", "b.svg": b"<svg></svg>"}
    a, b = (f"url(data:image/svg+xml;base64,{base64.b64encode(icons[name]).decode()})" for name in icons)

    text = embed_style_sheets.with_icons("p { x: light-dark(url(images/a.svg), url('images/b.svg')) }", icons)

    assert text == f"p {{ x: light-dark({a}, {b}) }}"


@pytest.mark.parametrize(
    "text",
    [
        "@namespace url(http://www.w3.org/1998/Math/MathML);",
        '@namespace "http://www.w3.org/1999/xhtml";',
        "p { content: url(data:image/svg+xml,%3Csvg%3E) }",
        'p { content: url("data:image/svg+xml,%3Csvg%3E") }',
    ],
)
def test_other_urls_stay_as_they_are(text: str) -> None:
    assert embed_style_sheets.with_icons(text, {}) == text


def test_an_icon_that_is_not_given_is_an_error() -> None:
    with pytest.raises(StyleSheetError, match=r"images/a\.svg"):
        embed_style_sheets.with_icons("p { x: url(images/a.svg) }", {"b.svg": b""})


@pytest.mark.parametrize("text", ['p { content: ")css" }', "p { content: '\N{BULLET}' }"])
def test_a_text_that_would_not_go_into_the_source_is_an_error(text: str) -> None:
    with pytest.raises(StyleSheetError):
        embed_style_sheets.definition("a.css", text)


def test_the_source_has_each_sheet(tmp_path: Path) -> None:
    (tmp_path / "a.svg").write_bytes(b"<svg/>")
    (tmp_path / "x-y.css").write_text("p { x: url(a.svg) }\n", encoding="utf-8")
    (tmp_path / "z.css").write_text("q {}\n", encoding="utf-8")
    output = tmp_path / "texts.cc"
    sheets = [str(tmp_path / name) for name in ("x-y.css", "z.css")]
    options = ["--header=mitto/a.h", f"--output={output}", "--icons", str(tmp_path / "a.svg"), "--"]

    assert embed_style_sheets.main([*options, *sheets]) == 0

    assert output.read_text(encoding="utf-8") == (
        "// Written by embed_style_sheets.py.\n\n"
        '#include "mitto/a.h"\n\n'
        "namespace mitto {\n\n"
        'const char kXYSheet[] = R"css(p { x: url(data:image/svg+xml;base64,PHN2Zy8+) }\n)css";\n\n'
        'const char kZSheet[] = R"css(q {}\n)css";\n\n'
        "}  // namespace mitto\n"
    )


def test_the_error_names_the_sheet(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    sheet = tmp_path / "a.css"
    sheet.write_text("p { x: url(b.svg) }", encoding="utf-8")

    assert embed_style_sheets.main(["--header=a.h", f"--output={tmp_path / 'a.cc'}", str(sheet)]) == 1

    assert f"{sheet}: it names b.svg" in capsys.readouterr().err
