"""Records the notices of the Chromium files that mitto ports, and keeps them in each port.

A file that ports code from Chromium names each file it comes from on an Upstream line (tools/workspace/upstream.py)
and starts with each of those files' notices, word for word: the copyright lines and the licence that the file has. A
.cc or .mm file without Upstream lines of its own, beside a .h that has them, takes the notices of all the .h's
upstream files, as it may port code from any of them. tools/upstream_notices.json records the notice of every upstream file
that a port names, as Chromium's source holds it at the Engine Release, so that a test can check every port without a
checkout of Chromium, which CI does not have. It also holds the full text of each licence that a notice names rather
than holds, such as the LGPL's, which THIRD_PARTY_NOTICES carries (tools/workspace/notices.py):

    uv run python -m tools.upstream_notices record /path/to/chromium-<tag>/src
    uv run python -m tools.upstream_notices check
    uv run python -m tools.upstream_notices write

record reads each upstream file and each licence that a notice names from a checkout at the Engine Release, check says which port lacks a notice of its
upstream files, and write puts the missing notices into each such port. record also reads each licence file that a
notice in a file which mitto links names, as THIRD_PARTY_NOTICES holds those notices once each part that
`tools.workspace.notices host` printed and `--notices` names replaces those of its binary on its Host. A patch build changes no notice that the
record holds unless the diff of an upstream file shows it. See docs/building.md.
"""

import argparse
import hashlib
import json
import re
import sys
import textwrap
from collections.abc import Callable, Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass, field, replace
from itertools import chain
from pathlib import Path, PurePosixPath

from tools.workspace import upstream

__all__ = [
    "RECORD",
    "Notice",
    "NoticeError",
    "Record",
    "chromium_licence",
    "compose",
    "copyright_items",
    "leading_comment",
    "named_licence_files",
    "notices_in",
    "other_notices",
    "parse_record",
    "problems",
    "read_upstream",
    "render_record",
    "sources",
    "text_id",
    "with_notices",
    "write",
]

RECORD = upstream.REPO / "tools" / "upstream_notices.json"

CHROMIUM_TAG = upstream.REPO / "tools" / "workspace" / "chromium_tag"

# The comment markers of each kind of file that Upstream lines name or that ports code. Others hold no notice.
_HASH_COMMENTS = {".gn", ".gni", ".py", ".pyl"}
_SLASH_COMMENTS = {
    ".c",
    ".cc",
    ".cpp",
    ".css",
    ".gperf",
    ".h",
    ".idl",
    ".inc",
    ".js",
    ".json",
    ".json5",
    ".mm",
    ".mojom",
    ".proto",
    ".rs",
    ".y",
}

# Kinds of file whose notices may be in any of their XML comments, as grit's files keep the notices of the strings
# they took from elsewhere above those strings. No port is one.
_XML_COMMENTS = {".grd"}

# Kinds of file whose notices may be anywhere in their text, as a document's are, with a paragraph on a line. No port
# is one.
_PLAIN_TEXT = {".md"}

# Kinds of file that hold no notice of their own: data, and Jinja templates, whose notice a macro puts into the files
# they generate, but for those that start with the comments of the kind of file that they make (_kind). Another copyright
# line in one is an error, as is a kind of file that none of these sets names.
_NO_NOTICES = {".csv", ".tmpl"}

# The width of a line of a notice in a port, with its comment marker: the column limit of Chromium's C++ style.
_COLUMNS = 80

# The sources beside a header that port what the header declares.
_IMPLEMENTATION_SUFFIXES = (".cc", ".mm", ".c")

# A line that starts a notice: a copyright line. A licence's text says "copyright" too, but never first and capitalised
# so, though a BSD licence's disclaimer may start a line with "COPYRIGHT HOLDER".
_COPYRIGHT = re.compile(r"^(?:Copyright\b|Portions (?:are )?Copyright\b|\([Cc]\) |©)")

# The lines that start and end Mozilla's licence block, a notice whose copyright lines are inside its text.
_BLOCK_BEGIN = re.compile(r"^\*+ BEGIN LICENSE BLOCK \*+$")
_BLOCK_END = re.compile(r"^\*+ END LICENSE BLOCK \*+$")

# A paragraph after a licence's end that goes on with the notice: what the code is based on, with its copyright.
_BASED_ON = re.compile(r"^This code is based on\b.*\bCopyright\b", re.IGNORECASE)

# A line that starts the text of a licence, after the copyright lines, or that goes on with it after its end.
_LICENCE_START = re.compile(
    r"^(?:use of this source code is governed|redistribution and use|this (?:library|program|file) is free software|"
    r"permission is hereby granted|permission to use, copy|licensed under|the contents of this file are subject|"
    r"alternatively,|this software is provided|this code is licensed|as a special exception|"
    r"this special exception was added|the copyright holder specifically disclaims|except as contained in this notice|\[\d+\] https?://|"
    r"license & terms of use: https?://)",
    re.IGNORECASE,
)

# Words that name a licence, which copyright lines with none do not have.
_LICENCE_WORDS = re.compile(r"\blicen[cs]e|\bSPDX-", re.IGNORECASE)

# ICU's licence in its files, a line that says where its terms are. It stands between two copyright lines, Unicode's and
# that of the code's earlier holder, such as IBM's, whose licence the same file holds.
_TERMS_OF_USE = re.compile(r"\blicense & terms of use: (https?://\S+)", re.IGNORECASE)

# Chromium's notice in one line with the copyright, as a few files have it.
_LICENCE_IN_LINE = re.compile(r" (?=Use of this source code is governed)")

# The last line of the text of a licence, of those that notices of ported files and of Chromium's own files have. A
# notice that names where its licence is in a footnote, as "found in the LICENSE file [1]", goes on to the footnote.
_LICENCE_END = re.compile(
    r"(?:found in the LICENSE file(?: of Chromium's source tree| \[\d+\])?|found in the file \S+ of Chromium's source tree|"
    r"such damage|(?:boston, )?ma\s+0211\d-\d{4},?\s+usa|^usa|<https?://www\.gnu\.org/licenses/>|dealings in the software|"
    r"without this special exception|under (?:the terms of )?any (?:one )?of the [LMG]+PL, the [LMG]+PL,? or the [LMG]+PL|"
    r"limitations under the license|fitness for any particular purpose|version [\d.]+ of bison|"
    r"enhancements, or modifications|without prior written authorization (?:from \w+|of the copyright holder)|provided that this notice is preserved|"
    r"^\[\d+\] https?://\S+|^license & terms of use: https?://\S+|"
    r"AUTHORS file (?:in the root of the source tree|of \S+ in Chromium's source tree))\.?$",
    re.IGNORECASE,
)

# The end of a notice that points to a LICENSE file, which names Chromium's tree, or for another project its file.
_LICENSE_FILE = re.compile(r"^(?P<lead>.*)found in the LICENSE file(?P<stop>\.?)$")

# WebRTC's licence in its files, by its words, which says what three files at the root of WebRTC's source hold.
_ROOT_FILES = re.compile(
    r"^(?P<licence>.* can be found in the) LICENSE file in the root of the source tree\. "
    r"(?P<patents>An additional intellectual property rights grant can be found in the file) PATENTS\. "
    r"(?P<authors>All contributing project authors may be found in the AUTHORS file) in the root of the source tree\.$"
)

_CHROMIUM_AUTHORS = "The Chromium Authors"

_CHROMIUM_LICENSE = "the LICENSE file of Chromium's source tree"

# Each wording of the LICENSE file that a notice's licence is in.
_LICENSE_WORDING = re.compile(r"found in (?:the LICENSE file|the file \S+)(?: of Chromium's source tree)?(?=\.?$)")

# Chromium's licence, which follows its copyright line with no empty line between them.
_CHROMIUM_TEXT = re.compile(r"^Use of this source code is governed")

# Where Chromium's source holds the full text of each licence that notices name by its version rather than hold, by
# the licence's name as they word it and its version. The LGPL 2 is the GNU Library General Public License, which
# some notices call the Lesser.
LICENCE_FILES = {
    ("GNU General Public License", "2"): "third_party/rust-toolchain/share/doc/rustc/licenses/GPL-2.0-only.txt",
    ("GNU General Public License", "3"): "third_party/rust-toolchain/share/doc/rustc/licenses/GPL-3.0-or-later.txt",
    ("GNU Lesser General Public License", "2"): "third_party/blink/renderer/core/LICENSE-LGPL-2",
    ("GNU Lesser General Public License", "2.1"): "third_party/blink/renderer/core/LICENSE-LGPL-2.1",
    ("GNU Library General Public License", "2"): "third_party/blink/renderer/core/LICENSE-LGPL-2",
    ("Mozilla Public License", "1.1"): "net/third_party/mozilla_security_manager/LICENSE",
}

# Where Chromium's source holds the full text of each licence that notices name by the URL of its terms.
TERMS_FILES = {"http://www.unicode.org/copyright.html": "third_party/icu/LICENSE"}

# A licence that a notice names by its version, within the sentence that names it.
_LICENCE_VERSION = re.compile(
    r"\b(Mozilla Public License|GNU (?:Library |Lesser )?General Public License)\b[^.]{0,80}?\b[Vv]ersion (\d+(?:\.\d+)?)"
)

# The file that a notice says its licence is in, other than Chromium's own.
_NAMED_FILE = re.compile(r"found in the file (\S+) of Chromium's source tree")


class NoticeError(Exception):
    """Stops the script with a message for the person running it."""


@dataclass(frozen=True, slots=True)
class Notice:
    """One notice of a file: the lines above its licence, mostly copyright lines, and the licence's text.

    Attributes:
        lines: The lines above the licence, without comment markers, with "" between paragraphs.
        text: The lines of the licence's text, as the file wraps them, with "" between paragraphs.
    """

    lines: tuple[str, ...]
    text: tuple[str, ...]


@dataclass(frozen=True, slots=True)
class Record:
    """The notices of the upstream files that ports name, as Chromium's source holds them at one tag.

    Attributes:
        chromium: The Chromium version the notices were read at.
        notices: Each upstream file's notices, by its path in Chromium's src; none for a file without one.
        licences: The text of each licence that a notice names rather than holds, by its file's path in Chromium's src,
            with "" for an empty line.
    """

    chromium: str
    notices: Mapping[str, tuple[Notice, ...]]
    licences: Mapping[str, tuple[str, ...]] = field(default_factory=dict[str, tuple[str, ...]])


@dataclass(frozen=True, slots=True)
class _CommentLine:
    """A line of a file's leading comments.

    Attributes:
        number: The line's number in the file, from 0.
        text: The line without its comment marker, indented as it is; "" for an empty comment line or a blank line.
        block: Which comment the line is in, from 0: a block comment, or lines of line comments with no blank line
            between them. A blank line is in none, -1.
        enclosed: Whether the line is in a block comment.
    """

    number: int
    text: str
    block: int
    enclosed: bool

    @property
    def content(self) -> str:
        return self.text.strip()


@dataclass(frozen=True, slots=True)
class _Found:
    """A notice in a file.

    Attributes:
        notice: The notice.
        first: The number of the first line of the comment it takes up.
        last: The number of the last line of that comment: of its text, or of the block comment that holds it.
        tail: Whether that block comment goes on after the notice with more than another notice.
    """

    notice: Notice
    first: int
    last: int
    tail: bool


def _normal(text: str) -> str:
    return " ".join(text.split())


def text_id(text: Sequence[str]) -> str:
    """Returns the id of a licence's text, from its words, as the record has it."""
    return hashlib.sha256(_normal(" ".join(text)).encode()).hexdigest()[:8]


def _kind(file: Path, text: str) -> str:
    """Returns the suffix that says how a file writes its comments, which for a Jinja template is that of the file that
    it makes: ".h" for "style_property_shorthand.h.tmpl". The name of one that holds only macros may not say it, as that
    of "style_builder_functions.tmpl", which starts with a comment of C++."""
    if file.suffix != ".tmpl":
        return file.suffix
    made = Path(file.stem).suffix
    if _marker(made):
        return made
    return ".cc" if text.startswith("//") else file.suffix


def _marker(suffix: str) -> str | None:
    if suffix in _HASH_COMMENTS:
        return "#"
    if suffix in _SLASH_COMMENTS:
        return "//"
    return None


# Reading notices.


def _comment_lines(text: str, suffix: str) -> list[_CommentLine]:
    """Returns the lines of the comments that a file starts with, up to its first line of code, which may follow the end
    of a block comment on its line, or of all its XML comments or its lines for a kind of file that keeps notices
    anywhere. Each line of plain text is a comment of its own."""
    if suffix in _XML_COMMENTS:
        return _xml_comment_lines(text)
    if suffix in _PLAIN_TEXT:
        return [
            _CommentLine(number, raw.rstrip(), number if raw.strip() else -1, enclosed=False)
            for number, raw in enumerate(text.splitlines())
        ]
    if suffix == ".css":
        return _sheet_comments(text)[0]
    marker = _marker(suffix)
    if marker is None:
        return []
    lines: list[_CommentLine] = []
    block = -1
    in_block = False
    for number, raw in enumerate(text.splitlines()):
        line = raw.strip()
        if in_block:
            in_block = "*/" not in line
            body = raw.split("*/")[0]
            if body.lstrip().startswith("*"):
                body = body.lstrip()[1:]
                body = body.removeprefix(" ")
            lines.append(_CommentLine(number, _unstarred(body), block, enclosed=True))
            if _code_after(line):
                break
        elif not line or (number == 0 and line.startswith(("#!", "%{"))):
            lines.append(_CommentLine(number, "", -1, enclosed=False))
        elif line.startswith(marker):
            if not lines or lines[-1].block == -1 or lines[-1].enclosed:
                block += 1
            body = line.removeprefix(marker).removeprefix(" ")
            if marker == "//":
                # Blink's position_with_affinity.cc ends its notice in the start of a block comment that is none.
                body = body.removesuffix("/*")
            lines.extend(_CommentLine(number, part, block, enclosed=False) for part in _split_in_line(body))
        elif marker == "//" and line.startswith("/*"):
            block += 1
            body, ended = _block_start(line)
            in_block = not ended
            lines.append(_CommentLine(number, body, block, enclosed=True))
            if _code_after(line):
                break
        else:
            break
    return lines


def _block_start(line: str) -> tuple[str, bool]:
    """Returns the text of the line that starts a block comment, and whether the comment ends on it."""
    body, end, _ = line.removeprefix("/*").partition("*/")
    return _unstarred(body.lstrip("*!").removeprefix(" ")), bool(end)


def _code_after(line: str) -> bool:
    """Says whether code follows the end of a block comment on a line, which may start on it too."""
    return bool(line.removeprefix("/*").partition("*/")[2].strip())


def _xml_comment_lines(text: str) -> list[_CommentLine]:
    """Returns the lines of each XML comment of a file, each comment a block of its own, and a block comment or a
    licence block inside one a block of its own too, without its stars or hash marks."""
    lines: list[_CommentLine] = []
    block = -1
    for match in re.finditer(r"<!--(.*?)-->", text, re.DOTALL):
        first = text.count("\n", 0, match.start(1))
        block += 1
        lines.append(_CommentLine(first, "", -1, enclosed=False))
        for offset, raw in enumerate(match[1].split("\n")):
            line = raw.strip()
            if line.startswith("/*") or _BLOCK_BEGIN.match(line.lstrip("# ")):
                block += 1
            body = re.sub(r"^(?:/\*+|\*+/|\*+(?!\*)|#)", "", line).removeprefix(" ") if line != "*/" else ""
            lines.append(_CommentLine(first + offset, _unstarred(body), block, enclosed=True))
    return lines


def _unstarred(body: str) -> str:
    """Returns a line of a block comment without trailing space, or "" if it is only a row of stars."""
    body = body.rstrip()
    return "" if body.strip(" *") == "" else body


def _split_in_line(body: str) -> list[str]:
    """Splits a copyright line that goes on with Chromium's notice in the same line."""
    if _COPYRIGHT.match(body.strip()) and (match := _LICENCE_IN_LINE.search(body)):
        return [body[: match.start()], body[match.end() :]]
    return [body]


def leading_comment(text: str, suffix: str) -> list[str]:
    """Returns the lines of the comments that a file starts with, without comment markers, up to its first code.

    An empty comment line and a blank line both come back as "".
    """
    return [line.text for line in _comment_lines(text, suffix)]


def _found_in(
    lines: Sequence[_CommentLine], *, anywhere: bool = False, starts: Callable[[int], bool] | None = None
) -> list[_Found]:
    """Returns the notices in a file's leading comments, or with `anywhere` in any of `lines`.

    A notice takes up the comment of its first copyright line, from the start of that comment or the end of the notice
    before it. The lines up to the start of a licence's text are its copyright lines. Its text ends at a line that ends
    a known licence, or where its block comment does if none does. Mozilla's licence block is a notice from its first
    line to its last. Another notice may follow, from a copyright line or a title above one. After ICU's notice at the
    top of a file, that may be one paragraph of copyright lines with no licence of their own, which are under ICU's too.
    What comes after them, such as a description of the file, is not a notice, unless `anywhere` says to look on.
    `starts` says by its index which line of `lines` starts a notice, if not every copyright line and licence block does.

    Raises:
        NoticeError: If copyright lines are not followed by the text of a licence that ends as known licences end.
    """

    def every_notice(at: int) -> bool:
        return _starts_notice(lines[at].content)

    starts = starts or every_notice
    found: list[_Found] = []
    index = next((index for index in range(len(lines)) if starts(index)), None)
    floor = 0
    while index is not None:
        block = lines[index].block
        start = index
        while start > floor and lines[start - 1].block == block:
            start -= 1
        last = index
        while last + 1 < len(lines) and lines[last + 1].block == block:
            last += 1
        stop = last + 1 if lines[index].enclosed else len(lines)
        after_terms = len(found) == 1 and bool(_TERMS_OF_USE.fullmatch(found[0].notice.text[0]))
        if after_terms:
            # The licence after the copyright lines of a later comment is theirs.
            stop = next((at for at in range(last + 1, stop) if _COPYRIGHT.match(lines[at].content)), stop)
        text_start = next((at for at in range(index, stop) if _LICENCE_START.match(lines[at].content)), None)
        if text_start is None:
            named = any(_LICENCE_WORDS.search(lines[at].content) for at in range(start, last + 1))
            if named or not after_terms:
                raise NoticeError(
                    f"line {lines[index].number + 1}: copyright lines without a licence that follows them"
                )
            # The last line of the copyright lines' paragraph.
            end = next(at for at in range(index, last + 1) if at == last or not lines[at + 1].content)
            text = found[-1].notice.text
            text_start = end + 1
        elif _BLOCK_BEGIN.match(lines[index].content):
            end = next((at for at in range(text_start, stop) if _BLOCK_END.match(lines[at].content)), None)
            if end is None:
                raise NoticeError(f"line {lines[index].number + 1}: a licence block that does not end")
            text = _paragraphs(lines[text_start : end + 1])
        else:
            end = _text_end(lines, text_start, stop)
            text = _paragraphs(lines[text_start : end + 1])
        notice = Notice(_paragraphs(lines[start:text_start]), text)
        if lines[index].enclosed:
            tail = any(lines[at].content for at in range(end + 1, last + 1))
            found.append(_Found(notice, lines[start].number, lines[last].number, tail))
        else:
            found.append(_Found(notice, lines[start].number, lines[end].number, tail=False))
        floor = end + 1
        if anywhere:
            index = next((at for at in range(end + 1, len(lines)) if starts(at)), None)
        else:
            following = _next_paragraph(lines, end)
            index = _notice_start(lines, following) if following is not None else None
    return found


def _starts_notice(line: str) -> bool:
    return bool(_COPYRIGHT.match(line) or _BLOCK_BEGIN.match(line))


def _notice_start(lines: Sequence[_CommentLine], paragraph: tuple[int, int]) -> int | None:
    """Returns the index of the copyright line of the notice that a paragraph starts, if it starts one.

    That is its first line, or after a title, such as the name of a project, its second line or the first of the next
    paragraph of the same comment.
    """
    first, last = paragraph
    if _starts_notice(lines[first].content):
        return first
    if first < last and lines[first + 1].block == lines[first].block and _COPYRIGHT.match(lines[first + 1].content):
        return first + 1
    after = _next_paragraph(lines, last)
    if after is not None and lines[after[0]].block == lines[first].block and _COPYRIGHT.match(lines[after[0]].content):
        return after[0]
    return None


def _text_end(lines: Sequence[_CommentLine], text_start: int, stop: int) -> int:
    """Returns the index of the last line of a licence's text, which lies before `stop`.

    The text goes on to another licence that follows, as in a choice of licences, or to a clause after it, such as a
    special exception, and to a paragraph of the same comment that says what code it is based on, with its copyright.
    A text that does not end as a known one does ends with its block comment, and a licence with such a text in a
    comment after it is one of its own.

    Raises:
        NoticeError: If a text in line comments does not end as a known one does.
    """
    end = _licence_end(lines, text_start, stop)
    if end is None:
        if lines[text_start].enclosed:
            return stop - 1
        raise NoticeError(f"line {lines[text_start].number + 1}: a licence whose text does not end as known ones do")
    while (paragraph := _next_paragraph(lines, end)) is not None and paragraph[1] < stop:
        first, last = paragraph
        if _LICENCE_START.match(lines[first].content):
            later = _licence_end(lines, first, stop)
            if later is None:
                if lines[first].block != lines[end].block and _LICENCE_ALONE.match(lines[first].content):
                    break
                after = next((at for at in range(first, stop) if lines[at].block != lines[first].block), stop)
                if any(_COPYRIGHT.match(lines[at].content) for at in range(first, after)):
                    break
                if not lines[first].enclosed:
                    raise NoticeError(
                        f"line {lines[first].number + 1}: a licence whose text does not end as known ones do"
                    )
                later = after - 1
            end = later
        elif lines[first].block == lines[end].block and _BASED_ON.match(
            " ".join(line.content for line in lines[first : last + 1])
        ):
            end = last
        else:
            break
    return end


def _licence_end(lines: Sequence[_CommentLine], start: int, stop: int) -> int | None:
    """Returns the index of the line that ends the licence whose text starts at `start`, if one does before `stop`.

    A known end may wrap onto the next line, as a port's notice wraps a line wider than its column limit.
    """
    for index in range(start, stop):
        if index > start and _COPYRIGHT.match(lines[index].content):
            return None
        if _LICENCE_END.search(lines[index].content):
            return index
        following = index + 1
        if (
            following < stop
            and lines[following].content
            and _LICENCE_END.search(f"{lines[index].content} {lines[following].content}")
        ):
            return following
    return None


def _next_paragraph(lines: Sequence[_CommentLine], index: int) -> tuple[int, int] | None:
    """Returns the indexes of the first and the last line of the paragraph after a line, if one follows."""
    first = next((at for at in range(index + 1, len(lines)) if lines[at].content), None)
    if first is None:
        return None
    last = first
    while last + 1 < len(lines) and lines[last + 1].content:
        last += 1
    return first, last


def _paragraphs(lines: Iterable[_CommentLine]) -> tuple[str, ...]:
    """Returns the lines' texts with one "" between paragraphs and none at either end, without their shared indent."""
    result: list[str] = []
    for line in lines:
        if line.content or (result and result[-1]):
            result.append(line.text if line.content else "")
    while result and not result[-1]:
        result.pop()
    indent = min((len(text) - len(text.lstrip()) for text in result if text), default=0)
    return tuple(text[indent:] for text in result)


def notices_in(text: str, suffix: str) -> tuple[Notice, ...]:
    """Returns the notices that a file starts with.

    Raises:
        NoticeError: If the file's copyright lines are not followed by the text of a known licence.
    """
    lines = _comment_lines(text, suffix)
    return tuple(found.notice for found in _found_in(lines, anywhere=suffix in _XML_COMMENTS | _PLAIN_TEXT))


# Reading the notices of other holders anywhere in a source file.

# A copyright line that starts a notice of another holder in a source file's comments. A comment may list cases as
# "(c) ...", so that form starts one only with a year.
_OTHER_START = re.compile(r"^(?:Copyright\b|Portions (?:are )?Copyright\b|\([Cc]\) \d|©)")

# A line that starts the text of a licence, which is a notice of its own where no copyright line is in its paragraph,
# as a notice may only point at another project's files. A few of V8's files put their copyright line within the lines
# of their licence, which is not such a notice.
_ALONE = (
    r"(?:use of this source code is governed|redistribution and use|this (?:library|program|file) is free software|"
    r"permission is hereby granted|permission to use, copy|licensed under|the contents of this file are subject|"
    r"this code is licensed|license & terms of use: https?://)"
)
_LICENCE_ALONE = re.compile(rf"^{_ALONE}", re.IGNORECASE)

# Where the text of Chromium's licence starts within a line of a comment, after a sentence.
_LICENCE_WITHIN = re.compile(r"(?<=\.) +(?=Use of this source code is governed)")

# Where the text of any of those licences starts within a line of a style sheet's comment, which may have the whole
# notice in one line. Its first word is capitalised, as it starts a sentence.
_LICENCE_WITHIN_SHEET = re.compile(rf"(?<=\S) +(?=(?-i:[A-Z]))(?={_ALONE})", re.IGNORECASE)


# What holds no comment in a style sheet, a string or an unquoted URL, and a comment.
_SHEET_COMMENT = re.compile(
    r""""(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|\burl\([^)"']*\)|/\*(?P<comment>.*?)(?:\*/|\Z)""",
    re.DOTALL | re.IGNORECASE,
)


def _sheet_comments(text: str) -> list[list[_CommentLine]]:
    """Returns the runs of comments of a style sheet, each run up to the next text between two comments, the first up to
    the sheet's first text. A comment may stand anywhere in a line, as a sheet with its spaces taken out has few lines,
    and its minifier keeps one that starts with "/*!"."""
    runs: list[list[_CommentLine]] = [[]]
    end = 0
    first = 0
    counted = 0
    for block, match in enumerate(_SHEET_COMMENT.finditer(text)):
        if match["comment"] is None or text[end : match.start()].strip():
            runs.append([])
        if match["comment"] is None:
            continue
        end = match.end()
        first += text.count("\n", counted, match.start())
        counted = match.start()
        runs[-1].append(_CommentLine(first, "", -1, enclosed=False))
        for offset, raw in enumerate(match["comment"].split("\n")):
            body = re.sub(r"^\s*\*" if offset else "^[*!]+", "", raw).removeprefix(" ")
            parts = _LICENCE_WITHIN_SHEET.split(_unstarred(body))
            runs[-1].extend(_CommentLine(first + offset, part, block, enclosed=True) for part in parts)
    return runs


def _source_comments(text: str) -> list[list[_CommentLine]]:
    """Returns the runs of comments of a C-like source file, in line comments and block comments, each run up to a line
    of code. A line of a comment goes on to the next where the text of Chromium's licence starts within it."""
    runs: list[list[_CommentLine]] = [[]]
    block = -1
    in_block = False
    for number, raw in enumerate(text.splitlines()):
        line = raw.strip()
        if in_block:
            in_block = "*/" not in line
            body = raw.split("*/")[0]
            if body.lstrip().startswith("*"):
                body = body.lstrip()[1:].removeprefix(" ")
            runs[-1].append(_CommentLine(number, _unstarred(body), block, enclosed=True))
            if _code_after(line):
                runs.append([])
        elif not line:
            runs[-1].append(_CommentLine(number, "", -1, enclosed=False))
        elif line.startswith("//"):
            if not runs[-1] or runs[-1][-1].block == -1 or runs[-1][-1].enclosed:
                block += 1
            body = line.removeprefix("//").removeprefix(" ")
            runs[-1].extend(_CommentLine(number, part, block, enclosed=False) for part in _LICENCE_WITHIN.split(body))
        elif line.startswith("/*"):
            block += 1
            body, ended = _block_start(line)
            in_block = not ended
            runs[-1].append(_CommentLine(number, body, block, enclosed=True))
            if _code_after(line):
                runs.append([])
        elif runs[-1]:
            runs.append([])
    return [run for run in runs if run]


def other_notices(text: str, suffix: str, own: re.Pattern[str]) -> tuple[Notice, ...]:
    """Returns the notices anywhere in the comments of a style sheet or a C-like source file, by its suffix: those of
    other holders than the ones that `own` finds in a copyright line, and those of its own holders, so that the caller
    can tell which licence those are under.

    A file of Chromium's or V8's own code may keep the notice of code that came from elsewhere beside its own, or further
    down, above the code it covers. Each run of comments up to a line of code is read on its own, as the notices that
    ports start with are read, from each copyright line that names another holder, from Mozilla's licence block, from a
    copyright line of an own holder that the text of a licence follows in its comment, and from the start of a licence's
    text with no copyright line in its paragraph. A copyright line of an own holder that no licence follows, as
    a file may say who adapted the code below, starts no notice.

    Raises:
        NoticeError: If a copyright line of another holder is not followed by the text of a licence that ends as known
            ones do.
    """
    found: list[Notice] = []
    for run in _sheet_comments(text) if suffix == ".css" else _source_comments(text):

        def starts(at: int, run: Sequence[_CommentLine] = run) -> bool:
            content = run[at].content
            if _BLOCK_BEGIN.match(content):
                return True
            if _OTHER_START.match(content):
                return not own.search(content) or any(
                    _LICENCE_START.match(line.content) for line in _rest_of_comment(run, at)
                )
            if not _LICENCE_ALONE.match(content):
                return False
            paragraph = chain(
                _rest_of_comment(run, at, back=True, paragraph=True), _rest_of_comment(run, at, paragraph=True)
            )
            if any(_starts_notice(line.content) for line in paragraph):
                return False
            # A line that only leads to a licence below a copyright line further down its comment starts no notice of
            # its own: that copyright line does, with the line above it.
            following = next(
                (index for index, line in enumerate(_rest_of_comment(run, at), at + 1) if _starts_notice(line.content)),
                None,
            )
            return following is None or _licence_end(run, at, following) is not None

        found.extend(each.notice for each in _found_in(run, anywhere=True, starts=starts))
    return tuple(found)


def _rest_of_comment(
    run: Sequence[_CommentLine], at: int, *, back: bool = False, paragraph: bool = False
) -> Iterator[_CommentLine]:
    """Yields the lines of the comment of a run's line after it, or with `back` before it, and with `paragraph` only
    those up to an empty line."""
    block = run[at].block
    step = -1 if back else 1
    index = at + step
    while 0 <= index < len(run) and run[index].block == block != -1 and (run[index].content or not paragraph):
        yield run[index]
        index += step


# Recording the notices of upstream files.


def _licence_file_reference(text: Sequence[str]) -> tuple[int, re.Match[str]] | None:
    """Returns how many of the last lines of a licence's text say that it is "found in the LICENSE file", without
    naming which, one or two as the words may wrap, and the match of those lines."""
    if text and (match := _LICENSE_FILE.match(text[-1])):
        return 1, match
    if len(text) > 1 and text[-2] and (match := _LICENSE_FILE.match(f"{text[-2].rstrip()} {text[-1].strip()}")):
        return 2, match
    return None


def _name_licence_file(src: Path, path: str, notice: Notice) -> Notice:
    """Returns the notice with "the LICENSE file" naming the file in Chromium's tree that it means.

    That is Chromium's own for The Chromium Authors' code, and otherwise the nearest LICENSE file above the upstream
    file, such as v8/LICENSE. WebRTC's notice names the PATENTS and the AUTHORS file beside its LICENSE file too.
    """
    if match := _ROOT_FILES.match(_normal(" ".join(notice.text))):
        root = _project_root(src, path)
        text = (
            f"{match['licence']} file {root / 'LICENSE'} of Chromium's source tree. "
            f"{match['patents']} {root / 'PATENTS'} of Chromium's source tree. "
            f"{match['authors']} of {root} in Chromium's source tree."
        )
        return replace(notice, text=tuple(_wrapped([text], _COLUMNS - len("// "))))
    reference = _licence_file_reference(notice.text)
    if reference is None:
        return notice
    lines, match = reference
    where = _CHROMIUM_LICENSE
    if not any(_CHROMIUM_AUTHORS in line for line in notice.lines):
        root = _project_root(src, path)
        if root != PurePosixPath("."):
            where = f"the file {root / 'LICENSE'} of Chromium's source tree"
    last = f"{match['lead']}found in {where}{match['stop']}"
    return replace(notice, text=(*notice.text[:-lines], last))


def _project_root(src: Path, path: str) -> PurePosixPath:
    """Returns the nearest directory above an upstream file that holds a LICENSE file, or "." for Chromium's own."""
    parents = PurePosixPath(path).parents
    return next((parent for parent in parents if (src / parent / "LICENSE").is_file()), parents[-1])


def read_upstream(src: Path, paths: Iterable[str]) -> Record:
    """Returns the record of the notices of `paths` in a checkout of Chromium at the Engine Release.

    Raises:
        NoticeError: If the checkout is at another version, a path is not a file in it or of a kind whose notices the
            script reads, or a notice is not one of a known licence, or cannot go into a port, as one that would not
            read back from its line comments.
    """
    tag = CHROMIUM_TAG.read_text(encoding="utf-8").strip()
    version_file = src / "chrome" / "VERSION"
    if not version_file.is_file():
        raise NoticeError(f"{src} is not Chromium's src: it has no chrome/VERSION")
    fields = dict(line.split("=", 1) for line in version_file.read_text(encoding="utf-8").split())
    version = ".".join(fields.get(name, "") for name in ("MAJOR", "MINOR", "BUILD", "PATCH"))
    if version != tag:
        raise NoticeError(f"{src} is Chromium {version}, but the Engine Release is {tag}")
    notices: dict[str, tuple[Notice, ...]] = {}
    errors: list[str] = []
    for path in sorted(set(paths)):
        file = src / path
        if not file.is_file():
            errors.append(f"{path} is not a file in Chromium {tag}")
            continue
        text = file.read_text(encoding="utf-8", errors="replace")
        try:
            found = notices_in(text, _kind(file, text))
        except NoticeError as error:
            errors.append(f"{path}:{error}")
            continue
        if error := _kind_error(file.suffix, text, found):
            errors.append(f"{path}: {error}")
            continue
        notices[path] = tuple(_name_licence_file(src, path, notice) for notice in found)
        for notice in notices[path]:
            try:
                with_notices("", ".cc", [notice])
            except NoticeError as error:
                errors.append(f"{path}: its notice cannot go into a port: {error}")
    if errors:
        raise NoticeError("\n".join(errors))
    return Record(tag, notices)


def named_licence_files(text: Sequence[str]) -> tuple[str, ...]:
    """Returns the files of Chromium's source, by path, that hold the licences that a notice's text names but does not
    hold: the LICENSE file that it says its licence is in, other than Chromium's own, the one that holds the terms of
    use that it names by their URL, and the full text of each version of the GPL, the LGPL or the MPL that it names.

    Raises:
        NoticeError: If it names a version of one of those licences, or terms of use, whose text the script does not
            know where to find.
    """
    words = _normal(" ".join(text))
    files = [match[1] for match in _NAMED_FILE.finditer(words)]
    for match in _TERMS_OF_USE.finditer(words):
        if match[1] not in TERMS_FILES:
            raise NoticeError(f"a notice names the terms of use at {match[1]}, whose text the script cannot find")
        files.append(TERMS_FILES[match[1]])
    for match in _LICENCE_VERSION.finditer(words):
        version = match[2].removesuffix(".0")
        if (match[1], version) not in LICENCE_FILES:
            raise NoticeError(f"a notice names the {match[1]} version {match[2]}, whose text the script cannot find")
        files.append(LICENCE_FILES[match[1], version])
    return tuple(dict.fromkeys(files))


def chromium_licence(text: Sequence[str]) -> bool:
    """Says whether a licence's text is The Chromium Project's: its BSD notice, pointing to Chromium's LICENSE file."""
    words = _normal(" ".join(text)).removesuffix(".")
    return bool(_CHROMIUM_TEXT.match(words)) and words.endswith(
        ("found in the LICENSE file", f"found in {_CHROMIUM_LICENSE}")
    )


def copyright_items(notice: Notice) -> list[tuple[str, ...]]:
    """Returns the items of the lines above a notice's licence: each copyright line with the lines that go on from it,
    and a line above them, such as a project's name."""
    return [item for item in _items(notice.lines) if item]


def read_licences(src: Path, paths: Iterable[str]) -> dict[str, tuple[str, ...]]:
    """Returns the text of each licence file in a checkout of Chromium, by its path, with "" for an empty line.

    Raises:
        NoticeError: If one is not a file.
    """
    licences: dict[str, tuple[str, ...]] = {}
    for path in sorted(set(paths)):
        file = src / path
        if not file.is_file():
            raise NoticeError(f"{path}, which holds a licence that a notice names, is not a file in {src}")
        text = file.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n").replace("\r", "\n")
        licences[path] = tuple(line.rstrip() for line in text.strip("\n").split("\n"))
    return licences


def _copyright_lines(lines: Iterable[str]) -> int:
    """Counts the copyright lines among the lines of any kind of file."""
    return sum(
        1
        for line in lines
        if re.match(r"\W*copyright\b", line, re.IGNORECASE) or _starts_notice(re.sub(r"^[\s{}#*/!<>%\"'-]+", "", line))
    )


def _kind_error(suffix: str, text: str, found: Sequence[Notice]) -> str | None:
    """Says why the notices of a kind of file cannot be read, if they cannot: the script knows no comments of its kind,
    or it is of a kind that holds no notice but has a copyright line that is in none of the notices `found`."""
    if suffix in _NO_NOTICES:
        # A licence's text may have a line that starts with "copyright notice".
        in_notices = sum(_copyright_lines((*notice.lines, *notice.text)) for notice in found)
        if _copyright_lines(text.splitlines()) <= in_notices:
            return None
        if found:
            return f"this {suffix} file has a copyright line outside the notice that it starts with"
        return f"a {suffix} file holds no notice, but this one has a copyright line"
    if _marker(suffix) is None and suffix not in _XML_COMMENTS | _PLAIN_TEXT:
        return f"the script cannot read the notices of a {suffix or 'suffixless'} file"
    return None


def render_record(record: Record) -> str:
    """Returns the text of a record.

    It holds each licence's text once, by an id from its words, and each upstream file's notices on a line of their
    own, as the id of the text followed by the lines above it, under the file's directory. So a new upstream file
    changes a line or two.

    Raises:
        NoticeError: If two texts have the same id.
    """
    texts: dict[str, tuple[str, ...]] = {}
    directories: dict[str, dict[str, list[list[str]]]] = {}
    for path in sorted(map(PurePosixPath, record.notices), key=lambda path: (str(path.parent), path.name)):
        entries: list[list[str]] = []
        for notice in record.notices[str(path)]:
            notice_id = text_id(notice.text)
            if _normal(" ".join(texts.setdefault(notice_id, notice.text))) != _normal(" ".join(notice.text)):
                raise NoticeError(f"two licence texts have the id {notice_id}")
            entries.append([notice_id, *notice.lines])
        directories.setdefault(str(path.parent), {})[path.name] = entries

    def line(value: object) -> str:
        return json.dumps(value, ensure_ascii=False, separators=(",", ":"))

    texts_part = ",\n".join(f"{line(key)}:{line(texts[key])}" for key in sorted(texts))
    directory_parts = [
        f"{line(directory)}:{{\n"
        + ",\n".join(f"{line(name)}:{line(entries)}" for name, entries in files.items())
        + "\n}"
        for directory, files in directories.items()
    ]
    upstream_part = ",\n".join(directory_parts)
    licences_part = ",\n".join(f"{line(path)}:{line(record.licences[path])}" for path in sorted(record.licences))
    return (
        f'{{\n"chromium":{line(record.chromium)},\n"texts":{{\n{texts_part}\n}},\n"upstream":{{\n{upstream_part}\n}},\n'
        f'"licences":{{\n{licences_part}\n}}\n}}\n'
    )


def parse_record(text: str) -> Record:
    """Returns the record that render_record() wrote.

    Raises:
        NoticeError: If a notice names a text that the record does not hold.
    """
    data = json.loads(text)
    texts: dict[str, list[str]] = data["texts"]
    directories: dict[str, dict[str, list[list[str]]]] = data["upstream"]
    notices: dict[str, tuple[Notice, ...]] = {}
    for directory, files in directories.items():
        for name, entries in files.items():
            path = str(PurePosixPath(directory, name))
            found: list[Notice] = []
            for text_id, *lines in entries:
                if text_id not in texts:
                    raise NoticeError(f"the notice of {path} names the text {text_id}, which the record does not hold")
                found.append(Notice(tuple(lines), tuple(texts[text_id])))
            notices[path] = tuple(found)
    licences: dict[str, list[str]] = data.get("licences", {})
    return Record(data["chromium"], notices, {path: tuple(lines) for path, lines in licences.items()})


# Checking and writing the ports.


def sources(files: Sequence[upstream.PortFile]) -> dict[PurePosixPath, tuple[str, ...]]:
    """Returns each port's upstream files, by its path: those its Upstream lines name, or for a .cc or .mm file without
    any beside a .h that has them, the .h's, the one of its own name first, so that its notice reads as upstream."""
    named = {port.path: port.upstream for port in files if port.upstream}
    result = dict(named)
    for port in files:
        if port.upstream or port.path.suffix not in _IMPLEMENTATION_SUFFIXES:
            continue
        if header := named.get(port.path.with_suffix(".h")):
            own = tuple(path for path in header if PurePosixPath(path).name == port.path.name)
            result[port.path] = (*own, *(path for path in header if path not in own))
    return dict(sorted(result.items()))


def _missing(text: str, suffix: str, notices: Iterable[Notice]) -> list[str]:
    """Returns each licence text of `notices` that a file's notices lack, and each item above one, a copyright line
    with the lines that go on from it, that no notice of the file with that licence has.

    An item may wrap otherwise than in the upstream file, as long as it takes up whole lines. A file whose notices
    cannot be read lacks them all.
    """
    try:
        own = notices_in(text, suffix)
    except NoticeError:
        own = ()
    missing: list[str] = []
    for notice in notices:
        licence = _normal(" ".join(notice.text))
        holders = [found.lines for found in own if licence in _normal(" ".join(found.text))]
        if not holders:
            missing.append(f"the licence that starts '{notice.text[0]}'")
        missing.extend(
            " / ".join(item)
            for item in _items(notice.lines)
            if item and holders and not any(_has_item(lines, item) for lines in holders)
        )
    return missing


def _has_item(lines: Sequence[str], item: Sequence[str]) -> bool:
    """Says whether whole lines of `lines` hold an item, wrapped in any way."""
    normal = _normal(" ".join(item))
    return any(
        _normal(" ".join(lines[start:stop])) == normal
        for start in range(len(lines))
        for stop in range(start + 1, len(lines) + 1)
    )


def problems(record: Record, files: Sequence[upstream.PortFile], root: Path = upstream.REPO) -> list[str]:
    """Says what the ports lack of their upstream files' notices, whose notices it cannot read or do not start it, after
    a #! line and with no title but one of an upstream notice, and where the record is out of step with them."""
    ported = sources(files)
    lines: list[str] = []
    for port, paths in ported.items():
        text = (root / port).read_text(encoding="utf-8")
        try:
            found = _found_in(_comment_lines(text, port.suffix))
        except NoticeError as error:
            lines.append(f"{port}: its notices cannot be read: {error}")
        else:
            titles = [_title(notice.lines) for path in paths for notice in record.notices.get(path, ())]
            if error := _misplaced(text, found, titles):
                lines.append(f"{port}: its notices do not start it: {error}")
        for path in paths:
            if path not in record.notices:
                lines.append(f"{port} names {path}, whose notice the record does not hold")
            elif missing := _missing(text, port.suffix, record.notices[path]):
                lines.append(f"{port} lacks the notice of {path}: {missing[0]}")
    named = {path for paths in ported.values() for path in paths}
    lines.extend(f"the record holds {path}, which no port names" for path in sorted(record.notices.keys() - named))
    return lines


def _misplaced(text: str, found: Sequence[_Found], titles: Iterable[Sequence[str]]) -> str | None:
    """Says how a port's notices do not start it, if they do not.

    The first starts it, after a #! line, and none has a title but one of `titles`, those of its upstream notices: a
    description above a notice would read as its title.
    """
    if not found:
        return None
    if found[0].first != (1 if text.startswith("#!") else 0):
        return f"line {found[0].first + 1}: the notices do not start the file"
    known = {_normal(" ".join(title)) for title in titles}
    for item in found:
        title = _title(item.notice.lines)
        if title and _normal(" ".join(title)) not in known:
            return f"line {item.first + 1}: no upstream notice has the title '{title[0]}'"
    return None


def compose(notices: Iterable[Notice]) -> list[str]:
    """Returns the lines of a port's notice, without comment markers, from its upstream files' notices in order.

    Notices with the same licence share one copy of its text, under the lines of each, and a line that two of them
    have, with the lines that go on from it, comes once.
    """
    groups: dict[str, tuple[tuple[str, ...], list[tuple[str, ...]]]] = {}
    seen: dict[str, set[str]] = {}
    for notice in notices:
        key = _normal(" ".join(notice.text))
        _, items = groups.setdefault(key, (notice.text, []))
        for item in _items(notice.lines):
            normal = _normal(" ".join(item))
            if not item or normal not in seen.setdefault(key, set()):
                items.append(item)
                seen[key].add(normal)
    block: list[str] = []
    for text, items in groups.values():
        if block:
            block.append("")
        for item in items:
            if item or (block and block[-1]):
                block.extend(item or ("",))
        while block and not block[-1]:
            block.pop()
        if not _CHROMIUM_TEXT.match(text[0]):
            block.append("")
        block.extend(text)
    return block


def _merged(own: Sequence[Notice], notices: Sequence[Notice]) -> list[Notice]:
    """Returns a port's own notices followed by its upstream files' notices.

    An own notice that does not say which LICENSE file its licence is in takes the wording of an upstream notice with
    one of its copyright lines and that licence, which does, so that the two share one copy of the text. One that
    names its file keeps it.
    """
    merged: list[Notice] = []
    for notice in map(_name_chromium_licence_file, own):
        if _licence_file_reference(notice.text) is None:
            merged.append(notice)
            continue
        key = _licence_key(notice.text)
        items = {_normal(" ".join(item)) for item in _items(notice.lines) if item}
        wording = next(
            (
                other.text
                for other in notices
                if _licence_key(other.text) == key
                and items & {_normal(" ".join(item)) for item in _items(other.lines) if item}
            ),
            notice.text,
        )
        merged.append(replace(notice, text=wording))
    return [*merged, *notices]


def _licence_key(text: Sequence[str]) -> str:
    """Returns the words of a licence's text, without how it names its LICENSE file."""
    return _LICENSE_WORDING.sub("found in LICENSE", _normal(" ".join(text)))


def _name_chromium_licence_file(notice: Notice) -> Notice:
    """Returns a port's own notice of The Chromium Authors' code with "the LICENSE file" naming Chromium's tree."""
    reference = _licence_file_reference(notice.text)
    if reference is None or not any(_CHROMIUM_AUTHORS in line for line in notice.lines):
        return notice
    lines, match = reference
    last = f"{match['lead']}found in {_CHROMIUM_LICENSE}{match['stop']}"
    return replace(notice, text=(*notice.text[:-lines], last))


def _title(lines: Sequence[str]) -> tuple[str, ...]:
    """Returns the lines above a notice's first copyright line, such as the name of a project."""
    end = next((at for at, line in enumerate(lines) if _starts_notice(line.strip())), len(lines))
    return tuple(lines[:end])


def _items(lines: Sequence[str]) -> list[tuple[str, ...]]:
    """Splits the lines above a licence into items: a copyright line with the lines that go on from it, and ()
    between paragraphs."""
    items: list[tuple[str, ...]] = []
    for line in lines:
        if not line:
            items.append(())
        elif _COPYRIGHT.match(line.strip()) or not items or not items[-1]:
            items.append((line,))
        else:
            items[-1] = (*items[-1], line)
    return items


def with_notices(text: str, suffix: str, notices: Sequence[Notice]) -> str:
    """Returns a file's text starting with its own notices and `notices`, in line comments, as compose puts them.

    The file's own notices must start it, with no title but one of `notices`, as check wants them, and they keep every
    line they have. A comment that follows is kept apart from the notices by an empty comment line, and code by a
    blank line.

    Raises:
        NoticeError: If the file's notices do not start it, code follows their comment on its last line, a line of the
            notices would carry the comment onto the next, or the notices would not read back from line comments.
    """
    marker = _marker(suffix)
    if marker is None:
        raise NoticeError(f"a {suffix} file cannot hold a notice")
    lines = text.splitlines(keepends=True)
    first = 1 if lines and lines[0].startswith("#!") else 0
    end = first
    comment = _comment_lines(text, suffix)
    found = _found_in(comment)
    if error := _misplaced(text, found, [_title(notice.lines) for notice in notices]):
        raise NoticeError(error)
    if found:
        if found[-1].tail:
            raise NoticeError(f"line {found[-1].last + 1}: the comment of the notices goes on after them")
        end = found[-1].last + 1
        enclosed = any(line.enclosed for line in comment if line.number == end - 1)
        if enclosed and _code_after(lines[end - 1]):
            raise NoticeError(f"line {end}: code follows the comment of the notices on its last line")
    merged = _merged([item.notice for item in found], notices)
    block = compose(merged)
    if any(line.endswith("\\") for line in block):
        raise NoticeError("a line of the notice ends in a backslash, which would make the next line a comment too")
    rendered = [f"{marker} {line}".rstrip() + "\n" for line in _wrapped(block, _COLUMNS - len(marker) - 1)]
    rest = lines[end:]
    following = rest[0].strip() if rest else ""
    if following.startswith((marker, "/*")):
        if following != marker:
            rendered.append(f"{marker}\n")
    elif following:
        rendered.append("\n")
    result = "".join([*lines[:first], *rendered, *rest])
    if missing := _missing(result, suffix, merged):
        raise NoticeError(f"the notices would not read back from line comments: {missing[0]}")
    return result


def _wrapped(lines: Iterable[str], width: int) -> list[str]:
    """Returns the lines with each that is wider than `width` wrapped between words, at its own indent."""
    result: list[str] = []
    for line in lines:
        indent = line[: len(line) - len(line.lstrip())]
        if len(line) <= width:
            result.append(line)
        else:
            result.extend(
                textwrap.wrap(
                    line,
                    width,
                    subsequent_indent=indent,
                    break_long_words=False,
                    break_on_hyphens=False,
                )
            )
    return result


def write(record: Record, files: Sequence[upstream.PortFile], root: Path = upstream.REPO) -> list[PurePosixPath]:
    """Puts the notices of their upstream files into each port that lacks one of them, and returns those ports.

    Raises:
        NoticeError: If a port names an upstream file that the record does not hold, its notices do not start it, as
            check wants them to, or they cannot be replaced.
    """
    written: list[PurePosixPath] = []
    for port, paths in sources(files).items():
        missing = [path for path in paths if path not in record.notices]
        if missing:
            raise NoticeError(f"{port} names {', '.join(missing)}, whose notice the record does not hold")
        file = root / port
        text = file.read_text(encoding="utf-8")
        notices = [notice for path in paths for notice in record.notices[path]]
        try:
            titles = [_title(notice.lines) for notice in notices]
            if error := _misplaced(text, _found_in(_comment_lines(text, port.suffix)), titles):
                raise NoticeError(error)
            if not _missing(text, port.suffix, notices):
                continue
            new_text = with_notices(text, port.suffix, notices)
        except NoticeError as error:
            raise NoticeError(f"{port}:{error}") from None
        file.write_text(new_text, encoding="utf-8", newline="\n")
        written.append(port)
    return written


def _ported_notices(ported: Iterable[PurePosixPath], root: Path = upstream.REPO) -> list[Notice]:
    """Returns the notices of the ports that can be read; check names those that cannot."""
    found: list[Notice] = []
    for port in ported:
        try:
            found += notices_in((root / port).read_text(encoding="utf-8"), port.suffix)
        except NoticeError:
            continue
    return found


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    record_command = commands.add_parser("record", help=f"rewrite {RECORD.name} from Chromium's source")
    record_command.add_argument(
        "src", type=Path, help="Chromium's src at the Engine Release, such as chromium-<tag>/src"
    )
    record_command.add_argument(
        "--notices",
        type=Path,
        nargs="+",
        default=[],
        help="parts that `tools.workspace.notices host` printed, whose notices in linked files name licences too",
    )
    commands.add_parser("check", help="say which port lacks a notice of its upstream files")
    commands.add_parser("write", help="put the missing notices into the ports")
    arguments = parser.parse_args(argv)
    files = upstream.port_files()
    try:
        match arguments.command:
            case "record":
                src: Path = arguments.src
                ported = sources(files)
                paths = {path for paths in ported.values() for path in paths}
                record = read_upstream(src, paths)
                # tools/workspace/notices.py reads this module, so it is read only here.
                from tools.workspace import notices

                named = {
                    file
                    for notice in (*_ported_notices(ported), *(n for found in record.notices.values() for n in found))
                    for file in named_licence_files(notice.text)
                }
                try:
                    texts = [path.read_text(encoding="utf-8") for path in (notices.NOTICES_FILE, *arguments.notices)]
                    named |= notices.linked_licence_files(texts[0], texts[1:])
                except (OSError, notices.NoticesError) as error:
                    raise NoticeError(f"the notices in linked files: {error}") from None
                record = replace(record, licences=read_licences(src, named))
                RECORD.write_text(render_record(record), encoding="utf-8", newline="\n")
                print(
                    f"upstream_notices: recorded the notices of {len(paths)} upstream files and {len(named)} licences",
                    file=sys.stderr,
                )
            case "check":
                lines = problems(parse_record(RECORD.read_text(encoding="utf-8")), files)
                for line in lines:
                    print(f"upstream_notices: {line}", file=sys.stderr)
                return 1 if lines else 0
            case _:
                written = write(parse_record(RECORD.read_text(encoding="utf-8")), files)
                for port in written:
                    print(f"upstream_notices: wrote the notices of {port}", file=sys.stderr)
    except NoticeError as error:
        print(f"upstream_notices: error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
