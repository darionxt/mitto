"""Tests of reading which files the source export holds, and of saving it for a release, from archives made here."""

import hashlib
import io
import json
import tarfile
from collections.abc import Mapping
from pathlib import Path

import pytest

from tools.release.source_export import ExportError, SourceExport, pinned_export, read_export, save_pinned_export

RELEASES = "https://example.test/mitto/releases/download/chromium-157.0.8103.39"


def archive(*names: str, links: tuple[str, ...] = (), contents: Mapping[str, bytes] | None = None) -> bytes:
    """Return a tar.xz that holds a file of each name, empty unless contents gives its bytes, and a symbolic link of
    each link."""
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:xz") as tar:
        for name in names:
            data = (contents or {}).get(name, b"")
            info = tarfile.TarInfo(name)
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
        for name in links:
            link = tarfile.TarInfo(name)
            link.type, link.linkname = tarfile.SYMTYPE, "elsewhere"
            tar.addfile(link)
    return buffer.getvalue()


def test_the_files_are_those_under_src_with_their_build() -> None:
    export = read_export(
        archive(
            "chromium-157.0.8103.39/README.md",
            "chromium-157.0.8103.39/export.json",
            "chromium-157.0.8103.39/patches/net-chrome-root-store-without-nss.patch",
            "chromium-157.0.8103.39/src/DEPS",
            "chromium-157.0.8103.39/src/net/http/partial_data.cc",
            links=("chromium-157.0.8103.39/src/third_party/llvm-libc/src/shared",),
        )
    )

    assert export == SourceExport(
        build="157.0.8103.39",
        files=frozenset({"DEPS", "net/http/partial_data.cc", "third_party/llvm-libc/src/shared"}),
    )


@pytest.mark.parametrize(
    "body",
    [
        b"not an archive",
        archive("chromium-157.0.8103.39/src/DEPS"),
        archive("mitto-157/export.json", "mitto-157/src/DEPS"),
        archive("chromium-157.0.8103.39/export.json", "chromium-157.0.8103.38/src/DEPS"),
        archive("chromium-157.0.8103.39/export.json"),
    ],
)
def test_an_archive_that_is_not_a_source_export_is_an_error(body: bytes) -> None:
    with pytest.raises(ExportError):
        read_export(body)


def test_the_pinned_export_is_downloaded_from_its_pin_and_checked(tmp_path: Path) -> None:
    body = archive("chromium-157.0.8103.39/export.json", "chromium-157.0.8103.39/src/DEPS")
    pin = tmp_path / "source_export.json"
    pin.write_text(
        json.dumps({"url": "https://example.test/export.tar.xz", "sha256": hashlib.sha256(body).hexdigest()})
    )
    asked: list[str] = []

    def fetch(url: str) -> bytes:
        asked.append(url)
        return body

    assert pinned_export(fetch, pin).files == {"DEPS"}
    assert asked == ["https://example.test/export.tar.xz"]


def test_a_download_that_is_not_the_pinned_archive_is_an_error(tmp_path: Path) -> None:
    pin = tmp_path / "source_export.json"
    pin.write_text(json.dumps({"url": "https://example.test/export.tar.xz", "sha256": "0" * 64}))

    with pytest.raises(ExportError, match="not 0000"):
        pinned_export(lambda _url: archive("chromium-157.0.8103.39/export.json"), pin)


def export_of(build: str, manifest: bytes | None = None) -> bytes:
    """Return the archive of an export of a build, whose export.json names that build unless manifest is given."""
    if manifest is None:
        manifest = json.dumps({"chromium_tag": build}).encode()
    root = f"chromium-{build}"
    return archive(f"{root}/export.json", f"{root}/src/DEPS", contents={f"{root}/export.json": manifest})


def pinned(tmp_path: Path, body: bytes, name: str = "mitto-chromium-157.0.8103.39-5.tar.xz") -> Path:
    """Write a pin of this archive, at a URL that ends in this name, and return the pin's path."""
    pin = tmp_path / "source_export.json"
    pin.write_text(json.dumps({"url": f"{RELEASES}/{name}", "sha256": hashlib.sha256(body).hexdigest()}))
    return pin


def test_the_pinned_export_is_saved_for_the_release_under_the_name_of_its_asset(tmp_path: Path) -> None:
    body = export_of("157.0.8103.39")
    asked: list[str] = []

    def fetch(url: str) -> bytes:
        asked.append(url)
        return body

    path = save_pinned_export(fetch, tmp_path / "assets", "157.0.8103.39", pinned(tmp_path, body))

    assert path == tmp_path / "assets" / "mitto-chromium-157.0.8103.39-5.tar.xz"
    assert path.read_bytes() == body
    assert asked == [f"{RELEASES}/mitto-chromium-157.0.8103.39-5.tar.xz"]


def test_the_first_export_of_a_build_is_saved_too(tmp_path: Path) -> None:
    body = export_of("157.0.8103.39")
    pin = pinned(tmp_path, body, "mitto-chromium-157.0.8103.39.tar.xz")

    path = save_pinned_export(lambda _url: body, tmp_path / "assets", "157.0.8103.39", pin)

    assert path.name == "mitto-chromium-157.0.8103.39.tar.xz"


def test_a_download_that_is_not_the_pinned_archive_is_not_saved(tmp_path: Path) -> None:
    body = export_of("157.0.8103.39")
    pin = pinned(tmp_path, body)

    with pytest.raises(ExportError, match="has SHA-256"):
        save_pinned_export(lambda _url: body + b"\0", tmp_path / "assets", "157.0.8103.39", pin)
    assert not (tmp_path / "assets").exists()


def test_an_export_of_another_build_than_the_engine_s_is_not_saved(tmp_path: Path) -> None:
    body = export_of("157.0.8103.38")
    pin = pinned(tmp_path, body, "mitto-chromium-157.0.8103.38.tar.xz")

    with pytest.raises(ExportError, match=r"an export of Chromium 157\.0\.8103\.38, and the engine is built from"):
        save_pinned_export(lambda _url: body, tmp_path / "assets", "157.0.8103.39", pin)
    assert not (tmp_path / "assets").exists()


@pytest.mark.parametrize(
    ("manifest", "named"),
    [
        (b'{"chromium_tag": "157.0.8103.38"}', r"names Chromium 157\.0\.8103\.38, not 157\.0\.8103\.39"),
        (b"", "names no build of Chromium"),
        (b'\xef\xbb\xbf{"chromium_tag": "157.0.8103.39"}', "names no build of Chromium"),
        (b"[]", "names no build of Chromium"),
        (b'{"chromium_tag": 157}', "names no build of Chromium"),
    ],
)
def test_an_export_whose_export_json_names_another_build_is_not_saved(
    tmp_path: Path, manifest: bytes, named: str
) -> None:
    body = export_of("157.0.8103.39", manifest)

    with pytest.raises(ExportError, match=rf"the export\.json of {RELEASES}/\S+ {named}"):
        save_pinned_export(lambda _url: body, tmp_path / "assets", "157.0.8103.39", pinned(tmp_path, body))
    assert not (tmp_path / "assets").exists()


@pytest.mark.parametrize(
    "name", ["export.tar.xz", "mitto-chromium-157.0.8103.38.tar.xz", "mitto-chromium-157.0.8103.39-a.tar.xz", ""]
)
def test_a_pin_whose_url_does_not_name_an_export_of_the_build_is_not_saved(tmp_path: Path, name: str) -> None:
    body = export_of("157.0.8103.39")
    pin = pinned(tmp_path, body, name)

    with pytest.raises(ExportError, match=r"does not end in mitto-chromium-157\.0\.8103\.39\.tar\.xz or"):
        save_pinned_export(lambda _url: body, tmp_path / "assets", "157.0.8103.39", pin)
    assert not (tmp_path / "assets").exists()
