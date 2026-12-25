"""What Chrome is asked about the font files of tools/fonts/loaded.py, and the run that asks it.

Each section is a list of cases for one function of tools/fonts/measure.html. A run opens that page from its file, with
no server, and gives it the fonts as `data:` URLs. Only numbers of our own fonts leave the machine: of Windows' fonts it
asks alone whether two texts are as wide as each other.
"""

import base64
import tempfile
from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path
from typing import Any

from tools.fonts import chrome

__all__ = ["FACES", "SCALES", "TIMES", "Section", "face_rules", "family", "measure_loaded", "sections"]

type Font = dict[str, Any]
type Section = tuple[str, list[Any]]

SCALES = (1.0, 1.25, 1.5, 2.0)
# Each scale's run is made anew this often, as an answer counts only if it comes again.
TIMES = 2

# At which a glyph is as many pixels wide as its font says units.
UNITS_SIZE = 1000
# Most are no whole number of 1/64 of a pixel, to which some of the rules cut a size.
SIZES = (9, 10, 11, 12, 13.1, 14.57, 16, 18.77, 20.43, 24, 33.3, 100)
_FEW_SIZES = (13.1, 16, 33.3, 100)

_EVERY_WEIGHT = {"font-weight": "1 1000", "font-stretch": "50% 200%", "font-style": "oblique -20deg 20deg"}
_OVERRIDES = {"ascent-override": "80%", "descent-override": "31.3%", "line-gap-override": "14.7%"}

# The faces of the page's rules: the font file of each and its other descriptors.
FACES: Mapping[str, tuple[str, Mapping[str, str]]] = {
    **{
        name: (name, {})
        for name in (
            "plain", "typo", "heights", "zeros", "cff", "hinted", "variable", "variable-plain", "avar2",
            "avar2-hinted", "cff2", "colr0", "colr1", "cbdt", "sbix", "cjk",
        )
    },
    "variable-ranges": ("variable", _EVERY_WEIGHT),
    "variable-settings": ("variable", {**_EVERY_WEIGHT, "font-variation-settings": '"wght" 600, "opsz" 30'}),
    "plain-ascent": ("plain", {"ascent-override": "80%"}),
    "plain-descent": ("plain", {"descent-override": "31.3%"}),
    "plain-gap": ("plain", {"line-gap-override": "14.7%"}),
    "plain-overrides": ("plain", _OVERRIDES),
    "plain-sized": ("plain", {"size-adjust": "87.7%"}),
    "plain-sized-overrides": ("plain", {"size-adjust": "87.7%", **_OVERRIDES}),
    "cff2-sized-overrides": ("cff2", {"size-adjust": "87.7%", **_OVERRIDES}),
    # Neither has the digit 0 or an ideograph.
    "plain-letters": ("plain", {"unicode-range": "U+61-7A"}),
    # It has the digit alone.
    "plain-latin": ("plain", {"unicode-range": "U+20-7F"}),
}  # fmt: skip

_FONTS = tuple(name for name, (file, descriptors) in FACES.items() if name == file and not descriptors)
# The last is long enough to show a size that is cut to 1/64 of a pixel.
_LETTERS = ("H", "x", "O", "o", "0", "a", " ", "Hx0 aOo", "x" * 50)
# Of these the wide font has no round ones.
_LETTERS_OF = {"cjk": ("H", "x", "0", "a", " ", "Hx0 a", "x" * 50)}


def family(name: str) -> str:
    """The family that a page's rules give the face `name`."""
    return f"mitto {name}"


def face_rules(fonts: Path) -> str:
    """The `@font-face` rules of `FACES`, with the files of the folder `fonts` in them."""
    out: list[str] = []
    for name, (file, descriptors) in FACES.items():
        data = base64.b64encode((fonts / f"{file}.ttf").read_bytes()).decode("ascii")
        lines = "".join(f" {descriptor}: {value};" for descriptor, value in descriptors.items())
        out.append(f'@font-face {{ font-family: "{family(name)}"; src: url("data:font/ttf;base64,{data}");{lines} }}\n')
    return "".join(out)


def _font(names: str | Iterable[str], size: float, css: Mapping[str, str] | None = None, **more: object) -> Font:
    """A font of measure.html, by faces of `FACES` or, for any other name, by a family of the machine."""
    each = [names] if isinstance(names, str) else list(names)
    font: Font = {"family": [family(name) if name in FACES else name for name in each], "size": size, **more}
    return {**font, "css": dict(css)} if css else font


def _on_axes() -> list[Any]:
    """Where on each axis the style, the rule and the settings put a font, by the glyph that shows the axis."""
    settings = (
        '"wght" 500', '"wght" 500, "wght" 650', '"wght" 650, "wght" 500', '"wght" 1', '"wght" 5000', '"ital" 1',
        '"ital" 0.3', '"slnt" -6', '"slnt" 6', '"opsz" 20', '"opsz" 1', '"opsz" 100', '"wdth" 80', '"WGHT" 500',
    )  # fmt: skip
    styles: list[dict[str, Any]] = [
        {},
        *({"weight": weight} for weight in (100, 399, 400, 475, 550, 625, 700, 900)),
        *({"stretch": stretch} for stretch in (50, 75, 80, 87.5, 100, 125)),
        *(
            {"style": style}
            for style in ("italic", "oblique", "oblique 5deg", "oblique 12deg", "oblique 20deg", "oblique -10deg")
        ),
        *({"css": {"font-variation-settings": value}} for value in settings),
        {"weight": 700, "stretch": 80, "css": {"font-variation-settings": '"wght" 500, "wdth" 90'}},
        {"css": {"font-optical-sizing": "none"}},
        {"style": "italic", "css": {"font-synthesis": "none"}},
    ]
    return [
        [{**_font(face, UNITS_SIZE), **style}, text]
        for face in ("variable", "variable-ranges", "variable-settings")
        for style in styles
        for text in "abcis"
    ]


def _trims() -> list[Any]:
    """Texts that `text-spacing-trim` makes shorter where the ink of two characters leaves room."""
    texts = (
        "\u6c34\uff09\uff08\u6c34", "\u6c34\u3002\uff08\u6c34", "\u6c34\u3001\uff09\u6c34", "\u6c34\uff0c\uff08\u6c34",
        "\u6c34\uff0e\uff09\u6c34", "\u6c34\uff1a\uff08\u6c34", "\u6c34\uff1b\uff08\u6c34", "\u6c34\uff09\uff1a\u6c34",
        "\u6c34\u201d\uff08\u6c34", "\u6c34\uff08\u201c\u6c34", "\u6c34\u2018\u201c\u6c34",
    )  # fmt: skip
    sizes = (*range(6, 33), 36, 40, 48, 64, 100)
    return [
        [_font("cjk", size, css, lang="ja"), text]
        for size in sizes
        for css in ({"text-spacing-trim": "normal"}, {"text-spacing-trim": "space-all"})
        if size in (16, 100) or css["text-spacing-trim"] == "normal"
        for text in texts
    ]


# From sizes at which an outline is thinner than a pixel to those at which Skia measures one of 64 px in its place, which
# begin above 256 px, or above 248 px where Blink slants the text.
_INK_SIZES = (
    1, 2, 3, 4, 5, 6, 8, 9, 11, 13.1, 14.57, 16, 18.77, 20, 20.43, 24, 33.3, 48, 64, 100, 200, 248, 250, 256, 260, 400,
)  # fmt: skip
# How Blink draws a font as it is, slanted, and bold.
_INK_STYLES: tuple[dict[str, Any], ...] = ({}, {"style": "italic"}, {"weight": 700})
_INK_LETTERS = "HxOo0abcis \u6c34"
_INK_LETTERS_OF = {"cjk": "Hx0a \u6c34\u2018\u2019\u201c\u201d\u3001\u3002\uff08\uff09\uff0c\uff0e\uff1a\uff1b"}


def _inks() -> list[Any]:
    """Each glyph by itself, as the ink of a longer text is that of all its glyphs."""
    return [
        [{**_font(face, size), **style}, text]
        for face in _FONTS
        for size in _INK_SIZES
        for style in _INK_STYLES
        for text in _INK_LETTERS_OF.get(face, _INK_LETTERS)
    ]


def _upright(cases: Iterable[Any]) -> list[Any]:
    return [[{**font, "orientation": "upright"}, text] for font, text in cases]


# Lists whose first face lacks what `ch` or `ic` goes by, or has a size of its own. One face of each has the space, as
# Chrome takes a list's units and lines from the first that has it, and else from a font of the machine.
_LISTS = (
    ("plain",),
    ("typo",),
    ("plain-letters", "typo"),
    ("typo", "plain-letters"),
    ("plain-latin", "cjk"),
    ("plain-letters", "cjk", "typo"),
    ("plain-sized",),
    ("plain-overrides",),
    ("cff2",),
    ("colr1",),
)
_ADJUSTS = (
    "none", "0.6", "ex-height 0.4", "cap-height 0.5", "ch-width 0.5", "ic-width 0.9", "ic-height 1.1", "from-font",
    "cap-height from-font", "ch-width from-font",
)  # fmt: skip
# The generic families, whose fonts are the settings', and two families of the machine by name.
_MACHINE = ("serif", "sans-serif", "monospace", "cursive", "fantasy", "system-ui", "math", "Arial", "Times New Roman")
# How high an x is in the plain font.
_PLAIN_ASPECT = 0.463


def _families_of_the_machine() -> list[Any]:
    """Whether a family after a page's own is resized by its own letters, by the page's or not at all, in this order."""
    adjust, size, text = 0.6, 100, "mnuvwMNUVW"
    css = {"font-size-adjust": str(adjust)}
    return [
        [[_font(["plain", name], size, css), text], [other, text]]
        for name in _MACHINE
        for other in (_font(name, size, css), _font(name, size * adjust / _PLAIN_ASPECT), _font(name, size))
    ]


def sections() -> dict[str, Section]:
    """Each section's function of measure.html and the cases it is called with."""
    adjusted = [
        _font(names, size, {"font-size-adjust": adjust})
        for names in _LISTS
        for adjust in _ADJUSTS
        for size in _FEW_SIZES
    ]
    weights = [
        _font(face, UNITS_SIZE, weight=weight)
        for face in ("variable", "variable-plain", "avar2", "cff2")
        for weight in (400, 437.5, 475, 550, 625, 700)
    ]
    made_up = [
        {**_font(face, size), **style}
        for face in ("plain", "cff", "cff2", "avar2")
        for size in (16, 33.3, UNITS_SIZE)
        for style in ({}, {"weight": 700}, {"style": "italic"}, {"weight": 700, "style": "italic"})
    ]
    overridden = [
        _font(name, size)
        for name, (_, descriptors) in FACES.items()
        if name.endswith(("sized", "ascent", "descent", "gap", "overrides")) and descriptors
        for size in (*SIZES, UNITS_SIZE)
    ]
    upright = [
        [_font(face, size, orientation=orientation), text]
        for face in ("plain", "cff", "colr0", "cff2", "cjk")
        for size in (*_FEW_SIZES, UNITS_SIZE)
        for orientation in ("mixed", "upright")
        for text in ("H", "a", "0", "\u6c34", "\u6c34Ha\u6c34")
    ]
    every_font = [_font(face, size) for face in _FONTS for size in (*SIZES, UNITS_SIZE)]

    def lines(fonts: list[Font]) -> list[Any]:
        # Each face has an x. A letter that it lacks would bring a font of the machine into the line.
        return [{**font, "text": "x"} for font in fonts]

    return {
        "widths": (
            "widths",
            [
                [_font(face, size), text]
                for face in _FONTS
                for size in (*SIZES, UNITS_SIZE)
                for text in _LETTERS_OF.get(face, _LETTERS)
            ],
        ),
        "metrics": ("metrics", lines(every_font)),
        "fields": ("fields", every_font),
        "upright": ("heights", upright),
        "weights": ("widths", [[font, text] for font in weights for text in "HxOo0 a"]),
        "weights-metrics": ("metrics", lines(weights)),
        "axes": ("widths", _on_axes()),
        "optical": (
            "widths",
            [
                [_font(face, size, {"font-optical-sizing": sizing}), "cccc"]
                for face in ("variable", "variable-settings")
                for size in (6, 8, 11, 16, 24, 33.3, 48, 72, 80)
                for sizing in ("auto", "none")
            ],
        ),
        "made-up": ("widths", [[font, text] for font in made_up for text in ("H", "a", "a\u0301", "a\ue000")]),
        "trims": ("widths", _trims()),
        "trims-upright": ("heights", _upright(_trims())),
        "overrides": ("widths", [[font, "Hx0 aOo"] for font in overridden]),
        "overrides-metrics": ("metrics", lines(overridden)),
        "adjusted": ("widths", [[font, "a0\u6c34"] for font in adjusted]),
        "adjusted-metrics": ("metrics", lines(adjusted)),
        "adjusted-shifts": ("shifts", adjusted),
        "inks": ("inks", _inks()),
        "families": ("same", _families_of_the_machine()),
    }


def _answers(page: chrome.DevTools, section: Section) -> list[Any]:
    function, cases = section
    return chrome.answers_of(page, function, cases)


def measure_loaded(
    executable: Path, fonts: Path, out: Path, scales: Sequence[float] = SCALES, times: int = TIMES
) -> None:
    """Writes each scale's and each time's answers of Chrome into a folder of its own in `out`, one file a section."""
    rules = face_rules(fonts)
    for time in range(1, times + 1):
        for scale in scales:
            folder = out / f"{scale:g}-{time}"
            folder.mkdir(parents=True, exist_ok=True)

            def work(page: chrome.DevTools, folder: Path = folder) -> None:
                chrome.write_section(folder, "browser", lambda: page.call("Browser.getVersion")["product"])
                chrome.write_section(folder, "ratio", lambda: page.run("devicePixelRatio"))
                faces = page.probe("faces", rules)
                if refused := [name for name, status in faces.items() if status != "loaded"]:
                    raise RuntimeError(f"Chrome did not load {refused}, whose lengths would be those of other fonts")
                chrome.write_section(folder, "faces", lambda: faces)
                for name, section in sections().items():
                    chrome.write_section(folder, name, lambda section=section: _answers(page, section))

            # In `out`, so that whatever Windows still holds of it goes with that folder.
            with tempfile.TemporaryDirectory(prefix="profile-", dir=out, ignore_cleanup_errors=True) as profile:
                chrome.with_page_file(executable, Path(profile), chrome.measuring_switches(scale), work)
