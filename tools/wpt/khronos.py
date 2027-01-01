"""Khronos' WebGL conformance suite: which of its tests the Runtime is held to, and their copy.

The suite is not testharness.js's. A page of mitto's, tools/wpt/reporter/khronos.html, shows one of its tests in a frame
and reports each of its checks as a subtest, so no file of the suite changes, and the rest of these tools takes the test
as one of web-platform-tests.
"""

import shutil
from collections.abc import Iterator
from pathlib import Path

from tools.wpt.copying import closure
from tools.wpt.needs import shows_media
from tools.wpt.parts import KHRONOS
from tools.wpt.tests import ListedTest

__all__ = ["SUITE_IN_CHECKOUT", "copy_suite"]

SUITE_IN_CHECKOUT = Path("third_party/webgl/src/sdk/tests")
"""Where the checkout's `src` holds the suite."""

_LICENCE_IN_CHECKOUT = Path("third_party/webgl/src/LICENSE.txt")

_LIST = "00_test_list.txt"
"""The suite's list of its tests, in which a name that ends in ".txt" is another list, beside it."""

_SUITES = ("conformance", "conformance2")
"""The suite's directories for WebGL 1 and for WebGL 2."""

_AREAS = frozenset(
    {
        "attribs",
        "buffers",
        "canvas",
        "context",
        "extensions",
        "limits",
        "misc",
        "offscreencanvas",
        "programs",
        "query",
        "reading",
        "renderbuffers",
        "samplers",
        "state",
        "sync",
        "transform_feedback",
        "typedarrays",
        "uniforms",
        "vertex_arrays",
    }
)
"""The directories of both that darionxt/mitto#968 chose: what joins a page to the renderer. The others, of shaders,
textures and drawing, mostly ask whether the renderer itself is right, which a Page takes from Chromium."""

_RESOURCES = ("resources",)
"""Where the suite's scripts take a file from whose name they join to a path of the test's."""


def copy_suite(checkout: Path, destination: Path) -> list[ListedTest]:
    """Copy the chosen tests from a checkout's `src`, with every file that they name and the suite's licence, each at its
    path in the suite, and return them as the harness runs them. What was in `destination` goes.

    Raises:
        FileNotFoundError: The checkout has no such suite, or its list names a file that is not there.
    """
    source = checkout / SUITE_IN_CHECKOUT
    chosen = {path: version for path, version in _listed(source, Path(_LIST), version=1) if _is_chosen(path)}
    files = closure(source, set(chosen), beside=_RESOURCES)
    if destination.exists():
        shutil.rmtree(destination)
    for name in sorted(files):
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source / name, target)
    shutil.copyfile(checkout / _LICENCE_IN_CHECKOUT, destination / "LICENSE.txt")
    # A renderer without a GPU is slow on a busy machine, so each has the long timeout.
    return [
        ListedTest(f"{KHRONOS}{path}?webglVersion={version}", long=True, needs=_needs(source / path))
        for path, version in sorted(chosen.items())
    ]


def _needs(test: Path) -> list[str]:
    """What a test needs, by its own markup alone: the suite's scripts have helpers for a video that each test includes."""
    return ["media"] if shows_media(test.read_text(encoding="utf-8")) else []


def _is_chosen(path: str) -> bool:
    suite, area, *_ = path.split("/")
    return suite in _SUITES and area in _AREAS


def _listed(root: Path, listing: Path, version: int) -> Iterator[tuple[str, int]]:
    """Yield each test of a list and of the lists that it names, as its path from the root and the version of WebGL that
    it runs with: 2 where a list gives a least version of 2, for itself or for what a list that it names holds, else 1.
    A test that may run with either runs once, with 1, as #968 counted them."""
    for line in (root / listing).read_text(encoding="utf-8").splitlines():
        words = line.split()
        if not words or words[0].startswith(("//", "#", ";")):
            continue
        needed = version
        while words[0].startswith("--"):
            option = words.pop(0)
            if option in ("--min-version", "--max-version"):
                value = words.pop(0)
                if option == "--min-version":
                    needed = 2 if value.startswith("2") else 1
        path = listing.parent / words[0]
        if path.suffix == ".txt":
            yield from _listed(root, path, needed)
        else:
            yield path.as_posix(), needed
