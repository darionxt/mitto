"""Tests of what a page learns of a call, of WebGPU's canvas and of WebXR before it starts any of them (#981).

tests/data/machine_values_cases.json has what tests/machine_values_cases.js gave in Chrome 157 on macOS without a GPU, with
the lines that its console got, and in "gpuAdds" the codecs of a video that the Mac's GPU adds to each list, and where. A
Machine does not say what its GPU encodes, so a sender's list stays without them. H.265 has the level of the largest frame
that the GPU decodes, which is 180 on the Mac. WebRTC's source gives the others, for the frames that docs/persona.md, "The
GPU", has.
Chrome 159 on GitHub's Windows Server 2022, Windows Server 2025 and Windows 11, which have no GPU, gave the same.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._machine import GpuVendor
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).parent
_RECORDED: dict[str, Any] = json.loads((_TESTS / "data" / "machine_values_cases.json").read_text("utf-8"))
_CASES = (_TESTS / "machine_values_cases.js").read_text("utf-8")

# The place of "video" among the kinds that the cases ask for.
_VIDEO = 1


@pytest.fixture
def server(native_library: Any) -> Iterator[RecordingServer]:
    """Return a server on 127.0.0.1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as page_server:
        yield page_server


def _expected(h264: bool, levels: list[int]) -> dict[str, Any]:
    """Chrome's answers where the GPU decodes H.264 if `h264`, and HEVC Main and Main 10 up to `levels`, if it does."""
    answers: dict[str, Any] = json.loads(json.dumps(_RECORDED["answers"]))
    place, added = _RECORDED["gpuAdds"]["RTCRtpReceiver"]
    of_h264 = [codec for codec in added if codec["mimeType"] == "video/H264"]
    of_hevc = [codec for codec in added if codec["mimeType"] == "video/H265"]
    of_hevc = [
        codec | {"sdpFmtpLine": codec["sdpFmtpLine"].replace("level-id=180", f"level-id={level}")}
        for codec, level in zip(of_hevc, levels, strict=False)
    ]
    codecs = answers["capabilities"]["RTCRtpReceiver"]["of"][_VIDEO]["codecs"]
    codecs[place:place] = [*(of_h264 if h264 else []), *of_hevc]
    return answers


@pytest.mark.parametrize(
    ("gpu", "h264", "levels"),
    [
        (("Intel", 0x0166, "Intel(R) HD Graphics 4000"), False, []),
        (("Intel", 0x0412, "Intel(R) HD Graphics 4600"), True, []),
        (("Intel", 0x1916, "Intel(R) HD Graphics 520"), True, [180, 150]),
        (("Intel", 0xA780, "Intel(R) UHD Graphics 770"), True, [186, 186]),
        (("AMD", 0x67DF, "Radeon RX 580 Series"), True, [150, 150]),
        (("AMD", 0x73FF, "AMD Radeon RX 6600"), True, [180, 180]),
        (("NVIDIA", 0x128B, "NVIDIA GeForce GT 710"), True, [93]),
        (("NVIDIA", 0x2F04, "NVIDIA GeForce RTX 5070"), True, [180, 180]),
    ],
    ids=["no-decoder", "h264", "skylake", "raptor-lake", "rx-580", "rx-6600", "gt-710", "rtx-5070"],
)
def test_a_page_learns_what_chrome_answers(
    server: RecordingServer, gpu: tuple[GpuVendor, int, str], h264: bool, levels: list[int]
) -> None:
    vendor, device_id, name = gpu
    machine = mitto.Machine.draw(seed=1, gpu_vendor=vendor, gpu_device_id=device_id, gpu_name=name)
    with (
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        given = page.evaluate(_CASES, timeout=TIMEOUT_SECONDS)
        console = [message.text for message in page.console_messages]

    assert given == _expected(h264, levels)
    assert console == _RECORDED["console"]
