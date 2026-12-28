"""Compares the Chromium files that mitto ports between two releases.

    MITTO_WORKSPACE=/absolute/path uv run python -m tools.workspace.upstream <old-tag> <new-tag>

Some of mitto is ported from Chromium rather than built from it. A file in native/, src/mitto/, tools/fonts/,
tools/release/ or tools/wpt/ that ports code names each file it comes from on a line of its own, beside its prose:
`// Upstream: <path from src>` in C++ and JavaScript and `# Upstream: <path from src>` in Python and GN. This collects
those paths, runs tools/workspace/compare on those of chromium/src, and then prints the diff of each one between the two
tags, so that a run of the release routine sees every change that a port may have to follow. A file of a project that
DEPS pins at a path of the tree, such as V8, Skia or ICU, comes from that project's repository at the two revisions. It
fails if a path is missing at either tag, and before it
compares anything if a file that says it is ported names no upstream file, or if a line meant as an Upstream line is not
in that form.

Progress and warnings go to stderr, and the comparison and the diffs to stdout. See docs/releasing.md.
"""

import argparse
import os
import re
import subprocess
import sys
from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path, PurePosixPath

from tools.workspace import bootstrap, export, update_export

__all__ = [
    "PORT_DIRECTORIES",
    "REPO",
    "PortFile",
    "Tree",
    "form_problems",
    "missing_paths",
    "port_files",
    "print_diffs",
    "read_port_file",
    "trees_of",
    "upstream_paths",
]

REPO = Path(__file__).resolve().parents[2]

# Where code that ports from Chromium lives, relative to the root of the repository.
PORT_DIRECTORIES = ("native", "src/mitto", "tools/fonts", "tools/release", "tools/wpt")

COMPARE = REPO / "tools" / "workspace" / "compare"

# What starts a comment, for each kind of file that can port code.
_COMMENT_MARKERS = {
    ".c": "//",
    ".cc": "//",
    ".h": "//",
    ".js": "//",
    ".mm": "//",
    ".gn": "#",
    ".gni": "#",
    ".py": "#",
}

_UPSTREAM_PREFIX = "Upstream: "

# A comment that is meant as an Upstream line, in whatever form.
_MEANT_AS_UPSTREAM = re.compile(r"^upstream\s*:", re.IGNORECASE)

# A comment that says its file is ported, or is a port, of something.
_SAYS_PORTED = re.compile(r"\bported\b|\ba port (?:of|from)\b", re.IGNORECASE)

# A path in Chromium's src: relative, with no empty, '.' or '..' part.
_PATH_PART = re.compile(r"^[A-Za-z0-9_.+-]+$")


@dataclass(frozen=True, slots=True)
class PortFile:
    """What a file in the repository says about where its code comes from.

    Attributes:
        path: The file, relative to the root of the repository.
        says_ported: Whether a comment of it says that it is ported, or a port.
        upstream: Each path from Chromium's src that an Upstream line names, in the order of the lines.
        malformed: Each line that is meant as an Upstream line but is not in the fixed form, as `number: line`.
    """

    path: PurePosixPath
    says_ported: bool
    upstream: tuple[str, ...]
    malformed: tuple[str, ...]


@dataclass(frozen=True, slots=True)
class Tree:
    """A git repository whose files lie in a directory of Chromium's src, as a commit of it has them.

    Attributes:
        directory: The directory from src: "" for chromium/src itself, or where DEPS pins a dependency, such as v8.
        repository: The local repository, which holds the commit.
        revision: The commit, or a name of it.
    """

    directory: str
    repository: Path
    revision: str

    @property
    def prefix(self) -> str:
        return f"{self.directory}/" if self.directory else ""


def _is_path_from_src(path: str) -> bool:
    parts = path.split("/")
    return all(_PATH_PART.match(part) and part not in (".", "..") for part in parts)


def read_port_file(path: Path, root: Path = REPO) -> PortFile | None:
    """Read what `path` says about where its code comes from, or None if it is not a kind of file that can port code.

    Only whole-line comments count, so that neither code nor a comment after code can look like an Upstream line.
    """
    marker = _COMMENT_MARKERS.get(path.suffix)
    if marker is None:
        return None
    says_ported = False
    upstream: list[str] = []
    malformed: list[str] = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = line.lstrip(" ")
        if not stripped.startswith(marker):
            continue
        comment = stripped.removeprefix(marker)
        if _SAYS_PORTED.search(comment):
            says_ported = True
        if not _MEANT_AS_UPSTREAM.match(comment.strip()):
            continue
        candidate = comment.removeprefix(" " + _UPSTREAM_PREFIX)
        if comment.startswith(" " + _UPSTREAM_PREFIX) and _is_path_from_src(candidate):
            upstream.append(candidate)
        else:
            malformed.append(f"{number}: {line}")
    return PortFile(
        path=PurePosixPath(path.relative_to(root).as_posix()),
        says_ported=says_ported,
        upstream=tuple(upstream),
        malformed=tuple(malformed),
    )


def port_files(root: Path = REPO) -> list[PortFile]:
    """Read every file under PORT_DIRECTORIES that can port code, in the order of their paths."""
    files: list[PortFile] = []
    for directory in PORT_DIRECTORIES:
        for path in sorted((root / directory).rglob("*")):
            if path.is_file() and (port_file := read_port_file(path, root)) is not None:
                files.append(port_file)
    return files


def form_problems(files: Iterable[PortFile]) -> list[str]:
    """Return what is wrong with how `files` name their upstream files, one line each, or nothing."""
    problems: list[str] = []
    for port_file in files:
        if port_file.says_ported and not port_file.upstream:
            problems.append(f"{port_file.path} says it is ported, but has no line '{_UPSTREAM_PREFIX}<path from src>'")
        problems.extend(
            f"{port_file.path}:{line} is not '{_UPSTREAM_PREFIX}<path from src>'" for line in port_file.malformed
        )
    return problems


def upstream_paths(files: Iterable[PortFile]) -> dict[str, list[PurePosixPath]]:
    """Return each upstream path that `files` name, in order, with the files that name it."""
    named: dict[str, list[PurePosixPath]] = {}
    for port_file in files:
        for path in port_file.upstream:
            ports = named.setdefault(path, [])
            if port_file.path not in ports:
                ports.append(port_file.path)
    return dict(sorted(named.items()))


def _git(repository: Path, *args: str) -> subprocess.CompletedProcess[str]:
    # Every path is a path, never a pattern.
    env = {**os.environ, "GIT_LITERAL_PATHSPECS": "1"}
    return subprocess.run(
        ["git", "-C", str(repository), *args],
        env=env,
        check=True,
        capture_output=True,
        encoding="utf-8",
        errors="replace",
    )


def trees_of(workspace: Path, tag: str, paths: Iterable[str]) -> dict[str, Tree]:
    """Return the tree that holds each of `paths` at the Chromium version `tag`, fetching what `workspace` lacks of it.

    The repositories are those that tools/workspace/compare and tools/workspace/update_export.py keep under compare/. Only
    dependencies that one of the paths lies in are fetched.

    Raises:
        UpdateError: If DEPS pins another repository at a dependency's path than the one that `workspace` holds for it.
    """
    compare = workspace / "compare"
    src = update_export.repository_at(compare / "src", update_export.CHROMIUM_SRC_URL)
    own = Tree("", src, update_export.fetch_tag(src, tag))
    deps = export.evaluate_deps(_git(src, "show", f"{own.revision}:DEPS").stdout)
    dependencies = update_export.git_dependencies(deps)
    trees = {"": own}
    found: dict[str, Tree] = {}
    for path in paths:
        directory = update_export.owner_of(path, dependencies)
        if directory not in trees:
            trees[directory] = _dependency_tree(compare / "deps", directory, dependencies[directory])
        found[path] = trees[directory]
    return found


def _dependency_tree(repositories: Path, directory: str, pinned: update_export.GitDependency) -> Tree:
    repository = update_export.repository_at(repositories / directory.replace("/", "_"), pinned.url)
    origin = _git(repository, "config", "remote.origin.url").stdout.strip()
    if origin != pinned.url:
        raise update_export.UpdateError(f"DEPS pins {pinned.url} at {directory}, but {repository} is of {origin}")
    if not update_export.has_commit(repository, pinned.revision):
        print(f"upstream: fetching {directory} {pinned.revision[:12]}", file=sys.stderr, flush=True)
    return Tree(directory, repository, update_export.fetch_revision(repository, pinned.revision))


def missing_paths(trees: Mapping[str, Tree]) -> list[str]:
    """Return those of the paths of `trees` that are not a file in their tree, in order."""
    files: dict[Tree, set[str]] = {}
    for tree in dict.fromkeys(trees.values()):
        paths = [path.removeprefix(tree.prefix) for path, holder in trees.items() if holder == tree]
        listed = _git(tree.repository, "ls-tree", "-r", "-z", "--name-only", tree.revision, "--", *paths).stdout
        files[tree] = set(listed.split("\0"))
    return [path for path, tree in trees.items() if path.removeprefix(tree.prefix) not in files[tree]]


def print_diffs(
    old_tag: str,
    new_tag: str,
    named: Mapping[str, Sequence[PurePosixPath]],
    old: Mapping[str, Tree],
    new: Mapping[str, Tree],
) -> list[str]:
    """Print the diff of each upstream path in `named` from `old_tag` to `new_tag`, with the files that port it.

    Returns:
        The paths that another repository holds at the new tag than at the old one, which git cannot compare.
    """
    changed = 0
    moved: list[str] = []
    for path, ports in named.items():
        print(f"== {path}, ported in {', '.join(str(port) for port in ports)}")
        before, after = old[path], new[path]
        if before.repository != after.repository:
            moved.append(path)
            print(f" moved from the repository of {before.prefix or 'src/'} to that of {after.prefix or 'src/'}\n")
            continue
        # A dependency's files keep their paths from src, as the Upstream lines have them.
        prefixes = [f"--src-prefix=a/{before.prefix}", f"--dst-prefix=b/{after.prefix}"]
        revisions = [before.revision, after.revision, "--", path.removeprefix(before.prefix)]
        diff = _git(before.repository, "diff", "--no-color", "--no-ext-diff", *prefixes, *revisions).stdout
        if diff:
            changed += 1
            print(diff, end="")
        else:
            print(" no changes")
        print()
    unchanged = len(named) - changed - len(moved)
    print(f"{len(named)} upstream files from {old_tag} to {new_tag}: {changed} changed, {unchanged} not.")
    return moved


def _version(text: str) -> str:
    """Returns a Chromium version, as compare takes one, so that nothing is fetched for what is none."""
    if not re.fullmatch(r"[0-9]+\.0\.[0-9]+\.[0-9]+", text):
        raise argparse.ArgumentTypeError(f"{text!r} is not a Chromium version")
    return text


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument(
        "old_tag", type=_version, help="the Chromium version that the ports follow now, such as 156.0.8078.80"
    )
    parser.add_argument("new_tag", type=_version, help="the Chromium version to compare it with, such as 157.0.8103.39")
    arguments = parser.parse_args(argv)
    old_tag: str = arguments.old_tag
    new_tag: str = arguments.new_tag

    files = port_files()
    if problems := form_problems(files):
        for problem in problems:
            print(f"upstream: error: {problem}", file=sys.stderr)
        return 1
    named = upstream_paths(files)

    try:
        workspace = bootstrap.workspace_root(os.environ.get("MITTO_WORKSPACE"))
        old, new = (trees_of(workspace, tag, named) for tag in (old_tag, new_tag))
    except (bootstrap.SetupError, export.ExportError, update_export.UpdateError) as error:
        print(f"upstream: error: {error}", file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as error:
        print(f"upstream: error: {error}\n{error.stderr or ''}".rstrip(), file=sys.stderr)
        return 1

    # compare reads chromium/src alone, and BoringSSL's and QUICHE's repositories whole.
    own = [path for path in named if not (old[path].directory and new[path].directory)]
    sys.stdout.flush()
    compared = subprocess.run([str(COMPARE), old_tag, new_tag, *own], check=False)
    if compared.returncode != 0:
        return compared.returncode

    moved = print_diffs(old_tag, new_tag, named, old, new)
    sys.stdout.flush()
    for path in moved:
        print(f"upstream: error: {path} is in another repository at {new_tag}; compare it by hand", file=sys.stderr)
    missing = {tag: missing_paths(trees) for tag, trees in ((old_tag, old), (new_tag, new))}
    for tag, tag_missing in missing.items():
        for path in tag_missing:
            ports = ", ".join(str(port) for port in named[path])
            print(f"upstream: error: {tag} has no file {path}, which {ports} names", file=sys.stderr)
    return 1 if moved or any(missing.values()) else 0


if __name__ == "__main__":
    sys.exit(main())
