"""Writes THIRD_PARTY_NOTICES: the licences of every project linked into the native library and the Page program, and
the notices of the code that mitto ports.

A wheel holds the native library, and one with the Runtime the Page program too. Both link Chromium and many projects
that Chromium uses, and their licences ask that a binary carries their notices. Which projects these are comes from
each binary's build graph: what it links, through static libraries, source sets, Rust libraries and groups. A code
generator or another build tool that only runs during the build is not linked, so it needs no notice. Each project is
named by the README.chromium of its directory, as Chromium's tools/licenses/licenses.py does for Chrome.

The Hosts link slightly different projects, and gn on one Host cannot describe another's build, so each entry says
which Hosts' library and Page program link its project, and each binary on each Host has its own part:

    uv run python -m tools.workspace.notices update /path/to/chromium-<tag>/src/out/mitto
    uv run python -m tools.workspace.notices update --page-program /path/to/chromium-<tag>/src/out/runtime
    uv run python -m tools.workspace.notices host /path/to/chromium-<tag>/src/out/mitto > part
    uv run python -m tools.workspace.notices merge part
    uv run python -m tools.workspace.notices ported

update rewrites this Host's part of THIRD_PARTY_NOTICES for one binary from a build directory of the source export or
of a checkout. host prints only that part, which a test compares with a wheel's notices, and merge takes such a part
from another Host, such as one that CI made. ported rewrites the notices of ported code, which follow the projects:
each notice other than The Chromium Authors' that a ported file starts with, and the full text of each licence that
those notices name, which tools/upstream_notices.json holds. Last come the ported files that carry a notice of the LGPL,
where their complete source is, the tag of a version and the source export that tools/workspace/source_export.json pins,
and a written offer of that source. See docs/building.md.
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
projects it uses, each with the text of its licence. The notices of the code
that mitto ports from Chromium follow them.

"Directory" is where a project lies in Chromium's source tree. "Library on"
names the Hosts whose library links it, and "Page program on" those whose Page
program links it.

tools/workspace/notices.py writes this file from the build graphs of the library
and the Page program and from the ported files. See docs/building.md.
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
the licences that those notices name rather than hold, and last where the source
of the code under the LGPL is.

tools/workspace/notices.py writes this part from the ported files and the
licences that tools/upstream_notices.json holds. See docs/building.md.
"""

LGPL_TITLE = "The source of the code under the LGPL"

# A notice of the GNU Library or Lesser General Public License, of any version, alone or beside other licences.
_LGPL = re.compile(r"\bGNU (?:Library|Lesser) General Public License\b|\bLGPL\b", re.IGNORECASE)

# The width of the lines of the part on the source of the code under the LGPL, as of the rest of the notices.
_WIDTH = 80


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
    directories: set[str] = set()
    for key in ("sources", "public"):
        files = target.get(key, [])
        if not isinstance(files, list):
            continue
        for file in cast("list[str]", files):
            path = file.removeprefix("//")
            # Generated files lie in the build directory, and files outside the source tree have absolute paths.
            if not file.startswith("//") or path.startswith(("out/", "mitto/")):
                continue
            directories.add(own_directory if path.startswith(RUST_CRATE_SOURCES) else str(PurePosixPath(path).parent))
    if label in ROOT_TARGETS.values():
        return directories
    return directories or {own_directory}


def linked_code_directories(graph: Mapping[str, Any], root: str = ROOT_TARGET) -> set[str]:
    directories: set[str] = set()
    for label in linked_targets(graph, root):
        if graph[label]["type"] in CODE_TYPES:
            directories |= code_directories(label, graph[label])
    return directories


# Finding the project of a directory and its licence.


def project_of(src: Path, directory: str) -> str:
    """Returns the project that the code in a directory belongs to, as a directory; Chromium's own is "".

    A project's directory holds its README.chromium. One without, such as a project inside another project, is the
    nearest directory that holds licence files, and one with neither belongs to the project around it. Outside
    third_party, a directory is Chromium's unless it is in one of the special cases, such as V8's.
    """
    match = PROJECT_DIRECTORY.match(directory)
    if match is None:
        path = PurePosixPath(directory)
        return next((str(name) for name in (path, *path.parents) if str(name) in SPECIAL_CASES), "")
    project = match[1]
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
    part = (binary, export.current_host().name)
    graph = describe(src, build_dir)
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


# The notices of ported code.


@dataclasses.dataclass
class _PortedNotice:
    """A licence that ported files carry, other than The Chromium Authors': its text, the copyright lines under it in
    those files, by their words in the order the files have them, and the files."""

    text: tuple[str, ...]
    items: dict[str, tuple[str, ...]] = dataclasses.field(default_factory=dict[str, tuple[str, ...]])
    files: set[str] = dataclasses.field(default_factory=set[str])


def ported_notices(
    record: upstream_notices.Record, files: Sequence[upstream.PortFile], root: Path = export.REPO
) -> str:
    """Returns the notices of ported code, as THIRD_PARTY_NOTICES holds them after the projects.

    Each notice that a ported file starts with goes in, except The Chromium Authors' copyright lines under The Chromium
    Project's licence, which the project's entry carries. Notices with one licence text share an entry, with the record's
    wording of it where the record has one. The full text of each licence that a notice names follows, from the record,
    and last, if a ported file carries a notice of the LGPL, where the source of the code under it is.

    Raises:
        NoticesError: If a ported file's notices cannot be read, the record lacks a licence that a notice names, or
            the repository's URL or the pin of the source export cannot be read.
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
    for path in sorted(named):
        blocks.append(_ported_block(f"Licence file: //{path}\n\n" + "\n".join(record.licences[path]).strip("\n")))
    if lgpl:
        blocks.append(_ported_block(lgpl_source(sorted(lgpl), root)))
    return "\n".join(blocks)


def under_lgpl(notice: upstream_notices.Notice) -> bool:
    """Says whether a notice puts its code under the GNU Library or Lesser General Public License, of any version,
    alone or as one of the licences that it offers."""
    return _LGPL.search(" ".join(" ".join(notice.text).split())) is not None


def lgpl_source(files: Sequence[str], root: Path = export.REPO) -> str:
    """Returns the part of the notices that lists the ported files under the LGPL and says where the complete source of
    the library and the Page program is, with a written offer of that source.

    That source is the tag of a version in the repository that pyproject.toml names, and the source export that
    tools/workspace/source_export.json pins, whose URL and SHA-256 the part names as the pin has them.

    Raises:
        NoticesError: If pyproject.toml names no repository, or the pin of the source export cannot be read.
    """
    repository, pin_file, url, sha256 = _source(root)
    paragraphs = [
        LGPL_TITLE,
        _wrapped(
            "The files below, of the library and of the Page program, carry a notice of the GNU Library General Public "
            "License or of the GNU Lesser General Public License, whose texts are above. Some of those notices also "
            "offer the code under other licences, which they name."
        ),
        "\n".join(["Files:", *(f"  {file}" for file in files)]),
        _wrapped(
            "For a version X.Y.Z of mitto, the complete source of its library and of its Page program is in two parts:"
        ),
        _wrapped(
            f"- the tag vX.Y.Z of {repository}, which holds mitto's own code, these files among it, and the scripts "
            "that build the two;",
            "  ",
        )
        + "\n"
        + _wrapped(
            f"- the source export of Chromium that {pin_file} names at that tag, which holds the files of Chromium "
            "that the build reads. For the version that this file comes with, these are its URL and its SHA-256:",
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
    """Says where the notices' list of ported files under the LGPL, or where it says their source is, is wrong.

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
    _, marker, part = text.partition(f"\n{SEPARATOR}\n{LGPL_TITLE}\n")
    if not marker:
        return [f"the notices have no part '{LGPL_TITLE}'"] if wanted else []
    listed = set(re.findall(r"^  (\S+)$", part.partition("\nFiles:\n")[2].partition("\n\n")[0], re.MULTILINE))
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


def render(entries: Iterable[Entry], ported: str = "") -> str:
    """Returns the text of a notices file with these entries, Chromium first, then by name, and these notices of ported
    code after them."""
    blocks = [HEADER]
    for entry in sorted(entries, key=lambda entry: (entry.directory != "//", entry.name.lower(), entry.directory)):
        lines = [f"Name: {entry.name}", f"Directory: {entry.directory}"]
        for binary, field in BINARY_LINES.items():
            if hosts := sorted(host for kind, host in entry.parts if kind == binary):
                lines.append(f"{field}: {', '.join(HOST_NAMES[host] for host in hosts)}")
        blocks.append(f"{SEPARATOR}\n" + "\n".join(lines) + f"\n{entry.body}")
    if ported:
        blocks.append(ported)
    return "\n".join(blocks)


def parse(text: str) -> list[Entry]:
    """Returns the entries of a notices file that render() wrote, without its notices of ported code.

    Raises:
        NoticesError: If the text is not such a file.
    """
    linked = text.partition(f"\n{SEPARATOR}\n{PORTED_TITLE}\n")[0]
    header, *blocks = linked.split(f"\n{SEPARATOR}\n")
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


def merge(entries: Sequence[Entry], part: tuple[str, str], fresh: Sequence[Entry]) -> list[Entry]:
    """Returns the entries with one part replaced, one binary on one Host: those of the projects that it links now.

    An entry that no binary links any longer goes. One that others link too takes its text from the fresh entries.
    """
    merged: dict[tuple[str, str], Entry] = {}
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


def part_of(entries: Sequence[Entry]) -> tuple[str, str]:
    """Returns the one binary and Host that a part of the notices, as the host command prints it, is for.

    Raises:
        NoticesError: If the entries are not all for one binary on one Host.
    """
    parts = {part for entry in entries for part in entry.parts}
    if len(parts) != 1 or any(len(entry.parts) != 1 for entry in entries):
        raise NoticesError("a part of the notices must name one binary on one Host, and only that, in every entry")
    return parts.pop()


def _read() -> tuple[list[Entry], str]:
    text = NOTICES_FILE.read_text(encoding="utf-8") if NOTICES_FILE.is_file() else ""
    return (parse(text), ported_part(text)) if text else ([], "")


def update(part: tuple[str, str], fresh: Sequence[Entry]) -> None:
    """Replaces one binary's part on one Host in THIRD_PARTY_NOTICES, and says what changed."""
    entries, ported = _read()
    changes = differences(entries, part, fresh)
    NOTICES_FILE.write_text(render(merge(entries, part, fresh), ported), encoding="utf-8", newline="\n")
    for line in changes:
        print(f"notices: {line}", file=sys.stderr)
    binary, host = part
    print(
        f"notices: {len(fresh)} entries linked into the {binary} on {HOST_NAMES[host]}, {len(changes)} changed",
        file=sys.stderr,
    )


def update_ported() -> None:
    """Rewrites the notices of ported code in THIRD_PARTY_NOTICES, and says whether they changed."""
    entries, ported = _read()
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))
    fresh = ported_notices(record, upstream.port_files())
    NOTICES_FILE.write_text(render(entries, fresh), encoding="utf-8", newline="\n")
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
                fresh = host_entries(source_tree_of(build_dir), build_dir, binary)
                if arguments.command == "host":
                    # As the file is written, whatever the console's encoding and line ends.
                    sys.stdout.buffer.write(render(fresh).encode())
                else:
                    update((binary, export.current_host().name), fresh)
            case "merge":
                part: Path = arguments.part
                fresh = parse(part.read_text(encoding="utf-8"))
                update(part_of(fresh), fresh)
            case _:
                update_ported()
    except (NoticesError, export.ExportError, upstream_notices.NoticeError) as error:
        print(f"notices: error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
