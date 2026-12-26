"""Tests of asking again where Windows refuses a connect. A stand-in makes the request, so they need no native library."""

import sys

import pytest

from mitto import ProxyError, RequestError
from tests.windows_refusals import PROXY_CONNECT_FAILED, past_a_refusal_of_windows

_NO_BUFFER_SPACE = RequestError("http://127.0.0.1/", -176, "GET", "ERR_NO_BUFFER_SPACE")
_ADDRESS_IN_USE = RequestError("http://127.0.0.1/", -147, "GET", "ERR_ADDRESS_IN_USE")
_PROXY_FAILED = ProxyError("http://127.0.0.1/", -130, "GET", PROXY_CONNECT_FAILED)


class _Request:
    """Fails with each of these errors in turn, and then succeeds."""

    def __init__(self, *errors: RequestError) -> None:
        self._errors = list(errors)
        self.made = 0

    def __call__(self) -> str:
        self.made += 1
        if self._errors:
            raise self._errors.pop(0)
        return "answered"


@pytest.fixture
def on_windows(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(sys, "platform", "win32")


@pytest.mark.usefixtures("on_windows")
@pytest.mark.parametrize("refusal", [_NO_BUFFER_SPACE, _ADDRESS_IN_USE], ids=lambda error: error.name)
def test_a_refusal_of_windows_has_the_request_made_once_more(refusal: RequestError) -> None:
    request = _Request(refusal)

    with pytest.warns(UserWarning, match=refusal.name):
        assert past_a_refusal_of_windows(request) == "answered"

    assert request.made == 2


@pytest.mark.usefixtures("on_windows")
def test_a_second_refusal_fails() -> None:
    request = _Request(_NO_BUFFER_SPACE, _NO_BUFFER_SPACE)

    with pytest.warns(UserWarning, match=_NO_BUFFER_SPACE.name), pytest.raises(RequestError):
        past_a_refusal_of_windows(request)

    assert request.made == 2


@pytest.mark.usefixtures("on_windows")
def test_the_error_of_a_proxy_counts_only_where_a_test_says_so() -> None:
    with pytest.raises(ProxyError):
        past_a_refusal_of_windows(_Request(_PROXY_FAILED))
    with pytest.warns(UserWarning, match=PROXY_CONNECT_FAILED):
        assert past_a_refusal_of_windows(_Request(_PROXY_FAILED), PROXY_CONNECT_FAILED) == "answered"


@pytest.mark.parametrize("platform", ["darwin", "linux"])
def test_no_other_system_refuses_a_connect(monkeypatch: pytest.MonkeyPatch, platform: str) -> None:
    monkeypatch.setattr(sys, "platform", platform)
    request = _Request(_NO_BUFFER_SPACE)

    with pytest.raises(RequestError):
        past_a_refusal_of_windows(request)

    assert request.made == 1
