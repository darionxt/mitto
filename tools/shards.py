"""Splits a run of tests between jobs of CI, for pytest and for tools.wpt."""

import argparse
import re
from dataclasses import dataclass
from zlib import crc32

__all__ = ["Shard"]


@dataclass(frozen=True, slots=True)
class Shard:
    """One of the equal parts that a run of tests is split into.

    Attributes:
        number: Which part this is, from 1.
        count: How many parts there are.
    """

    number: int
    count: int

    @classmethod
    def parse(cls, text: str) -> "Shard":
        """Read a part as the command line has it, such as "2/3".

        Raises:
            argparse.ArgumentTypeError: It is no such part.
        """
        match = re.fullmatch(r"([0-9]+)/([0-9]+)", text)
        if match is None or not 1 <= int(match[1]) <= int(match[2]):
            raise argparse.ArgumentTypeError(f"{text!r} is not a part such as 2/3")
        return cls(int(match[1]), int(match[2]))

    def holds(self, test: str) -> bool:
        """Whether a test is in this part, which its name alone decides: so each is in one part, and stays in it whatever
        tests come or go, and slow tests that stand side by side go to different parts."""
        return crc32(test.encode()) % self.count == self.number - 1
