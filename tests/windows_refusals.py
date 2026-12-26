"""Asking again where Windows itself refuses the one real connect that a test leaves a Session."""

import sys
import warnings
from collections.abc import Callable

from mitto import RequestError

# How many times in all a Session tries a connect that the system refuses, as Windows does now and then.
CONNECT_ATTEMPTS = 3

# What //net makes of a refusal, and what its SOCKS5 connect makes of any error of the connect below it.
_REFUSALS = frozenset({"ERR_NO_BUFFER_SPACE", "ERR_ADDRESS_IN_USE"})
PROXY_CONNECT_FAILED = "ERR_PROXY_CONNECTION_FAILED"


def past_a_refusal_of_windows[T](request: Callable[[], T], *hidden_as: str) -> T:
    """Make a request of a Session whose setting `refused_connects` fails all its attempts at a connect but the last, and
    make it once more if Windows refuses that one.

    Windows refuses about one connect in 7,000 before it sends anything (docs/building.md). A Session tries such a connect
    again, but here the made-up refusals have used up its tries. No other system does this, so there any error fails the
    test, and on Windows a second one does.

    Args:
        request: What makes the request, on a connection of its own.
        hidden_as: What else a refusal may be called, as by the proxy that the connect was for.
    """
    try:
        return request()
    except RequestError as error:
        if sys.platform != "win32" or error.name not in _REFUSALS.union(hidden_as):
            raise
        warnings.warn(f"{error}, which Windows does now and then, so the request is made once more", stacklevel=2)
    return request()
