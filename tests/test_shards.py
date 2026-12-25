"""The split of a run of tests between jobs of CI. A test that no job ran would go unnoticed."""

import argparse

import pytest

from tools.shards import Shard

_TESTS = [f"tests/test_{number}.py::test[{api}]" for number in range(500) for api in ("sync", "asyncio")]


@pytest.mark.parametrize("count", [1, 2, 3, 7])
def test_each_test_is_in_one_part_and_the_parts_are_about_equal(count: int) -> None:
    parts = [[test for test in _TESTS if Shard(number, count).holds(test)] for number in range(1, count + 1)]

    assert sorted(test for part in parts for test in part) == sorted(_TESTS)
    assert min(len(part) for part in parts) > 0.7 * len(_TESTS) / count


@pytest.mark.parametrize("text", ["0/3", "4/3", "1/0", "2", "1/3/5", "-1/3", ""])
def test_what_names_no_part_is_refused(text: str) -> None:
    """Rather than a job that runs no test and passes."""
    with pytest.raises(argparse.ArgumentTypeError):
        Shard.parse(text)
