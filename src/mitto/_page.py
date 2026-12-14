"""A Page, whose scripts run in a process of their own on the Engine Release's V8, on the Session that opened it.

Private until the Runtime ships: Session._open_page() opens one, and AsyncSession._open_page() an AsyncPage. Opening one
navigates it to its URL through its Session, and returns once the document and its classic scripts have loaded. Its scripts
run in that document's context, which has V8's built-ins, its console and the interfaces that the bindings have so far.
The windows that its pages open, its Popups, run in the same process, where a Session allows pop-ups. docs/runtime.md says
more.

What a Page's process sends waits in the native core, as a request's events do. Page takes it with the GIL released, as
the requests of Session do, and AsyncPage when the Session's event fd, or its waiting thread on Windows, names the Page.
"""

import contextlib
import json
import threading
import time
from collections import deque
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from types import TracebackType
from typing import Any, Self

from mitto._arguments import require_type
from mitto._errors import PageEndedError, PageTimeoutError, ScriptError
from mitto._native import (
    OWN_WINDOW,
    ConsoleMessage,
    KnownGap,
    NativePage,
    NativePageEvent,
    PageEnded,
    PageErrorCode,
    PageEvaluated,
    PageLoaded,
    PageNavigated,
    PageNavigationStarted,
    PageUrlChanged,
    PageWindowClosed,
    PageWindowOpened,
    UncaughtError,
)
from mitto._session_state import ABOUT_BLANK
from mitto._timeout import to_seconds

__all__ = [
    "EVENTS_PER_TURN",
    "KEPT_REPORTS",
    "KEPT_REPORT_TEXT",
    "OPENING_PASSED",
    "ConsoleMessage",
    "Page",
    "PageNavigation",
    "PagePopup",
    "PageRecord",
    "WindowRecord",
    "loaded_url",
    "navigation_of",
    "outcome_of",
    "popup_loaded",
    "take_waiting_events",
]

# How many console messages, and how many uncaught errors, a Page keeps: the last ones, and at most this many characters of
# their text, so that a Page that writes long messages cannot fill the caller's memory. The native core lets as many wait.
KEPT_REPORTS = 1000
KEPT_REPORT_TEXT = 32 * 1024 * 1024

# How many events a call takes at most before it looks for its result again, so that a Page that writes to the console
# without end cannot keep a call from its result or its timeout.
EVENTS_PER_TURN = 100

# The script that a wait for a Popup's load runs in a Popup that no navigation has started in yet, whose result comes
# after the start of the navigation that the Popup's open() started, if any, so that the wait can tell a Popup that stays
# at about:blank from one whose navigation has not arrived yet.
OPENING_PASSED = "0"


class LastReports[T]:
    """The last reports of one kind that a Page sent: at most KEPT_REPORTS of them, and KEPT_REPORT_TEXT characters of text.

    The oldest go first, and the newest stays, however long it is.
    """

    def __init__(self, text_of: Callable[[T], str]) -> None:
        self._text_of = text_of
        self._reports: deque[T] = deque()
        self._text = 0

    def __iter__(self) -> Iterator[T]:
        return iter(self._reports)

    def __len__(self) -> int:
        return len(self._reports)

    def append(self, report: T) -> None:
        self._reports.append(report)
        self._text += len(self._text_of(report))
        while len(self._reports) > 1 and (len(self._reports) > KEPT_REPORTS or self._text > KEPT_REPORT_TEXT):
            self._text -= len(self._text_of(self._reports.popleft()))


@dataclass(frozen=True, slots=True)
class PageNavigation:
    """A navigation that a Page's document started, once it has ended.

    Attributes:
        url: The URL of the document that it loaded, after any redirects, the document's new URL for one within the
            document, or the URL that it ended at with no document.
        status: The response's HTTP status code, or 0 for one within the document.
        same_document: Whether it stayed within the document, as one to a fragment does, with no request.
        kept_document: Whether it ended with no document, as one whose response is a 204 or a download does, and the
            Page kept the one it had.
        restored: Whether it went back to a document that the back/forward cache kept, as Chrome's does for a traversal
            of the session history, with no request: the document is the one that the Page left, as it was, and its
            status the one its response had.
    """

    url: str
    status: int
    same_document: bool = False
    kept_document: bool = False
    restored: bool = False


@dataclass(slots=True)
class _OwnNavigation:
    """A navigation that a Page's document started, as its events tell of it.

    Attributes:
        url: Where it goes, until it ends.
        navigated: How it ended, for one to another document, once it has.
        same_document: Whether it stayed within the document.
        done: Whether it has ended: its document has loaded or given way to another, or it ended with none, or failed.
    """

    url: str
    navigated: PageNavigated | None = None
    same_document: bool = False
    done: bool = False


class WindowRecord:
    """What a Page's events have said of one of its windows, its own or a Popup. It neither waits nor locks.

    Attributes:
        number: OWN_WINDOW for the Page's own window, or the number that the Popup's PageWindowOpened gave.
        navigated: How the navigation that opened the Page went, once its event has come, in the Page's own window.
        loaded: Whether a top-level document of the window has stopped loading as PageLoaded says: its window's load
            event has been dispatched, or window.stop() or a dropped navigation ended its loading first. In a Popup,
            only a document that its first navigation or a later one brought counts.
        stopped_loading: Whether a document stopped loading before it had loaded, with no new document to load after it:
            a navigation that it started ended with no document of its own, or the back/forward cache restored the
            document before it.
        document_url: The URL of the window's document, once a navigation has given it one, and about:blank's before
            that in a Popup.
        closed: How the Popup closed, once it has.
    """

    def __init__(self, number: int, document_url: str | None = None) -> None:
        self.number = number
        self.navigated: PageNavigated | None = None
        self.loaded = False
        self.stopped_loading = False
        self.document_url = document_url
        self.closed: PageWindowClosed | None = None
        # The navigations that the window's documents, or its opener's, started, in order, each until a caller takes it
        # once it has ended, and the one whose document loads.
        self._navigations: deque[_OwnNavigation] = deque()
        self._loading: _OwnNavigation | None = None
        # A Popup's first navigation to another document, which its opener's open() starts where it gives a URL.
        self._first: _OwnNavigation | None = None

    def add(self, event: PageNavigated | PageLoaded | PageNavigationStarted | PageUrlChanged) -> None:
        """Sort an event of the window."""
        match event:
            case PageNavigated():
                self._navigated(event)
            case PageLoaded():
                self.loaded = True
                if self._loading is not None:
                    self._loading.done = True
                    self._loading = None
            case PageNavigationStarted(url=url):
                navigation = _OwnNavigation(url)
                if self.number != OWN_WINDOW and self._first is None:
                    self._first = navigation
                self._add_navigation(navigation)
            case PageUrlChanged(url=url):
                self.document_url = url
                self._add_navigation(_OwnNavigation(url, same_document=True, done=True))

    def _navigated(self, event: PageNavigated) -> None:
        """Sort how a navigation ended: the one that opened the Page, until a document has started one."""
        navigation = next((n for n in self._navigations if not n.same_document and n.navigated is None), None)
        if navigation is None:
            self.navigated = event
        else:
            navigation.navigated = event
            # A document that the back/forward cache restores comes back as it was, so its navigation starts no load.
            navigation.done = event.net_error != 0 or event.restored
        if event.restored:
            self.document_url = event.url
            if self._loading is not None:
                self._loading.done = True
            self._loading = None
            # The document that comes back stopped loading when it started the navigation that left it, and so may never
            # fire its load event, and the one that it takes the place of does not either.
            if not self.loaded:
                self.stopped_loading = True
            return
        if event.net_error == 0:
            self.document_url = event.url
            # The document of a Popup's first navigation is the one that its loading is of, so what the documents
            # before it did, such as one that a javascript: URL gave, counts no more.
            if navigation is not None and navigation is self._first:
                self.loaded = False
                self.stopped_loading = False
            # A document that has not loaded before another takes its place never will.
            if self._loading is not None:
                self._loading.done = True
            self._loading = navigation
        elif navigation is not None:
            # A document stops loading when it starts a navigation, so one that had not loaded by then never will. Unless
            # another took this one's place, nothing comes to load after it.
            if self._loading is not None:
                self._loading.done = True
                self._loading = None
            if not self.loaded and not event.replaced:
                self.stopped_loading = True

    def _add_navigation(self, navigation: _OwnNavigation) -> None:
        self._navigations.append(navigation)
        # The oldest that have ended go first, so that a caller that takes none cannot fill the memory.
        while len(self._navigations) > KEPT_REPORTS and self._navigations[0].done:
            self._navigations.popleft()

    def take_navigation(self) -> _OwnNavigation | None:
        """Return the oldest navigation of the window that no caller has taken, once it has ended."""
        if self._navigations and self._navigations[0].done:
            return self._navigations.popleft()
        return None

    @property
    def blank(self) -> bool:
        """Whether the window is a Popup in which no navigation to another document has started, so that its document is
        the about:blank that it opened with, which is complete at once. Until a script has run in the Popup after the task
        that opened it, the navigation that its open() started may not have arrived yet."""
        return self.number != OWN_WINDOW and self._first is None

    def load_outcome(self) -> PageNavigated | None:
        """Return how loading the window's document went, once it has, or None until then: in the Page's own window the
        navigation that opened the Page, and in a Popup the first that its opener or its document started, which failed
        or ended with no document, or whose document, or one that a navigation of it started, has fired its load event or
        stopped loading for good."""
        if self.number == OWN_WINDOW:
            navigated = self.navigated
        else:
            navigated = None if self._first is None else self._first.navigated
        if navigated is not None and (navigated.net_error != 0 or self.loaded or self.stopped_loading):
            return navigated
        return None


class PageRecord:
    """What a Page's events have said, sorted for the calls that wait for their results. It neither waits nor locks.

    Attributes:
        console_messages: What the scripts of the Page's windows wrote to the console, the oldest first, as LastReports
            keeps them.
        uncaught_errors: What a console says of each error that no script caught, likewise.
        known_gaps: The members whose behaviour the Runtime lacks that each document reached, in order, likewise.
        ended: How the Page ended, once its event has come.
        own: What the events have said of the Page's own window.
    """

    def __init__(self) -> None:
        # The calls that a caller waits for, with their results once they have arrived.
        self._results: dict[int, PageEvaluated | None] = {}
        self.console_messages: LastReports[ConsoleMessage] = LastReports(lambda message: message.text)
        self.uncaught_errors: LastReports[str] = LastReports(str)
        self.known_gaps: LastReports[str] = LastReports(str)
        self.ended: PageEnded | None = None
        self.own = WindowRecord(OWN_WINDOW)
        # The Popups that are open, in the order they opened, and those that no caller has taken, in the same order.
        self._popups: dict[int, WindowRecord] = {}
        self._new_popups: deque[WindowRecord] = deque()

    @property
    def document_url(self) -> str | None:
        """The URL of the document of the Page's own window, once a navigation has given it one."""
        return self.own.document_url

    @property
    def popups(self) -> list[WindowRecord]:
        """The Popups that are open, in the order they opened, and none once the Page has ended."""
        return [] if self.ended is not None else list(self._popups.values())

    def expect(self, call: int) -> None:
        """Keep the result of `call` when it arrives, until take() or forget() asks for it."""
        self._results[call] = None

    def forget(self, call: int) -> None:
        """Stop keeping the result of `call`, which nobody waits for any longer, and drop it if it has arrived."""
        self._results.pop(call, None)

    def take(self, call: int) -> PageEvaluated | None:
        """Return the result of `call` if it has arrived, which forget() then drops, or its failure once the Page has ended.

        Each call that has no result when the Page ends fails as the Page ended, and its own event may come later, or with
        nothing to say that it has, as when the Session has closed.
        """
        if (evaluated := self._results.get(call)) is not None:
            return evaluated
        if self.ended is not None:
            return PageEvaluated(call=call, error=self.ended.error, message=self.ended.message)
        return None

    def add(self, event: NativePageEvent) -> None:
        """Sort an event of the Page. A result that nobody waits for any longer goes, and so does an event of a window
        that has closed."""
        match event:
            case PageEvaluated(call=call) if call in self._results:
                self._results[call] = event
            case ConsoleMessage():
                self.console_messages.append(event)
            case UncaughtError(text=text):
                self.uncaught_errors.append(text)
            case KnownGap(name=name):
                self.known_gaps.append(name)
            case PageEnded():
                self.ended = event
            case PageNavigated() | PageLoaded() | PageNavigationStarted() | PageUrlChanged():
                window = self.own if event.window == OWN_WINDOW else self._popups.get(event.window)
                if window is not None:
                    window.add(event)
            case PageWindowOpened(window=number, url=url):
                popup = WindowRecord(number, url)
                self._popups[number] = popup
                self._new_popups.append(popup)
                self._bound_new_popups()
            case PageWindowClosed(window=number):
                if (popup := self._popups.pop(number, None)) is not None:
                    popup.closed = event
                    self._bound_new_popups()
            case PageEvaluated():
                pass

    def _bound_new_popups(self) -> None:
        """Let the oldest Popups that no caller has taken and that have closed go past KEPT_REPORTS of them, wherever
        they are among the open ones, so that a caller that takes none cannot fill the memory."""
        while len(self._new_popups) > KEPT_REPORTS:
            oldest_closed = next((popup for popup in self._new_popups if popup.closed is not None), None)
            if oldest_closed is None:
                return
            self._new_popups.remove(oldest_closed)

    def take_popup(self) -> WindowRecord | PageEnded | None:
        """Return the oldest Popup that no caller has taken, which may have closed since, or how the Page ended first."""
        if self._new_popups:
            return self._new_popups.popleft()
        return self.ended

    def take_navigation(self, window: WindowRecord) -> _OwnNavigation | PageEnded | PageWindowClosed | None:
        """Return the oldest navigation of `window` that no caller has taken, once it has ended, or how the Page ended or
        the Popup closed first."""
        return window.take_navigation() or self.ended or window.closed

    def load_outcome(self) -> PageNavigated | PageEnded | None:
        """Return how loading the document of the Page's own window went, once it has, as WindowRecord.load_outcome()
        says, or how the Page ended first."""
        return self.own.load_outcome() or self.ended

    def popup_load_outcome(
        self, popup: WindowRecord
    ) -> PageNavigated | PageLoaded | PageEnded | PageWindowClosed | None:
        """Return how loading the document of `popup` went, once it has, as WindowRecord.load_outcome() says, a
        PageLoaded for one that is still blank and open, or how the Page ended or the Popup closed first."""
        if popup.blank:
            return self.ended or popup.closed or PageLoaded(window=popup.number)
        return popup.load_outcome() or self.ended or popup.closed


def take_waiting_events(native: NativePage, record: PageRecord, limit: int = EVENTS_PER_TURN) -> bool:
    """Sort the events that wait in the native core, without waiting, up to `limit` of them.

    Returns:
        Whether it stopped at `limit`, with more events perhaps waiting.

    Raises:
        ValueError: If the Page has been closed.
    """
    for _ in range(limit):
        event = native.next_event(0)
        if event is None:
            return False
        record.add(event)
    return True


def loaded_url(native: NativePage, url: str, record: PageRecord, outcome: PageNavigated | PageEnded) -> str:
    """Return the URL of the document that opening a Page for `url` loaded, after any redirects and the navigations that
    it started before it loaded, or about:blank's if the navigation ended with no document.

    Raises:
        RequestError: If the navigation failed, of the type that `session.get(url)` raises for that failure.
        PageEndedError: If the Page ended first.
    """
    match outcome:
        case PageEnded(message=message):
            raise PageEndedError(message)
        case PageNavigated() as navigated if navigated.kept_document:
            return ABOUT_BLANK
        case PageNavigated(net_error=0, url=document_url):
            return record.document_url or document_url
        case PageNavigated(net_error=net_error):
            raise native.request_error(url, net_error)


def popup_loaded(native: NativePage, outcome: PageNavigated | PageLoaded | PageEnded | PageWindowClosed) -> None:
    """Return once a Popup's document has loaded, as PageRecord.load_outcome() says, or raise why it will not.

    Raises:
        RequestError: If the Popup's first navigation failed before a response, or another took its place first, as a
            request to its URL raises for that failure.
        PageEndedError: If the Page ended first.
        ValueError: If the Popup closed first.
    """
    match outcome:
        case PageEnded(message=message):
            raise PageEndedError(message)
        case PageWindowClosed():
            raise ValueError("this Popup has closed")
        case PageNavigated(net_error=net_error, url=url) if net_error != 0 and not outcome.kept_document:
            raise native.request_error(url, net_error)
        case PageNavigated() | PageLoaded():
            pass


def navigation_of(native: NativePage, outcome: _OwnNavigation | PageEnded | PageWindowClosed) -> PageNavigation:
    """Return how a navigation that a document of a Page's window, or its opener, started ended.

    Raises:
        RequestError: If it failed before a response, or another took its place first, as a request to its URL raises for
            that failure.
        PageEndedError: If the Page ended first.
        ValueError: If its Popup closed first.
    """
    match outcome:
        case PageEnded(message=message):
            raise PageEndedError(message)
        case PageWindowClosed():
            raise ValueError("this Popup has closed")
        case _OwnNavigation(same_document=True, url=url):
            return PageNavigation(url=url, status=0, same_document=True)
        case _OwnNavigation(navigated=PageNavigated() as navigated) if (
            navigated.net_error == 0 or navigated.kept_document
        ):
            return PageNavigation(
                url=navigated.url,
                status=navigated.status,
                kept_document=navigated.kept_document,
                restored=navigated.restored,
            )
        case _OwnNavigation(navigated=PageNavigated(net_error=net_error), url=url):
            raise native.request_error(url, net_error)
        case _OwnNavigation():
            raise AssertionError("a navigation that has not ended")


def outcome_of(evaluated: PageEvaluated) -> Any:
    """Return the result of a call, as Python's json reads it, with None for what JSON.stringify() writes nothing for.

    Raises:
        ScriptError: If the script threw, the promise that it gave was rejected, or its result cannot be read as JSON,
            such as an array nested deeper than Python's json reads.
        PageEndedError: If the Page has ended.
    """
    match evaluated.error:
        case PageErrorCode.NONE:
            if not evaluated.result:
                return None
            try:
                return json.loads(evaluated.result)
            except (ValueError, RecursionError) as error:
                # The Page process writes it, so it may be anything.
                raise ScriptError(f"the result of the script cannot be read as JSON: {error}") from None
        case PageErrorCode.SCRIPT:
            raise ScriptError(evaluated.message)
        case _:
            raise PageEndedError(evaluated.message)


@dataclass(frozen=True, slots=True)
class _PopupCalls:
    """What a PagePopup asks of its Page, which takes the events of every window of the Page, with a lock.

    Attributes:
        url: Returns the URL of a Popup's document.
        closed: Returns whether a Popup has closed.
        evaluate: Runs a script in a window, with a timeout, and returns its result.
        wait_for_load: Waits, with a timeout, until a Popup's document has loaded.
        wait_for_navigation: Waits, with a timeout, for the next navigation of a window, and returns how it ended.
    """

    url: Callable[[WindowRecord], str]
    closed: Callable[[WindowRecord], bool]
    evaluate: Callable[[str, float | None, int], Any]
    wait_for_load: Callable[[float | None, WindowRecord], None]
    wait_for_navigation: Callable[[float | None, WindowRecord], PageNavigation]


class PagePopup:
    """A Popup: a window that a page of a Page opened, whose scripts run in the Page's process. Page.popups and
    Page.wait_for_popup() give it.

    Its own script, or another window's, closes it, as a page closes itself: popup.evaluate("close()"). Several threads may
    use it at once, as they may its Page.
    """

    def __init__(self, record: WindowRecord, calls: _PopupCalls) -> None:
        self._record = record
        self._calls = calls

    @property
    def url(self) -> str:
        """The URL of the Popup's document, as the Session last heard of it: about:blank until a navigation has given it
        another, and then as Page.url follows the Page's."""
        return self._calls.url(self._record)

    @property
    def closed(self) -> bool:
        """Whether the Popup has closed: its own script or another window's closed it, or its Page has ended or been
        closed."""
        return self._calls.closed(self._record)

    def evaluate(self, expression: str, *, timeout: float | None = None) -> Any:
        """Run a script in the Popup's document, and block until its result has arrived, as Page.evaluate() does in the
        Page's own.

        Raises:
            TypeError: As Page.evaluate() does.
            ValueError: As Page.evaluate() does.
            ScriptError: As Page.evaluate() does, and with "Execution context was destroyed." if the Popup has closed, or
                its document went before the result.
            PageEndedError: As Page.evaluate() does.
            PageTimeoutError: As Page.evaluate() does.
        """
        return self._calls.evaluate(expression, timeout, self._record.number)

    def wait_for_load(self, *, timeout: float | None = None) -> None:
        """Block until the document that the Popup's first navigation goes to has loaded.

        A navigation that its opener's open() started is there once the opener's call that opened it has returned. A
        Popup in which none has started, as open() with no URL leaves it, has the about:blank that it opened with, which
        is complete at once.

        Args:
            timeout: How many seconds to wait, or None to wait for as long as it takes.

        Raises:
            TypeError: If `timeout` is neither a number nor None.
            ValueError: If `timeout` is not a positive number of at most 2,000,000 seconds, the Popup closed first, or
                its Page has been closed.
            RequestError: If the navigation failed before a response, or another took its place first, as a request to
                its URL raises for that failure.
            PageEndedError: If the Page ended first.
            PageTimeoutError: If `timeout` passed first.
        """
        self._calls.wait_for_load(timeout, self._record)

    def wait_for_navigation(self, *, timeout: float | None = None) -> PageNavigation:
        """Block until the next navigation of the Popup has ended, and return how, as Page.wait_for_navigation() does.

        The first that its opener's open() started is one of them.

        Raises:
            TypeError: As Page.wait_for_navigation() does.
            ValueError: As Page.wait_for_navigation() does, and if the Popup closed first.
            RequestError: As Page.wait_for_navigation() does.
            PageEndedError: As Page.wait_for_navigation() does.
            PageTimeoutError: As Page.wait_for_navigation() does.
        """
        return self._calls.wait_for_navigation(timeout, self._record)


class Page:
    """A Page on a Session, whose scripts run in a process of its own. Close it with close() or a with statement.

    Several threads may use one Page at once: one of them at a time waits in the native core for the Page's events, and
    hands each the result it waits for.
    """

    def __init__(self, native: NativePage, url: str) -> None:
        self._native = native
        self._url = url
        self._record = PageRecord()
        self._lock = threading.Lock()
        self._event_taken = threading.Condition(self._lock)
        # Whether a thread waits in the native core, which close() waits for.
        self._taking = False
        self._closed = False
        # What stands for each Popup that a caller has had and that is open, so that it gets the same one each time, and
        # what each asks of this Page.
        self._popups: dict[int, PagePopup] = {}
        self._popup_calls = _PopupCalls(
            url=self._popup_url,
            closed=self._popup_closed,
            evaluate=self._evaluate,
            wait_for_load=self._wait_for_popup_load,
            wait_for_navigation=self._wait_for_navigation,
        )

    def __enter__(self) -> Self:
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        self.close()

    @property
    def url(self) -> str:
        """The URL of the Page's document, after the redirects of the navigation that loaded it, or about:blank.

        It follows the navigations that the Page's documents start, once each has its response, and those within a
        document, such as one to a fragment.
        """
        with self._lock:
            self._take_waiting_events()
            return self._record.document_url or self._url

    @property
    def process_id(self) -> int:
        """The ID of the Page's process, which stays the same after the process has ended."""
        return self._native.process_id

    @property
    def console_messages(self) -> list[ConsoleMessage]:
        """What the Page's scripts have written to the console, the oldest first, for debugging.

        The last 1000 at most, and fewer if their text is longer than 32 Mi characters.
        """
        with self._lock:
            self._take_waiting_events()
            return list(self._record.console_messages)

    @property
    def uncaught_errors(self) -> list[str]:
        """What a console says of each error that no script caught, the oldest first, as console_messages keeps them.

        Such as "Uncaught (in promise) Error: no", for a promise rejected with no handler once a script and the
        microtasks that it queued have run.
        """
        with self._lock:
            self._take_waiting_events()
            return list(self._record.uncaught_errors)

    @property
    def known_gaps(self) -> list[str]:
        """The members whose behaviour the Runtime lacks, Known Gaps, that the Page's documents have reached, in order.

        Each document names each one once, the first time it reaches it, such as "URL.prototype.href" or "new
        SpeechRecognition", as console_messages keeps them. docs/runtime.md, "What a Known Gap does", says what one does.
        """
        with self._lock:
            self._take_waiting_events()
            return list(self._record.known_gaps)

    @property
    def popups(self) -> list[PagePopup]:
        """The Popups that the Page's pages opened and that are open, in the order they opened.

        Only a Session that allows pop-ups lets a page open one: Session(_allow_popups=True). The console messages,
        uncaught errors and Known Gaps of a Popup are the Page's, which hold every window's.
        """
        with self._lock:
            if self._closed:
                return []
            self._take_waiting_events()
            return [self._popup(popup) for popup in self._record.popups]

    def wait_for_popup(self, *, timeout: float | None = None) -> PagePopup:
        """Block until the Page's pages have opened a Popup that no call has returned, and return the oldest.

        Each call takes the oldest that no call has taken, so that a Popup that a script opens before the call still
        counts, though it may have closed since.

        Args:
            timeout: How many seconds to wait, or None to wait for as long as it takes.

        Raises:
            TypeError: If `timeout` is neither a number nor None.
            ValueError: If `timeout` is not a positive number of at most 2,000,000 seconds, or this Page has been closed.
            PageEndedError: If the Page ended first.
            PageTimeoutError: If `timeout` passed first.
        """
        seconds = to_seconds(timeout)
        deadline = None if seconds is None else time.monotonic() + seconds
        with self._lock:
            self._require_open()
            outcome = self._wait_until(self._record.take_popup, deadline)
            match outcome:
                case None:
                    assert seconds is not None
                    raise PageTimeoutError(seconds)
                case PageEnded(message=message):
                    raise PageEndedError(message)
                case _:
                    return self._popup(outcome)

    def evaluate(self, expression: str, *, timeout: float | None = None) -> Any:
        """Run a script in the Page, and block until its result has arrived, with the GIL released while it waits.

        Each script runs as a classic script in one context, after the ones before it, and sees what they left there.

        Args:
            expression: The script.
            timeout: How many seconds to wait for the result, or None to wait for as long as it takes.

        Returns:
            The script's result, as JSON.stringify() writes it and Python's json reads it: None for null and for what
            JSON.stringify() writes nothing for, such as undefined. When it is a promise, this waits until the promise
            settles, and returns what it was fulfilled with. Nothing in a Page can run a timer yet, so a promise that only
            a timer would settle keeps this waiting.

        Raises:
            TypeError: If `expression` is not text, or `timeout` is neither a number nor None.
            ValueError: If `expression` holds a lone surrogate or is longer than a Page takes, which is 16 MiB less 16
                bytes of UTF-8, `timeout` is not a positive number of at most 2,000,000 seconds, or this Page has been
                closed, also by another thread while this waited.
            ScriptError: If the script threw, the promise that it gave was rejected, or its result cannot be read as JSON,
                such as a BigInt.
            PageEndedError: If the Page has ended.
            PageTimeoutError: If `timeout` passed first.
        """
        return self._evaluate(expression, timeout, OWN_WINDOW)

    def _evaluate(self, expression: str, timeout: float | None, window: int) -> Any:
        """Run a script in `window`, as evaluate() does in the Page's own."""
        require_type("expression", expression, str, "text")
        seconds = to_seconds(timeout)
        deadline = None if seconds is None else time.monotonic() + seconds
        with self._lock:
            self._require_open()
            # Under the lock, so that no thread that takes events can take this result before it is expected.
            call = self._native.evaluate(expression, window)
            self._record.expect(call)
            try:
                evaluated = self._wait_until(lambda: self._record.take(call), deadline)
            finally:
                self._record.forget(call)
        if evaluated is None:
            assert seconds is not None
            raise PageTimeoutError(seconds)
        return outcome_of(evaluated)

    def wait_for_load(self, seconds: float | None) -> None:
        """Block until the document that opening the Page navigated to has loaded, and take its URL as the Page's.

        Args:
            seconds: How long to wait, or None for as long as it takes.

        Raises:
            ValueError: If this Page has been closed.
            RequestError: If the navigation failed, as session.get(url) raises for that failure.
            PageEndedError: If the Page ended first.
            PageTimeoutError: If `seconds` passed first.
        """
        deadline = None if seconds is None else time.monotonic() + seconds
        with self._lock:
            self._require_open()
            outcome = self._wait_until(self._record.load_outcome, deadline)
        if outcome is None:
            assert seconds is not None
            raise PageTimeoutError(seconds)
        self._url = loaded_url(self._native, self._url, self._record, outcome)

    def wait_for_navigation(self, *, timeout: float | None = None) -> PageNavigation:
        """Block until the next navigation that the Page's documents started has ended, and return how.

        Each call takes the oldest that no call has taken, so that a navigation that ends before the call still counts:
        one that a script starts, such as through location or a link, is the next once the script's call has returned.
        One to another document ends once its document has loaded, or given way to another before it did, or with no
        document, as one whose response is a 204 or a download does. One within the document, such as to a fragment,
        has ended already.

        Args:
            timeout: How many seconds to wait, or None to wait for as long as it takes.

        Raises:
            TypeError: If `timeout` is neither a number nor None.
            ValueError: If `timeout` is not a positive number of at most 2,000,000 seconds, or this Page has been closed.
            RequestError: If the navigation failed before a response, or another took its place first, as a request to
                its URL raises for that failure.
            PageEndedError: If the Page ended first.
            PageTimeoutError: If `timeout` passed first.
        """
        return self._wait_for_navigation(timeout, self._record.own)

    def _wait_for_navigation(self, timeout: float | None, window: WindowRecord) -> PageNavigation:
        """Return how the next navigation of `window` ended, as wait_for_navigation() does for the Page's own."""
        seconds = to_seconds(timeout)
        deadline = None if seconds is None else time.monotonic() + seconds
        with self._lock:
            self._require_open()
            outcome = self._wait_until(lambda: self._record.take_navigation(window), deadline)
        if outcome is None:
            assert seconds is not None
            raise PageTimeoutError(seconds)
        return navigation_of(self._native, outcome)

    def _wait_for_popup_load(self, timeout: float | None, popup: WindowRecord) -> None:
        """Block until the document of `popup` has loaded, as PagePopup.wait_for_load() says."""
        seconds = to_seconds(timeout)
        deadline = None if seconds is None else time.monotonic() + seconds
        if popup.blank:
            # A script that runs in the Popup after the task that opened it gives its result after the start of the
            # navigation that its open() started, if any. One that fails says that the Popup has closed or the Page has
            # ended, as the wait below does.
            with contextlib.suppress(ScriptError, PageEndedError):
                self._evaluate(OPENING_PASSED, seconds, popup.number)
        with self._lock:
            self._require_open()
            outcome = self._wait_until(lambda: self._record.popup_load_outcome(popup), deadline)
        if outcome is None:
            assert seconds is not None
            raise PageTimeoutError(seconds)
        popup_loaded(self._native, outcome)

    def close(self) -> None:
        """Close the Page: end its process, and wait for it to go, which takes up to 2 seconds before a kill.

        A thread that waits for a result raises a ValueError, and so does each later call. A second call does nothing.
        """
        with self._lock:
            if self._closed:
                return
            self._closed = True
            self._native.end_waits()
            self._event_taken.notify_all()
            while self._taking:
                self._event_taken.wait()
            self._native.close()

    def _require_open(self) -> None:
        if self._closed:
            raise ValueError("this Page has been closed")

    def _popup(self, popup: WindowRecord) -> PagePopup:
        """Return what stands for `popup`, the same while it is open. Holds the lock."""
        open_popups = {open_popup.number for open_popup in self._record.popups}
        for number in [number for number in self._popups if number not in open_popups]:
            del self._popups[number]
        if (known := self._popups.get(popup.number)) is not None:
            return known
        made = PagePopup(popup, self._popup_calls)
        if popup.closed is None:
            self._popups[popup.number] = made
        return made

    def _popup_url(self, popup: WindowRecord) -> str:
        """Return the URL of the document of `popup`, as PagePopup.url says."""
        with self._lock:
            self._take_waiting_events()
            return popup.document_url or ABOUT_BLANK

    def _popup_closed(self, popup: WindowRecord) -> bool:
        """Return whether `popup` has closed, as PagePopup.closed says."""
        with self._lock:
            self._take_waiting_events()
            return popup.closed is not None or self._record.ended is not None or self._closed

    def _wait_until[T](self, outcome: Callable[[], T | None], deadline: float | None) -> T | None:
        """Return what `outcome` gives once it gives something, or None at `deadline`. Holds the lock, but while it waits.

        Raises:
            ValueError: If this Page has been closed meanwhile.
        """
        while (result := outcome()) is None:
            self._require_open()
            remaining = None if deadline is None else deadline - time.monotonic()
            if remaining is not None and remaining <= 0:
                return None
            if self._taking:
                # The thread that takes events hands this one its result.
                self._event_taken.wait(remaining)
            else:
                self._take_events(remaining)
        return result

    def _take_events(self, timeout: float | None) -> None:
        """Wait in the native core for the Page's next event, without the lock, and sort what has arrived."""
        self._taking = True
        events: list[NativePageEvent] = []
        self._lock.release()
        try:
            event = self._native.next_event(timeout)
            while event is not None:
                events.append(event)
                event = self._native.next_event(0) if len(events) < EVENTS_PER_TURN else None
        finally:
            self._lock.acquire()
            self._taking = False
            for event in events:
                self._record.add(event)
            self._event_taken.notify_all()

    def _take_waiting_events(self) -> None:
        """Sort what has arrived, without waiting, unless another thread takes the events or the Page has closed."""
        if not self._closed and not self._taking:
            take_waiting_events(self._native, self._record, KEPT_REPORTS)
