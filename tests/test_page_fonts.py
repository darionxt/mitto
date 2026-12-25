"""Tests of text that a Page measures by the caller's own copies of Windows' font files, which its Session reads.

Windows' files cannot be in the repository, and the library takes only a file that is one of them, so no test here goes
all the way but the one that MITTO_WINDOWS_FONTS turns on. The others hold one side at a time. The test itself stands in
for the library and answers the real Page with the font of native/test/sample_font. A fake Page, as in
tests/test_page_storage_keys.py, asks the real library for what it should not have. And a relay between the two holds the
library's answer back, to see how the Page's wait for it ends. native/test/fonts_test.cc holds what a copy gives a text,
and which files count.
"""

import asyncio
import dataclasses
import json
import os
import shutil
import struct
import subprocess
import sys
import textwrap
from collections.abc import Iterator, Mapping
from pathlib import Path
from typing import Any, NamedTuple

import pytest

import mitto
from mitto import _native
from tests.test_page_program import (  # pyright: ignore[reportPrivateUsage]
    _DEFAULT_START,  # pyright: ignore[reportPrivateUsage]
    _EVALUATE,  # pyright: ignore[reportPrivateUsage]
    _EVALUATED,  # pyright: ignore[reportPrivateUsage]
    _PROGRAM_ENV_VAR,  # pyright: ignore[reportPrivateUsage]
    _REFUSED,  # pyright: ignore[reportPrivateUsage]
    _TIMEOUT_SECONDS,  # pyright: ignore[reportPrivateUsage]
    _Session,  # pyright: ignore[reportPrivateUsage]
)

_NATIVE_DIRECTORY = Path(__file__).parent.parent / "native"
_SAMPLE = _NATIVE_DIRECTORY / "test" / "sample_font" / "sample.ttc"

# The folder of a Windows computer's own font files, such as C:\Windows\Fonts, for the test that needs them.
_WINDOWS_FONTS_ENV_VAR = "MITTO_WINDOWS_FONTS"

_GET_FONT_TABLES = 400
_FONT_TABLES = 401
_NO_COPY = b"\x00"
_COPY = b"\x01"

_needs_scripts = pytest.mark.skipif(sys.platform == "win32", reason="the Page program here is a script")


class _File(NamedTuple):
    """One of Windows' font files, by the list of a version's data."""

    size: int
    sha256: str
    faces: int

    def face(self, index: int = 0) -> bytes:
        """Return how a message names a face of it."""
        return bytes.fromhex(self.sha256) + struct.pack("<II", self.size, index)


def _windows_file(windows: int, name: str) -> _File:
    listed = _NATIVE_DIRECTORY / "fonts" / "data" / f"windows_{windows}" / "list.json"
    for file in json.loads(listed.read_text(encoding="utf-8"))["files"]:
        if file["file"] == name:
            return _File(file["size"], file["sha256"], len(file["faces"]))
    raise ValueError(f"Windows {windows} has no {name}")


_ARIAL = _windows_file(11, "arial.ttf")
_ARIAL_OF_WINDOWS_10 = _windows_file(10, "arial.ttf")


def _tables(index: int = 0) -> dict[bytes, bytes]:
    """Return the tables of a face of the sample font, by their tags."""
    data = _SAMPLE.read_bytes()
    (start,) = struct.unpack_from(">I", data, 12 + 4 * index)
    (count,) = struct.unpack_from(">H", data, start + 4)
    tables: dict[bytes, bytes] = {}
    for place in range(start + 12, start + 12 + 16 * count, 16):
        tag, _, offset, length = struct.unpack_from(">4sIII", data, place)
        tables[tag] = data[offset : offset + length]
    return tables


def _table(tag: bytes, data: bytes) -> bytes:
    """Return a table as the answer has it. The tag is a number there, whose first letter is its highest byte."""
    return tag[::-1] + struct.pack("<I", len(data)) + data


def _copy_of_the_sample() -> bytes:
    """Return the answer that has the sample font's tables, after the face's name."""
    asked_for = (b"GDEF", b"GPOS", b"GSUB", b"OS/2", b"cmap", b"head", b"hhea", b"hmtx", b"maxp", b"vhea", b"vmtx")
    tables = _tables()
    return _COPY + b"".join(_table(tag, tables[tag]) for tag in asked_for)


# How wide a text is in Arial at 1000 pixels to the em, in the document `document_of` gives.
def _width(text: str, document_of: str = "document") -> str:
    return f"""
        (() => {{
          const doc = {document_of};
          const div = doc.createElement("div");
          div.style.cssText = "width: fit-content; font: 1000px Arial";
          div.textContent = {json.dumps(text)};
          doc.body.append(div);
          const {{ width }} = doc.defaultView.getComputedStyle(div);
          div.remove();
          return width;
        }})()
    """


_FRAME = "document.body.appendChild(document.createElement('iframe')).contentDocument"

# How wide "ab" is by the numbers that the Page has of Arial, where each letter is 1139 of 2048 units wide, and "ab" and
# "aab" by the sample font in Arial's place. It draws an "a" before a "b" by another glyph, 300 units wide. Only a glyph
# that no character has takes its width from the file. The others' are in the numbers, which came from Windows' own.
_BY_NUMBERS = "1112.31px"
_BY_COPY = "702.641px"
_LONGER_BY_COPY = "1258.8px"


@pytest.fixture
def page() -> Iterator[_Session]:
    """Start the Page program with a channel whose other end the test holds, on macOS and Linux."""
    if sys.platform == "win32":
        pytest.skip("the channel is a named pipe on Windows")
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    session = _Session(Path(program))
    yield session
    session.socket.close()
    if session.process.poll() is None:
        session.process.kill()
    session.process.wait(_TIMEOUT_SECONDS)


def _measure(page: _Session, script: str, copies: Mapping[bytes, bytes], asked: list[bytes]) -> Any:
    """Return what the script gives, while each question for a face's tables is answered from `copies` and joins
    `asked`."""
    page.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    while True:
        message_type, payload = page.receive()
        assert message_type != _REFUSED, payload
        if message_type == _GET_FONT_TABLES:
            asked.append(payload)
            page.send(_FONT_TABLES, payload + copies.get(payload, _NO_COPY))
        elif message_type == _EVALUATED:
            assert payload[8] == 0, payload
            return json.loads(payload[9:])


def test_a_page_measures_text_by_the_callers_copy_and_asks_for_a_face_once(page: _Session) -> None:
    page.start({**_DEFAULT_START, "windows_fonts": True})
    copies = {_ARIAL.face(): _copy_of_the_sample()}
    asked: list[bytes] = []

    assert _measure(page, _width("ab"), copies, asked) == _BY_COPY
    # Another text, and another document of the Page.
    assert _measure(page, _width("aab"), copies, asked) == _LONGER_BY_COPY
    assert _measure(page, _width("ab", _FRAME), copies, asked) == _BY_COPY
    assert asked.count(_ARIAL.face()) == 1
    assert len(set(asked)) == len(asked)
    assert page.close() == 0


def test_a_page_asks_once_for_a_face_of_which_the_caller_has_no_copy(page: _Session) -> None:
    page.start({**_DEFAULT_START, "windows_fonts": True})
    asked: list[bytes] = []

    assert _measure(page, _width("ab"), {}, asked) == _BY_NUMBERS
    assert _measure(page, _width("ab", _FRAME), {}, asked) == _BY_NUMBERS
    assert asked.count(_ARIAL.face()) == 1
    assert len(set(asked)) == len(asked)


def test_a_page_asks_for_no_tables_without_the_callers_fonts(page: _Session) -> None:
    page.start({**_DEFAULT_START, "windows_fonts": False})
    asked: list[bytes] = []

    assert _measure(page, _width("ab"), {}, asked) == _BY_NUMBERS
    assert asked == []


def test_a_page_goes_by_its_numbers_where_a_copy_is_no_font(page: _Session) -> None:
    # The library sends only what Windows' own file holds, but a Page takes any bytes in a table.
    page.start({**_DEFAULT_START, "windows_fonts": True})
    broken = _COPY + b"".join(_table(tag, b"\xff" * 5) for tag in (b"cmap", b"head", b"hmtx", b"maxp"))

    _measure(page, _width("ab"), {_ARIAL.face(): broken}, [])

    assert _measure(page, "1 + 1", {}, []) == 2


@pytest.mark.parametrize(
    ("answer", "why"),
    [
        pytest.param(_ARIAL.face(), "malformed tables of a font", id="no-answer"),
        pytest.param(_ARIAL.face()[:-1], "malformed tables of a font", id="short-face"),
        pytest.param(_ARIAL.face() + b"\x02", "malformed tables of a font", id="neither-yes-nor-no"),
        pytest.param(
            _ARIAL.face() + _NO_COPY + _table(b"head", b""), "tables of a font that has no copy", id="none-and-tables"
        ),
        pytest.param(_ARIAL.face() + _COPY + _table(b"head", b"abc")[:-1], "malformed tables of a font", id="cut"),
        pytest.param(
            _ARIAL.face() + _COPY + _table(b"glyf", b""),
            "a table of a font that no text is measured by",
            id="outlines",
        ),
        pytest.param(
            _ARIAL.face() + _COPY + _table(b"hmtx", b"") + _table(b"head", b""),
            "tables of a font out of their order",
            id="out-of-order",
        ),
        pytest.param(
            _ARIAL.face() + _COPY + _table(b"head", b"") + _table(b"head", b""),
            "tables of a font out of their order",
            id="twice",
        ),
        pytest.param(_ARIAL.face() + _NO_COPY, "tables of a font that no text waits for", id="not-asked-for"),
    ],
)
def test_a_page_refuses_tables_that_are_no_answer(page: _Session, answer: bytes, why: str) -> None:
    page.start({**_DEFAULT_START, "windows_fonts": True})
    page.send(_FONT_TABLES, answer)

    assert page.refusal() == why


def test_a_page_refuses_the_tables_of_another_face_than_it_waits_for(page: _Session) -> None:
    page.start({**_DEFAULT_START, "windows_fonts": True})
    page.send(_EVALUATE, struct.pack("<QQ", 1, 0) + _width("ab").encode())
    message_type, face = page.receive()
    assert message_type == _GET_FONT_TABLES
    other = face[:-4] + struct.pack("<I", 1)
    page.send(_FONT_TABLES, other + _NO_COPY)

    assert page.refusal() == "tables of a font that no text waits for"


# The parts of a Page program that is a script: its end of the channel.
_CHANNEL = textwrap.dedent(
    """\
    #!{python}
    import os
    import select
    import socket
    import struct
    import subprocess
    import sys
    from pathlib import Path

    channel = socket.socket(fileno=int(sys.argv[1].removeprefix("--session=").split(",")[0]))
    """
)

# Stands in for the Page program with an about:blank, and asks for the tables of `faces` in turn once the Session asks it
# something, whose answer is whether it got each. `before` comes first.
_ASKING_PAGE = _CHANNEL + textwrap.dedent(
    """\
    pending = b""

    def send(message_type, payload):
        channel.sendall(struct.pack("<II", len(payload), message_type) + payload)

    def receive(wanted):
        global pending
        while True:
            while len(pending) < 8 or len(pending) < 8 + struct.unpack_from("<I", pending)[0]:
                chunk = channel.recv(65536)
                if not chunk:
                    sys.exit(0)
                pending += chunk
            size, message_type = struct.unpack_from("<II", pending)
            payload = pending[8 : 8 + size]
            pending = pending[8 + size :]
            if message_type == wanted:
                return payload

    # The library's hello comes first: speak its version back, as a Page of the same tree does.
    send(1, receive(1))
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    call = receive(4)[:8]
    {before}
    copies = []
    for face in {faces!r}:
        send(400, face)
        answer = receive(401)
        assert answer[:40] == face
        copies.append("true" if answer[40] else "false")
    send(5, call + bytes([0]) + ("[" + ",".join(copies) + "]").encode())
    while channel.recv(65536):
        pass
    """
)

# Stands between the library and the real Page program at `program`, and holds the tables of fonts back, with all that
# comes after them, until the file `release` is there. It makes the file `asked` once it has some, and writes the exit
# code of the Page to `ended`.
_HOLDING_PAGE = _CHANNEL + textwrap.dedent(
    """\
    library = channel
    page, theirs = socket.socketpair()
    if sys.platform == "darwin":
        # SO_NOSIGPIPE, with which the library makes the channel too.
        for end in (page, theirs):
            end.setsockopt(socket.SOL_SOCKET, 0x1022, 1)
    process = subprocess.Popen(
        [{program!r}, f"--session={{theirs.fileno()}},{{os.getpid()}}"], pass_fds=[theirs.fileno()]
    )
    theirs.close()
    pending = b""
    while True:
        readable = select.select([library, page], [], [], 0.02)[0]
        if page in readable:
            data = page.recv(65536)
            if not data:
                break
            library.sendall(data)
        if library in readable:
            data = library.recv(65536)
            if not data:
                break
            pending += data
        while len(pending) >= 8 and len(pending) >= 8 + struct.unpack_from("<I", pending)[0]:
            size, message_type = struct.unpack_from("<II", pending)
            if message_type == 401 and not os.path.exists({release!r}):
                Path({asked!r}).touch()
                break
            page.sendall(pending[: 8 + size])
            pending = pending[8 + size :]
    page.close()
    # Whole from the moment that it is there.
    part = Path({ended!r} + "-part")
    part.write_text(str(process.wait()))
    part.rename({ended!r})
    """
)

# What each Session of these tests starts with. Its arguments are the folder of the fonts, or nothing, and then those
# that a test adds.
_SESSION = textwrap.dedent(
    """\
    import asyncio
    import json
    import sys
    import threading
    import time
    from pathlib import Path

    import mitto
    from mitto._errors import PageEndedError, PageTimeoutError

    fonts = sys.argv[1] or None
    # Not one that the Session draws, whose display may be scaled, which rounds widths another way.
    machine = mitto.Machine.named("mitto-0.1")

    def wait_for(path):
        deadline = time.monotonic() + 60
        while not Path(path).exists():
            assert time.monotonic() < deadline, path
            time.sleep(0.01)

    """
)


def _run_session(tmp_path: Path, page_program: str, session: str, *arguments: str) -> Any:
    """Run a Session whose Page program is the script `page_program`, and return what the Session's script prints."""
    library = _native.find_library()
    assert library is not None
    directory = tmp_path / "library"
    directory.mkdir()
    copy = directory / library.name
    shutil.copy2(library, copy)
    program = directory / _native.PAGE_PROGRAM_NAME
    program.write_text(page_program)
    program.chmod(0o755)
    finished = subprocess.run(
        [sys.executable, "-c", _SESSION + session, *arguments],
        env={**os.environ, _native.LIBRARY_ENV_VAR: str(copy)},
        check=False,
        capture_output=True,
        text=True,
        timeout=2 * _TIMEOUT_SECONDS,
    )
    assert finished.returncode == 0, finished.stderr
    return json.loads(finished.stdout)


@pytest.fixture
def folder(tmp_path: Path) -> Path:
    """Return a folder with a file that is as large as Arial in each version of Windows, and as neither otherwise."""
    fonts = tmp_path / "fonts"
    fonts.mkdir()
    for number, file in enumerate((_ARIAL, _ARIAL_OF_WINDOWS_10)):
        with (fonts / f"{number}.ttf").open("wb") as font:
            font.truncate(file.size)
    return fonts


def _ask(tmp_path: Path, folder: Path | None, faces: list[bytes], before: str = "") -> Any:
    """Return which of `faces` a Session with the fonts of `folder` gave a Page tables of, or how it ended the Page."""
    session = textwrap.dedent(
        """\
        with mitto.Session(machine=machine, _windows_fonts=fonts) as session, session._open_page("about:blank", timeout=60) as page:
            try:
                print(json.dumps(page.evaluate("1", timeout=60)))
            except PageEndedError as error:
                print(json.dumps(str(error)))
        """
    )
    program = _ASKING_PAGE.format(python=sys.executable, faces=faces, before=before)
    return _run_session(tmp_path, program, session, "" if folder is None else str(folder))


@_needs_scripts
@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize(
    ("faces", "why"),
    [
        pytest.param(
            [bytes(32) + struct.pack("<II", _ARIAL.size, 0)],
            "a question for the tables of a font that no Machine has",
            id="another-file",
        ),
        pytest.param(
            [bytes.fromhex(_ARIAL.sha256) + struct.pack("<II", _ARIAL.size + 1, 0)],
            "a question for the tables of a font that no Machine has",
            id="another-size",
        ),
        pytest.param(
            [_ARIAL.face(_ARIAL.faces)],
            "a question for the tables of a font that no Machine has",
            id="past-the-last-face",
        ),
        pytest.param([_ARIAL.face()[:-1]], "a malformed question for the tables of a font", id="cut"),
        pytest.param([_ARIAL.face() + b"\x00"], "a malformed question for the tables of a font", id="too-long"),
        pytest.param([_ARIAL.face()] * 2, "a second question for the tables of a font", id="twice"),
    ],
)
def test_the_library_ends_a_page_that_asks_for_other_tables(
    tmp_path: Path, folder: Path, faces: list[bytes], why: str
) -> None:
    assert _ask(tmp_path, folder, faces).endswith(f"the library refused a message from the Page: {why}")


@_needs_scripts
@pytest.mark.usefixtures("native_library")
def test_the_library_ends_a_page_that_asks_for_tables_in_a_session_without_fonts(tmp_path: Path) -> None:
    assert _ask(tmp_path, None, [_ARIAL.face()]).endswith(
        "the library refused a message from the Page: a question for a font's tables without copies of the fonts"
    )


@_needs_scripts
@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize(
    "change",
    [
        pytest.param("", id="another-files-bytes"),
        pytest.param("os.remove(path)", id="gone"),
        pytest.param("os.truncate(path, 0)", id="emptied"),
        pytest.param("os.truncate(path, 1 << 40)", id="far-larger"),
        pytest.param("os.chmod(path, 0)", id="unreadable"),
        pytest.param("os.remove(path); os.mkdir(path)", id="a-folder"),
        pytest.param("os.remove(path); os.mkfifo(path)", id="a-fifo"),
        pytest.param("os.remove(path); os.symlink('/dev/zero', path)", id="a-device"),
        pytest.param("os.rename(os.path.dirname(path), os.path.dirname(path) + '-moved')", id="the-folder-is-gone"),
    ],
)
def test_a_file_that_is_not_windows_own_by_the_time_it_is_read_is_no_copy(
    tmp_path: Path, folder: Path, change: str
) -> None:
    # The Session has listed the folder when its Page changes the file. Another face's file is as it was, and no copy
    # either, and the Page goes on after both.
    before = f"path = {str(folder / '0.ttf')!r}\n{change}"

    assert _ask(tmp_path, folder, [_ARIAL.face(), _ARIAL_OF_WINDOWS_10.face()], before) == [False, False]


class _Hold(NamedTuple):
    """The files by which a Page program that holds the fonts' tables back and a test tell each other how far they are."""

    asked: Path
    release: Path
    ended: Path


def _run_waiting_page(tmp_path: Path, folder: Path, session: str) -> tuple[Any, str]:
    """Run a Session whose Page waits for tables that never come before the Session's script makes the file `release`,
    and return what the script prints, and the exit code of the Page."""
    library = _native.find_library()
    assert library is not None
    page_program = Path(os.environ.get(_PROGRAM_ENV_VAR) or library.parent / _native.PAGE_PROGRAM_NAME)
    if not page_program.exists():
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    hold = _Hold(*(tmp_path / name for name in _Hold._fields))
    program = _HOLDING_PAGE.format(
        python=sys.executable, program=str(page_program), **{name: str(path) for name, path in hold._asdict().items()}
    )
    names = f"measure = {_width('ab')!r}\nasked, release, ended = sys.argv[2:]\n"
    printed = _run_session(tmp_path, program, names + textwrap.dedent(session), str(folder), *map(str, hold))
    return printed, hold.ended.read_text()


@_needs_scripts
@pytest.mark.usefixtures("native_library")
def test_an_evaluate_that_times_out_while_the_page_waits_for_a_font_leaves_the_page_going(
    tmp_path: Path, folder: Path
) -> None:
    session = """
        with mitto.Session(machine=machine, _windows_fonts=fonts) as session, session._open_page("about:blank", timeout=60) as page:
            printed = []
            try:
                page.evaluate(measure, timeout=0.5)
            except PageTimeoutError:
                printed.append("timed out")
            wait_for(asked)
            Path(release).touch()
            printed += [page.evaluate("1 + 1", timeout=60), page.evaluate(measure, timeout=60)]
        wait_for(ended)
        print(json.dumps(printed))
    """

    assert _run_waiting_page(tmp_path, folder, session) == (["timed out", 2, _BY_NUMBERS], "0")


@_needs_scripts
@pytest.mark.usefixtures("native_library")
def test_a_task_that_is_cancelled_while_the_page_waits_for_a_font_leaves_the_page_going(
    tmp_path: Path, folder: Path
) -> None:
    session = """
        async def main():
            async with mitto.AsyncSession(machine=machine, _windows_fonts=fonts) as session:
                async with await session._open_page("about:blank", timeout=60) as page:
                    printed = []
                    task = asyncio.create_task(page.evaluate(measure))
                    await asyncio.to_thread(wait_for, asked)
                    task.cancel()
                    try:
                        await task
                    except asyncio.CancelledError:
                        printed.append("cancelled")
                    Path(release).touch()
                    printed.append(await page.evaluate("1 + 1", timeout=60))
                    printed.append(await page.evaluate(measure, timeout=60))
            return printed

        printed = asyncio.run(main())
        wait_for(ended)
        print(json.dumps(printed))
    """

    assert _run_waiting_page(tmp_path, folder, session) == (["cancelled", 2, _BY_NUMBERS], "0")


@_needs_scripts
@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize("closed", ["page", "session"])
def test_a_page_that_waits_for_a_font_ends_by_itself_when_it_or_its_session_closes(
    tmp_path: Path, folder: Path, closed: str
) -> None:
    # One that did not would be killed, and its exit code would not be 0.
    session = f"""
        session = mitto.Session(machine=machine, _windows_fonts=fonts)
        page = session._open_page("about:blank", timeout=60)
        raised = []

        def evaluate():
            try:
                page.evaluate(measure, timeout=60)
            except (ValueError, PageEndedError) as error:
                raised.append(type(error).__name__)

        thread = threading.Thread(target=evaluate)
        thread.start()
        wait_for(asked)
        {closed}.close()
        thread.join()
        page.close()
        session.close()
        wait_for(ended)
        print(json.dumps(raised))
    """
    raised = {"page": "ValueError", "session": "PageEndedError"}[closed]

    assert _run_waiting_page(tmp_path, folder, session) == ([raised], "0")


def _open_and_close(api: str, **options: Any) -> None:
    """Make a Session of either API, and close it."""
    if api == "sync":
        mitto.Session(**options).close()
        return

    async def run() -> None:
        async with mitto.AsyncSession(**options):
            pass

    asyncio.run(run())


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize("api", ["sync", "asyncio"])
def test_a_session_takes_a_folder_with_a_file_as_large_as_one_of_windows(
    folder: Path, monkeypatch: pytest.MonkeyPatch, api: str
) -> None:
    _open_and_close(api, _windows_fonts=folder)
    _open_and_close(api, _windows_fonts=str(folder))
    monkeypatch.chdir(folder.parent)
    _open_and_close(api, _windows_fonts=folder.name)

    # It is read only, and nothing is written beside it.
    assert sorted(path.name for path in folder.iterdir()) == ["0.ttf", "1.ttf"]


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize("api", ["sync", "asyncio"])
def test_a_session_refuses_a_folder_without_windows_font_files(tmp_path: Path, api: str) -> None:
    fonts = tmp_path / "fonts"
    fonts.mkdir()
    with pytest.raises(ValueError, match="holds none of Windows' font files"):
        _open_and_close(api, _windows_fonts=fonts)
    # Neither a file of another size counts, nor one in a folder below, nor a folder.
    (fonts / "arial.ttf").write_bytes(b"\x00\x01\x00\x00")
    below = fonts / "below"
    below.mkdir()
    with (below / "arial.ttf").open("wb") as font:
        font.truncate(_ARIAL.size)
    with pytest.raises(ValueError, match="holds none of Windows' font files"):
        _open_and_close(api, _windows_fonts=fonts)


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize("api", ["sync", "asyncio"])
def test_a_session_whose_fonts_are_refused_leaves_its_storage_free(tmp_path: Path, folder: Path, api: str) -> None:
    storage, fonts = tmp_path / "storage", tmp_path / "empty"
    fonts.mkdir()
    with pytest.raises(ValueError, match="holds none of Windows' font files"):
        _open_and_close(api, _storage=storage, _windows_fonts=fonts)

    _open_and_close(api, _storage=storage, _windows_fonts=folder)


@pytest.mark.parametrize("api", ["sync", "asyncio"])
def test_a_session_refuses_what_is_no_folder_of_fonts(tmp_path: Path, api: str) -> None:
    with pytest.raises(TypeError, match="_windows_fonts"):
        _open_and_close(api, _windows_fonts=3)
    with pytest.raises(ValueError, match="_windows_fonts is an empty string"):
        _open_and_close(api, _windows_fonts="")
    with pytest.raises(FileNotFoundError):
        _open_and_close(api, _windows_fonts=tmp_path / "missing")
    file = tmp_path / "arial.ttf"
    file.write_bytes(b"\x00")
    with pytest.raises(NotADirectoryError):
        _open_and_close(api, _windows_fonts=file)


_GENERIC_FAMILIES = frozenset(
    [
        "serif",
        "sans-serif",
        "monospace",
        "cursive",
        "fantasy",
        "math",
        "emoji",
        "system-ui",
        "ui-serif",
        "ui-sans-serif",
        "ui-monospace",
        "ui-rounded",
    ]
)


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize("windows", [10, 11])
def test_text_is_as_wide_as_in_chrome_by_windows_own_files(windows: int) -> None:
    """Every family of a Machine with that version of Windows, whose files the folder has to have."""
    fonts = os.environ.get(_WINDOWS_FONTS_ENV_VAR)
    if not fonts:
        pytest.skip(f"no folder of Windows' fonts; set {_WINDOWS_FONTS_ENV_VAR} to run this test")
    sizes = {path.stat().st_size for path in Path(fonts).iterdir() if path.is_file()}
    if _windows_file(windows, "arial.ttf").size not in sizes:
        pytest.skip(f"the folder's fonts are not those of Windows {windows}")
    chrome = json.loads((_NATIVE_DIRECTORY / "test" / "fonts" / f"windows_{windows}.json").read_text(encoding="utf-8"))[
        "widths"
    ]
    # At 16 pixels, on a display that is not scaled.
    case = chrome["cases"].index([1.0, 16.0, False, 400, "normal"])
    names = [
        "" if name is None else name if name in _GENERIC_FAMILIES else json.dumps(name) for name in chrome["families"]
    ]
    script = f"""
        (() => {{
          const div = document.body.appendChild(document.createElement("div"));
          const texts = {json.dumps(chrome["texts"])};
          return {json.dumps(names)}.map((name) => {{
            div.style.cssText = "width: fit-content; white-space: pre; font-size: 16px";
            div.style.fontFamily = name;
            return texts.map((text) => {{
              div.textContent = text;
              return Math.round(parseFloat(getComputedStyle(div).width) * 64);
            }});
          }});
        }})()
    """
    version = {10: "10.0.0", 11: "19.0.0"}[windows]
    machine = dataclasses.replace(mitto.Machine.named("mitto-0.1"), platform_version=version)
    assert machine.scale == 1
    with (
        mitto.Session(machine=machine, _windows_fonts=fonts) as session,
        session._open_page("about:blank", timeout=60) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        widths = page.evaluate(script, timeout=10 * _TIMEOUT_SECONDS)

    differ = [
        (name, text)
        for name, ours, theirs in zip(chrome["families"], widths, chrome["widths"], strict=True)
        for text, (our, their) in enumerate(zip(ours, (each[case] for each in theirs), strict=True))
        if our != their
    ]
    assert len(widths) == len(chrome["families"])
    assert not differ, f"{len(differ)} of {len(widths) * len(chrome['texts'])} widths"
