"""Tests of building a request. They need no native library and no connection, so they run on every machine."""

import io
from typing import Any

import pytest

from mitto._body import encode_query
from mitto._machine import Machine
from mitto._persona import WINDOWS_PERSONAS, Persona, RequestKind, load_persona
from mitto._request import BodyOptions, BuiltRequest, build_request
from mitto._timeout import Timeout

URL = "https://example.test:8444/any/path"

# As a Session has them, with the values of its Machine.
MACHINE = Machine.draw(seed=1)
PERSONAS = [load_persona(name).with_machine(MACHINE) for name in WINDOWS_PERSONAS.values()]
ENGINE_PERSONA = load_persona(WINDOWS_PERSONAS["157"]).with_machine(MACHINE)


# A ping is always Chrome's POST of PING, with a Ping-To, which tests of its own cover.
GENERIC_KINDS = [kind for kind in RequestKind if kind is not RequestKind.PING]


def _persona_id(persona: Persona) -> str:
    return persona.release


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
@pytest.mark.parametrize("kind", GENERIC_KINDS)
def test_a_request_of_a_kind_is_what_the_persona_sends_for_that_kind(persona: Persona, kind: RequestKind) -> None:
    assert build_request(persona, "GET", URL, kind=kind) == {
        "url": URL,
        "method": "GET",
        "timeout": Timeout(),
        "referrer": None,
        "follow_redirects": True,
        "body": None,
        **persona.request_defaults(kind),
    }


@pytest.mark.parametrize("kind", GENERIC_KINDS)
def test_a_kind_can_be_written_as_text(kind: RequestKind) -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL, kind=kind.value) == build_request(
        ENGINE_PERSONA, "GET", URL, kind=kind
    )


def test_an_unknown_kind_is_refused() -> None:
    with pytest.raises(ValueError, match="stylesheet"):
        build_request(ENGINE_PERSONA, "GET", URL, kind="stylesheet")


@pytest.mark.parametrize(
    ("method", "kind"),
    [
        ("GET", RequestKind.NAVIGATION),
        ("get", RequestKind.NAVIGATION),
        ("POST", RequestKind.FETCH),
        ("PUT", RequestKind.FETCH),
        ("PATCH", RequestKind.FETCH),
        ("DELETE", RequestKind.FETCH),
        ("HEAD", RequestKind.FETCH),
        ("OPTIONS", RequestKind.FETCH),
        ("PROPFIND", RequestKind.FETCH),
    ],
)
def test_the_default_kind_is_navigation_for_get_and_fetch_for_other_methods(method: str, kind: RequestKind) -> None:
    built = build_request(ENGINE_PERSONA, method, URL)

    assert built["headers"] == ENGINE_PERSONA.request_defaults(kind)["headers"]


# Each result here came from new Request().method in Chrome 156.
@pytest.mark.parametrize(
    ("given", "sent"),
    [
        ("get", "GET"),
        ("Post", "POST"),
        ("pUT", "PUT"),
        ("delete", "DELETE"),
        ("head", "HEAD"),
        ("options", "OPTIONS"),
        ("PATCH", "PATCH"),
        ("patch", "patch"),
        ("PropFind", "PropFind"),
    ],
)
def test_a_method_is_normalized_as_fetch_does(given: str, sent: str) -> None:
    assert build_request(ENGINE_PERSONA, given, URL)["method"] == sent


# Each query here came from URLSearchParams.toString() in Chrome 156.
@pytest.mark.parametrize(
    ("params", "query"),
    [
        (
            {"k": "".join(map(chr, range(128)))},
            "k=%00%01%02%03%04%05%06%07%08%09%0A%0B%0C%0D%0E%0F%10%11%12%13%14%15%16%17%18%19%1A%1B%1C%1D%1E%1F"
            "+%21%22%23%24%25%26%27%28%29*%2B%2C-.%2F0123456789%3A%3B%3C%3D%3E%3F%40ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "%5B%5C%5D%5E_%60abcdefghijklmnopqrstuvwxyz%7B%7C%7D%7E%7F",
        ),
        ({"a b": "é€😀"}, "a+b=%C3%A9%E2%82%AC%F0%9F%98%80"),
        ({"\ud800": "x\udc00y"}, "%EF%BF%BD=x%EF%BF%BDy"),
        ([("a", "1"), ("a", "2"), ("", "")], "a=1&a=2&="),
        ({"first": "1", "second": "2"}, "first=1&second=2"),
        ({}, ""),
        ([], ""),
    ],
)
def test_params_encode_as_url_search_params_does(params: dict[str, str] | list[tuple[str, str]], query: str) -> None:
    assert encode_query(params) == query


@pytest.mark.parametrize(
    ("url", "with_query"),
    [
        ("https://example.test/", "https://example.test/?q=x"),
        ("https://example.test", "https://example.test?q=x"),
        ("https://example.test/?a=1", "https://example.test/?a=1&q=x"),
        ("https://example.test/?", "https://example.test/?q=x"),
        ("https://example.test/?a=1&", "https://example.test/?a=1&q=x"),
        ("https://example.test/#part", "https://example.test/?q=x#part"),
        ("https://example.test/?a=1#part?b", "https://example.test/?a=1&q=x#part?b"),
        ("https://example.test/#part?b", "https://example.test/?q=x#part?b"),
        ("https://example.test/a%20b?c=d+e", "https://example.test/a%20b?c=d+e&q=x"),
    ],
)
def test_params_join_what_the_url_has_and_change_nothing_else(url: str, with_query: str) -> None:
    assert build_request(ENGINE_PERSONA, "GET", url, params={"q": "x"})["url"] == with_query


@pytest.mark.parametrize("params", [None, {}])
def test_no_params_leave_the_url_alone(params: dict[str, str] | None) -> None:
    assert build_request(ENGINE_PERSONA, "GET", "https://example.test/?", params=params)["url"] == (
        "https://example.test/?"
    )
    assert build_request(ENGINE_PERSONA, "GET", URL, params=params)["url"] == URL


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
@pytest.mark.parametrize("kind", GENERIC_KINDS)
def test_a_header_replaces_the_personas_line_in_place(persona: Persona, kind: RequestKind) -> None:
    lines = persona.request_defaults(kind)["headers"]

    for index, (name, _) in enumerate(lines):
        # A different case on purpose: the name stays as Chrome spells it.
        built = build_request(persona, "GET", URL, kind=kind, headers={name.swapcase(): "changed"})

        assert built["headers"] == (*lines[:index], (name, "changed"), *lines[index + 1 :])


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
@pytest.mark.parametrize("kind", GENERIC_KINDS)
def test_none_removes_a_personas_line(persona: Persona, kind: RequestKind) -> None:
    lines = persona.request_defaults(kind)["headers"]

    for index, (name, _) in enumerate(lines):
        built = build_request(persona, "GET", URL, kind=kind, headers={name.swapcase(): None})

        assert built["headers"] == (*lines[:index], *lines[index + 1 :])


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
@pytest.mark.parametrize("kind", GENERIC_KINDS)
def test_other_names_follow_the_personas_lines_in_the_order_given(persona: Persona, kind: RequestKind) -> None:
    lines = persona.request_defaults(kind)["headers"]

    built = build_request(persona, "GET", URL, kind=kind, headers={"X-Second": "2", "x-first": "1"})

    assert built["headers"] == (*lines, ("X-Second", "2"), ("x-first", "1"))


def test_none_for_a_name_the_persona_does_not_have_does_nothing() -> None:
    lines = ENGINE_PERSONA.request_defaults(RequestKind.NAVIGATION)["headers"]

    built = build_request(ENGINE_PERSONA, "GET", URL, headers={"Accept-Encoding": None, "X-Absent": None})

    assert built["headers"] == lines


def test_an_empty_value_is_a_value() -> None:
    built = build_request(ENGINE_PERSONA, "GET", URL, headers={"Accept": "", "X-Empty": ""})

    assert ("Accept", "") in built["headers"]
    assert built["headers"][-1] == ("X-Empty", "")


def test_names_that_differ_only_in_case_are_refused() -> None:
    with pytest.raises(ValueError, match="differ only in case"):
        build_request(ENGINE_PERSONA, "GET", URL, headers={"X-Thing": "1", "x-thing": "2"})


@pytest.mark.parametrize(
    ("options", "message"),
    [
        ({"params": {"page": 2}}, "the value of 'page' in params has to be text, not int"),
        ({"params": {"page": None}}, "the value of 'page' in params has to be text, not NoneType"),
        ({"params": {"a": ["1", "2"]}}, "the value of 'a' in params has to be text, not list"),
        ({"params": {1: "a"}}, "a name in params has to be text, not int"),
        ({"params": {None: "a"}}, "a name in params has to be text, not NoneType"),
        ({"params": [("page", 2)]}, "the value of 'page' in params has to be text, not int"),
        ({"params": [(1, "a")]}, "a name in params has to be text, not int"),
        ({"params": [("a", "1"), ("b", 2)]}, "the value of 'b' in params has to be text, not int"),
        ({"params": ("ab",)}, "an item of params has to be a (name, value) pair, not str"),
        ({"params": [b"ab"]}, "an item of params has to be a (name, value) pair, not bytes"),
        ({"params": [1]}, "an item of params has to be a (name, value) pair, not int"),
        ({"params": [("a",)]}, "an item of params has to be a (name, value) pair, not tuple"),
        ({"params": [("a", "1", "2")]}, "an item of params has to be a (name, value) pair, not tuple"),
        ({"params": "a=b"}, "params has to be a mapping or (name, value) pairs, not str"),
        ({"params": ""}, "params has to be a mapping or (name, value) pairs, not str"),
        ({"params": b"a=b"}, "params has to be a mapping or (name, value) pairs, not bytes"),
        ({"params": 2}, "params has to be a mapping or (name, value) pairs, not int"),
        ({"data": {"a": 1}}, "the value of 'a' in data has to be text, not int"),
        ({"data": {"a": None}}, "the value of 'a' in data has to be text, not NoneType"),
        ({"data": {1: "a"}}, "a name in data has to be text, not int"),
        ({"data": {"a": 1}, "files": {"f": b""}}, "the value of 'a' in data has to be text, not int"),
        ({"data": {1: "a"}, "files": {"f": b""}}, "a name in data has to be text, not int"),
        ({"files": {1: b""}}, "a name in files has to be text, not int"),
        ({"files": [(1, b"")]}, "a name in files has to be text, not int"),
        ({"files": [("f",)]}, "an item of files has to be a (name, value) pair, not tuple"),
        ({"files": "f"}, "files has to be a mapping or (name, value) pairs, not str"),
        ({"files": 1}, "files has to be a mapping or (name, value) pairs, not int"),
        ({"headers": {"X-A": 1}}, "the value of 'X-A' in headers has to be text or None, not int"),
        ({"headers": {"X-A": b"1"}}, "the value of 'X-A' in headers has to be text or None, not bytes"),
        ({"headers": {1: "a"}}, "a name in headers has to be text, not int"),
        ({"headers": {None: "a"}}, "a name in headers has to be text, not NoneType"),
        ({"headers": []}, "headers has to be a mapping of names to text or None, not list"),
        ({"headers": 0}, "headers has to be a mapping of names to text or None, not int"),
        ({"timeout": (3, 10)}, "timeout has to be a number of seconds or a Timeout, not tuple"),
        ({"timeout": "5"}, "timeout has to be a number of seconds or a Timeout, not str"),
        ({"timeout": True}, "timeout has to be a number of seconds or a Timeout, not bool"),
        ({"timeout": 1j}, "timeout has to be a number of seconds or a Timeout, not complex"),
        ({"method": 5}, "method has to be text, not int"),
        ({"method": b"POST"}, "method has to be text, not bytes"),
        ({"url": 5}, "url has to be text, not int"),
        ({"url": b"https://example.test/"}, "url has to be text, not bytes"),
        ({"kind": 5}, "kind has to be a RequestKind, its value or None, not int"),
        ({"credentials": 1}, "credentials has to be text or None, not int"),
        ({"mode": 1}, "mode has to be text or None, not int"),
        ({"initiator": 5}, "initiator has to be text or None, not int"),
        ({"initiator": b"https://example.test/"}, "initiator has to be text or None, not bytes"),
        ({"follow_redirects": "no"}, "follow_redirects has to be True or False, not str"),
        ({"follow_redirects": 0}, "follow_redirects has to be True or False, not int"),
        (
            {"files": {"f": "a,b"}},
            "the file 'f' in files has to be its content in bytes, (file name, content) or"
            " (file name, content, media type), not str",
        ),
        (
            {"files": [("f", ("report.csv", "a,b"))]},
            "the file 'f' in files has to be its content in bytes, (file name, content) or"
            " (file name, content, media type), not tuple",
        ),
        ({"json": {1}}, "json has to hold only what JSON has a form of: Object of type set is not JSON serializable"),
        (
            {"json": {"a": [b"1"]}},
            "json has to hold only what JSON has a form of: Object of type bytes is not JSON serializable",
        ),
        (
            {"json": {(1, 2): "a"}},
            "json has to hold only what JSON has a form of: keys must be str, int, float, bool or None, not tuple",
        ),
    ],
)
def test_an_argument_of_the_wrong_type_is_named_with_what_it_takes(options: dict[str, Any], message: str) -> None:
    arguments: dict[str, Any] = {"method": "POST", "url": URL, **options}

    with pytest.raises(TypeError) as caught:
        build_request(ENGINE_PERSONA, **arguments)

    assert str(caught.value) == message


@pytest.mark.parametrize(
    "options",
    [
        {"params": {"token": b"a secret"}},
        {"data": {"password": b"a secret"}},
        {"data": {"password": b"a secret"}, "files": {"f": b""}},
        {"headers": {"Authorization": b"a secret"}},
        {"files": {"report": "a secret"}},
        {"json": {"password": {"a secret"}}},
        {"initiator": b"https://a-secret.test/"},
    ],
)
def test_a_value_of_the_wrong_type_stays_out_of_the_message(options: dict[str, Any]) -> None:
    with pytest.raises(TypeError) as caught:
        build_request(ENGINE_PERSONA, "POST", URL, **options)

    assert "secret" not in str(caught.value)


@pytest.mark.parametrize(
    "params",
    [
        [["a", "1"], ["b", "2"]],
        (pair for pair in [("a", "1"), ("b", "2")]),
    ],
    ids=["lists", "generator"],
)
def test_pairs_of_params_come_in_any_sequence_from_any_iterable(params: Any) -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL, params=params)["url"] == f"{URL}?a=1&b=2"


class _Text(str):
    __slots__ = ()


def test_a_subclass_of_str_counts_as_text() -> None:
    built = build_request(
        ENGINE_PERSONA,
        "POST",
        URL,
        params={_Text("a"): _Text("1")},
        data={_Text("b"): _Text("2")},
        headers={_Text("X-A"): _Text("3")},
    )

    assert built["url"] == f"{URL}?a=1"
    assert built["body"] == b"b=2"
    assert ("X-A", "3") in built["headers"]


def test_a_referer_replaces_the_personas_and_never_goes_among_the_headers() -> None:
    built = build_request(
        ENGINE_PERSONA, "GET", URL, kind=RequestKind.FETCH, headers={"REFERER": "https://other.test/"}
    )

    assert built["referrer"] == "https://other.test/"
    assert built["headers"] == ENGINE_PERSONA.request_defaults(RequestKind.FETCH)["headers"]
    assert built["fetch"].fixed_headers == ("referer",)


def test_only_a_callers_names_are_fixed_and_not_what_a_body_says_of_itself() -> None:
    built = build_request(ENGINE_PERSONA, "POST", URL, data="x", headers={"X-Thing": "1", "Accept": None})

    assert built["fetch"].fixed_headers == ("x-thing", "accept")


def test_building_leaves_the_callers_headers_alone() -> None:
    headers = {"Accept": "text/plain", "Referer": None, "X-New": "1"}

    build_request(ENGINE_PERSONA, "GET", URL, headers=headers)

    assert headers == {"Accept": "text/plain", "Referer": None, "X-New": "1"}


def test_an_unknown_argument_is_refused() -> None:
    with pytest.raises(TypeError, match="retries"):
        build_request(ENGINE_PERSONA, "GET", URL, retries=1)  # pyright: ignore[reportCallIssue]


def test_no_timeout_runs_no_timer() -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL)["timeout"] == Timeout()
    assert build_request(ENGINE_PERSONA, "GET", URL, timeout=None)["timeout"] == Timeout()


def test_a_number_as_timeout_is_the_total_time() -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL, timeout=2.5)["timeout"] == Timeout(total=2.5)


def _names(built: BuiltRequest) -> list[str]:
    return [name for name, _ in built["headers"]]


def _line(built: BuiltRequest, name: str) -> str | None:
    return dict(built["headers"]).get(name)


def test_a_request_with_no_body_has_none_of_the_lines_of_a_body() -> None:
    for kind in (RequestKind.NAVIGATION, RequestKind.FETCH):
        built = build_request(ENGINE_PERSONA, "POST", URL, kind=kind)

        assert built["body"] is None
        assert {"Cache-Control", "Content-Type"}.isdisjoint(_names(built))


# Each Content-Type here came from fetch() or a form in Chrome 156, or from a Baseline.
@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
@pytest.mark.parametrize(
    ("kind", "options", "content_type"),
    [
        (RequestKind.FETCH, {"data": "text"}, "text/plain;charset=UTF-8"),
        (RequestKind.FETCH, {"data": ""}, "text/plain;charset=UTF-8"),
        (RequestKind.FETCH, {"data": {"a": "b"}}, "application/x-www-form-urlencoded;charset=UTF-8"),
        (RequestKind.FETCH, {"data": {}}, "application/x-www-form-urlencoded;charset=UTF-8"),
        (RequestKind.FETCH, {"data": b"bytes"}, None),
        (RequestKind.FETCH, {"data": b""}, None),
        (RequestKind.FETCH, {"json": {"a": 1}}, "application/json"),
        (RequestKind.NAVIGATION, {"data": "a b=c d\r\n"}, "text/plain"),
        (RequestKind.NAVIGATION, {"data": {"a": "b"}}, "application/x-www-form-urlencoded"),
        (RequestKind.NAVIGATION, {"data": {}}, "application/x-www-form-urlencoded"),
    ],
)
def test_a_body_has_the_content_type_chrome_gives_it(
    persona: Persona, kind: RequestKind, options: BodyOptions, content_type: str | None
) -> None:
    assert _line(build_request(persona, "POST", URL, kind=kind, **options), "Content-Type") == content_type


@pytest.mark.parametrize("kind", [RequestKind.FETCH, RequestKind.NAVIGATION])
def test_a_multipart_body_names_its_boundary_in_its_content_type(kind: RequestKind) -> None:
    built = build_request(ENGINE_PERSONA, "POST", URL, kind=kind, files={"file": b"content"})

    content_type = _line(built, "Content-Type")
    assert content_type is not None
    media_type, boundary = content_type.split("; boundary=")
    assert media_type == "multipart/form-data"
    assert isinstance(built["body"], bytes)
    assert built["body"].startswith(f"--{boundary}\r\n".encode())
    assert built["body"].endswith(f"--{boundary}--\r\n".encode())


def test_a_callers_content_type_takes_the_place_of_the_body_s_and_keeps_the_personas_spelling() -> None:
    built = build_request(ENGINE_PERSONA, "POST", URL, data="text", headers={"CONTENT-TYPE": "text/csv"})

    assert _line(built, "Content-Type") == "text/csv"
    assert _names(built) == _names(build_request(ENGINE_PERSONA, "POST", URL, data="text"))


@pytest.mark.parametrize("kind", [RequestKind.FETCH, RequestKind.NAVIGATION])
def test_a_callers_content_type_for_bytes_goes_where_chrome_puts_it(kind: RequestKind) -> None:
    built = build_request(ENGINE_PERSONA, "POST", URL, kind=kind, data=b"x", headers={"Content-Type": "a/b"})

    assert _line(built, "Content-Type") == "a/b"
    assert _names(built) == _names(build_request(ENGINE_PERSONA, "POST", URL, kind=kind, data="text"))


def test_none_removes_the_content_type_of_a_body() -> None:
    built = build_request(ENGINE_PERSONA, "POST", URL, data="text", headers={"Content-Type": None})

    assert _line(built, "Content-Type") is None


@pytest.mark.parametrize("method", ["get", "HEAD"])
@pytest.mark.parametrize("options", [{"data": b""}, {"files": {}}], ids=str)
def test_fetch_refuses_a_body_with_get_or_head_and_so_does_a_session(method: str, options: BodyOptions) -> None:
    with pytest.raises(ValueError, match="body"):
        build_request(ENGINE_PERSONA, method, URL, **options)


def test_a_kind_that_chrome_sends_no_body_with_is_refused() -> None:
    with pytest.raises(ValueError, match=RequestKind.SCRIPT.value):
        build_request(ENGINE_PERSONA, "POST", URL, kind=RequestKind.SCRIPT, data="x")


# A credentials mode and a mode


def test_a_credentials_mode_takes_the_place_of_the_kinds_and_changes_no_line() -> None:
    built = build_request(ENGINE_PERSONA, "GET", URL, kind="fetch", credentials="omit")
    defaults = ENGINE_PERSONA.request_defaults(RequestKind.FETCH)

    assert built["fetch"].credentials_mode == "omit"
    assert built["headers"] == defaults["headers"]


def test_no_cors_takes_the_place_of_a_fetchs_mode_in_its_line_and_its_parameters() -> None:
    built = build_request(ENGINE_PERSONA, "GET", URL, kind="fetch", mode="no-cors")
    lines = ENGINE_PERSONA.request_defaults(RequestKind.FETCH)["headers"]

    assert built["fetch"].mode == "no-cors"
    assert built["headers"] == tuple((name, "no-cors" if name == "Sec-Fetch-Mode" else value) for name, value in lines)


def test_a_no_cors_fetch_sends_a_json_body_with_the_type_that_chrome_gives_text() -> None:
    # Blink's request-no-cors guard drops Content-Type: application/json, and the body goes as a string's would. The
    # other types that the library gives are CORS-safelisted, and a caller's own line stays as it is given.
    def content_type(**options: Any) -> str | None:
        built = build_request(ENGINE_PERSONA, "POST", URL, kind="fetch", mode="no-cors", **options)
        return dict(built["headers"]).get("Content-Type")

    assert content_type(json={"a": 1}) == "text/plain;charset=UTF-8"
    assert content_type(data={"a": "1"}) == "application/x-www-form-urlencoded;charset=UTF-8"
    assert content_type(data=b"bytes") is None
    assert content_type(json={"a": 1}, headers={"Content-Type": "application/json"}) == "application/json"
    cors = build_request(ENGINE_PERSONA, "POST", URL, kind="fetch", json={"a": 1})
    assert dict(cors["headers"])["Content-Type"] == "application/json"


def test_an_element_in_cors_mode_gets_the_origin_that_blink_puts_first() -> None:
    built = build_request(ENGINE_PERSONA, "GET", URL, kind=RequestKind.SCRIPT, mode="cors", credentials="same-origin")

    assert built["headers"][0] == ("Origin", "<origin>")
    assert dict(built["headers"])["Sec-Fetch-Mode"] == "cors"
    assert (built["fetch"].mode, built["fetch"].credentials_mode) == ("cors", "same-origin")


def test_a_kinds_own_mode_changes_nothing() -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL, kind="font", mode="cors") == build_request(
        ENGINE_PERSONA, "GET", URL, kind="font"
    )


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
def test_a_prefetch_in_cors_mode_gets_an_origin_and_the_accept_that_chrome_gives_one(persona: Persona) -> None:
    # Blink puts the Origin first, as for any element's, and PrefetchURLLoader of Chrome 155 to 157 puts the Accept in
    # place of the frame's, which is longer than CORS safelists.
    built = build_request(persona, "GET", URL, kind="prefetch", mode="cors", credentials="same-origin")
    lines = persona.request_defaults(RequestKind.PREFETCH)["headers"]
    changed = {"Accept": "application/signed-exchange;v=b3;q=0.7,*/*;q=0.8", "Sec-Fetch-Mode": "cors"}

    assert built["headers"] == (("Origin", "<origin>"), *((name, changed.get(name, value)) for name, value in lines))
    # So that the Session keeps that Origin of its own origin too, where CorsURLLoader would add none.
    assert built["fetch"].request_context == "prefetch"
    assert build_request(persona, "GET", URL, kind="prefetch", mode="no-cors") == build_request(
        persona, "GET", URL, kind="prefetch"
    )
    mine = build_request(persona, "GET", URL, kind="prefetch", mode="cors", headers={"accept": "text/plain"})
    assert dict(mine["headers"])["Accept"] == "text/plain"


@pytest.mark.parametrize(
    ("kind", "method", "options", "message"),
    [
        ("fetch", "GET", {"credentials": "everything"}, "credentials has to be one of"),
        ("fetch", "GET", {"mode": "navigate"}, "mode has to be one of"),
        ("navigation", "GET", {"mode": "cors"}, "navigates"),
        ("iframe", "GET", {"credentials": "omit"}, "navigates"),
        ("frame", "GET", {"mode": "cors"}, "navigates"),
        ("worker", "GET", {"mode": "cors"}, "same-origin"),
        ("xslt", "GET", {"mode": "no-cors"}, "same-origin"),
        ("fetch", "PUT", {"mode": "no-cors"}, "no-cors with PUT"),
    ],
)
def test_a_credentials_mode_or_a_mode_that_the_kind_cannot_have_is_refused(
    kind: str, method: str, options: dict[str, str], message: str
) -> None:
    with pytest.raises(ValueError, match=message):
        build_request(
            ENGINE_PERSONA, method, URL, kind=kind, credentials=options.get("credentials"), mode=options.get("mode")
        )


def test_a_navigation_takes_its_own_credentials_mode() -> None:
    assert build_request(ENGINE_PERSONA, "GET", URL, credentials="include") == build_request(ENGINE_PERSONA, "GET", URL)


@pytest.mark.parametrize("persona", PERSONAS, ids=_persona_id)
def test_a_ping_is_a_post_of_ping_as_text_ping_that_says_where_its_link_goes(persona: Persona) -> None:
    built = build_request(persona, "post", URL, kind="ping", headers={"ping-to": "https://a.test/next"})

    assert built["method"] == "POST"
    assert built["body"] == b"PING"
    headers = dict(built["headers"])
    assert headers["Content-Type"] == "text/ping"
    assert headers["Cache-Control"] == "max-age=0"
    assert headers["Ping-To"] == "https://a.test/next"
    assert "ping-to" in built["fetch"].fixed_headers
    assert built["fetch"].request_context == "ping"


@pytest.mark.parametrize(
    ("method", "options", "message"),
    [
        ("GET", {"headers": {"Ping-To": "https://a.test/"}}, "a ping is a POST, not GET"),
        ("POST", {"headers": {"Ping-To": "https://a.test/"}, "data": "PING"}, "takes no data, json or files"),
        ("POST", {"headers": {"Ping-To": "https://a.test/"}, "json": {}}, "takes no data, json or files"),
        ("POST", {}, "headers needs a Ping-To"),
        ("POST", {"headers": {"Ping-To": None}}, "headers needs a Ping-To"),
        ("POST", {"headers": {"Ping-To": "https://a.test/"}, "mode": "cors"}, "a ping goes in mode no-cors"),
    ],
)
def test_a_ping_that_chrome_never_sends_is_refused(method: str, options: dict[str, Any], message: str) -> None:
    with pytest.raises(ValueError, match=message):
        build_request(ENGINE_PERSONA, method, URL, kind="ping", **options)


class _FileNotToTouch(io.BytesIO):
    """A file whose reads, seeks and tells all fail, as a refused request must not look at its body."""

    def read(self, size: int | None = -1, /) -> bytes:
        raise AssertionError("read")

    def seek(self, offset: int, whence: int = 0, /) -> int:
        raise AssertionError("seek")

    def tell(self) -> int:
        raise AssertionError("tell")


def test_a_refused_ping_leaves_a_callers_files_and_file_as_they_were() -> None:
    files = iter([("f", b"one")])
    file = _FileNotToTouch(b"two")
    ping_to = {"Ping-To": "https://a.test/"}

    with pytest.raises(ValueError, match="takes no data, json or files"):
        build_request(ENGINE_PERSONA, "POST", URL, kind="ping", headers=ping_to, files=files)
    with pytest.raises(ValueError, match="takes no data, json or files"):
        build_request(ENGINE_PERSONA, "POST", URL, kind="ping", headers=ping_to, data=file)

    assert list(files) == [("f", b"one")]
