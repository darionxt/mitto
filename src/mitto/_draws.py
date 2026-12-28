"""The draws that make a person's habits and what they do from one time to the next."""

import math
import random
import secrets
from statistics import NormalDist
from typing import Final

__all__ = ["deviation", "habits", "scattered"]

# No draw is further from the person's own than so many deviations.
_MOST_DEVIATIONS: Final = 2.5


def habits(of: str, seed: int | None) -> random.Random:
    """Return the source of a person's habits `of` one kind: of the person at a Machine with `seed`, or at random without.

    The draws are of their own, so that they change nothing else that a seed gives, and one seed gives one person.
    """
    return random.Random(f"mitto {of} {secrets.token_hex() if seed is None else seed}")


def deviation(source: random.Random) -> float:
    """Return a number around 0 with the deviation 1."""
    # random() alone gives the same numbers in every Python. It may give 0, which inv_cdf() does not take.
    drawn = NormalDist().inv_cdf(source.random() or 0.5)
    return min(max(drawn, -_MOST_DEVIATIONS), _MOST_DEVIATIONS)


def scattered(middle: float, spread: float, source: random.Random) -> float:
    """Return a number around `middle` whose logarithm has the deviation `spread`."""
    return middle * math.exp(spread * deviation(source))
