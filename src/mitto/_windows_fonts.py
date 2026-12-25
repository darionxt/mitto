"""The folder with a caller's own copies of Windows' font files, by whose rules a Session's Pages shape text.

A Page measures text by the numbers that mitto has of its Machine's fonts, which hold only some of a font's rules. A
caller with the right to use Windows' font files can give a folder with copies of them, whose rules the Pages then go by
too. The native core reads the files, only while each is Windows' own byte for byte, and writes nothing of them. Private
until the Runtime ships, as the Page API is: Session(_windows_fonts=...) takes it.
"""

import os
from pathlib import Path

__all__ = ["windows_fonts_directory"]


def windows_fonts_directory(folder: str | os.PathLike[str] | None) -> Path | None:
    """Return the absolute path of the folder that Session() takes as `_windows_fonts`, or None for none.

    The working directory may change before a Page asks for a font, and the native core only takes an absolute path.

    Raises:
        ValueError: If `folder` is an empty string, which would otherwise mean the working directory.
        OSError: If `folder` is not a directory that can be listed.
    """
    if folder is None:
        return None
    if folder == "":
        raise ValueError("_windows_fonts is an empty string, which names no directory")
    directory = Path(folder).resolve()
    # The native core finds no font there either way, and could not say why.
    os.scandir(directory).close()
    return directory
