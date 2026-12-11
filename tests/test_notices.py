"""Tests of the script that writes THIRD_PARTY_NOTICES, none of which need Chromium.

They build small source trees, build graphs and ported files of their own. The test that a wheel holds the notice of
every project its library and its Page program link is in test_wheel.py, because it needs a wheel of the real native
core. The test that THIRD_PARTY_NOTICES holds every notice of a ported file, other than The Chromium Authors', is here.
"""

import difflib
import tomllib
from pathlib import Path, PurePosixPath
from typing import Any

import pytest

from tools import upstream_notices
from tools.upstream_notices import Notice
from tools.workspace import export, notices, upstream

REPOSITORY = Path(__file__).parents[1]

LINUX = export.LINUX.name
MAC = export.MAC.name
WINDOWS = export.WINDOWS.name


def write(root: Path, path: str, content: str = "") -> Path:
    file = root / path
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(content)
    return file


def target(kind: str, deps: list[str] | None = None, sources: list[str] | None = None) -> dict[str, Any]:
    return {"type": kind, "deps": deps or [], "sources": sources or []}


def entry(
    name: str,
    hosts: set[str],
    body: str = "Licence file: //LICENSE\n\ntext\n",
    directory: str = "",
    binary: str = notices.LIBRARY,
) -> notices.Entry:
    return notices.Entry(name, directory or f"//third_party/{name}", frozenset((binary, host) for host in hosts), body)


def test_the_library_links_code_and_groups_but_not_build_tools() -> None:
    graph = {
        notices.ROOT_TARGET: target("shared_library", ["//net:net", "//base:group"]),
        "//net:net": target(
            "static_library", ["//third_party/zlib:zlib", "//net:generate", "//third_party/rust/serde/v1:lib"]
        ),
        "//base:group": target("group", ["//base:base"]),
        "//base:base": target("source_set"),
        "//third_party/zlib:zlib": target("source_set"),
        "//third_party/rust/serde/v1:lib": target("rust_library", ["//third_party/rust/serde_derive/v1:lib"]),
        # A code generator runs during the build, and so does a Rust procedural macro.
        "//net:generate": target("action", ["//net/tools:generator"]),
        "//net/tools:generator": target("executable", ["//third_party/protobuf:protoc_lib"]),
        "//third_party/protobuf:protoc_lib": target("static_library"),
        "//third_party/rust/serde_derive/v1:lib": target("rust_proc_macro", ["//third_party/rust/syn/v2:lib"]),
        "//third_party/rust/syn/v2:lib": target("rust_library"),
    }

    assert notices.linked_targets(graph) == [
        "//base:base",
        "//base:group",
        notices.ROOT_TARGET,
        "//net:net",
        "//third_party/rust/serde/v1:lib",
        "//third_party/zlib:zlib",
    ]


def test_a_graph_without_the_library_is_refused() -> None:
    with pytest.raises(notices.NoticesError, match="no //mitto:mitto_core"):
        notices.linked_targets({"//net:net": target("static_library")})


def test_the_page_program_links_from_its_own_target() -> None:
    page_program = notices.ROOT_TARGETS[notices.PAGE_PROGRAM]
    graph = {
        page_program: target("executable", ["//v8:v8_base", "//mitto:mitto_core"], ["//mitto/page/main.cc"]),
        "//v8:v8_base": target("static_library", sources=["//v8/src/api/api.cc"]),
        # A shared library is a binary of its own, with notices of its own.
        notices.ROOT_TARGET: target("shared_library", ["//net:net"]),
        "//net:net": target("static_library"),
    }

    assert notices.linked_targets(graph, page_program) == [page_program, "//v8:v8_base"]
    assert notices.linked_code_directories(graph, page_program) == {"v8/src/api"}


def test_code_lies_where_the_sources_of_a_target_are() -> None:
    sources = [
        "//third_party/libc++/src/src/string.cpp",
        "//third_party/libc++/src/include/string",
        "//out/mitto/gen/a.cc",
    ]

    assert notices.code_directories(
        "//buildtools/third_party/libc++:libc++", target("source_set", sources=sources)
    ) == {
        "third_party/libc++/src/src",
        "third_party/libc++/src/include",
    }


def test_generated_code_lies_where_its_target_is() -> None:
    sources = ["//out/mitto/gen/net/nqe/network_id_proto.pb.cc"]

    assert notices.code_directories("//net:net_nqe_proto", target("source_set", sources=sources)) == {"net"}


def test_a_rust_crate_lies_where_its_target_and_readme_are() -> None:
    sources = ["//third_party/rust/chromium_crates_io/vendor/serde-v1/src/lib.rs"]

    assert notices.code_directories("//third_party/rust/serde/v1:lib", target("rust_library", sources=sources)) == {
        "third_party/rust/serde/v1"
    }


def test_the_library_s_own_code_is_mitto_s() -> None:
    sources = ["//mitto/mitto_core.cc", "//mitto/include/mitto/mitto.h"]

    assert notices.code_directories(notices.ROOT_TARGET, target("shared_library", sources=sources)) == set()


def test_public_headers_count_and_absolute_paths_do_not() -> None:
    declared = {
        "type": "source_set",
        "public": ["//url/third_party/mozilla/url_parse.h"],
        "sources": ["/usr/include/a.h"],
    }

    assert notices.code_directories("//url:url", declared) == {"url/third_party/mozilla"}


@pytest.fixture
def tree(tmp_path: Path) -> Path:
    """A source tree with a project of each kind that the projects of a directory come from."""
    write(tmp_path, "LICENSE", "Chromium's licence")
    write(tmp_path, "third_party/boringssl/README.chromium", "Name: BoringSSL\nLicense File: src/LICENSE\n")
    write(tmp_path, "third_party/boringssl/src/LICENSE", "BoringSSL's licence")
    write(tmp_path, "third_party/boringssl/src/third_party/fiat/README.chromium", "Name: Fiat\n")
    write(tmp_path, "third_party/boringssl/src/third_party/fiat/LICENSE", "Fiat's licence")
    write(tmp_path, "third_party/protobuf/README.chromium", "Name: Protocol Buffers\n")
    write(tmp_path, "third_party/protobuf/LICENSE", "Protocol Buffers' licence")
    write(tmp_path, "third_party/protobuf/third_party/utf8_range/LICENSE", "utf8_range's licence")
    write(tmp_path, "third_party/perfetto/README.chromium", "Name: Perfetto\n")
    write(tmp_path, "third_party/perfetto/LICENSE", "Perfetto's licence")
    write(tmp_path, "third_party/perfetto/protos/third_party/android/BUILD.gn")
    write(tmp_path, "third_party/rust/serde/v1/README.chromium", "Name: serde\n")
    write(tmp_path, "v8/LICENSE", "V8's licence")
    write(tmp_path, "v8/LICENSE.strongtalk", "Strongtalk's licence")
    write(tmp_path, "v8/LICENSE.fdlibm", "fdlibm's licence")
    write(tmp_path, "v8/third_party/v8/builtins/LICENSE", "Python's licence")
    write(
        tmp_path,
        "v8/third_party/v8/builtins/array-sort.tq",
        "// Copyright (c) 2001, 2002,\n// 2026 Python Software Foundation; All Rights Reserved\n\n// A merge sort,\n"
        "//\n//   ported from Python.\n\n#include 'sort.h'\n// Not part of the notice.\n",
    )
    write(tmp_path, "v8/third_party/siphash/README.chromium", "Name: siphash\n")
    write(tmp_path, "v8/third_party/siphash/LICENSE", "siphash's licence")
    library = f"{notices.RUST_LIBRARY}"
    write(tmp_path, f"{library}/core/src/lib.rs")
    write(tmp_path, f"{library}/vendor/hashbrown-0.17.1/LICENSE-MIT", "hashbrown's licence")
    write(tmp_path, f"{library}/vendor/hashbrown-0.17.1/src/lib.rs")
    write(tmp_path, f"{library}/compiler-builtins/LICENSE.txt", "compiler-builtins' licence")
    write(tmp_path, f"{library}/compiler-builtins/compiler-builtins/src/lib.rs")
    return tmp_path


@pytest.mark.parametrize(
    ("directory", "project"),
    [
        ("net/http", ""),
        ("third_party/boringssl/src/crypto", "third_party/boringssl"),
        # A project inside another counts on its own.
        ("third_party/boringssl/src/third_party/fiat", "third_party/boringssl/src/third_party/fiat"),
        ("third_party/rust/serde/v1", "third_party/rust/serde/v1"),
        # One without a README.chromium is where its licence is.
        ("third_party/protobuf/third_party/utf8_range", "third_party/protobuf/third_party/utf8_range"),
        # One with neither belongs to the project around it.
        ("third_party/perfetto/protos/third_party/android/connectivity", "third_party/perfetto"),
        ("buildtools/third_party/libc++", ""),
        # V8 is no third-party project by its directory, but a special case.
        ("v8/src/api", "v8"),
        ("v8/third_party/siphash", "v8/third_party/siphash"),
        ("v8/src/third_party/valgrind", "v8"),
        (f"{notices.RUST_LIBRARY}/core/src", notices.RUST_LIBRARY),
        (f"{notices.RUST_LIBRARY}/vendor/hashbrown-0.17.1/src", f"{notices.RUST_LIBRARY}/vendor/hashbrown-0.17.1"),
        (
            f"{notices.RUST_LIBRARY}/compiler-builtins/compiler-builtins/src",
            f"{notices.RUST_LIBRARY}/compiler-builtins",
        ),
    ],
)
def test_a_directory_belongs_to_the_nearest_project(tree: Path, directory: str, project: str) -> None:
    assert notices.project_of(tree, directory) == project


def test_a_readme_names_each_dependency_and_its_licence_files(tmp_path: Path) -> None:
    readme = """\
Name: zlib
URL: https://zlib.net
License: Zlib
License File: LICENSE, //third_party/zlib/contrib/LICENSE, missing
Shipped: yes
Description: not a field that the notices use
-------------------- DEPENDENCY DIVIDER --------------------
Name: tests only
License File: LICENSE
Shipped: no
-------------------- DEPENDENCY DIVIDER --------------------
Name: old style
License File: NOT_SHIPPED
-------------------- DEPENDENCY DIVIDER --------------------
Name: no licence file named
"""
    write(tmp_path, "third_party/zlib/README.chromium", readme)
    write(tmp_path, "third_party/zlib/LICENSE")
    write(tmp_path, "third_party/zlib/contrib/LICENSE")

    assert notices.dependencies_of(tmp_path, "third_party/zlib") == [
        notices.Dependency(
            "zlib", "https://zlib.net", "Zlib", ("//third_party/zlib/LICENSE", "//third_party/zlib/contrib/LICENSE")
        ),
        notices.Dependency("no licence file named", "", "", ("//third_party/zlib/LICENSE",)),
    ]


def test_copying_is_the_licence_when_a_readme_names_none_that_exists(tmp_path: Path) -> None:
    write(tmp_path, "base/third_party/cityhash/README.chromium", "Name: CityHash\nLicense File: LICENSE\n")
    write(tmp_path, "base/third_party/cityhash/COPYING")

    (dependency,) = notices.dependencies_of(tmp_path, "base/third_party/cityhash")

    assert dependency.licence_files == ("//base/third_party/cityhash/COPYING",)


def test_a_linked_project_without_a_licence_file_stops_the_notices(tmp_path: Path) -> None:
    write(tmp_path, "third_party/zstd/README.chromium", "Name: Zstandard\nLicense File: src/LICENSE\n")

    with pytest.raises(notices.NoticesError, match=r"Zstandard in //third_party/zstd names no licence file"):
        notices.dependencies_of(tmp_path, "third_party/zstd")


def test_v8_s_code_carries_the_licences_of_the_code_it_comes_from(tree: Path) -> None:
    assert [(dependency.name, dependency.licence_files) for dependency in notices.dependencies_of(tree, "v8")] == [
        ("V8 JavaScript Engine", ("//v8/LICENSE",)),
        ("Strongtalk", ("//v8/LICENSE.strongtalk",)),
        ("fdlibm", ("//v8/LICENSE.fdlibm",)),
        ("Python's list sort, in V8's Array.prototype.sort", ("//v8/third_party/v8/builtins/LICENSE",)),
    ]


def test_an_entry_keeps_the_notice_of_the_file_that_ports_its_code(tree: Path) -> None:
    sort = notices.dependencies_of(tree, "v8")[-1]

    assert notices.entry_body(tree, sort) == (
        "URL: https://www.python.org/\nLicence: PSF-2.0\n\n"
        "Notice in //v8/third_party/v8/builtins/array-sort.tq:\n\n"
        "Copyright (c) 2001, 2002,\n2026 Python Software Foundation; All Rights Reserved\n\n"
        "A merge sort,\n\n  ported from Python.\n\n"
        "Licence file: //v8/third_party/v8/builtins/LICENSE\n\nPython's licence\n"
    )


def test_a_file_named_for_its_copyright_must_start_with_one(tree: Path) -> None:
    write(tree, "v8/third_party/v8/builtins/array-sort.tq", "// A merge sort.\n")

    with pytest.raises(notices.NoticesError, match="does not start with a copyright line"):
        notices.entry_body(tree, notices.dependencies_of(tree, "v8")[-1])


def test_a_missing_licence_of_a_special_case_stops_the_notices(tmp_path: Path) -> None:
    with pytest.raises(notices.NoticesError, match="The Rust Standard Library"):
        notices.dependencies_of(tmp_path, notices.RUST_LIBRARY)


def test_shipped_in_chromium_says_more_than_shipped(tmp_path: Path) -> None:
    write(tmp_path, "third_party/a/README.chromium", "Name: a\nShipped: yes\nShipped in Chromium: no\n")

    assert notices.dependencies_of(tmp_path, "third_party/a") == []


def test_a_project_with_neither_a_readme_nor_a_licence_stops_the_notices(tmp_path: Path) -> None:
    (tmp_path / "third_party/a").mkdir(parents=True)

    with pytest.raises(notices.NoticesError, match=r"neither a README\.chromium nor a licence file"):
        notices.dependencies_of(tmp_path, "third_party/a")


def test_a_readme_that_names_a_field_twice_is_refused() -> None:
    with pytest.raises(notices.NoticesError, match="'name' twice"):
        notices.parse_readme("Name: a\nName: b\n")


def test_a_project_without_a_readme_is_named_after_its_directory(tree: Path) -> None:
    assert notices.dependencies_of(tree, "third_party/protobuf/third_party/utf8_range") == [
        notices.Dependency("utf8_range", "", "", ("//third_party/protobuf/third_party/utf8_range/LICENSE",))
    ]


def test_this_host_s_entries_come_from_what_the_library_links(tree: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    graph = {
        notices.ROOT_TARGET: target("shared_library", ["//net:net"], ["//mitto/mitto_core.cc"]),
        "//net:net": target("static_library", ["//third_party/boringssl:boringssl"], ["//net/http/http_cache.cc"]),
        "//third_party/boringssl:boringssl": target("source_set", sources=["//third_party/boringssl/src/ssl/ssl.cc"]),
    }

    def describe(src: Path, build_dir: Path) -> dict[str, Any]:
        assert (src, build_dir) == (tree, tree / "out/mitto")
        return graph

    monkeypatch.setattr(notices, "describe", describe)

    entries = notices.host_entries(tree, tree / "out/mitto")

    host = export.current_host().name
    assert sorted(entries, key=lambda entry: entry.name) == [
        notices.Entry(
            "BoringSSL",
            "//third_party/boringssl",
            frozenset({(notices.LIBRARY, host)}),
            "\nLicence file: //third_party/boringssl/src/LICENSE\n\nBoringSSL's licence\n",
        ),
        notices.Entry(
            "The Chromium Project",
            "//",
            frozenset({(notices.LIBRARY, host)}),
            "URL: https://www.chromium.org\nLicence: BSD-3-Clause\n\nLicence file: //LICENSE\n\nChromium's licence\n",
        ),
    ]


def test_the_page_program_s_entries_come_from_what_it_links(tree: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    graph = {
        notices.ROOT_TARGETS[notices.PAGE_PROGRAM]: target("executable", ["//v8:v8"], ["//mitto/page/main.cc"]),
        "//v8:v8": target("static_library", sources=["//v8/src/api/api.cc"]),
    }

    def describe(src: Path, build_dir: Path) -> dict[str, Any]:
        assert (src, build_dir) == (tree, tree / "out/runtime")
        return graph

    monkeypatch.setattr(notices, "describe", describe)

    entries = notices.host_entries(tree, tree / "out/runtime", notices.PAGE_PROGRAM)

    part = (notices.PAGE_PROGRAM, export.current_host().name)
    assert sorted((entry.name, entry.directory, entry.parts) for entry in entries) == [
        ("Python's list sort, in V8's Array.prototype.sort", "//v8", frozenset({part})),
        ("Strongtalk", "//v8", frozenset({part})),
        ("V8 JavaScript Engine", "//v8", frozenset({part})),
        ("fdlibm", "//v8", frozenset({part})),
    ]


def test_a_licence_text_has_unix_line_ends_and_no_trailing_space(tmp_path: Path) -> None:
    file = tmp_path / "LICENSE"
    file.write_bytes(b"\r\nCopyright \xa9 2026  \r\n\r\nPermission\t\x0c\r\n\n")

    assert notices.licence_text(file) == "Copyright � 2026\n\nPermission"


def test_a_licence_text_with_the_line_between_entries_is_refused(tmp_path: Path) -> None:
    file = write(tmp_path, "LICENSE", f"a\n{notices.SEPARATOR}\nb\n")

    with pytest.raises(notices.NoticesError, match="separates two entries"):
        notices.licence_text(file)


def test_notices_read_back_as_they_were_written() -> None:
    entries = [
        entry("zlib", {LINUX, MAC, WINDOWS}),
        entry("Abseil", {MAC}, "URL: https://abseil.io\n\nLicence file: //third_party/abseil-cpp/LICENSE\n\na\n\nb\n"),
        entry("The Chromium Project", {LINUX, MAC}, directory="//"),
        notices.Entry("V8", "//v8", frozenset({(notices.PAGE_PROGRAM, LINUX), (notices.PAGE_PROGRAM, WINDOWS)}), "a\n"),
        notices.Entry(
            "zstd", "//third_party/zstd", frozenset({(notices.LIBRARY, MAC), (notices.PAGE_PROGRAM, MAC)}), "b\n"
        ),
    ]
    ported = f"{notices.SEPARATOR}\n{notices.PORTED_HEADER}\n{notices.SEPARATOR}\nFiles:\n  native/a.cc\n"

    text = notices.render(entries, ported)

    assert notices.parse(text) == [entries[2], entries[1], entries[3], entries[0], entries[4]]
    assert notices.ported_part(text) == ported
    assert notices.ported_part(notices.render(entries)) == ""
    assert text.startswith(notices.HEADER + "\n" + notices.SEPARATOR + "\nName: The Chromium Project\n")
    assert "\nLibrary on: Linux x86_64, macOS arm64\n" in text
    assert "\nLibrary on: Linux x86_64, macOS arm64, Windows x64\n" in text
    assert "\nDirectory: //v8\nPage program on: Linux x86_64, Windows x64\na\n" in text
    assert "\nLibrary on: macOS arm64\nPage program on: macOS arm64\nb\n" in text


def test_text_that_render_did_not_write_is_refused() -> None:
    with pytest.raises(notices.NoticesError, match="header"):
        notices.parse("Some other notices\n")
    with pytest.raises(notices.NoticesError, match="names a Host"):
        notices.parse(f"{notices.HEADER}\n{notices.SEPARATOR}\nName: a\nDirectory: //a\nLibrary on: FreeBSD\n")
    with pytest.raises(notices.NoticesError, match="names no binary"):
        notices.parse(f"{notices.HEADER}\n{notices.SEPARATOR}\nName: a\nDirectory: //a\nLinked on: Linux x86_64\n")


def test_a_part_replaces_only_that_binary_s_entries_on_that_host() -> None:
    entries = [
        entry("both", {LINUX, MAC}),
        entry("linux only", {LINUX}),
        entry("mac only", {MAC}),
        entry("changed", {LINUX, MAC}),
    ]
    fresh = [
        entry("both", {MAC}),
        entry("new", {MAC}),
        entry("linux only", {MAC}),
        entry("changed", {MAC}, "new text\n"),
    ]

    merged = notices.merge(entries, (notices.LIBRARY, MAC), fresh)

    assert sorted(merged, key=lambda entry: entry.name) == [
        entry("both", {LINUX, MAC}),
        entry("changed", {LINUX, MAC}, "new text\n"),
        entry("linux only", {LINUX, MAC}),
        entry("new", {MAC}),
    ]


def test_the_page_program_s_part_leaves_the_library_s_alone() -> None:
    entries = [entry("zlib", {LINUX, MAC}), entry("old", {MAC}, binary=notices.PAGE_PROGRAM)]
    fresh = [entry("zlib", {MAC}, binary=notices.PAGE_PROGRAM), entry("V8", {MAC}, binary=notices.PAGE_PROGRAM)]

    merged = notices.merge(entries, (notices.PAGE_PROGRAM, MAC), fresh)

    assert sorted((item.name, sorted(item.parts)) for item in merged) == [
        ("V8", [(notices.PAGE_PROGRAM, MAC)]),
        ("zlib", [(notices.PAGE_PROGRAM, MAC), (notices.LIBRARY, LINUX), (notices.LIBRARY, MAC)]),
    ]


def test_differences_name_each_project_that_a_host_s_notices_get_wrong() -> None:
    entries = [entry("stale", {MAC}), entry("other host", {LINUX}), entry("changed", {MAC}), entry("same", {MAC})]
    fresh = [entry("other host", {MAC}), entry("changed", {MAC}, "new text\n"), entry("same", {MAC})]

    part = (notices.LIBRARY, MAC)
    assert notices.differences(entries, part, fresh) == [
        "no notice for other host (//third_party/other host), which the library links on macOS arm64",
        "stale (//third_party/stale) is not linked into the library on macOS arm64, but its entry says so",
        "the notice for changed (//third_party/changed) differs from its licence files",
    ]
    assert notices.differences(notices.merge(entries, part, fresh), part, fresh) == []
    page = [entry("V8", {MAC}, binary=notices.PAGE_PROGRAM)]
    assert notices.differences(entries, (notices.PAGE_PROGRAM, MAC), page) == [
        "no notice for V8 (//third_party/V8), which the Page program links on macOS arm64"
    ]


def test_a_part_is_for_one_binary_on_one_host() -> None:
    assert notices.part_of([entry("a", {LINUX}), entry("b", {LINUX})]) == (notices.LIBRARY, LINUX)
    with pytest.raises(notices.NoticesError, match="one Host"):
        notices.part_of([entry("a", {LINUX}), entry("b", {MAC})])
    with pytest.raises(notices.NoticesError, match="one Host"):
        notices.part_of([entry("a", {LINUX, MAC})])
    with pytest.raises(notices.NoticesError, match="one binary"):
        notices.part_of([entry("a", {LINUX}), entry("b", {LINUX}, binary=notices.PAGE_PROGRAM)])


def test_the_notices_are_as_the_script_writes_them_and_go_into_each_wheel() -> None:
    text = notices.NOTICES_FILE.read_text(encoding="utf-8")
    entries = notices.parse(text)
    project = tomllib.loads((REPOSITORY / "pyproject.toml").read_text())["project"]

    assert notices.render(entries, notices.ported_part(text)) == text
    assert entries[0].name == "The Chromium Project"
    assert {part for entry in entries for part in entry.parts} == {
        (binary, host) for binary in notices.ROOT_TARGETS for host in notices.HOST_NAMES
    }
    assert sorted(project["license-files"]) == sorted(
        ["LICENSE", "MACHINE_TABLE_NOTICE", "TIME_ZONES_NOTICE", notices.NOTICES_FILE.name]
    )


# The notices of ported code.

APPLE = Notice(
    ("Copyright (C) 2010 Apple Inc. All rights reserved.",),
    (
        "Redistribution and use in source and binary forms, with or without",
        "modification, are permitted provided that the following conditions",
        "are met:",
        "1. Redistributions of source code must retain the above copyright",
        "   notice, this list of conditions and the following disclaimer.",
        "",
        "THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY EXPRESS OR",
        "IMPLIED WARRANTIES ARE DISCLAIMED, EVEN IF ADVISED OF THE POSSIBILITY OF",
        "SUCH DAMAGE.",
    ),
)

LGPL = Notice(
    ("Copyright (C) 1999 Lars Knoll (knoll@kde.org)",),
    (
        "This library is free software; you can redistribute it and/or",
        "modify it under the terms of the GNU Library General Public",
        "License as published by the Free Software Foundation; either",
        "version 2 of the License, or (at your option) any later version.",
        "",
        "You should have received a copy of the GNU Library General Public License",
        "along with this library; see the file COPYING.LIB.  If not, write to",
        "the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,",
        "Boston, MA 02110-1301, USA.",
    ),
)

LGPL_FILE = "third_party/blink/renderer/core/LICENSE-LGPL-2"
LGPL_TEXT = ("GNU LIBRARY GENERAL", "", "PUBLIC")

# A notice that offers its code under any of three licences, the LGPL 2.1 among them, as some of Chromium's files have.
TRI_LICENCE = Notice(
    (),
    (
        "***** BEGIN LICENSE BLOCK *****",
        "Version: MPL 1.1/GPL 2.0/LGPL 2.1",
        "",
        "The contents of this file are subject to the Mozilla Public License Version",
        '1.1 (the "License").',
        "",
        "The Original Code is mozilla.org code.",
        "",
        "Portions created by the Initial Developer are Copyright (C) 2006",
        "the Initial Developer. All Rights Reserved.",
        "",
        "Alternatively, the contents of this file may be used under the terms of",
        'either the GNU General Public License Version 2 or later (the "GPL"), or',
        'the GNU Lesser General Public License Version 2.1 or later (the "LGPL").',
        "",
        "***** END LICENSE BLOCK *****",
    ),
)

GPL = Notice(
    ("Copyright (C) 2006 Free Software Foundation, Inc.",),
    (
        "This program is free software; you can redistribute it and/or modify",
        "it under the terms of the GNU General Public License as published by",
        "the Free Software Foundation; either version 3 of the License, or",
        "(at your option) any later version.",
    ),
)

SOURCE = "https://example.com/mitto"
EXPORT_URL = "https://example.com/mitto/releases/download/chromium-1.0.0.1/mitto-chromium-1.0.0.1-2.tar.xz"
EXPORT_SHA256 = "0123456789abcdef" * 4


def chromium_notice(holder: str = "The Chromium Authors") -> Notice:
    return Notice(
        (f"Copyright 2014 {holder}",),
        (
            "Use of this source code is governed by a BSD-style license that can be",
            "found in the LICENSE file of Chromium's source tree.",
        ),
    )


def ported(root: Path, path: str, *found: Notice) -> upstream.PortFile:
    """Writes a ported file that starts with these notices, and returns it as tools/workspace/upstream.py reads it."""
    write(root, path, upstream_notices.with_notices(f"// Upstream: {path}\n", PurePosixPath(path).suffix, found))
    return upstream.PortFile(path=PurePosixPath(path), says_ported=False, upstream=(path,), malformed=())


def record(licences: dict[str, tuple[str, ...]] | None = None) -> upstream_notices.Record:
    return upstream_notices.Record("1", {}, licences or {})


def with_source(root: Path, url: str = EXPORT_URL, sha256: str = EXPORT_SHA256) -> Path:
    """Writes what the notices say the source of the code under the LGPL is from: the repository's URL in
    pyproject.toml and the pin of the source export."""
    write(root, "pyproject.toml", f'[project]\nname = "mitto"\n\n[project.urls]\nSource = "{SOURCE}"\n')
    write(root, "tools/workspace/source_export.json", f'{{"url": "{url}", "sha256": "{sha256}"}}\n')
    return root


def test_ported_files_share_the_entry_of_their_licence(tmp_path: Path) -> None:
    other = Notice(("Copyright (C) 2012 Apple Inc.",), APPLE.text)
    files = [ported(tmp_path, "native/a.cc", chromium_notice(), APPLE), ported(tmp_path, "native/b.h", other)]

    text = notices.ported_notices(record(), files, tmp_path)

    assert text == (
        f"{notices.SEPARATOR}\n{notices.PORTED_HEADER}\n{notices.SEPARATOR}\n"
        "Files:\n  native/a.cc\n  native/b.h\n\n"
        "Copyright (C) 2010 Apple Inc. All rights reserved.\nCopyright (C) 2012 Apple Inc.\n\n"
        + "\n".join(APPLE.text)
        + "\n"
    )


def test_the_chromium_authors_notices_are_the_chromium_project_s_entry(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", chromium_notice())]

    assert notices.ported_notices(record(), files, tmp_path) == f"{notices.SEPARATOR}\n{notices.PORTED_HEADER}"


def test_another_holder_under_chromium_s_licence_has_an_entry(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", chromium_notice("Google Inc."))]

    assert "\nFiles:\n  native/a.cc\n\nCopyright 2014 Google Inc.\n\nUse of this source code" in notices.ported_notices(
        record(), files, tmp_path
    )


def test_a_licence_that_a_notice_names_follows_in_full(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL)]

    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path))

    assert f"\nFiles:\n  native/a.cc\nLicence texts:\n  //{LGPL_FILE}\n\nCopyright (C) 1999 Lars Knoll" in text
    assert f"\n{notices.SEPARATOR}\nLicence file: //{LGPL_FILE}\n\nGNU LIBRARY GENERAL\n\nPUBLIC\n" in text


def test_a_licence_that_the_record_lacks_stops_the_notices(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL)]

    with pytest.raises(notices.NoticesError, match=f"lacks the text of {LGPL_FILE}, which a notice names"):
        notices.ported_notices(record(), files, tmp_path)


def test_a_new_notice_of_a_ported_file_changes_the_notices(tmp_path: Path) -> None:
    # So the test below fails for a port whose notice THIRD_PARTY_NOTICES does not hold.
    files = [ported(tmp_path, "native/a.cc", APPLE)]
    before = notices.ported_notices(record(), files, tmp_path)
    files.append(ported(tmp_path, "native/b.cc", Notice(("Copyright (C) 2015 Igalia S.L.",), APPLE.text)))

    after = notices.ported_notices(record(), files, tmp_path)

    assert after != before
    assert "\nCopyright (C) 2015 Igalia S.L.\n" in after
    assert "\n  native/b.cc\n" in after


@pytest.mark.parametrize(
    ("notice", "lgpl"),
    [(LGPL, True), (TRI_LICENCE, True), (APPLE, False), (GPL, False), (chromium_notice(), False)],
)
def test_a_notice_of_the_lgpl_is_one_that_offers_it(notice: Notice, lgpl: bool) -> None:
    assert notices.under_lgpl(notice) is lgpl


def test_the_files_under_the_lgpl_come_last_with_where_their_source_is(tmp_path: Path) -> None:
    files = [
        ported(tmp_path, "native/c.h", LGPL),
        ported(tmp_path, "native/a.cc", APPLE, LGPL),
        ported(tmp_path, "native/b.h", APPLE),
    ]

    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path))

    assert text.endswith(
        f"\n{notices.SEPARATOR}\nLicence file: //{LGPL_FILE}\n\nGNU LIBRARY GENERAL\n\nPUBLIC\n\n{notices.SEPARATOR}\n"
        f"{notices.LGPL_TITLE}\n\n"
        "The files below, of the library and of the Page program, carry a notice of the\n"
        "GNU Library General Public License or of the GNU Lesser General Public License,\n"
        "whose texts are above. Some of those notices also offer the code under other\n"
        "licences, which they name.\n\n"
        "Files:\n  native/a.cc\n  native/c.h\n\n"
        "For a version X.Y.Z of mitto, the complete source of its library and of its Page\n"
        "program is in two parts:\n\n"
        f"- the tag vX.Y.Z of {SOURCE}, which holds mitto's own code,\n"
        "  these files among it, and the scripts that build the two;\n"
        "- the source export of Chromium that tools/workspace/source_export.json names at\n"
        "  that tag, which holds the files of Chromium that the build reads. For the\n"
        "  version that this file comes with, these are its URL and its SHA-256:\n"
        f"  {EXPORT_URL}\n"
        f"  {EXPORT_SHA256}\n\n"
        "The GitHub release of mitto X.Y.Z,\n"
        f"{SOURCE}/releases/tag/vX.Y.Z, carries that source export beside\n"
        "the wheels. docs/building.md at the tag says how to build the library and the\n"
        "Page program from the two parts, so that whoever has them can change these files\n"
        "and build the two again.\n\n"
        "Written offer: for at least three years after mitto X.Y.Z is published, mitto's\n"
        "maintainers will give anyone who has a wheel of it a copy of this complete\n"
        "source, for no more than what it costs to make and send the copy. Ask for it in\n"
        f"an issue at {SOURCE}/issues.\n"
    )


def test_the_notices_name_the_pinned_source_export(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL)]
    other = f"https://example.com/elsewhere/{PurePosixPath(EXPORT_URL).name}"

    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path, other, "f" * 64))

    assert f"\n  {other}\n  {'f' * 64}\n" in text


def test_the_source_of_the_lgpl_s_code_needs_the_repository_and_the_pin(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL)]

    with pytest.raises(notices.NoticesError, match="the pin of the source export cannot be read"):
        notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, tmp_path)


def test_a_file_under_the_lgpl_that_the_notices_do_not_list_is_named(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL), ported(tmp_path, "native/b.cc", APPLE)]
    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path))
    files += [ported(tmp_path, "native/c.cc", LGPL)]
    ported(tmp_path, "native/b.cc", APPLE, LGPL)

    assert notices.lgpl_problems(text, files, tmp_path) == [
        "native/b.cc carries a notice of the LGPL, but the notices do not list it",
        "native/c.cc carries a notice of the LGPL, but the notices do not list it",
    ]
    fresh = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, tmp_path)
    assert notices.lgpl_problems(fresh, files, tmp_path) == []


def test_a_listed_file_without_a_notice_of_the_lgpl_is_named(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL), ported(tmp_path, "native/b.cc", LGPL)]
    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path))
    ported(tmp_path, "native/b.cc", APPLE)

    assert notices.lgpl_problems(text, files, tmp_path) == [
        "native/b.cc is listed under the LGPL, but carries no notice of it"
    ]


def test_notices_of_another_source_export_than_the_pinned_one_are_named(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", LGPL)]
    text = notices.ported_notices(record({LGPL_FILE: LGPL_TEXT}), files, with_source(tmp_path))
    url = EXPORT_URL.replace("-2.tar.xz", "-3.tar.xz")
    with_source(tmp_path, url, "f" * 64)

    assert notices.lgpl_problems(text, files, tmp_path) == [
        f"the notices do not name {'f' * 64}, of the source export that tools/workspace/source_export.json pins",
        f"the notices do not name {url}, of the source export that tools/workspace/source_export.json pins",
    ]


def test_notices_without_the_part_on_the_lgpl_are_named_once_a_file_is_under_it(tmp_path: Path) -> None:
    files = [ported(tmp_path, "native/a.cc", APPLE)]
    text = notices.ported_notices(record(), files, with_source(tmp_path))

    assert notices.LGPL_TITLE not in text
    assert notices.lgpl_problems(text, files, tmp_path) == []
    assert notices.lgpl_problems(text, [*files, ported(tmp_path, "native/b.cc", LGPL)], tmp_path) == [
        f"the notices have no part '{notices.LGPL_TITLE}'"
    ]


def test_the_notices_list_every_file_under_the_lgpl_and_where_its_source_is() -> None:
    problems = notices.lgpl_problems(notices.NOTICES_FILE.read_text(encoding="utf-8"), upstream.port_files())

    assert problems == [], (
        f"{notices.NOTICES_FILE.name} does not list the files under the LGPL, or where their source is, as the ported "
        "files and tools/workspace/source_export.json have them; run `uv run python -m tools.workspace.notices ported`:"
        "\n" + "\n".join(problems)
    )


def test_the_notices_hold_every_notice_of_a_ported_file() -> None:
    text = notices.NOTICES_FILE.read_text(encoding="utf-8")
    record = upstream_notices.parse_record(upstream_notices.RECORD.read_text(encoding="utf-8"))

    fresh = notices.ported_notices(record, upstream.port_files())

    held = notices.ported_part(text)
    diff = "\n".join(list(difflib.unified_diff(held.splitlines(), fresh.splitlines(), lineterm="", n=1))[:40])
    assert held == fresh, (
        f"{notices.NOTICES_FILE.name} does not hold the notices of ported code as the ported files have them; run "
        f"`uv run python -m tools.workspace.notices ported`:\n{diff}"
    )
