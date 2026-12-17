"""Writes THIRD_PARTY_NOTICES: the licences of every project linked into the native library and the Page program, the
notices of code from elsewhere that the files of Chromium and V8 they link carry, and the notices of the code that mitto
ports.

A wheel holds the native library, and one with the Runtime the Page program too. Both link Chromium and many projects
that Chromium uses, and their licences ask that a binary carries their notices. Which projects these are comes from
each binary's build graph: what it links, through static libraries, source sets, Rust libraries and groups. A code
generator or another build tool that only runs during the build is not linked, so it needs no notice. Each project is
named by the README.chromium of its directory, as Chromium's tools/licenses/licenses.py does for Chrome.

Most files of Chromium's own code and of V8's carry only their authors' notice, which the entries of The Chromium
Project and of V8 hold, but some also carry the notice of code that came from elsewhere, such as Mozilla's or Go's. So
the script also reads the comments of each such file that a binary links, and each notice of another holder that no
entry holds goes in, with the files that carry it.

The Hosts link slightly different projects and files, and gn on one Host cannot describe another's build, so each entry
says which Hosts' library and Page program link its project, each file with a notice which Hosts' link the file, and
each binary on each Host has its own part:

    uv run python -m tools.workspace.notices update /path/to/chromium-<tag>/src/out/mitto
    uv run python -m tools.workspace.notices update --page-program /path/to/chromium-<tag>/src/out/runtime
    uv run python -m tools.workspace.notices host /path/to/chromium-<tag>/src/out/mitto > part
    uv run python -m tools.workspace.notices merge part
    uv run python -m tools.workspace.notices ported

update rewrites this Host's part of THIRD_PARTY_NOTICES for one binary from a build directory of the source export or
of a checkout. host prints only that part, which a test compares with a wheel's notices, and merge takes such a part
from another Host, such as one that CI made. ported rewrites the notices of ported code, which follow the projects and
the notices in linked files: each notice other than The Chromium Authors' that a ported file starts with, and the full
text of each licence that those notices and the notices in linked files name, which tools/upstream_notices.json holds,
or tools/licences for a licence that Chromium's source does not hold as a file of its own. Last come the ported and the
linked files that carry a notice of the LGPL, where their complete source is, the tag of a version and the source export
that tools/workspace/source_export.json pins, and a written offer of that source. Each command writes the notices of
ported code anew, as they take in the linked files too. See docs/building.md.
"""

import argparse
import dataclasses
import json
import posixpath
import re
import subprocess
import sys
import tempfile
import textwrap
import tomllib
from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path, PurePosixPath
from typing import Any, cast

from tools import upstream_notices
from tools.workspace import export, upstream

NOTICES_FILE = export.REPO / "THIRD_PARTY_NOTICES"

# The binaries that the notices cover, and the target that each one's build graph starts from.
LIBRARY = "library"
PAGE_PROGRAM = "Page program"
ROOT_TARGETS = {LIBRARY: "//mitto:mitto_core", PAGE_PROGRAM: "//mitto/page:mitto_page"}
ROOT_TARGET = ROOT_TARGETS[LIBRARY]

# The line of an entry that names the Hosts on which a binary links its project.
BINARY_LINES = {LIBRARY: "Library on", PAGE_PROGRAM: "Page program on"}

# What a shared library links of a dependency: its code, or for a group, its own dependencies.
LINKED_TYPES = {"group", "rust_library", "source_set", "static_library"}
CODE_TYPES = {"rust_library", "shared_library", "source_set", "static_library"}

HOST_NAMES = {export.LINUX.name: "Linux x86_64", export.MAC.name: "macOS arm64", export.WINDOWS.name: "Windows x64"}

# A third-party project lies in a directory under third_party, and a Rust crate in third_party/rust/<crate>/<epoch>. The
# last such directory in a path is the project, so that a project inside another one counts on its own.
PROJECT_DIRECTORY = re.compile(r"^((?:.+/)?third_party/(?:rust/[^/]+/v[^/]+|[^/]+))(?:/|$)")

# Where Blink lies, which is Chromium's own code though it is under third_party. Directories in it hold the texts of the
# licences that its files name, which are the files' own and make no project.
BLINK = "third_party/blink"

# Where the sources of each Rust crate lie. Its README.chromium is in the directory of its target instead.
RUST_CRATE_SOURCES = "third_party/rust/chromium_crates_io/"

# The Rust standard library, which the build compiles from the sources in the Rust toolchain.
RUST_LIBRARY = "third_party/rust-toolchain/lib/rustlib/src/rust/library"
RUST_LICENCES = "//third_party/rust-toolchain/share/doc/rustc/licenses"

LICENCE_NAME = re.compile(r"^(licen[cs]e|copying|copyright|notice|unlicense)([._-].*)?$", re.IGNORECASE)
README_CHROMIUM = "README.chromium"
DEPENDENCY_DIVIDER = re.compile(r"^-{20} DEPENDENCY DIVIDER -{20}$")
NOT_SHIPPED = "NOT_SHIPPED"

SEPARATOR = "=" * 80

# The holder of Chromium's own code, whose notices The Chromium Project's entry covers.
_CHROMIUM_AUTHORS = "The Chromium Authors"

HEADER = """\
Third-party notices for mitto's native code

Each wheel of mitto holds a native library, mitto/libmitto_core.so on Linux,
mitto/libmitto_core.dylib on macOS and mitto/mitto_core.dll on Windows, built
from Chromium's network stack. A wheel with the Runtime also holds the Page
program, mitto/mitto_page, or mitto/mitto_page.exe on Windows, built from
Chromium's code and V8. mitto's own code is under the licence in LICENSE. The
entries below are the projects linked into the two: Chromium itself and the
projects it uses, each with the text of its licence. The notices of code from
elsewhere that some files of Chromium and V8 carry follow them, and then the
notices of the code that mitto ports from Chromium.

"Directory" is where a project lies in Chromium's source tree. "Library on"
names the Hosts whose library links it, and "Page program on" those whose Page
program links it.

tools/workspace/notices.py writes this file from the build graphs of the library
and the Page program and from the ported files. See docs/building.md.
"""

LINKED_TITLE = "Notices in the files of Chromium and V8 that mitto links"

LINKED_HEADER = f"""\
{LINKED_TITLE}

Most files of Chromium's own code carry only The Chromium Authors' notice, and
most of V8's only the V8 project authors', which the entries of The Chromium
Project and of V8 above hold. Some also carry the notice of code that came from
elsewhere. Each entry below is a licence of such notices: the files that carry
it, each with the Hosts whose library or Page program links it and its copyright
lines under the licence, then the licence's text as the files have it. The full
texts of the licences that these notices name rather than hold follow the
notices of ported code. A notice that an entry above holds already, with its
copyright lines, as the entries of V8 hold that of the Strongtalk assembler, is
not repeated.

tools/workspace/notices.py writes this part from the build graphs of the library
and the Page program and from the files they link. See docs/building.md.
"""

PORTED_TITLE = "Notices of the code that mitto ports"

PORTED_HEADER = f"""\
{PORTED_TITLE}

Much of the library and of the Page program is ported from Chromium's source
rather than built from it. Each file of mitto that ports Chromium's code names
the files it comes from and starts with their notices, word for word. The
Chromium Authors' code is under the licence of The Chromium Project, above, and
much of Blink's code came to Chromium from WebKit, KDE and other projects, whose
notices it keeps. Each entry below is a licence, other than The Chromium
Authors', that ported files carry: the files, the copyright lines under the
licence, and its text as the files have it. After them come the full texts of
the licences that those notices and the notices in linked files above name
rather than hold, and last where the source of the code under the LGPL is.

tools/workspace/notices.py writes this part from the ported files and the
licences that tools/upstream_notices.json and tools/licences hold. See
docs/building.md.
"""

LGPL_TITLE = "The source of the code under the LGPL"

# A notice of the GNU Library or Lesser General Public License, of any version, alone or beside other licences.
_LGPL = re.compile(r"\bGNU (?:Library|Lesser) General Public License\b|\bLGPL\b", re.IGNORECASE)

# The width of the lines of the part on the source of the code under the LGPL, as of the rest of the notices.
_WIDTH = 80

# The holders of the code in the directories of Chromium's own code and of V8's, whose notices the entries of The
# Chromium Project and of V8 hold. V8 keeps some files of The Chromium Authors' code too.
_OWN_HOLDERS = {
    "": re.compile(r"\bThe Chromium Authors\b", re.IGNORECASE),
    "v8": re.compile(r"\bThe Chromium Authors\b|\bthe V8 project authors\b", re.IGNORECASE),
}

# The kinds of linked file whose comments the script reads for notices: C, C++, Objective-C++, Rust and assembly,
# headers without a suffix, such as those that configure libc++, and CSS, as a binary can hold Chrome's style sheets. In
# a file of another kind, such as the MASM source of V8's heap that Windows links, the script only makes sure that no
# line names another holder's copyright.
_SOURCE_SUFFIXES = {"", ".c", ".cc", ".cpp", ".css", ".h", ".inc", ".mm", ".rs", ".S"}

# The entry whose licence the own holders of a project's files, which _OWN_HOLDERS finds, keep their code under, though
# a file may say so in the few lines that Chromium's licence takes or with the whole of V8's.
_OWN_ENTRIES = {"": ("//", "The Chromium Project"), "v8": ("//v8", "V8 JavaScript Engine")}

# A line that starts a copyright, after the marks of a comment.
_COPYRIGHT_LINE = re.compile(r"^[\s;#/*!-]*(?:Copyright\b|Portions (?:are )?Copyright\b|\([Cc]\) \d|©)")

# Licences of notices in linked files that an entry holds already, by the id of the licence's text as
# tools/upstream_notices.py words it, and the directory and name of that entry. V8's code keeps the notices of the
# Strongtalk assembler and of fdlibm, which V8's licence names, and base/i18n keeps IBM's notice of code from ICU, whose
# licence ICU's entry holds. Such a notice is left out only while the entry holds its copyright lines too: those of
# fdlibm's and IBM's code name other years than the entries, so their files are listed as any other.
HELD_LICENCES = {
    "67a0f7ae": ("//v8", "Strongtalk"),
    "ec42a53a": ("//v8", "fdlibm"),
    "094f1435": ("//third_party/icu", "icu"),
}

# Where this repository holds the full text of each licence that a notice in a linked file names by its URL, as
# Chromium's source holds no file of its own with it: the Apache License, as Chromium's Rust toolchain holds it in
# //third_party/rust-toolchain/share/doc/rustc/licenses/Apache-2.0.txt, and Go's and Dart's LICENSE files, from
# go.googlesource.com/go at 24e8bc0b481ecbe03dd253834fb1621796b4ce0c and github.com/dart-lang/sdk at
# ee0075fd39e05e74fea1d226a6803117cb804e40.
LICENCE_URLS = {
    "http://www.apache.org/licenses/LICENSE-2.0": "tools/licences/Apache-2.0.txt",
    "https://golang.org/LICENSE": "tools/licences/Go.txt",
    "https://github.com/dart-lang/sdk/blob/master/LICENSE": "tools/licences/Dart.txt",
}

# Words of a licence's text that point to a licence it does not hold.
_POINTS_ELSEWHERE = re.compile(r"found in the LICENSE file|obtain a copy of the License at", re.IGNORECASE)


class NoticesError(Exception):
    """Stops the script with a message for the person running it."""


@dataclasses.dataclass(frozen=True)
class Dependency:
    """What a README.chromium says of one dependency: its name, where it comes from and which files hold its licence.

    A licence file is named from the top of the source tree, as in GN, such as //LICENSE. A special case may also name
    source files whose notice the licence file does not hold, which the entry then carries: the comment each file
    starts with, its copyright lines and what it says of where its code comes from.
    """

    name: str
    url: str
    licence: str
    licence_files: tuple[str, ...]
    notice_files: tuple[str, ...] = ()


@dataclasses.dataclass(frozen=True)
class Entry:
    """One project's notice, as THIRD_PARTY_NOTICES holds it.

    Its parts are the binaries that link the project, each with a Host, such as (LIBRARY, "linux"). The body is
    everything below the lines that name the entry and its Hosts: where the project comes from and the text of each of
    its licence files.
    """

    name: str
    directory: str
    parts: frozenset[tuple[str, str]]
    body: str

    @property
    def key(self) -> tuple[str, str]:
        return self.directory, self.name


@dataclasses.dataclass(frozen=True)
class FileNotice:
    """A notice of code from elsewhere that a linked file of Chromium's own code or of V8's carries.

    The file is named from the top of the source tree, as in GN. The items are its copyright lines, each with the lines
    that go on from it, and the text is its licence's, both as THIRD_PARTY_NOTICES holds them. Its parts are the
    binaries that link the file, each with a Host.
    """

    file: str
    items: tuple[tuple[str, ...], ...]
    text: tuple[str, ...]
    parts: frozenset[tuple[str, str]]

    @property
    def key(self) -> tuple[str, str]:
        return self.file, upstream_notices.text_id(self.text)


# Directories whose licence no README.chromium names. V8 lies outside third_party, and as Chromium's licenses.py has
# it, its code also carries the licences of the Strongtalk assembler and of fdlibm, which parts of it come from. Its
# Array.prototype.sort is Torque code ported from Python's list sort, under Python's licence. That code reaches a
# binary only as generated code, which the walk of the build graph does not see, so it comes with V8 here too, with the
# comment that the file which ports it starts with: the copyright line and the summary of what changed, which the
# licence asks a derived work to keep and to give.
SPECIAL_CASES = {
    "": (Dependency("The Chromium Project", "https://www.chromium.org", "BSD-3-Clause", ("//LICENSE",)),),
    RUST_LIBRARY: (
        Dependency(
            "The Rust Standard Library",
            "https://www.rust-lang.org",
            "Apache-2.0 OR MIT, by the Rust Project Developers; Unicode-3.0 for the Unicode tables in core",
            (f"{RUST_LICENCES}/Apache-2.0.txt", f"{RUST_LICENCES}/MIT.txt", f"{RUST_LICENCES}/Unicode-3.0.txt"),
        ),
    ),
    "v8": (
        Dependency("V8 JavaScript Engine", "https://v8.dev/", "BSD-3-Clause", ("//v8/LICENSE",)),
        Dependency("Strongtalk", "https://www.strongtalk.org/", "BSD-3-Clause", ("//v8/LICENSE.strongtalk",)),
        Dependency("fdlibm", "https://www.netlib.org/fdlibm/", "Freely Distributable", ("//v8/LICENSE.fdlibm",)),
        Dependency(
            "Python's list sort, in V8's Array.prototype.sort",
            "https://www.python.org/",
            "PSF-2.0",
            ("//v8/third_party/v8/builtins/LICENSE",),
            ("//v8/third_party/v8/builtins/array-sort.tq",),
        ),
    ),
}


# Reading the build graph.


def describe(src: Path, build_dir: Path) -> dict[str, Any]:
    """Returns what gn knows of every target in the build graph of a build directory.

    gn runs in a directory of its own with the same arguments, because evaluating the build files writes into the
    build directory, and the build's own files must stay as they are.
    """
    host = export.current_host()
    with tempfile.TemporaryDirectory(dir=src / "out", prefix=".notices-") as temporary:
        directory = Path(temporary)
        (directory / "args.gn").write_text((build_dir / "args.gn").read_text())
        # gn desc needs a build.ninja but not its contents.
        (directory / "build.ninja").touch()
        command = [src / host.gn, "desc", directory, "//*", "--format=json", *export.GN_ROOT]
        result = subprocess.run(
            command, cwd=src, env=export.build_environment(), capture_output=True, encoding="utf-8", check=False
        )
    if result.returncode != 0:
        raise NoticesError(f"gn desc failed with status {result.returncode}:\n{result.stdout}{result.stderr}")
    return json.loads(result.stdout)


def linked_targets(graph: Mapping[str, Any], root: str = ROOT_TARGET) -> list[str]:
    """Returns the labels of a binary, the library unless another root is given, and of every target linked into it."""
    if root not in graph:
        raise NoticesError(f"the build graph has no {root}")
    linked: set[str] = set()
    pending = [root]
    while pending:
        label = pending.pop()
        if label in linked:
            continue
        linked.add(label)
        pending.extend(dep for dep in graph[label].get("deps", []) if graph[dep]["type"] in LINKED_TYPES)
    return sorted(linked)


def code_directories(label: str, target: Mapping[str, Any]) -> set[str]:
    """Returns the directories of the source tree whose code a target compiles.

    These are the directories of its sources, or of the target itself when all its sources are generated. A Rust
    crate's code counts as its target's directory, which holds its README.chromium. A binary's own code is mitto's.
    """
    own_directory = label.removeprefix("//").partition(":")[0]
    directories = {
        own_directory if path.startswith(RUST_CRATE_SOURCES) else str(PurePosixPath(path).parent)
        for path in source_files(target)
    }
    if label in ROOT_TARGETS.values():
        return directories
    return directories or {own_directory}


def source_files(target: Mapping[str, Any]) -> list[str]:
    """Returns the files of the source tree, by their paths in it, that a target compiles, other than mitto's own."""
    paths: list[str] = []
    for key in ("sources", "public"):
        files = target.get(key, [])
        if not isinstance(files, list):
            continue
        for file in cast("list[str]", files):
            path = file.removeprefix("//")
            # Generated files lie in the build directory, and files outside the source tree have absolute paths.
            if file.startswith("//") and not path.startswith(("out/", "mitto/")):
                paths.append(path)
    return paths


def linked_code_directories(graph: Mapping[str, Any], root: str = ROOT_TARGET) -> set[str]:
    directories: set[str] = set()
    for label in linked_targets(graph, root):
        if graph[label]["type"] in CODE_TYPES:
            directories |= code_directories(label, graph[label])
    return directories


def linked_source_files(graph: Mapping[str, Any], root: str = ROOT_TARGET) -> set[str]:
    """Returns the files of the source tree, by their paths in it, of the code that a binary links, other than mitto's."""
    return {
        path
        for label in linked_targets(graph, root)
        if graph[label]["type"] in CODE_TYPES
        for path in source_files(graph[label])
    }


# Finding the project of a directory and its licence.


def project_of(src: Path, directory: str) -> str:
    """Returns the project that the code in a directory belongs to, as a directory; Chromium's own is "".

    A project's directory holds its README.chromium. One without, such as a project inside another project, is the
    nearest directory that holds licence files, and one with neither belongs to the project around it. Blink's
    directories are Chromium's, and so is one outside third_party unless it is in one of the special cases, such as V8's.
    """
    match = PROJECT_DIRECTORY.match(directory)
    if match is None:
        path = PurePosixPath(directory)
        return next((str(name) for name in (path, *path.parents) if str(name) in SPECIAL_CASES), "")
    project = match[1]
    if project == BLINK:
        return ""
    if (src / project / README_CHROMIUM).is_file():
        return project
    path = PurePosixPath(directory)
    for candidate in (path, *path.parents):
        name = str(candidate)
        if name in SPECIAL_CASES or _licence_files_in(src, name):
            return name
        if name == project:
            break
    return project_of(src, str(PurePosixPath(project).parent))


def _licence_files_in(src: Path, directory: str) -> list[str]:
    folder = src / directory
    if not folder.is_dir():
        return []
    return sorted(
        f"//{directory}/{file.name}" for file in folder.iterdir() if file.is_file() and LICENCE_NAME.match(file.name)
    )


def dependencies_of(src: Path, project: str) -> list[Dependency]:
    """Returns the dependencies that a project's directory ships, with their licence files.

    Raises:
        NoticesError: If a dependency has no licence file.
    """
    if project in SPECIAL_CASES:
        for dependency in SPECIAL_CASES[project]:
            files = (*dependency.licence_files, *dependency.notice_files)
            missing = [path for path in files if not (src / path.removeprefix("//")).is_file()]
            if missing:
                raise NoticesError(f"{', '.join(missing)} is missing, which holds the notice of {dependency.name}")
        return list(SPECIAL_CASES[project])
    readme = src / project / README_CHROMIUM
    if not readme.is_file():
        if not (files := _licence_files_in(src, project)):
            raise NoticesError(f"//{project} has neither a {README_CHROMIUM} nor a licence file")
        return [Dependency(PurePosixPath(project).name, "", "", tuple(files))]
    dependencies: list[Dependency] = []
    for fields in parse_readme(readme.read_text(encoding="utf-8", errors="replace")):
        files = [file.strip() for file in fields.get("license file", "LICENSE").split(",")]
        shipped = fields.get("shipped in chromium", fields.get("shipped", "no" if NOT_SHIPPED in files else "yes"))
        if shipped.lower() == "no":
            continue
        name = fields.get("name", PurePosixPath(project).name)
        licence_files = _resolve(src, project, files) or _resolve(src, project, ["COPYING"])
        if not licence_files:
            raise NoticesError(f"{name} in //{project} names no licence file that exists; see its {README_CHROMIUM}")
        dependencies.append(Dependency(name, fields.get("url", ""), fields.get("license", ""), tuple(licence_files)))
    return dependencies


def parse_readme(text: str) -> list[dict[str, str]]:
    """Returns the fields of each dependency that a README.chromium describes, by lower-case name.

    Raises:
        NoticesError: If a dependency names a field twice.
    """
    dependencies: list[dict[str, str]] = []
    fields: dict[str, str] = {}
    for line in text.splitlines():
        line = line.strip()
        if DEPENDENCY_DIVIDER.match(line):
            if fields:
                dependencies.append(fields)
            fields = {}
            continue
        name, separator, value = line.partition(": ")
        name = name.lower()
        if not separator or name not in {"name", "url", "license", "license file", "shipped", "shipped in chromium"}:
            continue
        if name in fields:
            raise NoticesError(f"a {README_CHROMIUM} names '{name}' twice for one dependency")
        fields[name] = value.strip()
    if fields:
        dependencies.append(fields)
    return dependencies


def _resolve(src: Path, project: str, files: Iterable[str]) -> list[str]:
    """Returns the licence files that a README.chromium names and that exist, from the top of the source tree."""
    resolved: list[str] = []
    for file in files:
        if not file or file == NOT_SHIPPED:
            continue
        # A leading slash means the top of the source tree, as in GN, whose labels use slashes on every Host.
        path = posixpath.normpath(file.lstrip("/") if file.startswith("/") else f"{project}/{file}")
        if not path.startswith("..") and (src / path).is_file():
            resolved.append(f"//{path}")
    return resolved


# Making the entries.


def host_entries(src: Path, build_dir: Path, binary: str = LIBRARY) -> list[Entry]:
    """Returns the entry of every project linked into a binary of a build directory, linked on this Host."""
    return entries_of(src, describe(src, build_dir), (binary, export.current_host().name))


def host_part(src: Path, build_dir: Path, binary: str = LIBRARY) -> tuple[list[Entry], list[FileNotice]]:
    """Returns this Host's part for a binary of a build directory: the entry of every project linked into it, and the
    notice of code from elsewhere in each file of Chromium's own code and of V8's that it links, which no entry holds."""
    graph = describe(src, build_dir)
    part = (binary, export.current_host().name)
    entries = entries_of(src, graph, part)
    return entries, file_notices(src, graph, part, entries)


def entries_of(src: Path, graph: Mapping[str, Any], part: tuple[str, str]) -> list[Entry]:
    """Returns the entry of every project linked into a part's binary, as its build graph has it."""
    binary, _ = part
    projects = {project_of(src, directory) for directory in linked_code_directories(graph, ROOT_TARGETS[binary])}
    entries: list[Entry] = []
    for project in projects:
        for dependency in dependencies_of(src, project):
            entries.append(Entry(dependency.name, f"//{project}", frozenset({part}), entry_body(src, dependency)))
    return entries


def entry_body(src: Path, dependency: Dependency) -> str:
    lines = [f"URL: {dependency.url}"] if dependency.url else []
    if dependency.licence:
        lines.append(f"Licence: {dependency.licence}")
    for file in dependency.notice_files:
        lines += ["", f"Notice in {file}:", "", *leading_comment(src / file.removeprefix("//"))]
    for file in dependency.licence_files:
        lines += ["", f"Licence file: {file}", "", licence_text(src / file.removeprefix("//"))]
    return "\n".join(lines) + "\n"


def leading_comment(file: Path) -> list[str]:
    """Returns the line comments and blank lines that a source file starts with, without the comment marks.

    Raises:
        NoticesError: If the file does not start with a copyright line, or a line of the comment could be taken for the
            line between two entries.
    """
    lines: list[str] = []
    for line in file.read_text(encoding="utf-8").splitlines():
        if line.strip() and not line.startswith("//"):
            break
        lines.append(line.removeprefix("//").removeprefix(" ").rstrip())
    while lines and not lines[-1]:
        lines.pop()
    if not lines or not lines[0].startswith("Copyright"):
        raise NoticesError(f"{file} does not start with a copyright line")
    if SEPARATOR in lines:
        raise NoticesError(f"{file} holds a line that separates two entries of the notices")
    return lines


def licence_text(file: Path) -> str:
    """Returns the text of a licence file, with Unix line ends and no trailing white space.

    Raises:
        NoticesError: If a line of the text could be taken for the line between two entries.
    """
    text = file.read_bytes().decode("utf-8", errors="replace").replace("\r\n", "\n").replace("\r", "\n")
    lines = [line.rstrip() for line in text.split("\n")]
    if SEPARATOR in lines:
        raise NoticesError(f"{file} holds a line that separates two entries of the notices")
    return "\n".join(lines).strip("\n")


# The notices in linked files.


def file_notices(
    src: Path, graph: Mapping[str, Any], part: tuple[str, str], entries: Sequence[Entry]
) -> list[FileNotice]:
    """Returns the notices of code from elsewhere in the files of Chromium's own code and of V8's that a part's binary
    links, other than those whose licence and copyright lines an entry of the part holds, as HELD_LICENCES says.

    A notice under the licence of the file's own holders, Chromium's or V8's, leaves out their copyright lines, and one
    with no other is not a notice of code from elsewhere. A notice under another licence keeps every copyright line, and
    may have none, as one that only points at another project's files.

    Raises:
        NoticesError: If such a file or a notice in it cannot be read, a notice names a licence whose text the script
            does not know, or an entry that holds a notice's licence is not one of the part's or does not hold it.
    """
    binary, _ = part
    by_key = {entry.key: entry for entry in entries}
    found: dict[tuple[str, str], FileNotice] = {}
    for path in sorted(linked_source_files(graph, ROOT_TARGETS[binary])):
        project = project_of(src, str(PurePosixPath(path).parent))
        # The headers of Linux's sysroot, as of a toolchain, are the system's that the build fetches, as the SDKs of
        # macOS and Windows are, and not Chromium's code: the export leaves them out.
        if project not in _OWN_HOLDERS or not export.is_kept_path(path):
            continue
        own = _OWN_HOLDERS[project]
        for notice in _other_notices(src, path, own):
            items = upstream_notices.copyright_items(notice)
            text = tuple(_dedented(notice.text))
            if _own_licence(text, by_key.get(_OWN_ENTRIES[project])):
                items = [item for item in items if not own.search(" ".join(item))]
                if not items:
                    continue
            held = HELD_LICENCES.get(upstream_notices.text_id(text))
            if held is not None and _held(f"//{path}", text, items, part, by_key.get(held), held):
                continue
            named_licences(text)
            fresh = FileNotice(
                f"//{path}", tuple(tuple(line.strip() for line in item) for item in items), text, frozenset({part})
            )
            # A file may keep two notices under one licence, as two blocks of copyright lines.
            if (earlier := found.get(fresh.key)) is not None:
                fresh = dataclasses.replace(fresh, items=earlier.items + fresh.items)
            found[fresh.key] = fresh
    return list(found.values())


def _own_licence(text: Sequence[str], entry: Entry | None) -> bool:
    """Says whether a licence's text is the one that the own holders of a project's files keep their code under: the
    few lines of Chromium's licence, which V8's files word alike, or a text that the project's entry holds."""
    return upstream_notices.chromium_licence(text) or (
        entry is not None and _words(" ".join(text)) in _words(entry.body)
    )


def _other_notices(src: Path, path: str, own: re.Pattern[str]) -> tuple[upstream_notices.Notice, ...]:
    """Returns the notices anywhere in a linked file's comments other than those of the holders that `own` finds.

    Raises:
        NoticesError: If the file cannot be read, or it is of a kind whose comments the script does not read and one of
            its lines names another holder's copyright.
    """
    suffix = PurePosixPath(path).suffix
    readable = suffix in _SOURCE_SUFFIXES
    try:
        text = (src / path).read_text(encoding="utf-8", errors="strict" if readable else "replace")
    except (OSError, UnicodeDecodeError) as error:
        raise NoticesError(f"//{path}, which a binary links, cannot be read: {error}") from None
    if not readable:
        for line in text.splitlines():
            if _COPYRIGHT_LINE.match(line) and not own.search(line):
                raise NoticesError(
                    f"the script cannot read the comments of //{path}, which a binary links, and it names another "
                    f"holder's copyright: {line.strip()}"
                )
        return ()
    try:
        return upstream_notices.other_notices(text, suffix, own)
    except upstream_notices.NoticeError as error:
        raise NoticesError(f"//{path}: its notices cannot be read: {error}") from None


def _held(
    file: str,
    text: Sequence[str],
    items: Sequence[Sequence[str]],
    part: tuple[str, str],
    entry: Entry | None,
    key: tuple[str, str],
) -> bool:
    """Says whether a part's entry that HELD_LICENCES names holds a notice in a linked file: the words of each of its
    copyright items that has a copyright line, whole, as it holds the words of its licence.

    Raises:
        NoticesError: If the part has no such entry, or its licence files do not hold the licence's words.
    """
    binary, host = part
    if entry is None:
        raise NoticesError(
            f"{key[1]} ({key[0]}) holds the licence of a notice in {file}, but the {binary} does not link it on "
            f"{HOST_NAMES[host]}"
        )
    body = _words(entry.body)
    if _words(" ".join(text)) not in body:
        raise NoticesError(f"the entry of {key[1]} ({key[0]}) does not hold the licence of a notice in {file}")
    return all(_words(" ".join(item)) in body for item in items if any(map(_COPYRIGHT_LINE.match, item)))


def _words(text: str) -> str:
    return " " + " ".join(re.findall(r"[a-z0-9]+", text.lower())) + " "


def named_licences(text: Sequence[str]) -> tuple[str, ...]:
    """Returns the licences that a notice in a linked file names rather than holds: each file of Chromium's source that
    holds one, as //path, and each URL of LICENCE_URLS. Chromium's own licence names none, as the entry of The Chromium
    Project holds its text, though another holder's copyright line may stand above it.

    Raises:
        NoticesError: If the notice names a licence whose text the script does not know where to find.
    """
    if upstream_notices.chromium_licence(text):
        return ()
    try:
        files = [f"//{path}" for path in upstream_notices.named_licence_files(text)]
    except upstream_notices.NoticeError as error:
        raise NoticesError(str(error)) from None
    words = " ".join(" ".join(text).split())
    urls = [url for url in LICENCE_URLS if url in words.split()]
    if not files and not urls and _POINTS_ELSEWHERE.search(words):
        raise NoticesError(f"a notice names a licence whose text the script does not know: {words[:200]}")
    return (*files, *urls)


def under_lgpl_text(text: Sequence[str]) -> bool:
    """Says whether a licence's text puts its code under the GNU Library or Lesser General Public License, of any
    version, alone or as one of the licences that it offers."""
    return _LGPL.search(" ".join(" ".join(text).split())) is not None


def render_linked(found: Iterable[FileNotice]) -> str:
    """Returns the part of the notices that holds the notices in linked files, or "" if there are none.

    Notices with one licence text share an entry, by the order of their texts' words, which names each file that
    carries the licence, in the order of their paths, with the Hosts whose binaries link it and its copyright lines, if
    its notice has any.
    """
    licences: dict[str, list[FileNotice]] = {}
    for notice in sorted(found, key=lambda notice: notice.file):
        licences.setdefault(upstream_notices.text_id(notice.text), []).append(notice)
    if not licences:
        return ""
    blocks = [f"{SEPARATOR}\n{LINKED_HEADER}"]
    for files in sorted(licences.values(), key=lambda files: " ".join(" ".join(files[0].text).split()).lower()):
        lines = ["Files:"]
        for notice in files:
            lines += [f"  {notice.file}", *(f"    {line}" for line in _host_lines(notice.parts))]
            for item in notice.items:
                lines += [f"    {item[0]}", *(f"      {line}" for line in item[1:])]
        if referred := named_licences(files[0].text):
            lines += ["Licence texts:", *(f"  {key}" for key in referred)]
        lines += ["", *files[0].text]
        blocks.append(_ported_block("\n".join(lines)))
    return "\n".join(blocks)


def parse_linked(text: str) -> list[FileNotice]:
    """Returns the notices in linked files that a notices file holds, as render_linked wrote them.

    Raises:
        NoticesError: If its part on them is not as render_linked writes it.
    """
    _, marker, rest = text.partition(f"\n{SEPARATOR}\n{LINKED_TITLE}\n")
    if not marker:
        return []
    _, *blocks = rest.partition(f"\n{SEPARATOR}\n{PORTED_TITLE}\n")[0].split(f"\n{SEPARATOR}\n")
    found: list[FileNotice] = []
    for block in blocks:
        head, _, body = block.partition("\n\n")
        lines = head.split("\n")
        if lines[0] != "Files:" or not body:
            raise NoticesError(f"an entry of the notices in linked files does not start with its files:\n{block[:200]}")
        licence = tuple(body.removesuffix("\n").split("\n"))
        files: list[tuple[str, set[tuple[str, str]], list[list[str]]]] = []
        for line in lines[1:]:
            if line == "Licence texts:":
                break
            if line.startswith("  //"):
                files.append((line[2:], set(), []))
            elif files and line.startswith("      ") and files[-1][2]:
                files[-1][2][-1].append(line[6:])
            elif files and line.startswith("    ") and not line.startswith("     "):
                if (parts := _parts_in(line[4:])) is not None:
                    files[-1][1].update(parts)
                else:
                    files[-1][2].append([line[4:]])
            else:
                raise NoticesError(f"a line of the notices in linked files is not as the script writes it: {line}")
        for file, parts, items in files:
            if not parts:
                raise NoticesError(f"the notices in linked files name no Host for {file}")
            found.append(FileNotice(file, tuple(tuple(item) for item in items), licence, frozenset(parts)))
    return found


def _parts_in(line: str) -> set[tuple[str, str]] | None:
    """Returns the parts that a line naming the Hosts of a binary names, or None if it is not such a line.

    Raises:
        NoticesError: If it names a Host that is not one.
    """
    field, separator, names = line.partition(": ")
    binaries_by_line = {field: binary for binary, field in BINARY_LINES.items()}
    if not separator or field not in binaries_by_line:
        return None
    hosts_by_name = {name: host for host, name in HOST_NAMES.items()}
    if not set(names.split(", ")) <= hosts_by_name.keys():
        raise NoticesError(f"a line of the notices names a Host that is not one of {', '.join(HOST_NAMES.values())}")
    return {(binaries_by_line[field], hosts_by_name[name]) for name in names.split(", ")}


def _host_lines(parts: Iterable[tuple[str, str]]) -> list[str]:
    """Returns the lines that name the Hosts whose library and Page program are among the parts."""
    lines: list[str] = []
    for binary, field in BINARY_LINES.items():
        if hosts := sorted(host for kind, host in parts if kind == binary):
            lines.append(f"{field}: {', '.join(HOST_NAMES[host] for host in hosts)}")
    return lines


def _first_line(notice: FileNotice) -> str:
    """Returns a line that tells a notice in a linked file apart: its first copyright line, or its licence's first."""
    return notice.items[0][0] if notice.items else notice.text[0]


def linked_differences(found: Sequence[FileNotice], part: tuple[str, str], fresh: Sequence[FileNotice]) -> list[str]:
    """Says where the notices in linked files differ from those of the files that one binary on one Host links now,
    one line per notice of a file."""
    binary, host = part
    name = HOST_NAMES[host]
    held = {notice.key: notice for notice in found if part in notice.parts}
    wanted = {notice.key: notice for notice in fresh}
    lines = [
        f"the notices lack a notice in {key[0]}, which the {binary} links on {name}: {_first_line(wanted[key])}"
        for key in wanted.keys() - held.keys()
    ]
    lines += [
        f"the notices hold a notice in {key[0]} as linked into the {binary} on {name}, but the file is not or carries "
        f"no such notice: {_first_line(held[key])}"
        for key in held.keys() - wanted.keys()
    ]
    lines += [
        f"the copyright lines of a notice in {key[0]} differ from the file's"
        for key in wanted.keys() & held.keys()
        if wanted[key].items != held[key].items
    ]
    return sorted(lines)


# The notices of ported code.


@dataclasses.dataclass
class _PortedNotice:
    """A licence that ported files carry, other than The Chromium Authors': its text, the copyright lines under it in
    those files, by their words in the order the files have them, and the files."""

    text: tuple[str, ...]
    items: dict[str, tuple[str, ...]] = dataclasses.field(default_factory=dict[str, tuple[str, ...]])
    files: set[str] = dataclasses.field(default_factory=set[str])


def ported_notices(
    record: upstream_notices.Record,
    files: Sequence[upstream.PortFile],
    root: Path = export.REPO,
    linked: Sequence[FileNotice] = (),
) -> str:
    """Returns the notices of ported code, as THIRD_PARTY_NOTICES holds them after the projects and the notices in
    linked files.

    Each notice that a ported file starts with goes in, except The Chromium Authors' copyright lines under The Chromium
    Project's licence, which the project's entry carries. Notices with one licence text share an entry, with the record's
    wording of it where the record has one. The full text of each licence that a notice of a ported file or of a linked
    file names follows, from the record, or from tools/licences for one that LICENCE_URLS names, and last, if a ported or
    a linked file carries a notice of the LGPL, where the source of the code under it is.

    Raises:
        NoticesError: If a ported file's notices cannot be read, the record or tools/licences lacks a licence that a
            notice names, or the repository's URL or the pin of the source export cannot be read.
    """
    wording = {upstream_notices.text_id(n.text): n.text for found in record.notices.values() for n in found}
    licences: dict[str, _PortedNotice] = {}
    named: set[str] = set()
    lgpl: set[str] = set()
    for port in upstream_notices.sources(files):
        try:
            found = upstream_notices.notices_in((root / port).read_text(encoding="utf-8"), port.suffix)
            for notice in found:
                if under_lgpl(notice):
                    lgpl.add(str(port))
                items = upstream_notices.copyright_items(notice)
                if upstream_notices.chromium_licence(notice.text):
                    items = [item for item in items if not any(_CHROMIUM_AUTHORS in line for line in item)]
                    if not items:
                        continue
                named.update(upstream_notices.named_licence_files(notice.text))
                key = upstream_notices.text_id(notice.text)
                entry = licences.setdefault(key, _PortedNotice(wording.get(key, notice.text)))
                entry.files.add(str(port))
                for item in items:
                    entry.items.setdefault(" ".join(" ".join(item).split()), item)
        except upstream_notices.NoticeError as error:
            raise NoticesError(f"{port}: its notices cannot be read:{error}") from None
    if missing := sorted(named - record.licences.keys()):
        raise NoticesError(
            f"{upstream_notices.RECORD.name} lacks the text of {', '.join(missing)}, which a notice names; record it"
        )
    texts = {f"//{path}": "\n".join(record.licences[path]).strip("\n") for path in named}
    for key in {key for notice in linked for key in named_licences(notice.text)} - texts.keys():
        texts[key] = _licence_named(record, key, root)
    linked_lgpl = sorted({notice.file for notice in linked if under_lgpl_text(notice.text)})
    blocks = [f"{SEPARATOR}\n{PORTED_HEADER}"]
    for entry in sorted(licences.values(), key=lambda entry: " ".join(" ".join(entry.text).split()).lower()):
        lines = ["Files:", *(f"  {file}" for file in sorted(entry.files))]
        if referred := upstream_notices.named_licence_files(entry.text):
            lines += ["Licence texts:", *(f"  //{path}" for path in referred)]
        lines.append("")
        # As the ported files have them, in the order of their paths, so that a title stays above its copyright lines.
        for item in entry.items.values():
            lines += [item[0].strip(), *(f"    {line.strip()}" for line in item[1:])]
        lines += ["", *_dedented(entry.text)]
        blocks.append(_ported_block("\n".join(lines)))
    for key in sorted(texts):
        blocks.append(_ported_block(f"Licence file: {key}\n\n{texts[key]}"))
    if lgpl or linked_lgpl:
        blocks.append(_ported_block(lgpl_source(sorted(lgpl), root, linked_lgpl)))
    return "\n".join(blocks)


def linked_licence_files(text: str, parts: Sequence[str] = ()) -> set[str]:
    """Returns the files of Chromium's source, by their paths, that the notices in linked files of a notices file name
    as their licences, which tools.upstream_notices records, once each part that `host` printed replaces its binary's
    notices on its Host, as `merge` would.

    Raises:
        NoticesError: If a part on them is not as render_linked writes it, or a part is not for one binary on one Host.
    """
    linked = parse_linked(text)
    for part_text in parts:
        fresh = parse_linked(part_text)
        linked = merge(linked, part_of(parse(part_text), fresh), fresh)
    return {key.removeprefix("//") for notice in linked for key in named_licences(notice.text) if key.startswith("//")}


def _licence_named(record: upstream_notices.Record, key: str, root: Path) -> str:
    """Returns the text of a licence that a notice in a linked file names: a file of Chromium's source, as the record
    holds it, or a URL, as tools/licences holds it.

    Raises:
        NoticesError: If neither holds it.
    """
    if key.startswith("//") and (text := record.licences.get(key.removeprefix("//"))) is not None:
        return "\n".join(text).strip("\n")
    if key in LICENCE_URLS and (root / LICENCE_URLS[key]).is_file():
        return licence_text(root / LICENCE_URLS[key])
    if key.startswith("//"):
        raise NoticesError(
            f"{upstream_notices.RECORD.name} lacks the text of {key}, which a notice in a linked file names; record it "
            "with `python -m tools.upstream_notices record`, naming with --notices the part that `host` printed"
        )
    raise NoticesError(
        f"{LICENCE_URLS.get(key, 'tools/licences')} lacks the text of {key}, which a notice in a linked file names"
    )


def under_lgpl(notice: upstream_notices.Notice) -> bool:
    """Says whether a notice puts its code under the GNU Library or Lesser General Public License, of any version,
    alone or as one of the licences that it offers."""
    return under_lgpl_text(notice.text)


def lgpl_source(files: Sequence[str], root: Path = export.REPO, linked: Sequence[str] = ()) -> str:
    """Returns the part of the notices that lists the ported files and the linked files of Chromium under the LGPL and
    says where the complete source of the library and the Page program is, with a written offer of that source.

    That source is the tag of a version in the repository that pyproject.toml names, and the source export that
    tools/workspace/source_export.json pins, whose URL and SHA-256 the part names as the pin has them.

    Raises:
        NoticesError: If pyproject.toml names no repository, or the pin of the source export cannot be read.
    """
    repository, pin_file, url, sha256 = _source(root)
    if linked:
        listed = ["Files of mitto:", *(f"  {file}" for file in files)] if files else []
        listed += ["Files of Chromium:", *(f"  {file}" for file in linked)]
        own = ", the files of mitto above among it, and" if files else " and"
        chromium = ", the files of Chromium above among them"
    else:
        listed = ["Files:", *(f"  {file}" for file in files)]
        own, chromium = ", these files among it, and", ""
    paragraphs = [
        LGPL_TITLE,
        _wrapped(
            "The files below, of the library and of the Page program, carry a notice of the GNU Library General Public "
            "License or of the GNU Lesser General Public License, whose texts are above. Some of those notices also "
            "offer the code under other licences, which they name."
        ),
        "\n".join(listed),
        _wrapped(
            "For a version X.Y.Z of mitto, the complete source of its library and of its Page program is in two parts:"
        ),
        _wrapped(
            f"- the tag vX.Y.Z of {repository}, which holds mitto's own code{own} the scripts that build the two;",
            "  ",
        )
        + "\n"
        + _wrapped(
            f"- the source export of Chromium that {pin_file} names at that tag, which holds the files of Chromium "
            f"that the build reads{chromium}. For the version that this file comes with, these are its URL and its "
            "SHA-256:",
            "  ",
        )
        + f"\n  {url}\n  {sha256}",
        _wrapped(
            f"The GitHub release of mitto X.Y.Z, {repository}/releases/tag/vX.Y.Z, carries that source export beside "
            "the wheels. docs/building.md at the tag says how to build the library and the Page program from the two "
            "parts, so that whoever has them can change these files and build the two again."
        ),
        _wrapped(
            "Written offer: for at least three years after mitto X.Y.Z is published, mitto's maintainers will give "
            "anyone who has a wheel of it a copy of this complete source, for no more than what it costs to make and "
            f"send the copy. Ask for it in an issue at {repository}/issues."
        ),
    ]
    return "\n\n".join(paragraphs)


def lgpl_problems(text: str, files: Sequence[upstream.PortFile], root: Path = export.REPO) -> list[str]:
    """Says where the notices' list of ported and linked files under the LGPL, or where it says their source is, is
    wrong. Which linked files carry a notice of the LGPL comes from the notices' own part on the linked files.

    Raises:
        NoticesError: If a ported file's notices cannot be read, or the repository's URL or the pin of the source
            export cannot be read.
    """
    wanted: set[str] = set()
    for port in upstream_notices.sources(files):
        try:
            found = upstream_notices.notices_in((root / port).read_text(encoding="utf-8"), port.suffix)
        except upstream_notices.NoticeError as error:
            raise NoticesError(f"{port}: its notices cannot be read:{error}") from None
        if any(under_lgpl(notice) for notice in found):
            wanted.add(str(port))
    wanted |= {notice.file for notice in parse_linked(text) if under_lgpl_text(notice.text)}
    _, marker, part = text.partition(f"\n{SEPARATOR}\n{LGPL_TITLE}\n")
    if not marker:
        return [f"the notices have no part '{LGPL_TITLE}'"] if wanted else []
    block = next((paragraph for paragraph in part.split("\n\n") if paragraph.startswith("Files")), "")
    listed = set(re.findall(r"^  (\S+)$", block, re.MULTILINE))
    problems = [f"{file} carries a notice of the LGPL, but the notices do not list it" for file in wanted - listed]
    problems += [f"{file} is listed under the LGPL, but carries no notice of it" for file in listed - wanted]
    _, pin_file, url, sha256 = _source(root)
    problems += [
        f"the notices do not name {value}, of the source export that {pin_file} pins"
        for value in (url, sha256)
        if value not in part.split()
    ]
    return sorted(problems)


def _source(root: Path) -> tuple[str, str, str, str]:
    """Returns the repository's URL, as pyproject.toml names it, and the path of the pin of the source export, with the
    URL and the SHA-256 that it pins.

    Raises:
        NoticesError: If pyproject.toml names no repository, or the pin cannot be read.
    """
    pin_file = export.PIN_FILE.relative_to(export.REPO).as_posix()
    try:
        project = tomllib.loads((root / "pyproject.toml").read_text(encoding="utf-8"))["project"]
        pin = json.loads((root / pin_file).read_text(encoding="utf-8"))
        return str(project["urls"]["Source"]), pin_file, str(pin["url"]), str(pin["sha256"])
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise NoticesError(f"the repository's URL or the pin of the source export cannot be read: {error!r}") from None


def _wrapped(paragraph: str, indent: str = "") -> str:
    """Returns a paragraph of prose in lines of the notices' width, with an indent after its first line."""
    return textwrap.fill(
        paragraph, width=_WIDTH, subsequent_indent=indent, break_long_words=False, break_on_hyphens=False
    )


def _dedented(text: Sequence[str]) -> list[str]:
    """Returns a licence's lines without the indent that they all share, as a ported file's comments indent them."""
    indents = [len(line) - len(line.lstrip()) for line in text if line.strip()]
    indent = min(indents, default=0)
    return [line[indent:].rstrip() for line in text]


def _ported_block(body: str) -> str:
    if SEPARATOR in body.split("\n"):
        raise NoticesError("a notice of ported code holds a line that separates two entries of the notices")
    return f"{SEPARATOR}\n{body}\n"


# Reading, merging and writing the notices.


def render(entries: Iterable[Entry], ported: str = "", linked: Iterable[FileNotice] = ()) -> str:
    """Returns the text of a notices file with these entries, Chromium first, then by name, these notices in linked
    files after them, and these notices of ported code last."""
    blocks = [HEADER]
    for entry in sorted(entries, key=lambda entry: (entry.directory != "//", entry.name.lower(), entry.directory)):
        lines = [f"Name: {entry.name}", f"Directory: {entry.directory}", *_host_lines(entry.parts)]
        blocks.append(f"{SEPARATOR}\n" + "\n".join(lines) + f"\n{entry.body}")
    if part := render_linked(linked):
        blocks.append(part)
    if ported:
        blocks.append(ported)
    return "\n".join(blocks)


def parse(text: str) -> list[Entry]:
    """Returns the entries of a notices file that render() wrote, without its notices in linked files or of ported code.

    Raises:
        NoticesError: If the text is not such a file.
    """
    projects = text.partition(f"\n{SEPARATOR}\n{PORTED_TITLE}\n")[0].partition(f"\n{SEPARATOR}\n{LINKED_TITLE}\n")[0]
    header, *blocks = projects.split(f"\n{SEPARATOR}\n")
    if header != HEADER:
        raise NoticesError("the notices do not start with the header that tools/workspace/notices.py writes")
    hosts_by_name = {name: host for host, name in HOST_NAMES.items()}
    binaries_by_line = {field: binary for binary, field in BINARY_LINES.items()}
    entries: list[Entry] = []
    for block in blocks:
        match = re.match(r"Name: (.+)\nDirectory: (//.*)\n((?:[A-Z][a-z ]+ on: .+\n)+)", block)
        if match is None:
            raise NoticesError(
                f"an entry of the notices does not start with its name, directory and Hosts:\n{block[:200]}"
            )
        parts: set[tuple[str, str]] = set()
        for line in match[3].splitlines():
            field, _, names = line.partition(": ")
            if field not in binaries_by_line:
                raise NoticesError(f"the entry of {match[1]} has a line '{field}' that names no binary")
            if not set(names.split(", ")) <= hosts_by_name.keys():
                raise NoticesError(
                    f"the entry of {match[1]} names a Host that is not one of {', '.join(HOST_NAMES.values())}"
                )
            parts |= {(binaries_by_line[field], hosts_by_name[name]) for name in names.split(", ")}
        body = block[match.end() :]
        entries.append(Entry(match[1], match[2], frozenset(parts), body.removesuffix("\n") + "\n"))
    return entries


def ported_part(text: str) -> str:
    """Returns the notices of ported code that a notices file holds after its entries, or "" if it holds none."""
    _, marker, rest = text.partition(f"\n{SEPARATOR}\n{PORTED_TITLE}\n")
    return marker.removeprefix("\n") + rest


def merge[T: (Entry, FileNotice)](entries: Sequence[T], part: tuple[str, str], fresh: Sequence[T]) -> list[T]:
    """Returns the entries, or the notices in linked files, with one part replaced, one binary on one Host: those of the
    projects, or of the files, that it links now.

    An entry that no binary links any longer goes. One that others link too takes its text from the fresh entries.
    """
    merged: dict[tuple[str, str], T] = {}
    for entry in entries:
        if parts := entry.parts - {part}:
            merged[entry.key] = dataclasses.replace(entry, parts=parts)
    for entry in fresh:
        others = merged[entry.key].parts if entry.key in merged else frozenset[tuple[str, str]]()
        merged[entry.key] = dataclasses.replace(entry, parts=others | {part})
    return list(merged.values())


def differences(entries: Sequence[Entry], part: tuple[str, str], fresh: Sequence[Entry]) -> list[str]:
    """Says where the entries differ from what one binary on one Host links now, one line per project."""
    binary, host = part
    name = HOST_NAMES[host]
    linked = {entry.key: entry for entry in entries if part in entry.parts}
    wanted = {entry.key: entry for entry in fresh}
    lines = [
        f"no notice for {key[1]} ({key[0]}), which the {binary} links on {name}"
        for key in wanted.keys() - linked.keys()
    ]
    lines += [
        f"{key[1]} ({key[0]}) is not linked into the {binary} on {name}, but its entry says so"
        for key in linked.keys() - wanted.keys()
    ]
    lines += [
        f"the notice for {key[1]} ({key[0]}) differs from its licence files"
        for key in wanted.keys() & linked.keys()
        if wanted[key].body != linked[key].body
    ]
    return sorted(lines)


def source_tree_of(build_dir: Path) -> Path:
    src = build_dir.resolve().parent.parent
    if not (build_dir / "args.gn").is_file() or not (src / ".gn").is_file():
        raise NoticesError(
            f"{build_dir} is not a build directory of a Chromium tree, such as chromium-<tag>/src/out/mitto"
        )
    return src


def part_of(entries: Sequence[Entry], linked: Sequence[FileNotice] = ()) -> tuple[str, str]:
    """Returns the one binary and Host that a part of the notices, as the host command prints it, is for.

    Raises:
        NoticesError: If the entries and the notices in linked files are not all for one binary on one Host.
    """
    parts = {part for entry in (*entries, *linked) for part in entry.parts}
    if len(parts) != 1 or any(len(entry.parts) != 1 for entry in (*entries, *linked)):
        raise NoticesError("a part of the notices must name one binary on one Host, and only that, in every entry")
    return parts.pop()


def _read() -> tuple[list[Entry], list[FileNotice], str]:
    text = NOTICES_FILE.read_text(encoding="utf-8") if NOTICES_FILE.is_file() else ""
    return (parse(text), parse_linked(text), ported_part(text)) if text else ([], [], "")


def _write(entries: Sequence[Entry], linked: Sequence[FileNotice]) -> str:
    """Writes THIRD_PARTY_NOTICES with these entries and notices in linked files, and the notices of ported code as
    they are now, which take in the linked files under the LGPL and the licences they name; returns the latter."""
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))
    ported = ported_notices(record, upstream.port_files(), linked=linked)
    NOTICES_FILE.write_text(render(entries, ported, linked), encoding="utf-8", newline="\n")
    return ported


def update(part: tuple[str, str], fresh: Sequence[Entry], fresh_linked: Sequence[FileNotice]) -> None:
    """Replaces one binary's part on one Host in THIRD_PARTY_NOTICES, and says what changed."""
    entries, linked, _ = _read()
    changes = differences(entries, part, fresh) + linked_differences(linked, part, fresh_linked)
    _write(merge(entries, part, fresh), merge(linked, part, fresh_linked))
    for line in changes:
        print(f"notices: {line}", file=sys.stderr)
    binary, host = part
    print(
        f"notices: {len(fresh)} entries and {len(fresh_linked)} notices in files linked into the {binary} on "
        f"{HOST_NAMES[host]}, {len(changes)} changed",
        file=sys.stderr,
    )


def update_ported() -> None:
    """Rewrites the notices of ported code in THIRD_PARTY_NOTICES, and says whether they changed."""
    entries, linked, ported = _read()
    fresh = _write(entries, linked)
    print(
        f"notices: the notices of ported code {'changed' if fresh != ported else 'are as they were'}", file=sys.stderr
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    build_dir_help = "a build directory, such as chromium-<tag>/src/out/mitto, or out/runtime for the Page program"
    page_program_help = "the Page program's part, from the Runtime's build directory, rather than the library's"
    for command, help_text in (
        ("update", f"rewrite this Host's part of {NOTICES_FILE.name} for one binary from a build"),
        ("host", "print only this Host's part for one binary, from a build"),
    ):
        subparser = commands.add_parser(command, help=help_text)
        subparser.add_argument("--page-program", action="store_true", help=page_program_help)
        subparser.add_argument("build_dir", type=Path, help=build_dir_help)
    commands.add_parser(
        "merge", help=f"rewrite a binary's part on a Host in {NOTICES_FILE.name} from what host printed"
    ).add_argument("part", type=Path, help="what the host command printed, on any Host")
    commands.add_parser("ported", help=f"rewrite the notices of ported code in {NOTICES_FILE.name}")
    arguments = parser.parse_args()
    try:
        match arguments.command:
            case "update" | "host":
                build_dir: Path = arguments.build_dir
                binary = PAGE_PROGRAM if arguments.page_program else LIBRARY
                fresh, fresh_linked = host_part(source_tree_of(build_dir), build_dir, binary)
                if arguments.command == "host":
                    # As the file is written, whatever the console's encoding and line ends.
                    sys.stdout.buffer.write(render(fresh, linked=fresh_linked).encode())
                else:
                    update((binary, export.current_host().name), fresh, fresh_linked)
            case "merge":
                part: Path = arguments.part
                text = part.read_text(encoding="utf-8")
                fresh, fresh_linked = parse(text), parse_linked(text)
                update(part_of(fresh, fresh_linked), fresh, fresh_linked)
            case _:
                update_ported()
    except (NoticesError, export.ExportError, upstream_notices.NoticeError) as error:
        print(f"notices: error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
