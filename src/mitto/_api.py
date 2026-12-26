"""The public API: a Session, and get() as a shortcut that opens one for a single request."""

import os
from collections.abc import Generator, Sequence
from contextlib import contextmanager
from types import TracebackType
from typing import Self, Unpack

from mitto._arguments import require_type
from mitto._hand import Hand
from mitto._input import Typist
from mitto._machine import Machine
from mitto._native import PrivateSettings, encode_url, iter_body, wait_for_response
from mitto._page import Page
from mitto._persona import ENGINE_RELEASE_PERSONA
from mitto._request import RequestOptions
from mitto._response import Response, ResponseStream, to_response, to_response_stream
from mitto._session_state import ABOUT_BLANK, SessionState
from mitto._timeout import Timeout, to_seconds

__all__ = ["Session", "get"]


class Session:
    """A long-lived client that holds one Chrome-like browsing state: its Persona, Machine, cookies, cache and connections.

    It also keeps which client hints each origin has asked for, and sends those as Chrome does, with the values of its
    Machine for those that follow the machine. See docs/persona.md.

    One Session may run requests from several threads at once. Close it with close() or a with statement, which ends the
    requests still running, but not while another thread is starting one or using its cookies.

    Each method takes the keyword arguments of RequestOptions: `params`, `headers`, `kind`, `initiator`, `timeout`,
    `follow_redirects`, `data`, `json` and `files`.

    Attributes:
        cookies: The cookies, which //net sets from responses and sends with requests.
    """

    def __init__(
        self,
        *,
        persona: str = ENGINE_RELEASE_PERSONA,
        machine: Machine | None = None,
        accept_language: str | None = None,
        additional_trust_anchors: Sequence[str] = (),
        timeout: float | Timeout | None = None,
        cookie_file: str | os.PathLike[str] | None = None,
        proxy: str | None = None,
        cache: str | os.PathLike[str] | None = None,
        _settings: PrivateSettings | None = None,
        _storage: str | os.PathLike[str] | None = None,
        _allow_popups: bool = False,
        _windows_fonts: str | os.PathLike[str] | None = None,
    ) -> None:
        """Create the Session.

        Args:
            persona: The Persona to present, such as "chrome_157_windows". The default is the Engine Release's.
            machine: The Machine to claim, whose values go in the client hints that follow the machine. The default draws
                one with Machine.draw(), so that each Session has its own, unless `cookie_file` holds one.
            accept_language: The value of the Accept-Language header in place of the Persona's. An empty string sends none.
            additional_trust_anchors: Root certificates that this Session trusts beside the Chrome Root Store. Each entry is
                the text of a PEM file that holds at least one. A self-signed server certificate can be its own root. The
                network stack refuses QUIC to a root that is not known, so a server whose chain ends at one of these is
                reached over HTTP/1.1 or HTTP/2, whatever its Alt-Svc says.
            timeout: What a request's `timeout` defaults to: a number is the total time in seconds, and a Timeout sets each
                timer. The default runs no timer, leaving what //net has of its own.
            cookie_file: A file to keep the cookies in, with the Machine. They load from it now, if it exists, and the
                Session claims the Machine it holds. close() saves them to it, as Cookies.save() does. A crash loses what
                came after the last save, which a caller can make more often with `session.cookies.save(path)`. The
                default keeps them only until the Session closes.
            proxy: The proxy for every request, as a URL: "http://user:password@host:port", or the same with the scheme
                https or socks5. A username and password are percent-encoded, and answer the proxy when it asks, as they do
                in Chrome once a person has typed them. A SOCKS5 proxy, which Chrome has no way to answer, gets them by
                RFC 1929, each at most 255 bytes once decoded. As in Chrome, a request to localhost, a *.localhost name or
                a loopback address goes around the proxy, and a proxy that fails is an error and not a reason to go
                directly. The default reaches each server directly, whatever the system's proxy settings say.
            cache: Where to keep responses, which //net then answers from and revalidates as Chrome's HTTP cache does, split
                by the top-level site of the page a request comes from. A directory, made if it does not exist, is what
                Chrome has and keeps them for later Sessions too. //net only touches its subdirectory Cache_Data, and one
                Session at a time can have the directory, in any process. "memory" keeps them until the Session closes, as
                Chrome's Incognito mode does, and a server can tell the two apart by the stream a 304 cancels over HTTP/2.
                Write "./memory" for a directory of that name. The default keeps no responses, where a real Chrome always
                has a cache, so a server sees each request.
            _settings: Settings that only tests need, which are not part of the public API.
            _storage: A directory to keep what this Session's Pages store in, localStorage and the rest, as Chrome keeps
                a profile's, and the Machine whose storage it is, made if it does not exist. A Session that opens on it
                loads what is there and claims its Machine. One Session at a time can have it, in any process. The default
                keeps it in memory until the Session closes, though it acts as a normal window's: its quota comes from
                the disk that holds the user's home folder, and IndexedDB keeps the locks of a profile on disk.
                sessionStorage lasts as long as its Page either way. Private until the Runtime ships, as the Page API is.
            _allow_popups: Whether this Session's Pages may open windows, Popups, without the user's activation, as Chrome
                lets a page where its setting "Sites can send pop-ups and use redirects" allows them. The default blocks
                each window that a page opens, as Chrome's pop-up blocker does where a page has no user activation, which a
                Page never has. Private until the Runtime ships, as the Page API is.
            _windows_fonts: A folder with your own copies of Windows' font files, by all of whose rules this Session's
                Pages then shape text. The default shapes it by the numbers that mitto has of the fonts, which hold only
                some of their rules. A file counts only if it is byte for byte one that a Machine's Windows has, whatever
                its name, and any other is left out without a word. The files are read as Pages first draw text in them,
                and a file that has changed or gone by then is left out too. mitto only reads the folder, and writes
                nothing of it. You need the right to use the copies, which come with Windows and which mitto does not
                have to give. Private until the Runtime ships, as the Page API is.

        Raises:
            TypeError: If an argument is of a type it does not take, which the message names: `persona` that is not text,
                `machine` that is neither a Machine nor None, `accept_language` or `proxy` that is neither text nor None,
                `additional_trust_anchors` that is text, or holds anything but text, `timeout` that is neither a number, a
                Timeout nor None, `cookie_file`, `cache`, `_storage` or `_windows_fonts` that is neither text, a path
                nor None, or `_allow_popups` that is not True or False.
            ValueError: If there is no such Persona, the native core refuses `accept_language` or
                `additional_trust_anchors`, `timeout` is not a positive number of at most 2,000,000 seconds,
                `cookie_file` does not hold cookies that this Session can use or holds another Machine than `machine`,
                `proxy` cannot be used, `cache`, `_storage` or `_windows_fonts` is an empty string, `_storage` names
                another Machine than `machine` or `cookie_file`, or no file in `_windows_fonts` is as large as one of
                Windows' font files. The message leaves out `proxy`, which may hold a password.
            OSError: If `cookie_file` exists and cannot be read, a cache cannot be kept in the directory of `cache` or
                storage in that of `_storage`, another Session has either directory open, or `_windows_fonts` is not a
                directory that can be listed.
            NativeLibraryError: If the native library cannot be used.
        """
        self._state = SessionState(
            persona=persona,
            machine=machine,
            accept_language=accept_language,
            additional_trust_anchors=additional_trust_anchors,
            timeout=timeout,
            cookie_file=cookie_file,
            proxy=proxy,
            cache=cache,
            settings=_settings,
            storage=_storage,
            allow_popups=_allow_popups,
            windows_fonts=_windows_fonts,
        )
        self._native = self._state.native
        self.cookies = self._state.cookies

    def __enter__(self) -> Self:
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        self.close()

    @property
    def machine(self) -> Machine:
        """The Machine this Session claims, which `cookie_file` or `machine` gave or which was drawn for it."""
        return self._state.machine

    def close(self) -> None:
        """Save the cookies to `cookie_file`, if it has one, and close the Session's connections and any cache on disk.

        Requests still running end with a RequestError, and so do later ones. A response that arrives during this call
        may not reach the file. The connections close even if the save fails, and a second call does nothing. Another
        Session can open the same `cache` once this has returned.

        Raises:
            OSError: If `cookie_file` cannot be written.
        """
        self._state.close()

    def request(self, method: str, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Fetch `url` and block until the whole response has arrived, with the GIL released while it waits.

        Args:
            method: The HTTP method. Fetch's normalized methods are sent in upper case however they are given, as Chrome
                does, and any other is sent as it is written.
            url: The URL to fetch.
            **options: See RequestOptions.

        Raises:
            TypeError: If an argument is of a type it does not take, which the message names: `method`, `url` or
                `initiator` that is not text, `kind` that is not a Request Kind or its value, `follow_redirects` that is
                neither True nor False, `params` that is not a mapping or pairs of text, `headers` that is not a mapping
                with text for names and text or None for values, `timeout` that is neither a number, a Timeout nor None,
                `data` of no type that makes a body or a mapping in it that holds a name or value that is not text,
                `files` that is not a mapping or pairs with text for names or holds a file of another form, or `json` that
                holds a value that JSON has no form of. Also if a stream gives something other than bytes.
            ValueError: If `url`, `initiator` or a Referer in `headers` holds a NUL character or cannot be encoded as UTF-8,
                which the message names, a header cannot be encoded as Latin-1, `kind` is not a Request Kind, two names in
                `headers` differ only in case or `timeout` is not a positive number of at most 2,000,000 seconds. Also if
                the arguments of a body do not go together, `json` holds a NaN or an infinity, a body goes with GET or
                HEAD or with a Request Kind that Chrome sends none with, or a stream does not keep to its `Content-Length`.
            RequestError: If the request ends without a response. Its subclass says what a caller does next, and a timer
                that runs out is a RequestTimeoutError. A proxy that asks for credentials this Session does not have, or
                refuses those it has, is a ProxyError with ERR_PROXY_AUTH_REQUESTED, except that a SOCKS5 proxy asking a
                Session with none ends in ERR_SOCKS_CONNECTION_FAILED. An HTTP error status such as 404 is a response,
                which Response.raise_for_status() turns into an error. An invalid header or method, or an `initiator` that
                is not a valid URL, ends the request with ERR_INVALID_ARGUMENT.
            Exception: Whatever a stream's file or iterable raises, which ends the request.
        """
        return to_response(self._native.request(**self._state.build(method, url, options)))

    @contextmanager
    def stream(self, method: str, url: str, **options: Unpack[RequestOptions]) -> Generator[ResponseStream]:
        """Fetch `url` in a with statement, and read the response's body as it arrives.

        Entering the with statement blocks until the response's headers have arrived, with any stream body gone by then,
        and the GIL released while it waits. Leaving it ends the request if that is still running.

        Args:
            method: The HTTP method, as for request().
            url: The URL to fetch.
            **options: See RequestOptions.

        Raises:
            TypeError: As for request().
            ValueError: As for request().
            RequestError: As for request(), on entering the with statement. An end before the end of the body is raised by
                what reads it.
            Exception: Whatever a stream's file or iterable raises, which ends the request.
        """
        with self._native.start(**self._state.build(method, url, options)) as request:
            started, history = wait_for_response(request)
            yield to_response_stream(started, history, iter_body(request))

    def get(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a GET request, as request() does."""
        return self.request("GET", url, **options)

    def post(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a POST request, as request() does."""
        return self.request("POST", url, **options)

    def put(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a PUT request, as request() does."""
        return self.request("PUT", url, **options)

    def patch(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a PATCH request, as request() does."""
        return self.request("PATCH", url, **options)

    def delete(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a DELETE request, as request() does."""
        return self.request("DELETE", url, **options)

    def head(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send a HEAD request, as request() does."""
        return self.request("HEAD", url, **options)

    def options(self, url: str, **options: Unpack[RequestOptions]) -> Response:
        """Send an OPTIONS request, as request() does."""
        return self.request("OPTIONS", url, **options)

    def _open_page(self, url: str, *, timeout: float | None = None) -> Page:
        """Open a Page for `url` on this Session, whose scripts run in a process of its own. Private until the Runtime ships.

        The Page navigates to `url` through this Session, as `self.get(url)` sends it, follows its redirects, and loads the
        response as its document, whose classic scripts run in document order. This returns once the document has stopped
        loading, as Chrome's browser hears it: its window's load event has fired, or window.stop(), or a navigation that
        it started and that Chrome's browser dropped, such as a form's submission that form-action refuses, ended its
        loading first. The Page's requests and document.cookie are this Session's, and its requests run no timers, as
        Chrome's have none. "about:blank" navigates nowhere, as a new tab's first document needs no request. Starting the
        Page's process takes a few milliseconds. Closing the Session ends the Page, which still needs closing.

        Args:
            url: Where the Page navigates.
            timeout: How many seconds to wait for the document to load, or None to wait for as long as it takes.

        Raises:
            TypeError: If `url` is not text, or `timeout` is neither a number nor None.
            ValueError: If `url` holds a NUL character or cannot be encoded as UTF-8, `timeout` is not a positive number of
                at most 2,000,000 seconds, or this Session has been closed.
            NativeLibraryError: If the native library cannot be used, or this build of mitto has no Runtime.
            OSError: If the Page's process cannot start.
            RequestError: If the navigation failed, of the type that `self.get(url)` raises for that failure. The Page is
                closed then.
            PageEndedError: If the Page ended before its document loaded.
            PageTimeoutError: If `timeout` passed first. The Page is closed then.
        """
        require_type("url", url, str, "text")
        encode_url(url)
        seconds = to_seconds(timeout)
        state = self._state
        page = Page(state.open_page(url), url, Typist(state.typing_style), Hand(state.hand_style), state.machine.scale)
        if url == ABOUT_BLANK:
            return page
        try:
            page.wait_for_load(seconds)
        except BaseException:
            page.close()
            raise
        return page


def get(url: str, **options: Unpack[RequestOptions]) -> Response:
    """Send a GET request on a Session of its own, and close that Session before returning or raising.

    The Session presents the Engine Release's Persona, claims a Machine drawn for it and keeps no responses, so each call
    starts with no cookies or connections and leaves none for the next, as a new browser would. The whole response has
    arrived when this returns, as for Session.get(), so it stays whole once the Session has closed.

    Takes the arguments of Session.get(). A navigation is the default, as it is there.

    Raises:
        TypeError: As Session.request() does.
        ValueError: As Session.request() does.
        NativeLibraryError: If the native library cannot be used.
        RequestError: As Session.request() does.
    """
    # An invalid URL is reported before anything else, whether or not there is a native library.
    require_type("url", url, str, "text")
    encode_url(url)
    # The cache is named, so that the call keeps no responses whatever a Session keeps by default.
    with Session(cache=None) as session:
        return session.get(url, **options)
