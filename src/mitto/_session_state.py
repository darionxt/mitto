"""What a Session holds from when it opens until it closes, whichever API drives it.

Session and AsyncSession differ in how they wait, so everything that has nothing to do with waiting is here. Opening and
closing can block for a moment, on the system's DNS settings, a cache or storage on disk or a file of cookies.
"""

import os
from collections.abc import Buffer, Callable, Iterable, Sequence
from fractions import Fraction
from pathlib import Path
from typing import cast

from mitto import _native
from mitto._arguments import require_path, require_type
from mitto._cookie_file import CookieFile, read_cookie_file, write_cookie_file
from mitto._cookies import Cookies
from mitto._gpu import page_gpu
from mitto._hand import HandStyle
from mitto._input import TypingStyle
from mitto._machine import Machine, draw_noise_salts, effective_connection_type
from mitto._native import (
    MEMORY_CACHE,
    NativePage,
    NetworkQuality,
    PageMediaDevices,
    PageRequestTemplate,
    PageStart,
    PrivateSettings,
)
from mitto._navigator import page_navigator
from mitto._persona import RequestKind, load_persona
from mitto._request import BuiltRequest, RequestOptions, build_request
from mitto._storage_directory import read_storage_machine, storage_directory, write_storage_machine
from mitto._timeout import Timeout, to_timeout
from mitto._window import screen_size
from mitto._windows_fonts import windows_fonts_directory

__all__ = ["ABOUT_BLANK", "SessionState"]

ABOUT_BLANK = "about:blank"
"""The URL of a Page that navigates nowhere, as a new tab's first document needs no request."""

# What follows the name of a Request Kind for the template of a request of that kind with a body.
_WITH_BODY = "_with_body"


class SessionState:
    """A native Session with its Persona, its Machine, its default timeout, the file of its cookies and its storage.

    Attributes:
        machine: The Machine it claims, whose values its Persona's lines hold, and which its file of cookies and its
            storage directory keep.
        native: The native Session.
        cookies: Its cookies.
        typing_style: How the person at the Machine types.
    """

    def __init__(
        self,
        *,
        persona: str,
        machine: Machine | None,
        accept_language: str | None,
        additional_trust_anchors: Sequence[str],
        timeout: float | Timeout | None,
        cookie_file: str | os.PathLike[str] | None,
        proxy: str | None,
        cache: str | os.PathLike[str] | None,
        settings: PrivateSettings | None,
        storage: str | os.PathLike[str] | None = None,
        allow_popups: bool = False,
        windows_fonts: str | os.PathLike[str] | None = None,
    ) -> None:
        """Open a native Session and load any cookies, where Session() says what each argument means.

        Raises:
            TypeError: As Session() does.
            ValueError: As Session() does.
            OSError: As Session() does.
            NativeLibraryError: If the native library cannot be used.
        """
        # Before the library, so that these faults are named whether or not there is one.
        require_type("persona", persona, str, "text")
        require_type("machine", machine, Machine | None, "a Machine or None")
        require_type("accept_language", accept_language, str | None, "text or None")
        anchors = _trust_anchors(additional_trust_anchors)
        require_path("cookie_file", cookie_file, or_none=True)
        require_type("proxy", proxy, str | None, "text or None")
        require_path("cache", cache, or_none=True)
        require_path("_storage", storage, or_none=True)
        require_type("_allow_popups", allow_popups, bool, "True or False")
        require_path("_windows_fonts", windows_fonts, or_none=True)
        self._allow_popups = allow_popups
        persona_data = load_persona(persona)
        self._timeout = to_timeout(timeout)
        # Before anything that needs closing exists, because this can raise. The working directory may change before the
        # Session closes.
        self._cookie_file = None if cookie_file is None else Path(cookie_file).resolve()
        saved = None if self._cookie_file is None else _read_if_there(self._cookie_file)
        fonts = windows_fonts_directory(windows_fonts)
        directory = storage_directory(storage)
        stored = None if directory is None else read_storage_machine(directory)
        self.machine = _machine_to_claim(machine, saved, None if stored is None else stored.machine, directory)
        self._persona = persona_data.with_machine(self.machine)
        self.typing_style = TypingStyle.draw(self.machine.seed)
        self.hand_style = HandStyle.draw(self.machine.seed)
        # Each time the Session opens, for the Machine it claims, which may be the file's.
        salts = draw_noise_salts(self.machine)
        # What Chrome's language setting gives the requests and a Page's navigator alike.
        self._accept_language = self._persona.accept_language if accept_language is None else accept_language
        self.native = _native.Session(
            accept_language=self._accept_language,
            user_agent=self._persona.user_agent,
            additional_trust_anchors=anchors,
            proxy=proxy,
            http_cache=_http_cache_setting(cache),
            storage=None if directory is None else str(directory),
            windows_fonts=None if fonts is None else str(fonts),
            network_quality=NetworkQuality(
                http_rtt_ms=self.machine.round_trip_ms,
                downstream_throughput_kbps=self.machine.throughput_kbps,
                browser_salt=salts.browser,
                renderer_salt_key=salts.renderer_key,
            ),
            **(PrivateSettings() if settings is None else settings),
        )
        if directory is not None:
            self._claim_storage(directory)
        self.cookies = Cookies(self.native, self.machine)
        if saved is not None:
            self._add_saved(saved)

    def build(self, method: str, url: str, options: RequestOptions) -> BuiltRequest:
        """Return what to ask the native Session for, with this Session's default timeout unless `options` has its own.

        Raises:
            TypeError: As Session.request() does.
            ValueError: As Session.request() does.
        """
        options.setdefault("timeout", self._timeout)
        return build_request(self._persona, method, url, **options)

    def open_page(self, url: str) -> NativePage:
        """Open a Page that navigates to `url` through this Session, or nowhere for ABOUT_BLANK.

        It starts with this Session's Machine, its time zone, processors, window, refresh rate and the rest of what a page
        reads, the locale, user agent and user agent client hints of its Persona, and the languages of its Accept-Language.
        Its requests send what this Session's Persona says each Request Kind sends, as a request of that kind does, and run
        no timers, as Chrome's have none, whatever this Session's default timeout says.

        Raises:
            ValueError: If `url` holds a NUL character or cannot be encoded as UTF-8, or the native Session has closed.
            NativeLibraryError: If this build of mitto has no Runtime.
            OSError: If the Page's process cannot start.
        """
        start = self._page_start()
        if url == ABOUT_BLANK:
            return self.native.open_page(start)
        requests = {kind.value: self._page_request_template(kind) for kind in RequestKind}
        # A request with a body sends the lines that one has, with its Content-Type where the Persona puts it.
        requests |= {
            kind.value + _WITH_BODY: self._page_request_template(kind, with_body=True)
            for kind in RequestKind
            if self._persona.takes_body(kind)
        }
        return self.native.open_page(start, url=url, requests=requests)

    def _page_start(self) -> PageStart:
        """Return what a Page starts with: what this Session's Machine, Persona and Accept-Language say of what a page
        reads, worked out as its requests' client hints are."""
        machine = self.machine
        screen_width, screen_height = screen_size(
            machine.display_width, machine.display_height, Fraction(machine.scale)
        )
        return PageStart(
            time_zone=machine.time_zone,
            locale=self._persona.locale,
            processors=machine.processors,
            touch_points=machine.touch_points,
            work_area_x=machine.work_area_x,
            work_area_y=machine.work_area_y,
            work_area_width=machine.work_area_width,
            work_area_height=machine.work_area_height,
            window_state=machine.window_state,
            window_x=machine.window_x,
            window_y=machine.window_y,
            window_width=machine.window_width,
            window_height=machine.window_height,
            contrast_theme=machine.contrast_theme,
            inverted_colors=machine.inverted_colors,
            memory=machine.memory,
            screen_width=screen_width,
            screen_height=screen_height,
            scale=machine.scale,
            refresh_rate=machine.refresh_rate,
            viewport_width=machine.viewport_width,
            viewport_height=machine.viewport_height,
            color_scheme=machine.color_scheme,
            reduced_motion=machine.reduced_motion,
            reduced_transparency=machine.reduced_transparency,
            effective_type=effective_connection_type(machine.round_trip_ms),
            navigator=page_navigator(self._persona, self._accept_language, machine),
            features=self._persona.page_features,
            media_devices=PageMediaDevices(
                audio_input=machine.audio_input, video_input=machine.video_input, audio_output=machine.audio_output
            ),
            gpu=page_gpu(machine.gpu_vendor, machine.gpu_device_id, machine.gpu_name),
            audio_output_sample_rate=machine.audio_output_sample_rate,
            audio_output_period_frames=machine.audio_output_period_frames,
            audio_output_channels=machine.audio_output_channels,
            allow_popups=self._allow_popups,
        )

    def _page_request_template(self, kind: RequestKind, *, with_body: bool = False) -> PageRequestTemplate:
        """Return what a Page's request of `kind` sends, as this Session's Persona says."""
        defaults = self._persona.request_defaults(kind, with_body=with_body)
        return PageRequestTemplate(
            headers=defaults["headers"],
            priority=defaults["priority"],
            priority_incremental=defaults["priority_incremental"],
            fetch=defaults["fetch"],
        )

    def begin_close(self) -> Callable[[], None]:
        """Take the cookies to save and refuse every later call to the native Session, none of which blocks for long.

        Returns:
            What does the rest, which is the part that can block: it writes the cookies to the file and closes the native
            Session, which it does even if the write fails. It raises an OSError if the file cannot be written. What a
            later call returns does nothing.
        """
        cookie_file, self._cookie_file = self._cookie_file, None
        to_save = None if cookie_file is None else (cookie_file, self.machine, self.native.list_cookies())
        destroy = self.native.detach()

        def finish() -> None:
            try:
                if to_save is not None:
                    write_cookie_file(*to_save)
            finally:
                destroy()

        return finish

    def close(self) -> None:
        """Save the cookies and close the native Session, as begin_close() and what it returns do.

        Raises:
            OSError: If the file of cookies cannot be written.
        """
        self.begin_close()()

    def _claim_storage(self, directory: Path) -> None:
        """Make the storage directory name this Session's Machine, now that the native Session holds it and no other
        Session can write it. A file that an older mitto wrote gets the values that it lacks, as a later one could draw
        others for them. Close the Session if that fails.

        Raises:
            OSError: If its file cannot be read or written.
            ValueError: If another Session named another Machine there after this one read it.
        """
        try:
            stored = read_storage_machine(directory)
            if stored is not None and stored.machine != self.machine:
                raise ValueError(f"{directory} holds the storage of another Machine than this Session claims")
            if stored is None or not stored.is_whole:
                write_storage_machine(directory, self.machine)
        except BaseException:
            self.native.close()
            raise

    def _add_saved(self, saved: CookieFile) -> None:
        """Add the cookies of the file that this Session claims the Machine of. Close the Session if that fails."""
        try:
            saved.add_to(self.native)
        except BaseException:
            self.native.close()
            raise


def _read_if_there(path: Path) -> CookieFile | None:
    """Return what a Session's file of cookies holds, or None for a file that does not exist yet.

    Raises:
        OSError: If it exists and cannot be read.
        ValueError: If it holds no cookies that a Session can use.
    """
    try:
        return read_cookie_file(path)
    except FileNotFoundError:
        return None


def _machine_to_claim(
    machine: Machine | None, saved: CookieFile | None, stored: Machine | None, directory: Path | None
) -> Machine:
    """Return the Machine of a Session's file of cookies or storage directory, or else the one given, or else one drawn.

    A Session that comes back with its cookies or its storage has to be the machine it was, since a server can tell.

    Raises:
        ValueError: If a Machine is given and the file or the directory holds another, or the two hold different ones.
    """
    if saved is not None and stored is not None and saved.machine != stored:
        raise ValueError(f"{saved.path} holds the cookies of another Machine than {directory} holds the storage of")
    if saved is not None and machine is not None and machine != saved.machine:
        raise ValueError(
            f"{saved.path} holds the cookies of another Machine than `machine` gives: leave it out to claim the file's"
        )
    if stored is not None and machine is not None and machine != stored:
        raise ValueError(
            f"{directory} holds the storage of another Machine than `machine` gives: leave it out to claim its own"
        )
    if machine is not None:
        return machine
    if saved is not None:
        return saved.machine
    return Machine.draw() if stored is None else stored


def _trust_anchors(anchors: object) -> tuple[str, ...]:
    """Return what Session() takes as `additional_trust_anchors`, each the text of a PEM file.

    Raises:
        TypeError: If it is text or bytes, whose every character would be an anchor of its own, or anything else that is
            not an iterable, or an anchor is not text.
    """
    if isinstance(anchors, str | Buffer) or not isinstance(anchors, Iterable):
        raise TypeError(f"additional_trust_anchors has to be a sequence of PEM texts, not {type(anchors).__name__}")
    # A generator goes once, so its anchors are kept for the native Session.
    texts = tuple(cast(Iterable[object], anchors))
    for anchor in texts:
        require_type("an item of additional_trust_anchors", anchor, str, "text")
    return cast(tuple[str, ...], texts)


def _http_cache_setting(cache: str | os.PathLike[str] | None) -> str | None:
    """Return the native Session's setting for what Session() takes as `cache`.

    Raises:
        ValueError: If `cache` is an empty string, which would otherwise mean the working directory.
    """
    if cache is None:
        return None
    if cache == "":
        raise ValueError("cache is an empty string, which names no directory")
    if cache == MEMORY_CACHE:
        return MEMORY_CACHE
    # The working directory may change before the Session closes, and the native core only takes an absolute path.
    return str(Path(cache).resolve())
