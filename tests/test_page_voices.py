"""Tests of the voices that a page finds in speechSynthesis (#981).

tests/data/voices.json has the name, the language, localService and default of each, as Chrome 159 listed them on
GitHub's Windows Server 2022, Windows Server 2025 and Windows 11 on 2027-01-02. What the arrays are and what a removed
frame keeps is what Chrome 157 on macOS gave, with the voices of macOS. docs/runtime.md, "Voices", says more.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_VOICES = json.loads((Path(__file__).parent / "data" / "voices.json").read_text("utf-8"))

# What a window's voices are at the first look, in the microtask after it and at each voiceschanged of the next 200 ms.
_WATCH = """(async (view) => {
    const list = () => view.speechSynthesis.getVoices();
    const seen = [list().length];
    view.speechSynthesis.onvoiceschanged = (event) => {
        seen.push(
            [event.constructor.name, event.bubbles, event.cancelable, event.isTrusted],
            list().map((voice) => [voice.name, voice.lang, voice.localService, voice.default]),
            list().every((voice) => voice.voiceURI === voice.name),
        );
    };
    await null;
    seen.push(list().length);
    await new Promise((resolve) => setTimeout(resolve, 200));
    return seen;
})"""

_SEEN = [0, 0, ["Event", False, False, True], _VOICES, True]


@pytest.fixture
def page(native_library: Any) -> Iterator[Page]:
    """Return a Page on a server of 127.0.0.1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        RecordingServer() as server,
        mitto.Session(machine=mitto.Machine.draw(seed=1)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page


def test_a_page_and_its_frame_each_get_chrome_s_voices_at_once(page: Page) -> None:
    assert page.evaluate(f"{_WATCH}(window)") == _SEEN
    in_frame = f"{_WATCH}(document.documentElement.appendChild(document.createElement('iframe')).contentWindow)"
    assert page.evaluate(in_frame) == _SEEN
    assert page.known_gaps == []


def test_each_list_is_a_new_array_of_the_same_voices(page: Page) -> None:
    script = """(async () => {
        const {speechSynthesis} = window;
        await new Promise((resolve) => speechSynthesis.addEventListener('voiceschanged', resolve));
        const [one, other] = [speechSynthesis.getVoices(), speechSynthesis.getVoices()];
        one.length = 1;
        return [
            speechSynthesis === window.speechSynthesis, one === other, one[0] === other[0], Object.isFrozen(other),
            speechSynthesis.getVoices().length, String(other[0]),
        ];
    })()"""
    answer = page.evaluate(script, timeout=TIMEOUT_SECONDS)
    assert answer == [True, False, True, False, len(_VOICES), "[object SpeechSynthesisVoice]"]


def test_a_removed_frame_keeps_its_voices_and_gets_none_anew(page: Page) -> None:
    script = """(async () => {
        const frame = () => document.documentElement.appendChild(document.createElement('iframe'));
        const [known, asked, silent] = [frame(), frame(), frame()];
        const before = known.contentWindow.speechSynthesis;
        await new Promise((resolve) => before.addEventListener('voiceschanged', resolve));
        const windows = [asked.contentWindow, silent.contentWindow];
        const pending = windows[0].speechSynthesis;
        [known, asked, silent].forEach((gone) => gone.remove());
        const late = windows[1].speechSynthesis;
        await new Promise((resolve) => setTimeout(resolve, 200));
        return [before, pending, late].map((synthesis) => synthesis && synthesis.getVoices().length);
    })()"""
    assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == [len(_VOICES), 0, 0]
