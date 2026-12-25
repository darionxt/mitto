"""Tests of encoding a body. They need no native library and no connection, so they run on every machine.

The bodies that Chrome recorded come from the Baselines, and what those do not hold comes from a hand check in headless
Chrome 156 on macOS: a page's fetch() and forms sent these to a local server, and the tables here hold what arrived. Blink's
source at Chrome 157 says the same: FormData::EncodeMultiPartFormData() and FormDataEncoder.
"""

import io
import re
from pathlib import Path
from typing import Any, cast

import pytest

from mitto._body import (
    BodyEncoding,
    EncodedBody,
    FileFields,
    RequestData,
    StreamBody,
    encode_body,
    with_declared_size,
)
from tools.capture import HINTS_ASKED
from tools.parity import BASELINES_DIRECTORY, load_baselines
from tools.parity.replay import REPLAYS

_BOUNDARY_PREFIX = "----WebKitFormBoundary"
_BOUNDARY = re.compile(rf"{_BOUNDARY_PREFIX}[0-9A-Za-z]{{16}}")

_STREAM_CASE = "fetch_post_stream"
_ALL_BASELINES = load_baselines(BASELINES_DIRECTORY)
# A case that its replay makes by asking for another, such as a preflight, holds that other's body, not its own.
_BASELINES = [
    baseline
    for baseline in _ALL_BASELINES
    if REPLAYS[baseline.case].body and baseline.case != _STREAM_CASE and REPLAYS[baseline.case].start is None
]


def _encode(data: RequestData | None = None, json_value: object = None, files: FileFields | None = None) -> EncodedBody:
    body = encode_body(data, json_value, files)
    assert isinstance(body, EncodedBody)
    return body


def _stream(data: RequestData) -> StreamBody:
    body = encode_body(data, None, None)
    assert isinstance(body, StreamBody)
    return body


def _bytes_of(body: StreamBody) -> bytes:
    return b"".join(body.chunks)


def _with_marker(body: EncodedBody) -> bytes:
    """Return a multipart body with `B` in place of its boundary, which is different each time."""
    return body.content.replace(body.boundary.encode(), b"B")


def test_the_recorded_cases_hold_a_body_of_each_kind_that_a_baseline_has() -> None:
    assert {baseline.case for baseline in _BASELINES} == {
        "navigation_form_urlencoded",
        "navigation_form_multipart",
        "fetch_post_text_same_origin",
        "fetch_post_text_cross_site",
        "fetch_post_json_same_origin",
        "client_hints_fetch_post",
        "client_hints_form",
        *(asked.post.name for asked in HINTS_ASKED),
        "xhr_post_text",
        "xhr_post_text_sync",
        "beacon_text",
        "beacon_blob",
        "beacon_form_data",
        "beacon_text_cross_site",
        "fetch_post_json_cross_site",
        "navigation_form_text",
        "navigation_form_cross_site",
    }


def test_anything_that_holds_bytes_goes_as_bytes() -> None:
    body = _encode(memoryview(b"bytes"))

    assert body.content == b"bytes"
    assert type(body.content) is bytes


def test_a_json_value_that_is_false_in_python_is_still_a_body() -> None:
    assert _encode(json_value=0) == EncodedBody(b"0", BodyEncoding.JSON)


def test_text_goes_as_utf_8_as_it_is_written() -> None:
    body = _encode("text é \ud800 line\r\nline\nline\rend")

    assert body == EncodedBody(b"text \xc3\xa9 \xef\xbf\xbd line\r\nline\nline\rend", BodyEncoding.TEXT)


def test_json_goes_as_json_stringify_writes_it() -> None:
    value: dict[str, object] = {"é": "\ud800", "a": [1, 1.5, 1e21, True, None, '\u2028\x7f\x01"\\/\n\t'], "😀": {}}

    body = _encode(json_value=value)

    assert body.encoding is BodyEncoding.JSON
    assert (
        body.content.decode() == '{"é":"\\ud800","a":[1,1.5,1e+21,true,null,"\u2028\x7f\\u0001\\"\\\\/\\n\\t"],"😀":{}}'
    )


def test_a_number_that_json_cannot_hold_is_refused() -> None:
    with pytest.raises(ValueError, match="JSON"):
        _encode(json_value=float("nan"))


def test_a_multipart_body_escapes_as_blink_does() -> None:
    fields = {
        'quote"name': "plain",
        "lf\nname": "l1\nl2",
        "cr\rname": "l1\rl2",
        "crlf\r\nname": "l1\r\nl2",
        "é\ud800": "é\ud800",
        "percent%22": "%22",
        "semi;colon= x": "semi;colon= x",
    }
    files: dict[str, Any] = {
        "file1": ('q"uote\nlf\rcr é\ud800.txt', b"content\r\nkept\n", "Text/Plain; Charset=UTF-8"),
        "file2": ("no-type.bin", b"c"),
        "blob1": b"\x00\xff",
        "blob2": ("named.bin", b"x", "a/b"),
        "file3": ("bad-type.bin", b"c", "a/é"),
        "file4": ("bad-type2.bin", b"c", "a/b\r\nX: y"),
        "file5": ("", b"c"),
    }

    body = _encode(fields, files=files)

    assert body.encoding is BodyEncoding.MULTIPART
    assert _with_marker(body) == (
        b'--B\r\nContent-Disposition: form-data; name="quote%22name"\r\n\r\nplain\r\n'
        b'--B\r\nContent-Disposition: form-data; name="lf%0D%0Aname"\r\n\r\nl1\r\nl2\r\n'
        b'--B\r\nContent-Disposition: form-data; name="cr%0D%0Aname"\r\n\r\nl1\r\nl2\r\n'
        b'--B\r\nContent-Disposition: form-data; name="crlf%0D%0Aname"\r\n\r\nl1\r\nl2\r\n'
        b'--B\r\nContent-Disposition: form-data; name="\xc3\xa9\xef\xbf\xbd"\r\n\r\n\xc3\xa9\xef\xbf\xbd\r\n'
        b'--B\r\nContent-Disposition: form-data; name="percent%22"\r\n\r\n%22\r\n'
        b'--B\r\nContent-Disposition: form-data; name="semi;colon= x"\r\n\r\nsemi;colon= x\r\n'
        b'--B\r\nContent-Disposition: form-data; name="file1"; filename="q%22uote%0Alf%0Dcr \xc3\xa9\xef\xbf\xbd.txt"\r\n'
        b"Content-Type: text/plain; charset=utf-8\r\n\r\ncontent\r\nkept\n\r\n"
        b'--B\r\nContent-Disposition: form-data; name="file2"; filename="no-type.bin"\r\n'
        b"Content-Type: application/octet-stream\r\n\r\nc\r\n"
        b'--B\r\nContent-Disposition: form-data; name="blob1"; filename="blob"\r\n'
        b"Content-Type: application/octet-stream\r\n\r\n\x00\xff\r\n"
        b'--B\r\nContent-Disposition: form-data; name="blob2"; filename="named.bin"\r\n'
        b"Content-Type: a/b\r\n\r\nx\r\n"
        b'--B\r\nContent-Disposition: form-data; name="file3"; filename="bad-type.bin"\r\n'
        b"Content-Type: application/octet-stream\r\n\r\nc\r\n"
        b'--B\r\nContent-Disposition: form-data; name="file4"; filename="bad-type2.bin"\r\n'
        b"Content-Type: application/octet-stream\r\n\r\nc\r\n"
        b'--B\r\nContent-Disposition: form-data; name="file5"; filename=""\r\n'
        b"Content-Type: application/octet-stream\r\n\r\nc\r\n"
        b"--B--\r\n"
    )


def test_files_can_repeat_a_field_name() -> None:
    body = _encode(files=[("file", ("a", b"1")), ("file", ("b", b"2"))])

    assert body.content.count(b'name="file"; filename="') == 2


def test_each_multipart_body_has_a_new_boundary_of_the_form_chrome_gives_it() -> None:
    boundaries = {_encode(files={}).boundary for _ in range(20)}

    assert len(boundaries) == 20
    assert all(_BOUNDARY.fullmatch(boundary) for boundary in boundaries)
    # With no parts, the body is its last boundary alone.
    assert _with_marker(_encode(files={})) == b"--B--\r\n"


@pytest.mark.parametrize(
    ("data", "json_value", "files"),
    [
        ("text", {"a": 1}, None),
        (None, {"a": 1}, {}),
        ("text", None, {}),
    ],
    ids=["json-and-data", "json-and-files", "text-and-files"],
)
def test_arguments_that_do_not_go_together_are_refused(
    data: RequestData | None, json_value: object, files: FileFields | None
) -> None:
    with pytest.raises(ValueError, match=r"data|json"):
        encode_body(data, json_value, files)


def test_data_of_another_type_is_refused() -> None:
    with pytest.raises(TypeError, match="data"):
        encode_body(cast(Any, 1), None, None)


def test_a_part_that_holds_something_other_than_bytes_counts_its_bytes() -> None:
    body = _stream([memoryview(b"\0\0\0\0").cast("I")])

    assert [chunk.nbytes for chunk in body.chunks] == [4]


def test_a_part_that_is_not_bytes_is_refused_when_it_comes() -> None:
    body = _stream([cast(Any, "text")])

    with pytest.raises(TypeError, match="has to give bytes"):
        next(body.chunks)


def test_a_file_goes_from_where_it_stands_with_a_size() -> None:
    file = io.BytesIO(b"skipped, then the rest")
    file.seek(len(b"skipped, "))

    body = _stream(file)

    assert file.tell() == len(b"skipped, ")
    assert body.size == len(b"then the rest")
    assert _bytes_of(body) == b"then the rest"


def test_a_file_past_its_end_is_empty() -> None:
    file = io.BytesIO(b"short")
    file.seek(100)

    body = _stream(file)

    assert body.size == 0
    assert _bytes_of(body) == b""


def test_a_file_that_grows_goes_no_further_than_its_size() -> None:
    file = io.BytesIO(b"first")
    body = _stream(file)
    file.seek(0, io.SEEK_END)
    file.write(b" and more")
    file.seek(0)

    assert _bytes_of(body) == b"first"


class _ReadOnly:
    """What a pipe offers: it reads, and cannot say how much it holds."""

    def __init__(self, content: bytes) -> None:
        self._content = io.BytesIO(content)

    def read(self, size: int, /) -> bytes:
        return self._content.read(size)


def test_a_file_that_cannot_seek_has_no_size() -> None:
    body = _stream(_ReadOnly(b"from a pipe"))

    assert body.size is None
    assert _bytes_of(body) == b"from a pipe"


def test_a_raw_file_that_says_it_cannot_seek_has_no_size(tmp_path: Path) -> None:
    class NotSeekable(io.RawIOBase):
        def readable(self) -> bool:
            return True

        def readinto(self, buffer: Any) -> int:
            return 0

    assert _stream(NotSeekable()).size is None


def test_a_file_in_text_mode_is_refused_at_once(tmp_path: Path) -> None:
    path = tmp_path / "body"
    path.write_text("text")

    with path.open() as file, pytest.raises(TypeError, match="binary"):
        encode_body(cast(Any, file), None, None)


@pytest.mark.parametrize(("given", "named"), [(None, "NoneType"), ("text", "str")], ids=["nothing yet", "text"])
def test_a_file_with_no_bytes_yet_is_refused_rather_than_taken_for_its_end(given: object, named: str) -> None:
    """A file that gives text is refused in the same way."""

    class GivesNoBytes:
        def read(self, size: int, /) -> Any:
            return given

    body = _stream(GivesNoBytes())

    with pytest.raises(TypeError, match=f"has to give bytes, not {named}"):
        next(body.chunks)


def test_a_stream_that_gives_more_than_it_declared_is_refused_at_that_part() -> None:
    body = with_declared_size(_stream([b"12", b"345"]), 4)

    assert bytes(next(body.chunks)) == b"12"
    with pytest.raises(ValueError, match="more bytes than its Content-Length of 4"):
        next(body.chunks)


@pytest.mark.parametrize("file", [("a",), (b"a", b"b"), ("a", b"b", 1)])
def test_a_file_of_another_shape_is_refused(file: Any) -> None:
    with pytest.raises(TypeError, match="file"):
        encode_body(None, None, {"file": file})


def test_the_bytes_of_a_body_stay_out_of_its_repr() -> None:
    assert "secret" not in repr(_encode(b"secret"))
