"""A label's activation of its control in the Page program, as Chrome 157 gives it.

tests/label_activation_cases.js runs on the markup of tests/data/label_activation_page.html, and each case's value is
compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/label_activation_cases.json: the click that a label's click fires at its control and what it takes from the
label's click, the clicks inside interactive content and at disabled controls that a label leaves alone, and labels
inside links and summaries, nested labels, and labels of buttons, form-associated custom elements and reference
targets. Chrome for Testing gave the same record with --disable-blink-features=CleanUpActivationBehavior, under which
a label always has activation behaviour and a link follows from its click's default handler, so the Page runs the cases
in both ways. The interactive content check without LabelInteractiveContentCheckBeforeHandler, and a login element
with LoginElement, are tested apart. docs/runtime.md, "Forms", says what a Page does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "label_activation_cases.js"
_PAGE = (_TESTS / "data" / "label_activation_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "label_activation_cases.json").read_text(encoding="utf-8")
)["cases"]
_LEGACY_FLAG = "--disable-blink-features=CleanUpActivationBehavior"


@pytest.fixture(scope="module", params=[(), (_LEGACY_FLAG,)], ids=["clean-up", "legacy"])
def cases(request: pytest.FixtureRequest) -> dict[str, str]:
    """Return what each case gave in the Page program, with the flags of the parameter, or skip without a program."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    flags: tuple[str, ...] = request.param
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, *flags, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    page_cases: dict[str, str] = json.loads(result.stdout)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_label_activation_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def _run_program(script: str, *flags: str) -> str:
    """Return what `script` gave in the Page program on an empty page, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, *flags, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


# An img with usemap that its click's listener takes out of its label, and a login element in a label: what Chrome for
# Testing 157.0.8103.79 gave for this script, twice with each set of flags. With
# LabelInteractiveContentCheckBeforeHandler, as Chrome 157 has it, the click's path decides, and without it the
# image's place once the listeners have run; a login element, an HTMLLoginElement only with LoginElement, is
# interactive content.
_INTERACTIVE = """(() => {
  document.body.innerHTML = "<label><input type=checkbox id=c><img id=i usemap='#m'></label>" +
    "<label><input type=checkbox id=d><login id=g>x</login></label>";
  const img = document.getElementById("i");
  img.addEventListener("click", () => img.remove(), { once: true });
  img.click();
  const login = document.getElementById("g");
  login.click();
  const result = [document.getElementById("c").checked, login.constructor.name, document.getElementById("d").checked];
  document.body.textContent = "";
  return JSON.stringify(result);
})()"""

_INTERACTIVE_IN_CHROME: dict[tuple[str, ...], list[bool | str]] = {
    (): [False, "HTMLUnknownElement", True],
    ("--disable-blink-features=LabelInteractiveContentCheckBeforeHandler",): [True, "HTMLUnknownElement", True],
    ("--enable-blink-features=LoginElement",): [False, "HTMLLoginElement", False],
}


@pytest.mark.parametrize("flags", list(_INTERACTIVE_IN_CHROME))
def test_interactive_content_follows_the_features(flags: tuple[str, ...]) -> None:
    assert json.loads(_run_program(_INTERACTIVE, *flags)) == _INTERACTIVE_IN_CHROME[flags]
