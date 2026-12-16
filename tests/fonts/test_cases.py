"""Tests of what the builder asks Chrome to measure."""

from pathlib import Path

import pytest

from tools.fonts import cases


def test_fallback_code_points_leave_out_controls_and_surrogates_and_sample_han() -> None:
    covered = [0x09, 0x41, 0x85, 0xE9, 0xD800, *range(0x4E00, 0x4E00 + 3 * cases.HAN_STEP)]
    each, samples = cases.fallback_code_points(covered)
    assert each == [0x41, 0xE9]
    assert samples == [0x41, 0x4E00, 0x4E00 + cases.HAN_STEP, 0x4E00 + 2 * cases.HAN_STEP]


def test_each_compatibility_ideograph_is_measured() -> None:
    covered = {0xF900, 0xFAD9, 0x2F800, 0x2FA1D}

    assert cases.fallback_code_points(covered)[0] == sorted(covered)
    assert cases.compatibility_ideographs({0x4E00, 0x20000, *covered}) == sorted(covered)


def test_fallback_samples_take_one_in_a_step_of_the_rest() -> None:
    each, samples = cases.fallback_code_points(range(0x100, 0x100 + 2 * cases.SAMPLE_STEP))
    assert len(each) == 2 * cases.SAMPLE_STEP
    assert samples == [0x100, 0x100 + cases.SAMPLE_STEP]


def test_emoji_sequences_are_read_from_emoji_test_lines(tmp_path: Path) -> None:
    emoji_test = tmp_path / "emoji-test.txt"
    emoji_test.write_text(
        "# Version: 17.0\n"
        "# group: Smileys & Emotion\n"
        "1F600                                                  ; fully-qualified     # 😀 E1.0 grinning face\n"
        "1F468 200D 1F469 200D 1F467                            ; fully-qualified     # 👨‍👩‍👧 E2.0 family\n"
        "263A                                                   ; unqualified         # ☺ E0.6 smiling face\n"
        "\n",
        encoding="utf-8",
    )
    assert cases.emoji_sequences(emoji_test) == ["\U0001f600", "\U0001f468‍\U0001f469‍\U0001f467", "☺"]


@pytest.mark.parametrize("head", ["# Version: 5.0\n", ""])
def test_a_list_of_fewer_emoji_is_refused(tmp_path: Path, head: str) -> None:
    emoji_test = tmp_path / "emoji-test.txt"
    emoji_test.write_text(head + "1F600 ; fully-qualified # grinning face\n", encoding="utf-8")

    with pytest.raises(ValueError, match=r"emoji 17\.0 or later"):
        cases.emoji_sequences(emoji_test)


def test_families_start_with_the_default_and_list_each_once() -> None:
    families = cases.families(["Arial", "Zebra Sans"])
    assert families[0] is None
    assert families.count("Arial") == 1
    assert families[-1] == "Zebra Sans"
    assert cases.NO_SUCH_FAMILY in families


def test_probe_device_sizes_floor_to_themselves_at_every_scale() -> None:
    for scale in (1.0, 1.25, 1.5, 2.0):
        for size in (*cases.DEVICE_SIZES, *cases.STRIKE_SIZES):
            css = (size + cases.DEVICE_SIZE_MARGIN) / scale
            assert int(css * scale * 100) / 100 == size


def test_names_ask_for_every_optional_family_whatever_is_installed() -> None:
    assert set(cases.FEATURE_FAMILIES) <= set(cases.names([]))
    assert set(cases.FEATURE_FAMILIES).isdisjoint(cases.WINDOWS_FAMILIES)


def test_a_letter_is_measured_as_it_joins_on_each_side() -> None:
    joiner = "\u200d"
    lam, alef = "\u0644", "\u0627"

    texts = cases.joined_texts([ord(lam), ord(alef), 0x0660, 0x064B])

    # Neither the digit nor the mark is a letter, and no word has lam and alef alone.
    assert texts == [
        form
        for letter in (alef, lam, lam + alef)
        for form in (letter, joiner + letter, joiner + letter + joiner, letter + joiner)
    ]


@pytest.mark.parametrize(
    ("characters", "text"),
    [
        ([0x66, 0x69], "fi"),
        # An initial lam and a final alef, and the same after a letter that joins the lam.
        ([0xFEDF, 0xFE8E], "\u0644\u0627"),
        ([0xFEE0, 0xFE8E], "\u200d\u0644\u0627"),
        ([0xFEE0, 0xFEE0], "\u200d\u0644\u0644\u200d"),
        # A form of two letters stays as it is, and so does a letter that Unicode takes apart into a letter and a mark.
        ([0xFEFB, 0x00E9], "\ufefb\u00e9"),
        ([0x66, 0x110000], None),
    ],
)
def test_a_ligature_is_typed_by_the_letters_of_its_forms(characters: list[int], text: str | None) -> None:
    assert cases.typed(characters) == text
