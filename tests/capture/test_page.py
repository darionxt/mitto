"""Tests of what the capture server's paths share: here, the answers a connection holds until their time."""

from tools.capture.page import HeldAnswers


def test_held_answers_come_due_in_the_order_of_their_times_and_once() -> None:
    held = HeldAnswers[str]()
    held.hold(2.0, "later")
    held.hold(1.0, "sooner")
    first = held.next_due()

    assert first is not None
    assert held.take_due(first - 0.5) == []
    assert held.take_due(first) == ["sooner"]
    assert held.take_due(float("inf")) == ["later"]
    assert held.next_due() is None


def test_a_held_answer_that_was_abandoned_never_comes_due() -> None:
    held = HeldAnswers[int]()
    held.hold(1.0, 1)
    held.hold(1.0, 3)

    held.discard(lambda stream: stream == 1)

    assert held.take_due(float("inf")) == [3]
