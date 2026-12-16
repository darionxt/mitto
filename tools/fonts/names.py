"""Which texts of a font's `name` table are names, and may leave the Windows machine and come into the data."""

import re

__all__ = ["is_name"]

# As long as a PostScript name may be.
_LONGEST_NAME = 63
# What a notice or an address holds.
_NOT_A_NAME = re.compile(r"[\u00a9\u00ae\u2122]|copyright|trademark|licen|://|www\.|\.(com|net|org)\b", re.IGNORECASE)


def is_name(text: str) -> bool:
    """Whether `text` looks like a face's name, whatever its ID and its language, and not like a notice."""
    return len(text) <= _LONGEST_NAME and not _NOT_A_NAME.search(text)
