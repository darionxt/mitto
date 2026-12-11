"""Which files of Chromium's tree the source export holds, from its archive. See docs/building.md.

The archive holds `chromium-<tag>/export.json` and every file under `chromium-<tag>/src/`, as
tools/workspace/export.py writes it.
"""

import hashlib
import io
import json
import lzma
import re
import tarfile
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from urllib.parse import urlsplit

from tools.release.web import Fetch

__all__ = [
    "PIN_PATH",
    "ExportError",
    "SourceExport",
    "asset_name",
    "pinned_export",
    "read_export",
    "save_pinned_export",
]

PIN_PATH = Path(__file__).resolve().parents[1] / "workspace" / "source_export.json"
"""Where the repository pins the export that CI and the release workflow build from."""


class ExportError(Exception):
    """The archive is not the source export, or not the one the pin names."""


@dataclass(frozen=True, slots=True)
class SourceExport:
    """What a source export holds.

    Attributes:
        build: The Chromium build it was made from, such as "157.0.8103.39".
        files: The path of each file it holds, from the top of Chromium's tree, such as "net/http/partial_data.cc".
    """

    build: str
    files: frozenset[str]


def read_export(archive: bytes) -> SourceExport:
    """Return what the archive of a source export holds.

    Raises:
        ExportError: The archive is not a source export.
    """
    return _read(archive)[0]


def pinned_export(fetch: Fetch, pin_path: Path = PIN_PATH) -> SourceExport:
    """Return what the export that the repository pins holds, downloaded from where the pin says.

    Raises:
        ExportError: The download is not the archive that the pin names by its SHA-256, or not a source export.
        WebError: The download failed.
    """
    return read_export(_pinned_archive(fetch, pin_path)[1])


def save_pinned_export(fetch: Fetch, directory: Path, engine_build: str, pin_path: Path = PIN_PATH) -> Path:
    """Save the archive of the export that the repository pins in a directory, under the name of its asset, for the
    GitHub release of a version, and return its path.

    With the version's tag, the archive is the complete source of the library and the Page program, which
    THIRD_PARTY_NOTICES says each release carries. So it must be the archive that the pin names by its SHA-256, and an
    export of the build that the engine is built from.

    Raises:
        ExportError: The download is not the archive that the pin names, not a source export, or an export of another
            build by its folder or its export.json, or the pin's URL does not end in the name of an export of that
            build.
        WebError: The download failed.
    """
    url, archive = _pinned_archive(fetch, pin_path)
    export, manifest = _read(archive)
    build = export.build
    if build != engine_build:
        raise ExportError(f"{url} is an export of Chromium {build}, and the engine is built from {engine_build}")
    if (tag := _named_build(manifest)) != build:
        named = f"Chromium {tag}" if tag else "no build of Chromium"
        raise ExportError(f"the export.json of {url} names {named}, not {build}")
    name = asset_name(url)
    if not re.fullmatch(rf"mitto-chromium-{re.escape(build)}(?:-[0-9]+)?\.tar\.xz", name):
        raise ExportError(f"{url} does not end in mitto-chromium-{build}.tar.xz or mitto-chromium-{build}-N.tar.xz")
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / name
    path.write_bytes(archive)
    return path


def asset_name(url: str) -> str:
    """Return the name of the file that a URL of a release's asset downloads, such as mitto-chromium-<build>.tar.xz."""
    return PurePosixPath(urlsplit(url).path).name


def _read(archive: bytes) -> tuple[SourceExport, bytes]:
    """Return what the archive of a source export holds, and its export.json.

    Raises:
        ExportError: The archive is not a source export.
    """
    names: list[str] = []
    manifests: dict[str, bytes] = {}
    try:
        with tarfile.open(fileobj=io.BytesIO(archive), mode="r:xz") as tar:
            for member in tar:
                if not (member.isfile() or member.issym()):
                    continue
                names.append(member.name)
                # Read here, where the archive is, as a later read would decompress it again from the start.
                if member.isfile() and re.fullmatch(r"[^/]+/export\.json", member.name):
                    manifest = tar.extractfile(member)
                    manifests[member.name] = manifest.read() if manifest else b""
    except (tarfile.TarError, lzma.LZMAError, EOFError) as error:
        raise ExportError(f"the archive cannot be read: {error}") from error
    roots = {name.split("/", 1)[0] for name in names}
    root = roots.pop() if len(roots) == 1 else ""
    if not root.startswith("chromium-") or f"{root}/export.json" not in names:
        raise ExportError("the archive has no chromium-<build>/export.json, so it is not a source export")
    prefix = f"{root}/src/"
    files = frozenset(name.removeprefix(prefix) for name in names if name.startswith(prefix))
    if not files:
        raise ExportError(f"the archive holds nothing under {prefix}")
    return SourceExport(build=root.removeprefix("chromium-"), files=files), manifests.get(f"{root}/export.json", b"")


def _named_build(manifest: bytes) -> str | None:
    """Return the Chromium build that an export's export.json names as its `chromium_tag`, or None if it names none.

    It reads the file as the build does, as text, so that what the build cannot read names none.
    """
    try:
        tag = json.loads(manifest.decode("utf-8")).get("chromium_tag")
    except (ValueError, AttributeError):
        return None
    return tag if isinstance(tag, str) and tag else None


def _pinned_archive(fetch: Fetch, pin_path: Path) -> tuple[str, bytes]:
    """Return the URL that the pin names and the archive downloaded from it.

    Raises:
        ExportError: The download is not the archive that the pin names by its SHA-256.
        WebError: The download failed.
    """
    pin = json.loads(pin_path.read_text(encoding="utf-8"))
    archive = fetch(pin["url"])
    digest = hashlib.sha256(archive).hexdigest()
    if digest != pin["sha256"]:
        raise ExportError(f"{pin['url']} has SHA-256 {digest}, not {pin['sha256']} as {pin_path.name} pins")
    return pin["url"], archive
