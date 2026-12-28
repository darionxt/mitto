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
import functools
import json
import threading
import time
from collections import deque
from collections.abc import Callable, Generator, Iterator, Mapping, Sequence
from dataclasses import dataclass
from types import TracebackType
from typing import Any, Self

from mitto._arguments import require_type
from mitto._errors import PageEndedError, PageError, PageTimeoutError, ScriptError
from mitto._gestures import Gesture, Gestures, Locate, Play, Target, require_played
from mitto._hand import Hand
from mitto._input import Typist, button_samples, key_samples, move_samples, wheel_samples
from mitto._native import (
    OWN_WINDOW,
    ConsoleMessage,
    KnownGap,
    NativePage,
    NativePageEvent,
    PageEnded,
    PageErrorCode,
    PageEvaluated,
    PageInputPlayed,
    PageLoaded,
    PageLocated,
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
    "INPUT_END",
    "KEPT_REPORTS",
    "KEPT_REPORT_TEXT",
    "OPENING_PASSED",
    "CallResult",
    "ConsoleMessage",
    "InputTurns",
    "Keyboard",
    "Page",
    "PageNavigation",
    "PagePopup",
    "PageRecord",
    "WindowRecord",
    "loaded_url",
    "navigation_of",
    "outcome_of",
    "popup_loaded",
    "start_step",
    "step_result",
    "take_waiting_events",
]

type CallResult = PageEvaluated | PageInputPlayed | PageLocated
"""What a call to a Page gets."""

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

# What a call that plays input waits for, as its timeout says.
INPUT_END = "the end of the input"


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
        self._results: dict[int, CallResult | None] = {}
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

    def has_closed(self, window: int) -> bool:
        """Return whether the window of that number, which a caller has had, has closed, or the Page has ended."""
        return self.ended is not None or (window != OWN_WINDOW and window not in self._popups)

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

    def take(self, call: int) -> CallResult | None:
        """Return the result of `call` if it has arrived, which forget() then drops, or its failure once the Page has ended.

        Each call that has no result when the Page ends fails as the Page ended, and its own event may come later, or with
        nothing to say that it has, as when the Session has closed.
        """
        if (result := self._results.get(call)) is not None:
            return result
        if self.ended is not None:
            return PageEvaluated(call=call, error=self.ended.error, message=self.ended.message)
        return None

    def add(self, event: NativePageEvent) -> None:
        """Sort an event of the Page. A result that nobody waits for any longer goes, and so does an event of a window
        that has closed."""
        match event:
            case PageEvaluated(call=call) | PageInputPlayed(call=call) | PageLocated(call=call) if (
                call in self._results
            ):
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
            case PageEvaluated() | PageInputPlayed() | PageLocated():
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


@dataclass(slots=True, eq=False)
class InputTurn:
    """What stands for a call that uses the mouse or the keyboard.

    Attributes:
        alone: Whether the call has several steps, each of which counts on what the one before has seen.
        has_sent: Whether the Page has got a step of it.
    """

    alone: bool
    has_sent: bool = False


class InputTurns:
    """The calls that use a Page's mouse and keyboard, of which it has one each for all its windows, in their order.

    Those of one step share them, as the Page plays what comes to it in order, also while a script holds its main thread:
    each begins once those before it have sent theirs. One of several steps has them alone. This neither waits nor locks.
    """

    def __init__(self) -> None:
        self._turns: deque[InputTurn] = deque()

    def enter(self, *, alone: bool) -> InputTurn:
        """Return what stands for a new call, behind all the others."""
        turn = InputTurn(alone)
        self._turns.append(turn)
        return turn

    def send(self, turn: InputTurn, start: Callable[[], int]) -> int:
        """Send a step of a call with `start`, and return its number. Another call may begin after it."""
        call = start()
        turn.has_sent = True
        return call

    def leave(self, turn: InputTurn) -> None:
        """Forget a call that has ended, or that waits no longer."""
        self._turns.remove(turn)

    def has_come(self, turn: InputTurn) -> bool:
        """Return whether a call can begin."""
        for other in self._turns:
            if other is turn:
                return True
            if other.alone or turn.alone or not other.has_sent:
                return False
        return False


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


def start_step(native: NativePage, step: Locate | Play, window: int) -> int:
    """Send a step of a gesture in `window`, and return its call's number."""
    match step:
        case Locate(selector=selector):
            return native.locate(selector, window)
        case Play(samples=samples, after=after):
            return native.play_input(samples, window, after=after)


def step_result(result: CallResult) -> PageLocated | PageInputPlayed:
    """Return what a step of a gesture has got.

    Raises:
        PageEndedError: If the Page has ended.
    """
    if isinstance(result, PageEvaluated) or result.error is not PageErrorCode.NONE:
        raise PageEndedError(result.message)
    return result


def outcome_of(result: CallResult) -> Any:
    """Return the result of a call, as Python's json reads a script's, with None for what JSON.stringify() writes nothing
    for and for an input that has been played.

    Raises:
        PageInputError: If an input found no element that its selector matches, or would press a button of the mouse
            outside the window's viewport.
        ValueError: If an input's selector is none, or it presses a button that is down or releases one that is up.
        PageError: If the window of an input closed first.
        ScriptError: If the script threw, the promise that it gave was rejected, or its result cannot be read as JSON,
            such as an array nested deeper than Python's json reads.
        PageEndedError: If the Page has ended.
    """
    match result:
        case PageInputPlayed(error=PageErrorCode.NONE, outcome=outcome, message=message):
            require_played(outcome, message)
        case PageEvaluated(error=PageErrorCode.NONE, result=text):
            if not text:
                return None
            try:
                return json.loads(text)
            except (ValueError, RecursionError) as error:
                # The Page process writes it, so it may be anything.
                raise ScriptError(f"the result of the script cannot be read as JSON: {error}") from None
        case PageEvaluated(error=PageErrorCode.SCRIPT, message=message):
            raise ScriptError(message)
        case PageEvaluated(message=message) | PageInputPlayed(message=message) | PageLocated(message=message):
            raise PageEndedError(message)


class Keyboard:
    """The keyboard of a Page's window, a US one, whose keys go to what has the focus there. Page.keyboard and
    PagePopup.keyboard give it.

    A key that down() presses stays down until up() releases it, for every call and every window of the Page, and does not
    repeat by itself: another down() of it is a repeat.
    """

    def __init__(self, typist: Typist, play: Callable[[bytes, float | None, bool], None]) -> None:
        self._typist = typist
        self._play = play

    def down(self, key: str, *, after: float | None = None, timeout: float | None = None) -> None:
        """Press a key, and block until the Page's scripts have had its events.

        Args:
            key: The key: a KeyboardEvent.code, such as "ShiftRight" or "Numpad1", a character of the US layout, whose
                case makes no difference, as Shift decides what the key gives, or a KeyboardEvent.key, such as "Enter" or
                "Control", which is the left one.
            after: How many seconds after the end of the input before it goes down, or None for now.
            timeout: How many seconds to wait for its end, or None to wait for as long as it takes.

        Raises:
            TypeError: As Page.type() does.
            ValueError: If no US keyboard has the key, and as Page.type() does.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        self._play(key_samples(key, down=True, after=after), timeout, after is not None)

    def up(self, key: str, *, after: float | None = None, timeout: float | None = None) -> None:
        """Release a key, as down() presses one.

        Raises:
            TypeError: As down() does.
            ValueError: As down() does.
            PageError: As down() does.
            PageEndedError: As down() does.
            PageTimeoutError: As down() does.
        """
        self._play(key_samples(key, down=False, after=after), timeout, after is not None)

    def type(
        self, text: str, *, gaps: Sequence[float] | None = None, hold: float | None = None, timeout: float | None = None
    ) -> None:
        """Type `text` into whatever has the focus, as Page.type() does into an element.

        Raises:
            TypeError: As Page.type() does.
            ValueError: As Page.type() does.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        self._play(self._typist.type(text, gaps=gaps, hold=hold), timeout, False)


class Mouse:
    """The mouse of a Page's window. Page.mouse and PagePopup.mouse give it.

    A Page has one mouse, which stays where it is from one call to the next: in another window of the Page, it leaves the
    window that it was in. A button that down() presses stays down until up() releases it, and until then the window that
    it went down in has the mouse, also outside its viewport.
    """

    def __init__(self, scale: float, play: Callable[[bytes, float | None, bool], None]) -> None:
        self._scale = scale
        self._play = play

    def move(self, path: Sequence[tuple[float, float, float]], *, timeout: float | None = None) -> None:
        """Move the mouse through the places of `path`, and block until the Page's scripts have had its events.

        The page gets the moves that came since its last frame as one event as it begins the next, as Chrome gives them.

        Args:
            path: Each place in CSS pixels from the top left corner of the window's viewport, and when the mouse is there,
                in seconds from the call's start. The mouse leaves the page at a place outside the viewport.
            timeout: How many seconds to wait for the end, or None to wait for as long as it takes.

        Raises:
            TypeError: If `path` does not hold threes of numbers, or `timeout` is neither a number nor None.
            ValueError: If `path` is empty or longer than 65,536 places, a place is further than 32,767 of the display's
                pixels from the corner, a time goes back, is negative or over an hour, and as Page.type() does.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        self._play(move_samples(path, self._scale), timeout, False)

    def down(self, button: str = "left", *, after: float | None = None, timeout: float | None = None) -> None:
        """Press a button of the mouse where that is, and block until the Page's scripts have had its events.

        A press soon after another at the same place makes a double click with it, and a third one a triple click, as on
        Windows.

        Args:
            button: "left", "middle" or "right".
            after: How many seconds after the end of the input before it goes down, or None for now.
            timeout: How many seconds to wait for its end, or None to wait for as long as it takes.

        Raises:
            TypeError: If `button` is not text, `after` or `timeout` is neither a number nor None.
            ValueError: If the mouse has no such button or it is down, `after` is negative or over an hour, and as
                Page.type() does.
            PageInputError: If the mouse is not in the window's viewport, where move() takes it. While a button is down,
                the window that it went down in has the mouse, wherever that is, and no other window has it.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        self._play(button_samples(button, down=True, after=after), timeout, after is not None)

    def up(self, button: str = "left", *, after: float | None = None, timeout: float | None = None) -> None:
        """Release a button of the mouse, as down() presses one, wherever the mouse is by then.

        Raises:
            TypeError: As down() does.
            ValueError: If the button is up, and as down() does.
            PageError: As down() does.
            PageEndedError: As down() does.
            PageTimeoutError: As down() does.
        """
        self._play(button_samples(button, down=False, after=after), timeout, after is not None)

    def wheel(self, dx: float = 0, dy: float = 0, *, after: float | None = None, timeout: float | None = None) -> None:
        """Turn the wheel of the mouse where that is, and block until the Page's scripts have had its event.

        What is under the mouse then scrolls, unless a script cancels the event, smoothly as in Chrome, which this does
        not wait for. Turns up to half a second apart go on scrolling the same thing.

        Args:
            dx: How far to scroll to the right in CSS pixels, as WheelEvent.deltaX has it. A notch of a mouse's wheel is
                100, and less is a finer wheel's.
            dy: How far to scroll down, as WheelEvent.deltaY has it.
            after: How many seconds after the end of the input before it turns, or None for now.
            timeout: How many seconds to wait for its end, or None to wait for as long as it takes.

        Raises:
            TypeError: If `dx` or `dy` is no number, or `after` or `timeout` is neither a number nor None.
            ValueError: If both are 0 or nearly so, one is over 100,000, `after` is negative or over an hour, and as
                Page.type() does.
            PageInputError: If the mouse is not in the window's viewport, where move() takes it.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        self._play(wheel_samples(dx, dy, after=after), timeout, after is not None)


@dataclass(frozen=True, slots=True)
class _PopupCalls:
    """What a PagePopup asks of its Page, which takes the events of every window of the Page, with a lock.

    Attributes:
        url: Returns the URL of a Popup's document.
        closed: Returns whether a Popup has closed.
        evaluate: Runs a script in a window, with a timeout, and returns its result.
        wait_for_load: Waits, with a timeout, until a Popup's document has loaded.
        wait_for_navigation: Waits, with a timeout, for the next navigation of a window, and returns how it ended.
        typist: Works out the samples of what a caller types.
        scale: The display's pixels to a CSS pixel.
        play: Plays the samples of an input in a window, with a timeout, after a wait that counts from the end of the
            input before if the last argument says so.
        gestures: Works out the steps of what a caller does with the mouse.
        carry_out: Carries out the steps of a gesture in a window, with a timeout.
    """

    url: Callable[[WindowRecord], str]
    closed: Callable[[WindowRecord], bool]
    evaluate: Callable[[str, float | None, int], Any]
    wait_for_load: Callable[[float | None, WindowRecord], None]
    wait_for_navigation: Callable[[float | None, WindowRecord], PageNavigation]
    typist: Typist
    scale: float
    play: Callable[[bytes, float | None, int, bool], None]
    gestures: Gestures
    carry_out: Callable[[Gesture, float | None, int], None]


class PagePopup:
    """A Popup: a window that a page of a Page opened, whose scripts run in the Page's process. Page.popups and
    Page.wait_for_popup() give it.

    Its own script, or another window's, closes it, as a page closes itself: popup.evaluate("close()"). Several threads may
    use it at once, as they may its Page.
    """

    def __init__(self, record: WindowRecord, calls: _PopupCalls) -> None:
        self._record = record
        self._calls = calls
        self._keyboard = Keyboard(
            calls.typist, lambda samples, timeout, after: calls.play(samples, timeout, record.number, after)
        )
        self._mouse = Mouse(
            calls.scale, lambda samples, timeout, after: calls.play(samples, timeout, record.number, after)
        )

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

    @property
    def keyboard(self) -> Keyboard:
        """The keyboard, whose keys go to what has the focus in the Popup."""
        return self._keyboard

    @property
    def mouse(self) -> Mouse:
        """The mouse, in the Popup's viewport."""
        return self._mouse

    def click(
        self,
        target: Target,
        *,
        button: str = "left",
        count: int = 1,
        hold: float | None = None,
        timeout: float | None = None,
    ) -> None:
        """Move the mouse to `target` in the Popup's viewport and click it there, as Page.click() does.

        Raises:
            TypeError: As Page.click() does.
            ValueError: As Page.click() does.
            PageInputError: As Page.click() does.
            PageError: As Page.click() does.
            PageEndedError: As Page.click() does.
            PageTimeoutError: As Page.click() does.
        """
        self._calls.carry_out(
            self._calls.gestures.click(target, button=button, count=count, hold=hold), timeout, self._record.number
        )

    def hover(self, target: Target, *, timeout: float | None = None) -> None:
        """Move the mouse to `target` in the Popup's viewport, as Page.hover() does.

        Raises:
            TypeError: As Page.hover() does.
            ValueError: As Page.hover() does.
            PageInputError: As Page.hover() does.
            PageError: As Page.hover() does.
            PageEndedError: As Page.hover() does.
            PageTimeoutError: As Page.hover() does.
        """
        self._calls.carry_out(self._calls.gestures.hover(target), timeout, self._record.number)

    def drag(self, start: Target, end: Target, *, timeout: float | None = None) -> None:
        """Drag from `start` to `end` in the Popup's viewport, as Page.drag() does.

        Raises:
            TypeError: As Page.drag() does.
            ValueError: As Page.drag() does.
            PageInputError: As Page.drag() does.
            PageError: As Page.drag() does.
            PageEndedError: As Page.drag() does.
            PageTimeoutError: As Page.drag() does.
        """
        self._calls.carry_out(self._calls.gestures.drag(start, end), timeout, self._record.number)

    def scroll(self, notches: int, *, at: Target | None = None, timeout: float | None = None) -> None:
        """Turn the mouse's wheel in the Popup's viewport, as Page.scroll() does.

        Raises:
            TypeError: As Page.scroll() does.
            ValueError: As Page.scroll() does.
            PageInputError: As Page.scroll() does.
            PageError: As Page.scroll() does.
            PageEndedError: As Page.scroll() does.
            PageTimeoutError: As Page.scroll() does.
        """
        self._calls.carry_out(self._calls.gestures.scroll(notches, at=at), timeout, self._record.number)

    def type(
        self,
        selector: str,
        text: str,
        *,
        gaps: Sequence[float] | None = None,
        hold: float | None = None,
        timeout: float | None = None,
    ) -> None:
        """Type `text` into the first element of the Popup's document that `selector` matches, as Page.type() does.

        Raises:
            TypeError: As Page.type() does.
            ValueError: As Page.type() does.
            PageInputError: As Page.type() does.
            PageError: As Page.type() does.
            PageEndedError: As Page.type() does.
            PageTimeoutError: As Page.type() does.
        """
        typed = self._calls.gestures.type(selector, text, gaps=gaps, hold=hold)
        self._calls.carry_out(typed, timeout, self._record.number)

    def press(self, keys: str, *, hold: float | None = None, timeout: float | None = None) -> None:
        """Press a key or a chord in the Popup, as Page.press() does in the Page's own window.

        Raises:
            TypeError: As Page.press() does.
            ValueError: As Page.press() does.
            PageError: As Page.press() does.
            PageEndedError: As Page.press() does.
            PageTimeoutError: As Page.press() does.
        """
        self._calls.play(self._calls.typist.press(keys, hold=hold), timeout, self._record.number, False)

    def paste(self, text: str, *, timeout: float | None = None) -> None:
        """Paste `text` in the Popup, as Page.paste() does in the Page's own window.

        Raises:
            TypeError: As Page.paste() does.
            ValueError: As Page.paste() does.
            PageError: As Page.paste() does.
            PageEndedError: As Page.paste() does.
            PageTimeoutError: As Page.paste() does.
        """
        self._calls.play(self._calls.typist.paste(text), timeout, self._record.number, False)


class Page:
    """A Page on a Session, whose scripts run in a process of its own. Close it with close() or a with statement.

    Several threads may use one Page at once: one of them at a time waits in the native core for the Page's events, and
    hands each the result it waits for. Calls that use the mouse or the keyboard take turns, as InputTurns says.
    """

    def __init__(self, native: NativePage, url: str, typist: Typist, hand: Hand, scale: float) -> None:
        self._native = native
        self._url = url
        self._typist = typist
        self._gestures = Gestures(hand, typist, scale)
        self._keyboard = Keyboard(
            typist, lambda samples, timeout, after: self._play(samples, timeout, OWN_WINDOW, after)
        )
        self._scale = scale
        self._mouse = Mouse(scale, lambda samples, timeout, after: self._play(samples, timeout, OWN_WINDOW, after))
        self._record = PageRecord()
        self._lock = threading.Lock()
        self._event_taken = threading.Condition(self._lock)
        self._turns = InputTurns()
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
            typist=typist,
            scale=scale,
            play=self._play,
            gestures=self._gestures,
            carry_out=self._carry_out,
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

        A page opens one with the activation that a click or a key gives, as Chrome lets it, and without only in a
        Session that allows pop-ups, Session(_allow_popups=True). The console messages, uncaught errors and Known Gaps
        of a Popup are the Page's, which hold every window's.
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

    @property
    def keyboard(self) -> Keyboard:
        """The keyboard, whose keys go to what has the focus in the Page's own window."""
        return self._keyboard

    @property
    def mouse(self) -> Mouse:
        """The mouse, in the viewport of the Page's own window."""
        return self._mouse

    def click(
        self,
        target: Target,
        *,
        button: str = "left",
        count: int = 1,
        hold: float | None = None,
        timeout: float | None = None,
    ) -> None:
        """Move the mouse to `target` as a hand does, click it there, and block until the last release has been handled.

        A target that does not show is scrolled into view with the wheel first. The way, the times and the place in an
        element are drawn in the habits of the person at the Session's Machine, which its seed fixes, and differ from call
        to call. The first move comes in from an edge of the viewport. The page's scripts see the events that Chrome on
        Windows gives a mouse, and a press gives the page user activation.

        Args:
            target: A CSS selector, for the first element that it matches, or a place as its x and y, in CSS pixels from the
                viewport's top left corner.
            button: "left", "middle" or "right".
            count: How many clicks in a row, 2 for a double click.
            hold: The seconds that the button stays down each time, or None to draw them.
            timeout: How many seconds to wait for the end, or None to wait for as long as it takes. What the mouse does at
                that moment, such as one move, is played to its end, and nothing after it.

        Raises:
            TypeError: If an argument is not of its type.
            ValueError: If `target` is no selector or a place that no mouse can be at, `button` is no button, `count` is not
                from 1 to 10, `hold` is negative or not finite, `timeout` is not a positive number of at most 2,000,000
                seconds, or this Page has been closed, also by another thread while this waited.
            PageInputError: If no element matches the selector, it can't be scrolled into view, something else covers the
                middle of what shows of it, it keeps moving away, or the place is outside the viewport.
            PageError: If the window has closed first.
            PageEndedError: If the Page has ended.
            PageTimeoutError: If `timeout` passed first.
        """
        self._carry_out(self._gestures.click(target, button=button, count=count, hold=hold), timeout)

    def hover(self, target: Target, *, timeout: float | None = None) -> None:
        """Move the mouse to `target` as click() does, and press nothing.

        Raises:
            TypeError: As click() does.
            ValueError: As click() does.
            PageInputError: As click() does.
            PageError: As click() does.
            PageEndedError: As click() does.
            PageTimeoutError: As click() does.
        """
        self._carry_out(self._gestures.hover(target), timeout)

    def drag(self, start: Target, end: Target, *, timeout: float | None = None) -> None:
        """Move the mouse to `start` as click() does, press the left button, move to `end` and let go.

        Nothing scrolls while the button is down, so `end` has to show together with `start`. What covers `end` ends
        nothing, since what is dragged often does.

        Raises:
            TypeError: As click() does.
            ValueError: As click() does.
            PageInputError: As click() does.
            PageError: As click() does.
            PageEndedError: As click() does.
            PageTimeoutError: As click() does.
        """
        self._carry_out(self._gestures.drag(start, end), timeout)

    def scroll(self, notches: int, *, at: Target | None = None, timeout: float | None = None) -> None:
        """Turn the mouse's wheel, and block until the page has handled the last notch, whose scroll may still run.

        Args:
            notches: How many notches down, or up below 0, each of which scrolls 100 CSS pixels with Windows' defaults.
            at: Where the mouse moves first, as click() takes it, or None for where it is.
            timeout: As click() takes it.

        Raises:
            TypeError: As click() does.
            ValueError: As click() does.
            PageInputError: As click() does.
            PageError: As click() does.
            PageEndedError: As click() does.
            PageTimeoutError: As click() does.
        """
        self._carry_out(self._gestures.scroll(notches, at=at), timeout)

    def type(
        self,
        selector: str,
        text: str,
        *,
        gaps: Sequence[float] | None = None,
        hold: float | None = None,
        timeout: float | None = None,
    ) -> None:
        """Type `text` into the first element that `selector` matches, key by key, and block until the last key is up.

        Each character is the press of its key on a US keyboard, with Shift where it takes it, a line feed the Enter key's
        and a tab the Tab key's. The Page's scripts see the events that Chrome on Windows gives those keys, and a key does
        what it does there. If the element does not have the focus, click() clicks it first, which puts the caret where the
        mouse is.

        Args:
            selector: A CSS selector.
            text: What to type.
            gaps: The seconds from each key's press to the next one's, one fewer than the characters, played as they are,
                or None for the rhythm of the person at the Session's Machine, which differs from call to call.
            hold: The seconds that each key stays down, or None for that person's.
            timeout: How many seconds to wait for the end, or None to wait for as long as it takes. The input is played to
                its end either way.

        Raises:
            TypeError: If an argument is not of its type.
            ValueError: If `text` is empty, holds a character that no US key types, which paste() gives a Page, or takes
                more than an hour or 65,536 presses, releases and pauses to type, `selector` is no selector, the gaps are
                not as many as they have to be, a time is negative or not finite, `timeout` is not a positive number of at
                most 2,000,000 seconds, or this Page has been closed, also by another thread while this waited.
            PageInputError: If no element matches `selector`, or it gets no focus from a click, or the mouse can't click it
                as click() says.
            PageError: If the window has closed first.
            PageEndedError: If the Page has ended.
            PageTimeoutError: If `timeout` passed first.
        """
        self._carry_out(self._gestures.type(selector, text, gaps=gaps, hold=hold), timeout)

    def press(self, keys: str, *, hold: float | None = None, timeout: float | None = None) -> None:
        """Press a key, or several at once, in what has the focus, and block until the last is up.

        Args:
            keys: A key as Keyboard.down() takes it, where "A" or "!" alone comes with Shift, or a chord with "+" between
                its keys, such as "Control+A" or "Shift+Tab", which go down in order and come up in reverse. A chord has
                Shift only where it names it.
            hold: The seconds that the last key stays down, or None for the person's at the Session's Machine.
            timeout: How many seconds to wait for the end, or None to wait for as long as it takes.

        Raises:
            TypeError: As type() does.
            ValueError: If no US keyboard has a key, and as type() does.
            PageError: As type() does.
            PageEndedError: As type() does.
            PageTimeoutError: As type() does.
        """
        self._play(self._typist.press(keys, hold=hold), timeout)

    def paste(self, text: str, *, timeout: float | None = None) -> None:
        """Put `text` on the Page's clipboard, which is no other Page's nor the computer's, and press Control and V.

        Args:
            text: What to paste, which may hold any character.
            timeout: How many seconds to wait for the end, or None to wait for as long as it takes.

        Raises:
            TypeError: As type() does.
            ValueError: If `text` holds a lone surrogate or is longer than a Page takes, and as type() does.
            PageError: As type() does.
            PageEndedError: As type() does.
            PageTimeoutError: As type() does.
        """
        self._play(self._typist.paste(text), timeout)

    def _perform_actions(
        self,
        sources: Sequence[Mapping[str, object]],
        *,
        popup: "PagePopup | None" = None,
        timeout: float | None = None,
    ) -> None:
        """Play the input sources of WebDriver's Perform Actions in this Page's window, or in a `popup` of it, tick by tick,
        as ChromeDriver does, and block until the last tick is over, for the tests that drive a browser through it.

        Raises:
            ValueError: If the actions are not WebDriver's, press a key that no US keyboard has, or have a selector that is
                not valid, and as type() does.
            NotImplementedError: If a source is a pointer that is no mouse.
            PageInputError: If no element matches the selectors that a pointer moves from or a wheel turns at, or it has no
                box, or the place is outside the viewport. What came before that has been played.
            PageError: As type() does.
            PageEndedError: As type() does.
            PageTimeoutError: If the timeout passes before the last tick is over. What comes after the action that is
                played then is not.
        """
        steps = self._typist.perform(sources, self._scale)
        window = OWN_WINDOW if popup is None else popup._record.number  # pyright: ignore[reportPrivateUsage]
        answer: object = None
        with self._using_hands(timeout, window, alone=True) as result_of:
            while True:
                try:
                    step = steps.send(answer)
                except StopIteration:
                    return
                if isinstance(step, str):
                    start = functools.partial(self._native.evaluate, step, window)
                else:
                    start = functools.partial(self._native.play_input, step, window, after=False)
                answer = outcome_of(result_of(start))

    def _evaluate(self, expression: str, timeout: float | None, window: int) -> Any:
        """Run a script in `window`, as evaluate() does in the Page's own."""
        require_type("expression", expression, str, "text")
        return self._call(lambda: self._native.evaluate(expression, window), timeout, PageTimeoutError)

    def _play(self, samples: bytes, timeout: float | None, window: int = OWN_WINDOW, after: bool = False) -> None:
        """Play the samples of an input in `window`, and block until it has ended."""
        with self._using_hands(timeout, window, alone=False) as result_of:
            outcome_of(result_of(functools.partial(self._native.play_input, samples, window, after=after)))

    def _carry_out(self, gesture: Gesture, timeout: float | None, window: int = OWN_WINDOW) -> None:
        """Carry out the steps of `gesture` in `window`, one after the other, and block until the last has its result."""
        answer: PageLocated | PageInputPlayed | None = None
        with self._using_hands(timeout, window, alone=True) as result_of:
            while True:
                try:
                    step = next(gesture) if answer is None else gesture.send(answer)
                except StopIteration:
                    return
                answer = step_result(result_of(functools.partial(start_step, self._native, step, window)))

    @contextlib.contextmanager
    def _using_hands(
        self, timeout: float | None, window: int, *, alone: bool
    ) -> Generator[Callable[[Callable[[], int]], CallResult]]:
        """Have the mouse and the keyboard for a call for `window`, `alone` or with others that share them, and give what
        sends each step and returns its result.

        A call whose window closes waits for no turn, since the Page ends it at once.

        Raises:
            ValueError: If this Page has been closed.
            PageTimeoutError: If `timeout` passes, before or in a step.
        """
        seconds = to_seconds(timeout)
        deadline = None if seconds is None else time.monotonic() + seconds

        def timed_out() -> PageTimeoutError:
            assert seconds is not None
            return PageTimeoutError(seconds, what=INPUT_END)

        def send(start: Callable[[], int]) -> int:
            # _result_by() has the lock.
            call = self._turns.send(turn, start)
            self._event_taken.notify_all()
            return call

        def result_of(start: Callable[[], int]) -> CallResult:
            result = self._result_by(deadline, functools.partial(send, start))
            if result is None:
                raise timed_out()
            return result

        with self._lock:
            turn = self._turns.enter(alone=alone)
        try:
            with self._lock:
                while not self._turns.has_come(turn) and not self._record.has_closed(window):
                    self._require_open()
                    remaining = None if deadline is None else deadline - time.monotonic()
                    if remaining is not None and remaining <= 0:
                        raise timed_out()
                    # Some thread takes the Page's events as long as the calls before wait for their results.
                    self._event_taken.wait(remaining)
            yield result_of
        finally:
            with self._lock:
                self._turns.leave(turn)
                self._event_taken.notify_all()

    def _call(self, start: Callable[[], int], timeout: float | None, timed_out: Callable[[float], PageError]) -> Any:
        """Send the call that `start` starts, which returns its number, and block until its result has arrived."""
        seconds = to_seconds(timeout)
        result = self._result_by(None if seconds is None else time.monotonic() + seconds, start)
        if result is None:
            assert seconds is not None
            raise timed_out(seconds)
        return outcome_of(result)

    def _result_by(self, deadline: float | None, start: Callable[[], int]) -> CallResult | None:
        """Send the call that `start` starts, and return its result once it has arrived, or None at `deadline`."""
        with self._lock:
            self._require_open()
            # Under the lock, so that no thread that takes events can take this result before it is expected.
            call = start()
            self._record.expect(call)
            try:
                return self._wait_until(lambda: self._record.take(call), deadline)
            finally:
                self._record.forget(call)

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
