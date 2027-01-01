"""Tests of the types of media that a page asks whether Chrome plays or records, in Pages that a Session opened.

tests/data/media_type_cases.json holds 1,906 types, each container of a list with each codecs parameter of another and
some types on their own, and those of them to which canPlayType(), MediaSource.isTypeSupported() and
MediaRecorder.isTypeSupported() said yes. Chrome 159 gave those answers on GitHub's Windows Server 2025 and Windows 11,
which have no GPU, and Chrome 157 on macOS without a GPU gave the same, but for HEVC in MediaRecorder, which the Mac
encodes. Only the Mac's Chrome was asked for 36 more, which are written oddly: in capitals, with spaces, two codecs
parameters, a null or characters beyond ASCII. native/test/media has the rules on their own, with Chromium's cases.

Two answers depend on the Machine:

- xHE-AAC, "mp4a.40.42", is the one codec that the same Chrome lacked on Windows Server 2022, which is older than
  Windows 11. That it came with Windows 11 22H2, and not with 21H2, is Chromium's source alone.
- HEVC needs a GPU that decodes it. Its types are those that Chrome 157 plays on a Mac with a GPU and not without one,
  as GitHub's Windows computers have none, and Chromium's source has the same profiles for Windows.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._machine import GpuVendor
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_CASES: dict[str, Any] = json.loads((Path(__file__).parent / "data" / "media_type_cases.json").read_text("utf-8"))
_XHE_AAC = "mp4a.40.42"
# Gives each of the types to which Chrome says yes, with its answer, in a page or a worker.
_ANSWERS = """
  const answers = (types, ask) => Object.fromEntries(types.map((type) => [type, ask(type)]).filter(([, yes]) => yes));
"""
_IN_A_PAGE = (
    "((types) => {"
    + _ANSWERS
    + """
      return {
        audio: answers(types, (type) => document.createElement('audio').canPlayType(type)),
        video: answers(types, (type) => document.createElement('video').canPlayType(type)),
        mediaSource: answers(types, (type) => MediaSource.isTypeSupported(type)),
        mediaRecorder: answers(types, (type) => MediaRecorder.isTypeSupported(type)),
      };
    })"""
)
_IN_A_WORKER = (
    "((types) => new Promise((resolve, reject) => {\n  const source = `"
    + _ANSWERS
    + """
        onmessage = ({data}) => postMessage({
          mediaSource: answers(data, (type) => MediaSource.isTypeSupported(type)),
          mediaRecorder: typeof MediaRecorder,
        });`;
      const worker = new Worker(URL.createObjectURL(new Blob([source])));
      worker.onmessage = ({data}) => resolve(data);
      worker.onerror = (event) => reject(event.message);
      worker.postMessage(types);
    }))"""
)


@pytest.fixture(scope="module")
def types() -> list[str]:
    """Return every type that the cases ask for."""
    asked = _CASES["asked"]
    combined = [f'{container}; codecs="{codecs}"' for container in asked["containers"] for codecs in asked["codecs"]]
    return asked["bare"] + combined + asked["written_oddly"]


@pytest.fixture
def server(native_library: Any) -> Iterator[RecordingServer]:
    """Return a server on 127.0.0.1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as page_server:
        yield page_server


def _evaluate(page: Page, script: str, types: list[str]) -> dict[str, Any]:
    return page.evaluate(f"{script}({json.dumps(types)})", timeout=TIMEOUT_SECONDS)


@pytest.mark.parametrize(
    ("platform_version", "gpu", "xhe_aac", "hevc"),
    [
        ("10.0.0", ("Intel", 0x0166, "Intel(R) HD Graphics 4000"), False, False),
        ("14.0.0", ("NVIDIA", 0x2F04, "NVIDIA GeForce RTX 5070"), False, True),
        ("15.0.0", ("Intel", 0x0166, "Intel(R) HD Graphics 4000"), True, False),
        ("19.0.0", ("NVIDIA", 0x2F04, "NVIDIA GeForce RTX 5070"), True, True),
    ],
    ids=["windows-10", "windows-11-21h2-hevc", "windows-11-22h2", "windows-11-24h2-hevc"],
)
def test_the_types_that_a_page_plays_and_records_are_chrome_s(
    server: RecordingServer,
    types: list[str],
    platform_version: str,
    gpu: tuple[GpuVendor, int, str],
    xhe_aac: bool,
    hevc: bool,
) -> None:
    def on_this_machine(api: str, recorded: list[str]) -> set[str]:
        # For MPEG-2 TS, MediaSource takes any AAC without asking for its decoder.
        plays = {type_ for type_ in recorded if xhe_aac or _XHE_AAC not in type_ or type_.startswith("video/mp2t")}
        return plays | set(_CASES["hevc"][api]) if hevc else plays

    probably = on_this_machine("canPlayType", _CASES["canPlayType"]["probably"])
    can_play_type = dict.fromkeys(probably, "probably") | dict.fromkeys(_CASES["canPlayType"]["maybe"], "maybe")
    media_source = dict.fromkeys(on_this_machine("mediaSource", _CASES["mediaSource"]), True)
    vendor, device_id, name = gpu
    machine = mitto.Machine.draw(
        seed=1, platform_version=platform_version, gpu_vendor=vendor, gpu_device_id=device_id, gpu_name=name
    )

    with (
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        in_page = _evaluate(page, _IN_A_PAGE, types)
        in_worker = _evaluate(page, _IN_A_WORKER, types)

    assert in_page["video"] == can_play_type
    assert in_page["audio"] == can_play_type
    assert in_page["mediaSource"] == media_source
    assert in_page["mediaRecorder"] == dict.fromkeys(_CASES["mediaRecorder"], True)
    assert in_worker == {"mediaSource": media_source, "mediaRecorder": "undefined"}
