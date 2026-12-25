"""Tests of how two normal forms are compared. They need no native library."""

from typing import Any

from hypothesis import given, settings
from hypothesis import strategies as st

from tests.parity.conftest import sample_form
from tools.capture.recording import Json
from tools.parity import differences


def diff(baseline: Any, mitto: Any) -> list[tuple[str, Json, Json]]:
    return list(differences(baseline, mitto))


def extension(form: dict[str, Any], name: str) -> dict[str, Any]:
    return next(item for item in form["tls"]["extensions"] if item["type"] == name)


def test_a_field_on_one_side_only_differs_from_nothing() -> None:
    assert diff({"a": {"b": 1}}, {"a": {}}) == [("a.b", 1, None)]
    assert diff({"a": {}}, {"a": {"b": 1}}) == [("a.b", None, 1)]


def test_a_difference_inside_an_extension_is_in_the_extensions_field() -> None:
    mitto = sample_form("http2")
    extension(mitto, "supported_groups")["groups"].pop()

    assert diff(sample_form("http2"), mitto) == [
        (
            "tls.extensions.supported_groups.groups",
            ["GREASE", "X25519MLKEM768", "x25519", "secp256r1", "secp384r1"],
            ["GREASE", "X25519MLKEM768", "x25519", "secp256r1"],
        )
    ]


def test_headers_compare_by_name() -> None:
    baseline = {"headers": ["host: a", "accept: b", "user-agent: c"]}
    mitto = {"headers": ["host: a", "user-agent: d", "x-extra: e"]}

    assert diff(baseline, mitto) == [
        ("headers.accept", "accept: b", None),
        ("headers.user-agent", "user-agent: c", "user-agent: d"),
        ("headers.x-extra", None, "x-extra: e"),
    ]


def test_the_name_of_a_header_keeps_its_case() -> None:
    assert diff({"headers": ["Accept: a"]}, {"headers": ["accept: a"]}) == [
        ("headers.Accept", "Accept: a", None),
        ("headers.accept", None, "accept: a"),
    ]


def test_pseudo_headers_and_empty_values_have_names() -> None:
    assert diff({"headers": [":path: /", "user-agent: "]}, {"headers": [":path: /a", "user-agent: b"]}) == [
        ("headers.:path", ":path: /", ":path: /a"),
        ("headers.user-agent", "user-agent: ", "user-agent: b"),
    ]


def test_repeated_headers_compare_in_turn() -> None:
    assert diff({"headers": ["cookie: a", "cookie: b"]}, {"headers": ["cookie: a"]}) == [
        ("headers.cookie#2", "cookie: b", None)
    ]


def test_the_order_looks_only_at_headers_on_both_sides() -> None:
    assert diff({"headers": ["a: 1", "b: 2", "c: 3"]}, {"headers": ["a: 1", "c: 3"]}) == [("headers.b", "b: 2", None)]
    assert diff({"headers": ["a: 1", "b: 2", "c: 3"]}, {"headers": ["c: 3", "a: 1"]}) == [
        ("headers.b", "b: 2", None),
        ("headers.<order>", ["a", "c"], ["c", "a"]),
    ]
    assert diff({"frames": [{"type": "a"}, {"type": "b"}]}, {"frames": [{"type": "b"}, {"type": "a"}]}) == [
        ("frames.<order>", ["a", "b"], ["b", "a"])
    ]


def test_values_of_different_shapes_differ_as_a_whole() -> None:
    assert diff({"a": [1]}, {"a": {"b": 1}}) == [("a", [1], {"b": 1})]
    assert diff({"a": ["x: 1"]}, {"a": ["y"]}) == [("a", ["x: 1"], ["y"])]
    assert diff({"a": 1}, {"a": None}) == [("a", 1, None)]


_FORMS = st.recursive(
    st.none()
    | st.booleans()
    | st.integers(0, 2)
    | st.sampled_from(["GREASE", "plain", "a: 1", "a: 2", "b: 1", "a#2: 1"]),
    lambda children: (
        st.lists(children, max_size=4) | st.dictionaries(st.sampled_from(["type", "x", "y"]), children, max_size=3)
    ),
    max_leaves=12,
)


@settings(derandomize=True, deadline=None)
@given(_FORMS, _FORMS)
def test_there_is_a_difference_exactly_when_two_forms_are_not_equal(baseline: Json, mitto: Json) -> None:
    assert bool(diff(baseline, mitto)) == (baseline != mitto)
