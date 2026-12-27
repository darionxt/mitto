"""One Parity Check: load Baselines, make the same requests through the public API, and find the gaps."""

import json
import tempfile
from collections.abc import Callable, Container, Iterable
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, replace
from pathlib import Path
from typing import cast

from mitto import RequestError, Session
from mitto._persona import WINDOWS_PERSONAS
from tools.capture import CaptureServer, Case, Recording, RecordingError, normal_form
from tools.capture.recording import Json
from tools.parity.gaps import Gap, differences
from tools.parity.replay import (
    made_by_a_page,
    needs_cache,
    proxy_of,
    replay,
    run_of,
    session_settings,
    through_page,
)

BASELINES_DIRECTORY = Path(__file__).parents[2] / "tests" / "baselines"

_RAW_SUFFIX = ".raw.json"
# The directories of a Chrome Release whose runs record into one of their own.
_RUN_DIRECTORIES = ("cases", "documents", "style", "clicks")
_REQUESTS = "requests"
_REQUEST = "request"
_ORDER = "order"
_RESPONSE_FIELD = "response"
_A_RESPONSE = "a response"

_REFUSED: Json = {"refused": True}
"""A Baseline's request when Chrome refused to send it at all."""

_REFUSAL_ERROR = "ERR_ALPN_NEGOTIATION_FAILED"
"""What a client sees when //net settles on HTTP/1.1 for a stream body, which it refuses to send over that."""

_PAGES_AT_ONCE = 8
"""How many Baselines are replayed through a Page at a time. Such a replay takes about three seconds and spends nearly all
of them waiting to see that the Page navigates no further, and each has a server, a Session and a Page of its own."""

_FIELDS_OF_A_RAISED_IMAGE = frozenset({
    "order", "request.later_frames", "request.headers.priority", "request.priority.weight", "request.priority_updates",
})  # fmt: skip
"""Where it shows that a layout has raised an image, which it does only while the image's request is on its way: after
the request if that has gone out, and in the request itself if not."""

_LOADS = 5
"""How often a Page loads a page anew while only the fields of a raised image differ. A frame comes at a vsync, wherever
that falls among the page's requests, in Chrome too. In the Baselines the server's answers, or the headers of a request
that it held, were there before it, and in a load of ours they now and then are not."""

type Recorder = Callable[[Baseline], dict[str, Json]]
"""What makes the request of a Baseline, and returns the fingerprint of what it sent."""


class BaselineError(Exception):
    """A file under the Baselines directory is not a usable Baseline."""


@dataclass(frozen=True, slots=True)
class Baseline:
    """What real Chrome sent for one Chrome Release, Recording Case and protocol.

    Attributes:
        release: The Chrome Release, such as "157".
        case: The name of the Recording Case, such as "navigation" or "fetch_post_text_cross_site".
        protocol: The protocol, such as "h2".
        fingerprint: See fingerprint().
    """

    release: str
    case: str
    protocol: str
    fingerprint: dict[str, Json]


def fingerprint(form: dict[str, Json], case: str, ordered: Container[str] = ()) -> dict[str, Json]:
    """Return the part of a normal form that is about one Recording Case.

    That is everything about its connection, and that case's entry in "requests" as "request". The entry is None if the
    normal form has none. The order of the cases whose order counts is about each of those cases, and about no other.

    Args:
        form: A normal form.
        case: The name of the Recording Case.
        ordered: The names of the cases whose order on the wire counts, as their run says.
    """
    connection = {key: value for key, value in form.items() if key not in (_REQUESTS, _ORDER)}
    requests = form.get(_REQUESTS)
    found: dict[str, Json] = {**connection, _REQUEST: requests.get(case) if isinstance(requests, dict) else None}
    if case in ordered and _ORDER in form:
        found[_ORDER] = form[_ORDER]
    return found


def load_baselines(directory: Path) -> list[Baseline]:
    """Read the Baselines from directory, in a fixed order.

    Each file named RELEASE/NAME.json, or NAME.json in RELEASE's cases/, documents/, style/ or clicks/, holds a normal
    form, with one Baseline for each Recording Case in it. Other files, such as raw recordings and notes on where a
    Baseline came from, are left alone.

    Raises:
        BaselineError: A file is not a normal form, or two files hold the same Baseline.
    """
    baselines: list[Baseline] = []
    seen: dict[tuple[str, str, str], Path] = {}
    found = (
        *directory.glob("*/*.json"),
        *(path for runs in _RUN_DIRECTORIES for path in directory.glob(f"*/{runs}/*.json")),
    )
    for path in sorted(found):
        if path.name.endswith(_RAW_SUFFIX):
            continue
        for baseline in _read_baselines(path, path.relative_to(directory).parts[0]):
            key = (baseline.release, baseline.case, baseline.protocol)
            if key in seen:
                raise BaselineError(f"{path} and {seen[key]} both hold {key}")
            seen[key] = path
            baselines.append(baseline)
    return baselines


def _read_baselines(path: Path, release: str) -> list[Baseline]:
    try:
        form = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as error:
        raise BaselineError(f"{path} is not JSON: {error}") from error
    if not isinstance(form, dict):
        raise BaselineError(f"{path} is not a normal form")
    form = cast(dict[str, Json], form)
    protocol = form.get("protocol")
    requests = form.get(_REQUESTS)
    if not isinstance(protocol, str) or not isinstance(requests, dict) or not requests:
        raise BaselineError(f"{path} is not a normal form with a protocol and requests")
    baselines: list[Baseline] = []
    for case in requests:
        run = run_of(case, protocol)
        if run is None:
            raise BaselineError(f"{path} holds an unknown Recording Case: {case} over {protocol}")
        baselines.append(Baseline(release, case, protocol, fingerprint(form, case, _names(run.ordered))))
    return baselines


def _persona_of(release: str) -> str:
    name = WINDOWS_PERSONAS.get(release)
    if name is None:
        raise BaselineError(f"no Persona presents Chrome {release}, so its Baselines cannot be checked")
    return name


def record(baseline: Baseline) -> dict[str, Json]:
    """Replay the Recording Case of a Baseline through a new Session to a new capture server.

    The request presents the Persona of the Baseline's Chrome Release, with a Machine drawn for the Session as a caller's
    is, whose values the normal form hides. It goes where the Chrome that recorded the Baseline went, also through the
    server's proxy. The Session accepts the server's private certificate and finds the case pages' names, in settings that
    the public API keeps private. Over HTTP/3 it has Chrome's --origin-to-force-quic-on as well, because //net refuses QUIC
    to that certificate otherwise.

    Returns:
        The fingerprint of what the capture server received. A request that never reached the server is None there, and
        with no connection to compare, its connection counts as the Baseline's, so that it is one gap.

    Raises:
        BaselineError: No Persona presents the Baseline's Chrome Release, or no run records its Recording Case.
        RequestError: A request got no response, and that is not what the Baseline shows.
        RecordingError: The connections that carried the requests do not look the same.
        NativeLibraryError: The native library cannot be used.
    """
    persona = _persona_of(baseline.release)
    run = run_of(baseline.case, baseline.protocol)
    if run is None:
        raise BaselineError(f"no run records {baseline.case} over {baseline.protocol}")
    refused: Json = None
    with (
        CaptureServer() as server,
        tempfile.TemporaryDirectory(prefix="mitto-parity-") as cache_directory,
        Session(
            persona=persona,
            proxy=proxy_of(server, run),
            cache=cache_directory if needs_cache(baseline.case) else None,
            _settings=session_settings(server, run),
        ) as session,
    ):
        try:
            replay(session, server, run, baseline.case)
        except RequestError as error:
            if error.name != _REFUSAL_ERROR or baseline.fingerprint.get(_REQUEST) != _REFUSED:
                raise
            refused = _REFUSED
    recording = server.recording(run.route, host=run.host)
    cases = [as_recorded(case, recording, run.cases) for case in run.cases]
    if not any(_was_recorded(case, recording) for case in cases):
        return {**baseline.fingerprint, _REQUEST: refused}
    ordered = [case for case in cases if case.name in _names(run.ordered)]
    return fingerprint(normal_form(recording, cases, ordered), baseline.case, _names(run.ordered))


def _names(cases: Iterable[Case]) -> frozenset[str]:
    return frozenset(case.name for case in cases)


def _was_recorded(case: Case, recording: Recording) -> bool:
    return any(case.matches(request) for connection in recording.connections for request in connection.requests)


def as_recorded(case: Case, recording: Recording, others: Iterable[Case] = ()) -> Case:
    """Return a case, or if no request carries what it should, the case that any request to its path stands for.

    So a request without its Cookie is a gap in that header, rather than a request that is missing. A request that
    another case of the run stands for at the same path, such as the request after a preflight, does not count, so a
    preflight that never went is a request that is missing.
    """
    if case.carries is None or _was_recorded(case, recording):
        return case
    claimed = any(
        other.path == case.path and other.carries is not None and _was_recorded(other, recording)
        for other in others
        if other is not case
    )
    return case if claimed else replace(case, carries=None)


def find_gaps(baselines: Iterable[Baseline], recorder: Recorder = record) -> list[Gap]:
    """Make the request of each Baseline, and return every gap in the order of the Baselines and of their fields.

    A request that gets no response has nothing to compare, so it is one gap, in the field "response". A Baseline of a
    case that only a page makes, until a Page makes it (made_by_a_page()), is left out.

    Raises:
        BaselineError: No Persona presents the Chrome Release of a Baseline, or no run records its Recording Case.
        RecordingError: The connections that carried a Baseline's requests do not look the same. It names the Baseline.
        NativeLibraryError: The native library cannot be used.
    """
    replayed = [baseline for baseline in baselines if made_by_a_page(baseline.case) is None]

    def gaps_of(baseline: Baseline) -> list[Gap]:
        found: list[tuple[str, Json, Json]] = []
        for _ in range(_LOADS if through_page(baseline.case) else 1):
            try:
                recorded = recorder(baseline)
            except RequestError as error:
                found = [(_RESPONSE_FIELD, _A_RESPONSE, f"net error {error.net_error}")]
            except RecordingError as error:
                name = f"Chrome {baseline.release}, {baseline.case}, {baseline.protocol}"
                raise RecordingError(f"{name}: {error}") from error
            else:
                found = list(differences(baseline.fingerprint, recorded))
            if not found or any(field not in _FIELDS_OF_A_RAISED_IMAGE for field, *_ in found):
                break
        return [Gap(baseline.release, baseline.case, baseline.protocol, *difference) for difference in found]

    pool = ThreadPoolExecutor(_PAGES_AT_ONCE)
    try:
        of_pages = pool.map(gaps_of, [baseline for baseline in replayed if through_page(baseline.case)])
        found = [next(of_pages) if through_page(baseline.case) else gaps_of(baseline) for baseline in replayed]
    finally:
        # After an error, the replays that have not started are left out.
        pool.shutdown(cancel_futures=True)
    return [gap for gaps in found for gap in gaps]
