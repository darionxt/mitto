"""Tests of navigator.mediaCapabilities, in Pages that a Session opened and in workers of them.

tests/data/media_capabilities_cases.json holds what Chrome answered. Each of its "cases" is a content type, what else its
configuration has, and four answers, or one where they agree: of a page and of a worker without a GPU, and of both with
one. An answer is a digit each for supported, smooth and powerEfficient, such as "110", or the error. Chrome 159 gave those
without a GPU on GitHub's Windows Server 2025 and Windows 11, which have none, and Chrome 157 on macOS without a GPU gave
the same, for every size of "sizes" alike and for a file as for a MediaSource. The cases with a configuration of their own
were asked of one size and of a file alone. Those with a GPU are of Chrome 157 on a Mac
that has one, as no Windows computer with one was asked: of the sizes that a Windows GPU decodes too, and without what
the Mac's GPU encodes, since a Machine does not say what its own does.

The smallest and the largest frame that a GPU decodes are not the Mac's. native/test/media holds them, the smallest as
Chromium's source has them for Windows and the largest as docs/persona.md, "The GPU", has them. That xHE-AAC,
"mp4a.40.42", came with Windows 11 22H2 is Chromium's source alone: the same Chrome lacked it on Windows Server 2022.

"odd" holds what tests/media_capabilities_cases.js gave in Chrome 157 on macOS without a GPU, and the lines that its
console got, "policy" the same of tests/encrypted_media_policy_cases.js, "frames" that of
tests/media_capabilities_frames_cases.js, and "keySystems" that of tests/key_system_cases.js. "clearKey" holds what
tests/clear_key_cases.js gave in the same Chrome, without a GPU and with the Mac's, and its console's lines.

Chrome 159 on GitHub's Windows Server 2022, Windows Server 2025 and Windows 11 gave the same for three of these scripts,
"odd", "keySystems" and "clearKey", with two exceptions: Windows Server 2022 lacked xHE-AAC, and Chrome 159 refuses a call's
hdrMetadataType, colorGamut and transferFunction, which Chrome 157 takes.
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

_TESTS = Path(__file__).parent
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "media_capabilities_cases.json").read_text("utf-8"))
_ODD_CASES = (_TESTS / "media_capabilities_cases.js").read_text("utf-8")
_POLICY_CASES = (_TESTS / "encrypted_media_policy_cases.js").read_text("utf-8")
_FRAMES_CASES = (_TESTS / "media_capabilities_frames_cases.js").read_text("utf-8")
_KEY_SYSTEM_CASES = (_TESTS / "key_system_cases.js").read_text("utf-8")
_CLEAR_KEY_CASES = (_TESTS / "clear_key_cases.js").read_text("utf-8")
_XHE_AAC = "mp4a.40.42"

_WITHOUT_DECODERS: tuple[GpuVendor, int, str] = ("Intel", 0x0166, "Intel(R) HD Graphics 4000")
_WITH_DECODERS: tuple[GpuVendor, int, str] = ("NVIDIA", 0x2F04, "NVIDIA GeForce RTX 5070")
# What a side of a frame may be for such a GPU, whatever the codec. H.264 has the smallest of the largest frames, and HEVC
# the largest of the smallest.
_SIDE = range(144, 4096 + 1)

# The size of a case that was asked of one alone.
_SIZE_OF_ONE = {"file": (1920, 1080), "webrtc": (1280, 720), "record": (1280, 720)}

# Asks [method, configuration] of each question, in a page or a worker.
_ASK = """
  const ask = (questions) => Promise.all(questions.map(([method, configuration]) =>
    navigator.mediaCapabilities[method](configuration).then(
      ({supported, smooth, powerEfficient}) => [supported, smooth, powerEfficient].map(Number).join(''), String)));
"""
_IN_BOTH = (
    "((questions) => {"
    + _ASK
    + "const source = `"
    + _ASK
    + """
      onmessage = ({data}) => ask(data).then(postMessage);`;
      const worker = new Worker(URL.createObjectURL(new Blob([source])));
      const answers = new Promise((resolve, reject) => {
        worker.onmessage = ({data}) => resolve(data);
        worker.onerror = (event) => reject(event.message);
      });
      worker.postMessage(questions);
      return Promise.all([ask(questions), answers]);
    })"""
)


@pytest.fixture
def server(native_library: Any) -> Iterator[RecordingServer]:
    """Return a server on 127.0.0.1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as page_server:
        yield page_server


def _machine(platform_version: str, gpu: tuple[GpuVendor, int, str]) -> mitto.Machine:
    vendor, device_id, name = gpu
    return mitto.Machine.draw(
        seed=1, platform_version=platform_version, gpu_vendor=vendor, gpu_device_id=device_id, gpu_name=name
    )


def _answers(server: RecordingServer, machine: mitto.Machine, questions: list[Any]) -> tuple[list[str], list[str]]:
    """What a page and a worker of it on `machine` learn of each of `questions`."""
    with (
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        in_page, in_worker = page.evaluate(f"{_IN_BOTH}({json.dumps(questions)})", timeout=TIMEOUT_SECONDS)
    return in_page, in_worker


def _file(content_type: str, width: int, height: int) -> list[Any]:
    """The question whether a video of `content_type` plays from a file."""
    video = {"contentType": content_type, "width": width, "height": height, "bitrate": 5e6, "framerate": 30}
    return ["decodingInfo", {"type": "file", "video": video}]


def _questions(*, with_gpu: bool) -> Iterator[tuple[list[Any], list[str]]]:
    """Each question of the cases with its four answers, of the sizes alone that a GPU decodes if `with_gpu`."""
    for asked, cases in _CASES["cases"].items():
        method, kind = asked.split()
        sizes = _CASES["sizes"]["webrtc" if kind == "webrtc" else "file"]
        if with_gpu:
            sizes = [size for size in sizes if min(size) in _SIDE and max(size) in _SIDE]
        for content_type, more, answers in cases:
            recorded = [answers] * 4 if isinstance(answers, str) else answers
            if content_type.startswith("audio/"):
                yield [method, {"type": kind, "audio": {"contentType": content_type} | more}], recorded
                continue
            for width, height in [_SIZE_OF_ONE[kind]] if more or kind == "record" else sizes:
                video = {"contentType": content_type, "width": width, "height": height}
                video |= {"bitrate": 5e6, "framerate": 30} | more
                yield [method, {"type": kind, "video": video}], recorded
                if kind == "file" and not more:
                    yield [method, {"type": "media-source", "video": video}], recorded


@pytest.mark.parametrize(
    ("platform_version", "gpu"),
    [("10.0.0", _WITHOUT_DECODERS), ("15.0.0", _WITHOUT_DECODERS), ("19.0.0", _WITH_DECODERS)],
    ids=["windows-10", "windows-11-22h2", "windows-11-24h2-gpu"],
)
def test_what_a_page_and_a_worker_learn_is_what_chrome_answers(
    server: RecordingServer, platform_version: str, gpu: tuple[GpuVendor, int, str]
) -> None:
    with_gpu = gpu is _WITH_DECODERS
    cases = list(_questions(with_gpu=with_gpu))
    questions = [question for question, _ in cases]
    expected: list[tuple[str, str]] = []
    for question, answers in cases:
        page, worker = answers[2:] if with_gpu else answers[:2]
        if platform_version == "10.0.0" and _XHE_AAC in json.dumps(question):
            page = worker = "000"
        expected.append((page, worker))

    in_page, in_worker = _answers(server, _machine(platform_version, gpu), questions)

    found = list(zip(in_page, in_worker, strict=True))
    assert [
        (question, is_, chrome)
        for question, is_, chrome in zip(questions, found, expected, strict=True)
        if is_ != chrome
    ] == []


def test_hevc_of_a_size_that_the_gpu_leaves_is_smooth_and_unsupported(server: RecordingServer) -> None:
    # Chrome takes "supported" back in a page once the GPU has refused the size, and forgets "smooth". A worker does not
    # ask the GPU, and keeps its yes.
    hevc = 'video/mp4; codecs="hvc1.1.6.L120.90"'
    questions = [_file(hevc, 16384, 16384), _file(hevc, 8192, 8192)]

    in_page, in_worker = _answers(server, _machine("19.0.0", _WITH_DECODERS), questions)

    assert in_page == ["010", "111"]
    assert in_worker == ["111", "111"]


@pytest.mark.parametrize(
    ("gpu", "in_a_call"), [(_WITHOUT_DECODERS, "110"), (_WITH_DECODERS, "111")], ids=["no-decoders", "decoders"]
)
def test_a_worker_s_answers_follow_the_gpu_in_a_call_alone(
    server: RecordingServer, gpu: tuple[GpuVendor, int, str], in_a_call: str
) -> None:
    file = _file('video/webm; codecs="vp09.00.40.08"', 1280, 720)
    call = {"type": "webrtc", "video": {**file[1]["video"], "contentType": "video/VP9"}}

    in_page, in_worker = _answers(server, _machine("19.0.0", gpu), [file, ["decodingInfo", call]])

    assert in_page == [in_a_call, in_a_call]
    assert in_worker == ["111", in_a_call]


def test_odd_configurations_get_chrome_s_answers_and_errors(server: RecordingServer) -> None:
    recorded = _CASES["odd"]
    with (
        mitto.Session(machine=_machine("19.0.0", _WITHOUT_DECODERS)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        given = page.evaluate(_ODD_CASES, timeout=TIMEOUT_SECONDS)
        console = _console(page)

    for method in ("decodingInfo", "encodingInfo"):
        # A row has a worker's answer after a page's where the two differ.
        for place, answer in (("page", 1), ("worker", -1)):
            differences = [
                (is_, row)
                for is_, row in zip(given[place][method], recorded[method], strict=True)
                if is_ != [row[0], row[answer]]
            ]
            assert differences == [], place
    for name in ("shapes", "atOnce"):
        assert {place: given[place][name] for place in ("page", "worker")} == recorded[name]
    assert console == recorded["console"]


@pytest.mark.parametrize(
    ("name", "cases"),
    [("policy", _POLICY_CASES), ("frames", _FRAMES_CASES), ("keySystems", _KEY_SYSTEM_CASES)],
    ids=["policy", "frames", "key-systems"],
)
def test_scripts_get_chrome_s_answers_and_console(server: RecordingServer, name: str, cases: str) -> None:
    recorded = _CASES[name]
    with (
        mitto.Session(machine=_machine("19.0.0", _WITHOUT_DECODERS)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        given = page.evaluate(cases, timeout=TIMEOUT_SECONDS)
        console = _console(page)

    assert given == recorded["answers"]
    assert console == recorded["console"]


@pytest.mark.parametrize(
    ("codec", "asks_key_system"),
    [
        *((codec, True) for codec in ("dvh1.05.06", "dvhe.05.06", "dvh1.08.06", "dvhe.08.06")),
        *((codec, False) for codec in ("dva1.09.05", "dvav.09.05", "dav1.10.06", "hvc1.1.6.L93.B0")),
    ],
)
def test_which_encrypted_dolby_vision_is_left_to_the_key_system(
    server: RecordingServer, codec: str, asks_key_system: bool
) -> None:
    # A page gets what Chrome 159 gave on GitHub's Windows: the Chrome for macOS, which gave the other cases, has no Dolby
    # Vision. What shows it is the error, as neither ClearKey nor an unknown key system plays such a video.
    video = _file(f'video/mp4; codecs="{codec}"', 1280, 720)[1]
    key_systems = ["", "org.w3.clearkey", "org.example.none"]
    questions = [["decodingInfo", video | {"keySystemConfiguration": {"keySystem": name}}] for name in key_systems]

    in_page, in_worker = _answers(server, _machine("19.0.0", _WITHOUT_DECODERS), [["decodingInfo", video], *questions])

    failed = "Failed to execute 'decodingInfo' on 'MediaCapabilities':"
    no_name = f"TypeError: {failed} The key system String is not valid."
    no_worker = f"InvalidStateError: {failed} Encrypted Media decoding info not available in Worker context."
    assert in_page == ["000", no_name if asks_key_system else "000", "000", "000"]
    assert in_worker == ["000", *[no_worker if asks_key_system else "000"] * 3]


@pytest.mark.parametrize(
    "name", ["com.microsoft.playready.recommendation", "com.microsoft.playready.recommendation.3000"]
)
def test_playready_warns_a_page(server: RecordingServer, name: str) -> None:
    # Chrome 159 wrote this on GitHub's Windows, where it asked for H.264. The Chrome for macOS has no PlayReady.
    video = _file('video/webm; codecs="vp8"', 1280, 720)[1] | {"keySystemConfiguration": {"keySystem": name}}
    with (
        mitto.Session(machine=_machine("19.0.0", _WITHOUT_DECODERS)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        page.evaluate(
            f"navigator.mediaCapabilities.decodingInfo({json.dumps(video)}).then(() => 0)", timeout=TIMEOUT_SECONDS
        )
        console = _console(page)

    assert console == [
        f"{name}: Internal testing is highly recommended prior to enabling PlayReady playback on Windows. Failure to do so "
        "may cause application instability or playback errors.\n\nBefore generating a request, setServerCertificate() must "
        "be called with a valid server certificate. Otherwise, generateRequest() could fail."
    ]


@pytest.mark.parametrize("gpu", [_WITHOUT_DECODERS, _WITH_DECODERS], ids=["no-decoders", "decoders"])
def test_clear_key_gives_the_access_that_chrome_gives(server: RecordingServer, gpu: tuple[GpuVendor, int, str]) -> None:
    recorded = _CASES["clearKey"]
    with (
        mitto.Session(machine=_machine("19.0.0", gpu)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        given = page.evaluate(_CLEAR_KEY_CASES, timeout=TIMEOUT_SECONDS)
        console = _console(page)

    # A row has the answer with a GPU after the one without where the two differ.
    answer = -1 if gpu is _WITH_DECODERS else 1
    differences = [
        (is_, row)
        for is_, row in zip(given["answers"], recorded["answers"], strict=True)
        if is_ != [row[0], *row[answer]]
    ]
    assert differences == []
    assert given["access"] == recorded["access"]
    assert console == recorded["console"]


def test_clear_key_s_access_is_of_the_frame_that_was_asked(server: RecordingServer) -> None:
    # Both by Blink's source: the promise's ScriptState makes the one, and getConfiguration()'s receiver the other.
    script = """
        (async () => {
          const iframe = document.createElement('iframe');
          const loaded = new Promise((resolve) => iframe.addEventListener('load', resolve, {once: true}));
          iframe.srcdoc = '<title>t</title>';
          document.documentElement.append(iframe);
          await loaded;
          const other = iframe.contentWindow;
          const question = {
            type: 'file',
            audio: {contentType: 'audio/webm; codecs="opus"'},
            keySystemConfiguration: {keySystem: 'org.w3.clearkey'},
          };
          const {decodingInfo} = MediaCapabilities.prototype;
          const {keySystemAccess} = await decodingInfo.call(other.navigator.mediaCapabilities, question);
          const configuration = MediaKeySystemAccess.prototype.getConfiguration.call(keySystemAccess);
          return [
            keySystemAccess instanceof other.MediaKeySystemAccess,
            configuration instanceof other.Object,
            configuration.audioCapabilities instanceof other.Array,
            configuration.audioCapabilities[0] instanceof other.Object,
          ];
        })()
    """
    with (
        mitto.Session(machine=_machine("19.0.0", _WITHOUT_DECODERS)) as session,
        session._open_page(server.page("/", "<title>t</title>"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == [True] * 4


def _console(page: Page) -> list[str]:
    """The lines of the console of `page`, in an order of their own, as a page and its worker write at the same time."""
    return sorted(message.text for message in page.console_messages)
