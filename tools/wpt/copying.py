"""Copy the web-platform-tests that the Runtime is held to, and the server's part of their tools, from the Engine
Release's checkout into the repository, and list their tests."""

import json
import posixpath
import re
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Iterable, Iterator, Sequence
from pathlib import Path
from urllib.parse import urlsplit

from tools.wpt.needs import needs_of
from tools.wpt.parts import DIRECTORIES, milestone_of
from tools.wpt.tests import ListedTest, dumps_tests

__all__ = ["WPT_IN_CHECKOUT", "closure", "copy_tests", "write_tests"]

WPT_IN_CHECKOUT = Path("third_party/blink/web_tests/external/wpt")
"""Where the checkout's `src` holds web-platform-tests, as Chromium imported them."""

_TOOLS_IN_CHECKOUT = Path("third_party/wpt_tools/wpt/tools")

_DRIVER_IN_CHECKOUT = Path("third_party/wpt_tools/wpt/resources")
"""Where the checkout holds testdriver.js, which Chromium keeps with the tools and not among the tests."""

_DRIVER = (
    "testdriver.js",
    "testdriver.js.headers",
    "testdriver-actions.js",
    "testdriver-actions.js.headers",
)

_WHOLE = ("resources/", "common/", "interfaces/", *DIRECTORIES)
"""What the copy takes whole: M8's directories, what nearly every test includes, and the Web IDL files that
idlharness.js fetches by the name of their spec."""

_SUPPORT_DIRECTORIES = ("support", "resources", "helpers", "processors")
"""The directories beside a test of M9's or M10's parts that the copy takes whole with it: their files are what a test most
often names in a way that the closure cannot follow, such as a name that a script joins to a directory."""

_ROOT_FILES = ("LICENSE.md",)

_TOOLS = (
    "__init__.py",
    "localpaths.py",
    "certs",
    "gitignore",
    "manifest",
    "metadata",
    "serve",
    "wptserve",
    "third_party/atomicwrites",
    "third_party/h2",
    "third_party/hpack",
    "third_party/html5lib",
    "third_party/hyperframe",
    "third_party/pywebsocket3",
    "third_party/six",
    "third_party/webencodings",
    "wpt/__init__.py",
    "wpt/utils.py",
    "wptrunner/wptrunner/executors/message-queue.js",
    "wptrunner/wptrunner/testdriver-extra.js",
)
"""What `wpt serve` and the manifest need of the tools, about 2.5 MB, what some handlers import, and the two scripts
that wptrunner serves with testdriver.js."""

_CHROMIUM_FILES = {"OWNERS", "DIR_METADATA", "META.yml", "WEB_FEATURES.yml", "PRESUBMIT.py"}
"""Files that no test reads: Chromium's own, and upstream's metadata."""

_LEFT_OUT = frozenset({"xml/xslt/resources/large_CDATA.xml"})
"""Files of the chosen directories that the copy leaves out, by their paths from the root: each is far larger than the
rest and serves only a reftest, which the harness never runs. `large_CDATA.xml`, 11.8 MB, is `large-cdata.html`'s."""

_BASELINE = re.compile(r"-expected\.(?:txt|png)$")
"""Chromium's baselines, which sit beside the tests in its tree. The one sound that is named so is no baseline, but what a
test of Web Audio compares its own with."""

_TEXT = (".html", ".htm", ".js", ".mjs", ".xhtml", ".xht", ".svg", ".py", ".headers", ".json", ".css", ".xml", ".asis")
_ABSOLUTE = re.compile(r"""["'(=\s,`}]/((?:[A-Za-z0-9_\-.]+/)*[A-Za-z0-9_\-.]+/?)""")
"""A path from the root, after a quote, a bracket, a space or the end of a template's `${self.origin}`."""
_RELATIVE = re.compile(r"""["'(=`](\.\.?/(?:[A-Za-z0-9_\-.]+/)*[A-Za-z0-9_\-.]*)""")
_PLAIN_RELATIVE = re.compile(
    r"""(?:\b(?:src|href|poster|data)\s*=\s*["'`]?|\burl\(\s*["']?|@import\s+["']|\bscript="""
    r"""|\bsetAttribute(?:NS\(\s*[^,()]*,|\()\s*["'](?:xlink:)?(?:src|href|poster|data)["']\s*,\s*["'`])"""
    r"""(?![A-Za-z][A-Za-z0-9+.\-]*:)([A-Za-z0-9_\-][A-Za-z0-9_\-.]*(?:/[A-Za-z0-9_\-.]+)*)""",
    re.IGNORECASE,
)
"""A path from the naming file's directory with nothing in front, such as `src="support/x.png"`, `url(y.png)`,
`@import "z.css"`, a `// META: script=helper.js` line, `setAttribute("href", "scripts/x.js")` or the start of a template
literal that a script gives `src`, but no URL with a scheme."""
_QUOTED_RELATIVE = re.compile(
    r"""["'`]([A-Za-z0-9_\-][A-Za-z0-9_\-.]*(?:/[A-Za-z0-9_\-.]+)*\.[A-Za-z0-9]{1,5})(?=["'`?#])"""
)
"""A quoted name with an extension, such as `window.open("helper.html")` or `new Worker("worker.js")` gives, which names
a file of the naming file's directory where there is one."""
_JOINED = re.compile(r"""(["'`])\s*\+\s*\1""")
"""Where a script goes on with a string that it has begun, such as `"/css/support/" + "stash.py"`."""
_LONGEST_NAME = 255
_LONGEST_PATH = 1024
"""The longest part of a path, and the longest path, that a file system takes. What reads as a longer path, such as a
run of a base64 `data:` URL between two slashes, names no file, and asking for it would fail."""
_QUOTED_NAME = re.compile(r"""["']([A-Za-z0-9_\-.]+\.[A-Za-z0-9]{1,5})["']""")
_MOST_FILES_OF_A_NAME = 3
"""A name that more files of the tree have, such as `blank.html`, names none of them in particular."""
_PYTHON_IMPORT = re.compile(
    r"""import_module\(\s*["']([A-Za-z0-9_.\-]+)["']|^from\s+((?:common|fetch|html|resources|service-workers"""
    r"""|IndexedDB|workers|cookies|images|media|webmessaging|xhr|dom|encoding)[A-Za-z0-9_.\-]*)\s+import""",
    re.MULTILINE,
)

_MANIFEST_SCRIPT = """
import json, sys
tools, root, cache = sys.argv[1], sys.argv[2], sys.argv[3]
sys.path.insert(0, tools)
import localpaths
from manifest import manifest
built = manifest.load_and_update(
    root, cache + "/MANIFEST.json", "/", rebuild=True, cache_root=cache, write_manifest=False, parallel=False
)
tests = []
for _, path, items in built.itertypes("testharness"):
    for item in items:
        scripts = [value for key, value in (item.script_metadata or []) if key == "script"]
        tests.append([path, item.url, item.timeout or "normal", bool(item.testdriver), scripts])
json.dump(tests, sys.stdout)
"""
"""Lists the testharness.js tests of a tree with the tree's manifest tool, which a run of the Engine Release has, its
cache in a directory of its own, so that it writes nothing into the tree."""

_NOT_RUN_VARIANTS = (".sharedworker", ".serviceworker", "shadowrealm")
"""Variants of a `.any.js` test for scopes that M8 leaves out, which #260 chose not to run."""


def copy_tests(checkout: Path, destination: Path) -> list[ListedTest]:
    """Copy web-platform-tests from a checkout's `src`, and return their tests.

    `destination` becomes a small root of web-platform-tests: M8's directories whole, the testharness.js tests that M9's
    and M10's parts hold with the support directories beside them, `resources`, `common` and `interfaces` whole, every
    other file that their files name, testdriver.js, and the tools that serve them. What was there goes.

    Raises:
        FileNotFoundError: The checkout has no web-platform-tests or no tools.
        subprocess.CalledProcessError: The manifest tool failed.
    """
    source = checkout / WPT_IN_CHECKOUT
    tools = checkout / _TOOLS_IN_CHECKOUT
    driver = checkout / _DRIVER_IN_CHECKOUT
    for required in (source, tools, driver):
        if not required.is_dir():
            raise FileNotFoundError(f"{required} is not a directory")
    chosen = set(_files_under(source, _WHOLE, ())) | set(_ROOT_FILES) | _testharness_files(source, tools)
    files = closure(source, chosen)
    if destination.exists():
        shutil.rmtree(destination)
    for name in sorted(files):
        _copy(source / name, destination / name)
    for name in _TOOLS:
        for path in _files_under(tools, (name,), ("tests",)):
            _copy(tools / path, destination / "tools" / path)
    for name in _DRIVER:
        _copy(driver / name, destination / "resources" / name)
    return _list_tests(destination)


def _testharness_files(root: Path, tools: Path) -> set[str]:
    """The files of the testharness.js tests that M9's and M10's parts hold in a tree, and of the support directories
    beside them, as paths from the root. What the tests name comes with the closure."""
    files: set[str] = set()
    directories: set[str] = set()
    for source, url, *_ in _manifest(root, tools):
        if milestone_of(url.removeprefix("/")) in ("M9", "M10") and _wanted(Path(source)):
            files.add(source)
            directories.add(posixpath.dirname(source))
    beside = [
        posixpath.join(directory, name)
        for directory in sorted(directories)
        for name in _SUPPORT_DIRECTORIES
        if (root / directory / name).is_dir()
    ]
    return files | set(_files_under(root, beside, ()))


def _files_under(root: Path, names: Iterable[str], skipped: tuple[str, ...]) -> Iterator[str]:
    """Yield every file under the named files and directories of root, as paths from root, but Chromium's own files and
    those in a directory with a skipped name."""
    for name in names:
        top = root / name
        paths = [top] if top.is_file() else (path for path in top.rglob("*") if path.is_file())
        for path in paths:
            relative = path.relative_to(root)
            if _wanted(relative) and not any(part in skipped for part in relative.parts[:-1]):
                yield relative.as_posix()


def _wanted(relative: Path) -> bool:
    if relative.name in _CHROMIUM_FILES or _BASELINE.search(relative.name) or relative.as_posix() in _LEFT_OUT:
        return False
    return not any(part == "__pycache__" or part.startswith(".") for part in relative.parts[:-1])


def closure(root: Path, files: set[str], beside: Sequence[str] = ()) -> set[str]:
    """Return files of a tree, as paths from its root, with those that they need.

    That is every file that the text files name, by an absolute or relative path, a path with nothing in front of it in an
    attribute, a `url()`, an `@import`, a `META: script=` line or a `setAttribute()`, or a Python import, until none is
    new, and the headers files that wptserve sends with each file. A path may be in several strings that a script joins.
    A quoted name with an extension may also be that of a file in a directory of `beside`, by its path from the root.

    A handler often joins a file's name to a directory, as `os.path.join(..., "images", "green-96x96.svg")` does, so a
    name with an extension that a Python file quotes counts too, as the few files of the tree that have that name.
    """
    have = set(files)
    have.update(
        sidecar
        for name in files
        for sidecar in _sidecars(name)
        if _can_name_a_file(sidecar) and (root / sidecar).is_file()
    )
    by_name: dict[str, list[str]] = {}
    for path in root.rglob("*"):
        if path.is_file():
            by_name.setdefault(path.name, []).append(path.relative_to(root).as_posix())
    todo = [name for name in have if name.endswith(_TEXT)]
    while todo:
        name = todo.pop()
        references = set(_references(root, name, beside))
        if name.endswith(".py"):
            for quoted in _QUOTED_NAME.findall((root / name).read_text(encoding="utf-8", errors="replace")):
                candidates = by_name.get(quoted, [])
                if len(candidates) <= _MOST_FILES_OF_A_NAME:
                    references.update(candidates)
        for reference in references:
            candidates = [reference, *_sidecars(reference)]
            if not Path(reference).suffix and (root / reference).parent.is_dir():
                # A media file that a test names without its extension, which it picks by what the browser plays.
                stem = Path(reference).name
                candidates += [
                    path.relative_to(root).as_posix() for path in (root / reference).parent.glob(f"{stem}.*")
                ]
            for candidate in candidates:
                if (
                    candidate in have
                    or not _can_name_a_file(candidate)
                    or not (root / candidate).is_file()
                    or not _wanted(Path(candidate))
                ):
                    continue
                have.add(candidate)
                if candidate.endswith(_TEXT):
                    todo.append(candidate)
    return have


def _sidecars(name: str) -> list[str]:
    """The files whose headers wptserve sends with a file: its own and its directory's, each with or without
    substitutions."""
    directory = posixpath.join(posixpath.dirname(name), "__dir__")
    return [f"{path}{suffix}" for path in (name, directory) for suffix in (".headers", ".sub.headers")]


def _references(root: Path, name: str, beside: Sequence[str]) -> Iterator[str]:
    try:
        text = (root / name).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return
    found: set[str] = set()
    # Names in the tree are a URL's paths, with "/" on every Host.
    directory = posixpath.dirname(name)
    for written in {text, _JOINED.sub("", text)}:
        found.update(_ABSOLUTE.findall(written))
        for pattern in (_RELATIVE, _PLAIN_RELATIVE, _QUOTED_RELATIVE):
            found.update(posixpath.join(directory, relative) for relative in pattern.findall(written))
        found.update(posixpath.join(place, quoted) for place in beside for quoted in _QUOTED_RELATIVE.findall(written))
    for module, imported in _PYTHON_IMPORT.findall(text):
        path = (module or imported).replace(".", "/")
        found.update((f"{path}.py", path))
    for reference in found:
        cleaned = _normalized(reference.split("?")[0].split("#")[0].rstrip("/"))
        if cleaned and _can_name_a_file(cleaned):
            yield cleaned


def _can_name_a_file(path: str) -> bool:
    return len(path) <= _LONGEST_PATH and all(len(part) <= _LONGEST_NAME for part in path.split("/"))


def _normalized(path: str) -> str | None:
    parts: list[str] = []
    for part in path.split("/"):
        if part == "..":
            if not parts:
                return None
            parts.pop()
        elif part not in ("", "."):
            parts.append(part)
    return "/".join(parts) or None


def _copy(source: Path, target: Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


type _ManifestItem = tuple[str, str, str, bool, list[str]]
"""A testharness.js test as the manifest lists it: its file, its URL, its timeout, whether it uses testdriver.js, and
the scripts that its `// META: script=` lines include."""


def _manifest(root: Path, tools: Path) -> list[_ManifestItem]:
    """The testharness.js tests of a tree, as its manifest tool lists them."""
    with tempfile.TemporaryDirectory(prefix="mitto-wpt-manifest-") as cache:
        output = subprocess.run(
            [sys.executable, "-I", "-c", _MANIFEST_SCRIPT, str(tools), str(root), cache],
            check=True,
            capture_output=True,
            text=True,
            encoding="utf-8",
        ).stdout
    # The manifest names a file by a path of the Host, with "\\" on Windows, and the copy by a URL's path.
    return [
        (source.replace("\\", "/"), url, timeout, testdriver, scripts)
        for source, url, timeout, testdriver, scripts in json.loads(output)
    ]


def _list_tests(root: Path) -> list[ListedTest]:
    tests: list[ListedTest] = []
    for source, url, timeout, testdriver, scripts in _manifest(root, root / "tools"):
        test = url.removeprefix("/")
        if milestone_of(test) is None or any(variant in test for variant in _NOT_RUN_VARIANTS):
            continue
        tests.append(
            ListedTest(test, timeout == "long", needs_of(root, source, scripts, testdriver, urlsplit(url).query))
        )
    return sorted(tests, key=lambda entry: entry.test)


def write_tests(path: Path, tests: Iterable[ListedTest]) -> None:
    """Write the list of tests that copy_tests() returned."""
    path.write_text(dumps_tests(tests), encoding="utf-8")
