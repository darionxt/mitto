"""Tests of the Upstream lines that name where each port comes from, and of the script that compares those files.

CI has no checkout of Chromium, so the lines of the repository are checked for their form and not for their paths.
"""

import os
import shutil
import subprocess
import sys
from collections.abc import Mapping
from pathlib import Path, PurePosixPath

import pytest

from tools.workspace import update_export, upstream

GIT = shutil.which("git")
# tools/workspace/compare, which the script runs, is a bash script.
needs_git = pytest.mark.skipif(GIT is None or sys.platform == "win32", reason="needs git, on macOS or Linux")


def test_every_ported_file_names_its_upstream_in_the_fixed_form() -> None:
    assert upstream.form_problems(upstream.port_files()) == []


def test_the_ports_in_native_the_package_and_the_tools_are_read() -> None:
    named = upstream.upstream_paths(upstream.port_files())

    assert named["services/network/sec_header_helpers.cc"] == [PurePosixPath("native/sec_header_helpers.cc")]
    assert PurePosixPath("src/mitto/_machine.py") in named["net/nqe/network_quality_estimator_params.cc"]
    assert PurePosixPath("native/string_hasher.h") in named["third_party/rapidhash/rapidhash.h"]
    assert PurePosixPath("tools/release/variations_seed.py") in named["components/variations/study_filtering.cc"]


def write(directory: Path, name: str, text: str) -> Path:
    path = directory / name
    path.write_text(text, encoding="utf-8")
    return path


def test_a_port_in_cpp_names_its_upstream_files(tmp_path: Path) -> None:
    path = write(
        tmp_path,
        "port.h",
        "// Ported from services/network/a.h.\n//\n// Upstream: services/network/a.h\n"
        "#include <string>\n  // Upstream: third_party/b/c.mojom\n",
    )

    assert upstream.read_port_file(path, tmp_path) == upstream.PortFile(
        path=PurePosixPath("port.h"),
        says_ported=True,
        upstream=("services/network/a.h", "third_party/b/c.mojom"),
        malformed=(),
    )


def test_a_port_in_python_names_its_upstream_files(tmp_path: Path) -> None:
    path = write(tmp_path, "port.py", '"""A port of a.cc."""\n\n# A port of a.cc.\n# Upstream: content/a.cc\nX = 1\n')

    port_file = upstream.read_port_file(path, tmp_path)

    assert port_file is not None
    assert port_file.says_ported
    assert port_file.upstream == ("content/a.cc",)


@pytest.mark.parametrize(
    "line",
    [
        "//Upstream: net/a.cc",
        "// Upstream:net/a.cc",
        "// upstream: net/a.cc",
        "// Upstream : net/a.cc",
        "// Upstream:  net/a.cc",
        "// Upstream: net/a.cc ",
        "// Upstream: ",
        "// Upstream: /net/a.cc",
        "// Upstream: //net/a.cc",
        "// Upstream: net/",
        "// Upstream: net/../a.cc",
        "// Upstream: ./net/a.cc",
        "// Upstream: net/a.cc and net/a.h",
        "// Upstream: net\\a.cc",
    ],
)
def test_a_line_meant_as_an_upstream_line_has_to_be_in_the_form(tmp_path: Path, line: str) -> None:
    path = write(tmp_path, "port.cc", f"// Ported from net/a.cc.\n{line}\n")

    port_file = upstream.read_port_file(path, tmp_path)

    assert port_file is not None
    assert port_file.upstream == ()
    assert port_file.malformed == (f"2: {line}",)
    assert upstream.form_problems([port_file]) == [
        "port.cc says it is ported, but has no line 'Upstream: <path from src>'",
        f"port.cc:2: {line} is not 'Upstream: <path from src>'",
    ]


@pytest.mark.parametrize(
    "text",
    [
        "// Upstream asks Foo::Bar(), which is nullopt here.\n",
        'const char kLine[] = "// Upstream: net/a.cc";\n',
        "int a;  // Upstream: net/a.cc\n",
        "#include <string>  // Ported from nothing\n",
        '// - "source_port" is a port, -1 for none.\n',
    ],
)
def test_other_lines_say_nothing_of_a_port(tmp_path: Path, text: str) -> None:
    path = write(tmp_path, "file.cc", text)

    assert upstream.read_port_file(path, tmp_path) == upstream.PortFile(
        path=PurePosixPath("file.cc"), says_ported=False, upstream=(), malformed=()
    )


def test_a_file_that_says_it_is_a_port_needs_an_upstream_line(tmp_path: Path) -> None:
    path = write(tmp_path, "port.h", "// This is a port of Blink's tokenizer.\n")

    port_file = upstream.read_port_file(path, tmp_path)

    assert port_file is not None
    assert upstream.form_problems([port_file]) == [
        "port.h says it is ported, but has no line 'Upstream: <path from src>'"
    ]


def test_only_files_that_can_port_code_are_read(tmp_path: Path) -> None:
    assert upstream.read_port_file(write(tmp_path, "corpus.json", '"// Ported from a.cc"'), tmp_path) is None
    assert upstream.read_port_file(write(tmp_path, "BUILD.gn", "# Upstream: a/BUILD.gn\n"), tmp_path) is not None


def test_each_upstream_path_lists_the_files_that_port_it() -> None:
    files = [
        upstream.PortFile(PurePosixPath("native/b.h"), True, ("z/a.cc", "a/b.cc"), ()),
        upstream.PortFile(PurePosixPath("native/b.cc"), False, ("z/a.cc", "z/a.cc"), ()),
    ]

    assert upstream.upstream_paths(files) == {
        "a/b.cc": [PurePosixPath("native/b.h")],
        "z/a.cc": [PurePosixPath("native/b.h"), PurePosixPath("native/b.cc")],
    }


def git(repository: Path, *args: str) -> str:
    assert GIT is not None
    return subprocess.run(
        [GIT, "-C", str(repository), "-c", "user.name=A", "-c", "user.email=a@example.com", *args],
        check=True,
        capture_output=True,
        encoding="utf-8",
    ).stdout.strip()


def commit(repository: Path, files: Mapping[str, str | None], tag: str | None = None) -> str:
    """Commits these contents of files, or without one for None, and returns the commit."""
    for name, text in files.items():
        (repository / name).parent.mkdir(parents=True, exist_ok=True)
        if text is None:
            (repository / name).unlink()
        else:
            write(repository, name, text)
    git(repository, "add", "--all")
    git(repository, "commit", "--quiet", "-m", "change")
    if tag:
        git(repository, "tag", tag)
    return git(repository, "rev-parse", "HEAD")


def new_repository(directory: Path) -> Path:
    directory.mkdir(parents=True)
    git(directory, "init", "--quiet")
    git(directory, "config", "core.autocrlf", "false")
    git(directory, "config", "uploadpack.allowAnySHA1InWant", "true")
    return directory


def deps(**pinned: str) -> str:
    """A DEPS file that pins these repositories, as url@revision, in third_party."""
    entries = {f"src/third_party/{name}": url for name, url in pinned.items()}
    return f"vars = {{}}\ndeps = {entries}\n"


OLD = "1.0.0.1"
NEW = "1.0.0.2"


@pytest.fixture
def workspace(tmp_path: Path) -> Path:
    """A workspace that holds chromium/src at two tags, in which a/b.cc changes, c.h goes and d.h stays, and lacks the
    repository of a dependency, third_party/icu, which moves between them: e.cpp changes and f.cpp goes."""
    icu = new_repository(tmp_path / "upstream-icu")
    old_icu = commit(icu, {"source/e.cpp": "int e = 1;\n", "source/f.cpp": "int f;\n"})
    new_icu = commit(icu, {"source/e.cpp": "int e = 2;\n", "source/f.cpp": None})
    directory = tmp_path / "workspace"
    src = new_repository(directory / "compare" / "src")
    url = icu.as_uri()
    old = {"a/b.cc": "int a = 1;\n", "c.h": "#define C\n", "d.h": "#define D\n", "DEPS": deps(icu=f"{url}@{old_icu}")}
    commit(src, old, OLD)
    commit(src, {"a/b.cc": "int a = 2;\n", "c.h": None, "DEPS": deps(icu=f"{url}@{new_icu}")}, NEW)
    return directory


@needs_git
def test_a_path_is_in_chromium_s_repository_or_in_that_of_the_dependency_around_it(workspace: Path) -> None:
    paths = ["a/b.cc", "third_party/icu/source/e.cpp", "third_party/icu.gni"]

    trees = upstream.trees_of(workspace, NEW, paths)

    src = upstream.Tree("", workspace / "compare" / "src", f"refs/tags/{NEW}")
    new_icu = git(workspace.parent / "upstream-icu", "rev-parse", "HEAD")
    icu = upstream.Tree("third_party/icu", workspace / "compare" / "deps" / "third_party_icu", new_icu)
    assert trees == {"a/b.cc": src, "third_party/icu/source/e.cpp": icu, "third_party/icu.gni": src}


@needs_git
def test_only_the_dependencies_that_hold_a_path_are_fetched(workspace: Path) -> None:
    upstream.trees_of(workspace, OLD, ["a/b.cc"])

    assert not (workspace / "compare" / "deps").exists()


@needs_git
def test_a_path_that_is_no_file_at_a_tag_is_missing(workspace: Path) -> None:
    paths = ["a/b.cc", "c.h", "a", "a/*", "e.h", "third_party/icu/source/e.cpp", "third_party/icu/source/f.cpp"]
    never = ["a", "a/*", "e.h"]

    assert upstream.missing_paths(upstream.trees_of(workspace, OLD, paths)) == never
    assert upstream.missing_paths(upstream.trees_of(workspace, NEW, paths)) == [
        "c.h",
        *never,
        "third_party/icu/source/f.cpp",
    ]


@needs_git
def test_the_diff_of_each_upstream_file_is_printed(workspace: Path, capsys: pytest.CaptureFixture[str]) -> None:
    named = {
        "a/b.cc": [PurePosixPath("native/b.cc")],
        "d.h": [PurePosixPath("native/d.h"), PurePosixPath("x.py")],
        "third_party/icu/source/e.cpp": [PurePosixPath("native/e.cc")],
    }
    old, new = (upstream.trees_of(workspace, tag, named) for tag in (OLD, NEW))

    assert upstream.print_diffs(OLD, NEW, named, old, new) == []

    output = capsys.readouterr().out
    assert output.startswith("== a/b.cc, ported in native/b.cc\ndiff --git a/a/b.cc b/a/b.cc\n")
    assert "-int a = 1;\n+int a = 2;\n" in output
    assert "== d.h, ported in native/d.h, x.py\n no changes\n" in output
    assert "diff --git a/third_party/icu/source/e.cpp b/third_party/icu/source/e.cpp\n" in output
    assert "-int e = 1;\n+int e = 2;\n" in output
    assert output.endswith(f"3 upstream files from {OLD} to {NEW}: 2 changed, 1 not.\n")


@needs_git
def test_a_file_that_moved_to_another_repository_has_no_diff(
    workspace: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    named = {"a/b.cc": [PurePosixPath("native/b.cc")]}
    old = upstream.trees_of(workspace, OLD, named)
    new = {"a/b.cc": upstream.Tree("a", workspace / "compare" / "deps" / "a", "abc")}

    assert upstream.print_diffs(OLD, NEW, named, old, new) == ["a/b.cc"]

    assert " moved from the repository of src/ to that of a/\n" in capsys.readouterr().out


@needs_git
def test_a_dependency_that_deps_pins_at_another_repository_is_refused(workspace: Path) -> None:
    paths = ["third_party/icu/source/e.cpp"]
    upstream.trees_of(workspace, OLD, paths)
    commit(workspace / "compare" / "src", {"DEPS": deps(icu="https://example.com/icu.git@abc")}, "1.0.0.3")

    with pytest.raises(update_export.UpdateError, match=r"DEPS pins https://example\.com/icu\.git at third_party/icu"):
        upstream.trees_of(workspace, "1.0.0.3", paths)


@needs_git
def test_the_script_fails_on_a_path_missing_at_either_tag(
    workspace: Path, tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capfd: pytest.CaptureFixture[str]
) -> None:
    compare = write(tmp_path, "compare-stub", '#!/bin/sh\necho compared "$@"\n')
    compare.chmod(0o755)
    monkeypatch.setattr(upstream, "COMPARE", compare)
    monkeypatch.setenv("MITTO_WORKSPACE", str(workspace))
    files = [
        upstream.PortFile(PurePosixPath("native/b.cc"), True, ("a/b.cc",), ()),
        upstream.PortFile(PurePosixPath("native/c.h"), True, ("c.h",), ()),
        upstream.PortFile(PurePosixPath("native/e.h"), True, ("third_party/icu/source/e.cpp",), ()),
    ]
    monkeypatch.setattr(upstream, "port_files", lambda: files)

    assert upstream.main([OLD, NEW]) == 1

    output = capfd.readouterr()
    assert output.out.startswith(f"compared {OLD} {NEW} a/b.cc c.h\n== a/b.cc, ported in native/b.cc\n")
    assert f"3 upstream files from {OLD} to {NEW}: 3 changed, 0 not.\n" in output.out
    assert output.err.endswith(f"upstream: error: {NEW} has no file c.h, which native/c.h names\n")
    assert output.err.count("upstream: error: ") == 1


@needs_git
def test_the_script_says_why_it_cannot_read_a_build(
    workspace: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    files: list[upstream.PortFile] = []
    monkeypatch.setattr(upstream, "port_files", lambda: files)
    monkeypatch.delenv("MITTO_WORKSPACE", raising=False)
    assert upstream.main([OLD, NEW]) == 1
    assert "upstream: error: set MITTO_WORKSPACE to an absolute path" in capsys.readouterr().err

    monkeypatch.setenv("MITTO_WORKSPACE", str(workspace))
    git(workspace / "compare" / "src", "config", "remote.origin.url", workspace.as_uri())
    assert upstream.main([OLD, "9.0.0.9"]) == 1
    assert "upstream: error: Command " in capsys.readouterr().err


@pytest.mark.parametrize("version", ["157.0.8103", "157.0.*.39", "main"])
def test_the_script_takes_only_versions(version: str, capsys: pytest.CaptureFixture[str]) -> None:
    with pytest.raises(SystemExit):
        upstream.main([OLD, version])

    assert f"{version!r} is not a Chromium version" in capsys.readouterr().err


@needs_git
def test_the_script_compares_nothing_while_a_port_names_no_upstream(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    compare = write(tmp_path, "compare-stub", "#!/bin/sh\nexit 3\n")
    compare.chmod(0o755)
    monkeypatch.setattr(upstream, "COMPARE", compare)
    monkeypatch.setattr(upstream, "port_files", lambda: [upstream.PortFile(PurePosixPath("native/a.h"), True, (), ())])

    assert upstream.main(["1.0.0.1", "1.0.0.2"]) == 1

    assert capsys.readouterr().err == (
        "upstream: error: native/a.h says it is ported, but has no line 'Upstream: <path from src>'\n"
    )


def test_the_compare_script_is_where_the_script_runs_it() -> None:
    assert upstream.COMPARE.is_file()
    assert os.access(upstream.COMPARE, os.X_OK) or sys.platform == "win32"
