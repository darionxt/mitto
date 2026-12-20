"""Tests of how the Parity Checks of a Script Fingerprint compare, name and sort a gap, and of their list.

They change the Baseline of Chrome 157 on purpose and need no native library.
"""

import copy
import hashlib
import json
from typing import Any

import pytest

from mitto import Machine
from mitto._persona import WINDOWS_PERSONAS
from tools.capture.probe import FOURTH_STEP, STYLE, TEXT, RecordValue
from tools.capture.script_delta import dumps_script_delta, script_delta
from tools.capture.script_normal_form import (
    FRAME_MACHINE_PLACES,
    MACHINE_PLACES,
    WORKER_MACHINE_PLACES,
    Computed,
    Getter,
    Styled,
    script_normal_form,
)
from tools.capture.script_page import SCRIPT_RUNS
from tools.parity import BASELINES_DIRECTORY, BaselineError, KnownGapsError, dumps_known_gaps, mismatches
from tools.parity.script import ScriptBaseline, ScriptRecording, find_script_gaps, load_script_baselines
from tools.parity.script_gaps import (
    GROUPED_UNTIL,
    PERSONA_PLACES,
    GapKind,
    ScriptDifference,
    ScriptGap,
    field_of,
    loads_script_known_gaps,
    place_kind,
    same_json,
    script_differences,
)
from tools.parity.script_machine import NOISED, NOT_THE_MACHINES, PAGE_READS, THE_MACHINES, machine_misses

type Form = dict[str, Any]


@pytest.fixture(scope="module")
def chrome_157() -> Form:
    return next(baseline.form for baseline in load_script_baselines(BASELINES_DIRECTORY) if baseline.release == "157")


@pytest.fixture
def page(chrome_157: Form) -> Form:
    """A Page's Normal Form that is the Baseline's to begin with, for a test to change."""
    return copy.deepcopy(chrome_157)


def entry(form: Form, path: str) -> dict[str, Any]:
    return next(item for item in form["objects"] if item["path"] == path)


def item(form: Form, path: str, section: str, key: str) -> list[Any]:
    return next(each for each in entry(form, path)[section] if each[0] == key)


def differences(baseline: Form, page: Form) -> list[tuple[str, GapKind, RecordValue, RecordValue]]:
    return [(each.field, each.kind, each.baseline, each.mitto) for each in script_differences(baseline, page)]


def test_a_baseline_has_no_gap_with_itself(chrome_157: Form, page: Form) -> None:
    assert differences(chrome_157, page) == []


def test_each_release_of_the_supported_window_has_a_baseline_of_each_case() -> None:
    baselines = load_script_baselines(BASELINES_DIRECTORY)

    assert [(baseline.release, baseline.case) for baseline in baselines] == [
        (release, run.case) for release in sorted(WINDOWS_PERSONAS) for run in SCRIPT_RUNS
    ]


@pytest.mark.parametrize(
    ("path", "section", "key", "value", "kind"),
    [
        ("Navigator.prototype", "own", "vendor", "-e-", GapKind.SHAPE),
        (
            "CookieStore.prototype",
            "calls",
            "set",
            ["rejects", "TypeError: Failed to execute 'set' on 'CookieStore': Illegal invocation"],
            GapKind.SHAPE,
        ),
        ("history", "get", "length", 0, GapKind.BEHAVIOUR),
        ("navigator", "get", "userAgent", "Mozilla/5.0", GapKind.PERSONA),
        ("navigator", "get", "hardwareConcurrency", ["throws", "TypeError: no"], GapKind.MACHINE),
    ],
    ids=["flags", "check", "getter", "persona", "machine"],
)
def test_a_changed_item_is_one_gap_of_its_kind(
    chrome_157: Form, page: Form, path: str, section: str, key: str, value: RecordValue, kind: GapKind
) -> None:
    item(page, path, section, key)[1] = value

    def shown(changed: list[Any]) -> RecordValue:
        return changed[1:] if section == "own" else changed[1]

    assert differences(chrome_157, page) == [
        (
            f"{path} {section} {key}",
            kind,
            shown(item(chrome_157, path, section, key)),
            shown(item(page, path, section, key)),
        )
    ]


def test_a_number_in_the_place_of_a_boolean_is_a_gap(chrome_157: Form, page: Form) -> None:
    item(page, "navigator", "get", "webdriver")[1] = 0
    key = 'new Intl.DateTimeFormat(undefined, {hour: "numeric"}).resolvedOptions()'
    page["values"][key]["value"]["hour12"] = 1

    assert differences(chrome_157, page) == [
        ("navigator get webdriver", GapKind.BEHAVIOUR, False, 0),
        (f'values[{json.dumps(key)}]["hour12"]', GapKind.PERSONA, True, 1),
    ]


@pytest.mark.parametrize(
    ("baseline", "mitto", "same"),
    [(False, 0, False), (True, 1, False), ([1, True], [1.0, True], True), ({"a": False}, {"a": 0}, False)],
)
def test_json_tells_a_boolean_from_a_number(baseline: RecordValue, mitto: RecordValue, same: bool) -> None:
    assert same_json(baseline, mitto) is same


def test_a_property_that_a_page_lacks_is_one_gap(chrome_157: Form, page: Form) -> None:
    entry(page, "Navigator.prototype")["own"].remove(item(page, "Navigator.prototype", "own", "vendor"))

    assert differences(chrome_157, page) == [
        ("Navigator.prototype own vendor", GapKind.SHAPE, ["ec", ["function", 0], None], None)
    ]


def test_a_key_of_an_object_compares_whole(chrome_157: Form, page: Form) -> None:
    entry(page, "Navigator.prototype")["tag"] = "Object"

    assert differences(chrome_157, page) == [("Navigator.prototype tag", GapKind.SHAPE, "Navigator", "Object")]


def test_an_object_that_a_page_lacks_is_one_gap_of_its_head(chrome_157: Form, page: Form) -> None:
    page["objects"].remove(entry(page, "Navigator.prototype"))

    assert differences(chrome_157, page) == [
        (
            "Navigator.prototype",
            GapKind.SHAPE,
            {"kind": "prototype", "tag": "Navigator", "proto": ["object", "Object.prototype"]},
            None,
        )
    ]


def test_an_object_that_a_getter_gives_is_behaviour_and_so_is_what_it_holds(chrome_157: Form, page: Form) -> None:
    # A Page whose navigation.currentEntry gives null lacks the object, and what the walk reached from it.
    item(page, "navigation", "get", "currentEntry")[1] = None
    page["objects"].remove(entry(page, "navigation.currentEntry"))

    kinds = {field: kind for field, kind, _, _ in differences(chrome_157, page)}

    assert kinds == {"navigation get currentEntry": GapKind.BEHAVIOUR, "navigation.currentEntry": GapKind.BEHAVIOUR}


def test_what_an_array_that_the_persona_decides_holds_is_the_personas(chrome_157: Form, page: Form) -> None:
    languages = entry(page, "navigator.languages")
    languages["own"] = [own for own in languages["own"] if own[0] != "0"]

    assert [(field, kind) for field, kind, _, _ in differences(chrome_157, page)] == [
        ("navigator.languages own 0", GapKind.PERSONA)
    ]


def test_an_array_index_of_a_platform_object_is_behaviour(chrome_157: Form, page: Form) -> None:
    scripts = entry(page, "document.scripts")
    scripts["own"] = [own for own in scripts["own"] if own[0] != "0"]

    assert [(field, kind) for field, kind, _, _ in differences(chrome_157, page)] == [
        ("document.scripts own 0", GapKind.BEHAVIOUR)
    ]


def test_a_key_that_moved_is_the_only_one_an_order_gap_names(chrome_157: Form, page: Form) -> None:
    own = entry(page, "globalThis")["own"]
    moved = own.pop(5)
    own.append(moved)
    shared = [each[0] for each in entry(chrome_157, "globalThis")["own"]]

    assert differences(chrome_157, page) == [
        ("globalThis own <order>", GapKind.SHAPE, [[moved[0], 5]], [[moved[0], len(shared) - 1]])
    ]


def test_the_values_of_the_third_step_compare_into_their_objects(chrome_157: Form, page: Form) -> None:
    values = page["values"]
    values["new Intl.NumberFormat().resolvedOptions()"]["value"]["locale"] = "en-GB"
    values["navigator.permissions.query(): the state of each"]["value"]["camera"] = {"value": "granted"}
    values["new Intl.DateTimeFormat().resolvedOptions()"]["value"]["timeZone"] = ["throws", "RangeError: no"]

    assert [(field, kind) for field, kind, _, _ in differences(chrome_157, page)] == [
        ('values["new Intl.DateTimeFormat().resolvedOptions()"]["timeZone"]', GapKind.MACHINE),
        ('values["new Intl.NumberFormat().resolvedOptions()"]["locale"]', GapKind.PERSONA),
        ('values["navigator.permissions.query(): the state of each"]["camera"]["value"]', GapKind.BEHAVIOUR),
    ]


def test_a_value_that_threw_compares_whole(chrome_157: Form, page: Form) -> None:
    key = "document.featurePolicy.features()"
    page["values"][key] = {"throws": "TypeError: no"}

    assert differences(chrome_157, page) == [
        (f"values[{json.dumps(key)}]", GapKind.BEHAVIOUR, chrome_157["values"][key], {"throws": "TypeError: no"})
    ]


def test_each_place_the_persona_decides_is_in_a_baseline(chrome_157: Form) -> None:
    getters = {(each["path"], getter[0]) for each in chrome_157["objects"] for getter in each.get("get", [])}

    for place in PERSONA_PLACES:
        if isinstance(place, Getter):
            assert (place.path, place.name) in getters
        else:
            assert isinstance(place, Computed)
            assert place.key in chrome_157["values"]


def test_a_gap_at_a_place_has_the_field_that_the_comparison_names() -> None:
    assert field_of(Getter("navigator", "deviceMemory")) == "navigator get deviceMemory"
    assert field_of(Computed("Date: x", ("winter", "toString"))) == 'values["Date: x"]["winter"]["toString"]'
    assert field_of(Styled("outline-width")) == 'values["getComputedStyle(): ..."]["outline-width"]'


# The values of the fourth step.

_DIV = f"{STYLE}<div>, where nothing is rendered"
_HR = f"{STYLE}<hr>, where it differs from <div>"
_SERIF = f"{TEXT}the widths in device pixels in serif"
_SANS_SERIF = f"{TEXT}the widths in device pixels in sans-serif"


def _fourth_step() -> Form:
    """A Normal Form of format 2 with a few values of the fourth step, as a Baseline of Chrome has them."""
    values = {
        f"{STYLE}the properties in order": {"value": ["border-top-width", "color"]},
        _DIV: {"value": {"border-top-width": "<machine>", "color": "rgb(0, 0, 0)"}},
        _HR: {"value": {"border-top-width": "<machine>", "color": "gray"}},
        f"{TEXT}the runs, at 16 and 72 device pixels": {"value": ["mmmmmmmmmmlli"]},
        _SERIF: {"value": {"16": [107.203125], "72": [482.3125]}},
        _SANS_SERIF: {"value": {"16": [116.65625], "72": [524.953125]}},
        "Number: toLocaleString() of 1234567.891": {"value": "1,234,567.891"},
    }
    return {"format": 2, "objects": [], "values": values, "reports": []}


def _digest(value: Any) -> str:
    return hashlib.sha256(json.dumps(value, ensure_ascii=False, sort_keys=True).encode()).hexdigest()[:12]


_TEXT_FIELD = 'values["text: ..."]'


def _values_of(form: Form, group: str) -> dict[str, Any]:
    return {key: value for key, value in form["values"].items() if key.startswith(group)}


def _gap(field: str, baseline: Form, page: Form, group: str, same: int) -> tuple[str, GapKind, str, str]:
    """A group's gap: how many values the Baseline has and how many of them the Page gives the same, each side with a
    digest of its values in the group."""
    in_baseline = _values_of(baseline, group)
    return (
        field,
        GapKind.BEHAVIOUR,
        f"{len(in_baseline)} values, {_digest(in_baseline)}",
        f"{same} of them the same, {_digest(_values_of(page, group))}",
    )


def test_each_group_of_the_fourth_step_that_a_page_does_not_give_yet_names_its_ticket() -> None:
    assert set(GROUPED_UNTIL) <= set(FOURTH_STEP)
    assert all(ticket.startswith("#") and ticket[1:].isdigit() for ticket in GROUPED_UNTIL.values())


def test_a_group_that_a_page_does_not_give_is_one_gap_with_how_many_of_its_values_are_the_same() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)
    page["values"][_SERIF]["value"] = {"16": [0], "72": [0]}
    page["values"][_SANS_SERIF]["value"] = {"16": [0], "72": [0]}
    page["values"]["Number: toLocaleString() of 1234567.891"]["value"] = "1234567.891"

    assert differences(baseline, page) == [
        _gap(_TEXT_FIELD, baseline, page, TEXT, 1),
        ('values["Number: toLocaleString() of 1234567.891"]', GapKind.PERSONA, "1,234,567.891", "1234567.891"),
    ]


def test_a_value_of_a_group_that_comes_right_as_another_goes_wrong_changes_its_gap() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)
    page["values"][_SERIF]["value"] = {}
    fixed = copy.deepcopy(baseline)
    fixed["values"][_SANS_SERIF]["value"] = {}

    assert differences(baseline, page) == [_gap(_TEXT_FIELD, baseline, page, TEXT, 2)]
    assert differences(baseline, fixed) == [_gap(_TEXT_FIELD, baseline, fixed, TEXT, 2)]
    assert differences(baseline, page) != differences(baseline, fixed)


def test_a_value_of_a_group_that_goes_wrong_in_another_way_changes_its_gap() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)
    page["values"][_SERIF]["value"] = {}
    throws = copy.deepcopy(page)
    throws["values"][_SERIF] = {"throws": "TypeError: Illegal invocation"}

    assert differences(baseline, page) == [_gap(_TEXT_FIELD, baseline, page, TEXT, 2)]
    assert differences(baseline, throws) == [_gap(_TEXT_FIELD, baseline, throws, TEXT, 2)]
    assert differences(baseline, page) != differences(baseline, throws)


def test_a_baseline_recorded_again_changes_its_gap_also_where_the_page_already_differs() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)
    page["values"][_SERIF]["value"] = {}
    # One value comes right and another goes wrong, and the Page's are as they were.
    flipped = copy.deepcopy(baseline)
    flipped["values"][_SERIF]["value"] = {}
    flipped["values"][_SANS_SERIF]["value"] = {"16": [1], "72": [2]}
    # A value that the Page already gives wrong is another.
    other = copy.deepcopy(baseline)
    other["values"][_SERIF]["value"] = {"16": [3], "72": [4]}

    gap = differences(baseline, page)

    assert gap == [_gap(_TEXT_FIELD, baseline, page, TEXT, 2)]
    assert differences(flipped, page) == [_gap(_TEXT_FIELD, flipped, page, TEXT, 2)] != gap
    assert differences(other, page) == [_gap(_TEXT_FIELD, other, page, TEXT, 2)] != gap


def test_a_group_whose_values_are_all_the_same_has_no_gap_and_a_key_only_a_page_has_breaks_it() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)

    assert differences(baseline, page) == []

    page["values"][f"{TEXT}the widths in device pixels in cursive"] = {"value": {}}
    assert differences(baseline, page) == [_gap(_TEXT_FIELD, baseline, page, TEXT, 3)]


def test_a_style_is_compared_property_by_property() -> None:
    baseline = _fourth_step()
    page = copy.deepcopy(baseline)
    page["values"][_DIV]["value"]["color"] = "rgb(255, 0, 0)"
    del page["values"][_HR]["value"]["color"]

    assert differences(baseline, page) == [
        (f'values["{_DIV}"]["color"]', GapKind.BEHAVIOUR, "rgb(0, 0, 0)", "rgb(255, 0, 0)"),
        (f'values["{_HR}"]["color"]', GapKind.BEHAVIOUR, "gray", None),
    ]


def test_a_snapped_width_in_each_style_is_the_machines_where_a_window_has_style() -> None:
    assert place_kind(Styled("border-top-width")) == GapKind.MACHINE
    assert place_kind(Computed(_HR, ("border-top-width",))) == GapKind.MACHINE
    assert place_kind(Computed(_HR, ("-webkit-border-horizontal-spacing",))) == GapKind.MACHINE
    assert place_kind(Computed(_HR, ("color",))) == GapKind.BEHAVIOUR
    assert place_kind(Computed(_HR)) == GapKind.BEHAVIOUR
    assert place_kind(Computed(_HR, ("border-top-width",)), FRAME_MACHINE_PLACES) == GapKind.MACHINE
    assert place_kind(Computed(_HR, ("border-top-width",)), WORKER_MACHINE_PLACES) == GapKind.BEHAVIOUR


# The values of the machine.


def _record_of_the_machine(machine: Machine) -> dict[str, RecordValue]:
    """A record whose values at the places of PAGE_READS are the Machine's, as a Page should give them."""
    getters: dict[str, list[RecordValue]] = {}
    values: dict[str, Any] = {}
    for place in MACHINE_PLACES:
        read = PAGE_READS.get(place)
        if read is None:
            continue
        if isinstance(place, Getter):
            getters.setdefault(place.path, []).append([place.name, read(machine)])
        else:
            assert isinstance(place, Computed)
            values.setdefault(place.key, {"value": {}})["value"][place.keys[0]] = read(machine)
    objects: list[RecordValue] = [
        {"path": path, "kind": "instance", "get": list(items)} for path, items in getters.items()
    ]
    return {"format": 2, "objects": objects, "values": values, "reports": []}


def _set(record: dict[str, RecordValue], place: Getter, value: RecordValue) -> None:
    objects = record["objects"]
    assert isinstance(objects, list)
    for each in objects:
        assert isinstance(each, dict)
        if each["path"] == place.path:
            getters = each["get"]
            assert isinstance(getters, list)
            for getter in getters:
                assert isinstance(getter, list)
                if getter[0] == place.name:
                    getter[1] = value


def test_a_page_that_gives_the_machines_values_has_no_gap_of_the_machine() -> None:
    machine = Machine.draw(seed=7)

    assert list(machine_misses(_record_of_the_machine(machine), machine)) == []


def test_a_value_that_is_not_the_machines_is_a_gap_that_holds_no_value() -> None:
    machine = Machine.draw(seed=7)
    record = _record_of_the_machine(machine)
    place = Getter("globalThis", "innerWidth")
    _set(record, place, machine.viewport_width + 1)

    assert list(machine_misses(record, machine)) == [(place, THE_MACHINES, NOT_THE_MACHINES)]


def test_a_value_with_noise_is_held_to_its_form_and_a_getter_that_threw_is_left_out() -> None:
    machine = Machine.draw(seed=7)
    record = _record_of_the_machine(machine)
    rtt, downlink = Getter("navigator.connection", "rtt"), Getter("navigator.connection", "downlink")
    assert {rtt, downlink} == NOISED
    _set(record, rtt, 3)
    _set(record, downlink, ["throws", "TypeError: no"])

    misses = list(machine_misses(record, machine))

    assert [(place, page) for place, _, page in misses] == [(rtt, "<machine>: not of that form")]
    assert misses[0][1].startswith("<machine>: ")


def test_a_snapped_width_is_held_to_its_form_once_for_all_the_styles_that_miss_it() -> None:
    machine = Machine.draw(seed=7)
    record = _record_of_the_machine(machine)
    values = record["values"]
    assert isinstance(values, dict)
    values[_DIV] = {"value": {"border-top-width": "medium", "outline-width": "2.4px", "color": "red"}}
    values[_HR] = {"value": {"border-top-width": "1.6", "outline-width": "2.4px"}}

    misses = list(machine_misses(record, machine))

    assert [(place, page) for place, _, page in misses] == [(Styled("border-top-width"), "<machine>: not of that form")]


def test_false_is_no_zero() -> None:
    machine = Machine.draw(seed=7)
    record = _record_of_the_machine(machine)
    _set(record, Getter("screen", "isExtended"), 0)

    assert [place for place, _, _ in machine_misses(record, machine)] == [Getter("screen", "isExtended")]


# Running a check, with a recorder in the place of a Page.


def test_a_check_compares_the_normal_form_and_the_values_of_the_machine() -> None:
    machine = Machine.draw(seed=7)
    page = _record_of_the_machine(machine)
    page["objects"].append({"path": "Thing", "kind": "function"})  # type: ignore[union-attr]
    _set(page, Getter("navigator", "deviceMemory"), 3)
    baseline = ScriptBaseline("157", "page", {"format": 2, "objects": [], "values": {}, "reports": []})

    gaps = find_script_gaps([baseline], lambda _: ScriptRecording("https://capture.test/script/page", page, machine))

    assert ScriptGap("157", "page", GapKind.SHAPE, "Thing", None, {"kind": "function"}) in gaps
    assert (
        ScriptGap("157", "page", GapKind.MACHINE, "navigator get deviceMemory", THE_MACHINES, NOT_THE_MACHINES) in gaps
    )


def test_a_style_of_the_fourth_step_is_compared_and_held_to_the_machine() -> None:
    machine = Machine.draw(seed=7)
    url = "https://capture.test/script/page"
    page = _record_of_the_machine(machine)
    values = page["values"]
    assert isinstance(values, dict)
    # A width of a keyword where Chrome gives one snapped to the scale, which only the fourth step's style holds.
    values[_DIV] = {"value": {"color": "rgb(0, 0, 0)", "border-top-width": "medium"}}
    form: Form = script_normal_form(page, url)
    form["values"][_DIV]["value"]["color"] = "rgb(255, 0, 0)"

    def recorder(_: ScriptBaseline) -> ScriptRecording:
        return ScriptRecording(url, page, machine)

    assert [gap.field for gap in find_script_gaps([ScriptBaseline("157", "page", form)], recorder)] == [
        f'values["{_DIV}"]["color"]',
        'values["getComputedStyle(): ..."]["border-top-width"]',
    ]


def test_a_frames_own_viewport_is_behaviour_and_the_rest_of_the_machine_is_the_machines() -> None:
    inner_width = Getter("globalThis", "innerWidth")
    outer_width = Getter("globalThis", "outerWidth")

    assert place_kind(inner_width) == GapKind.MACHINE
    assert place_kind(inner_width, FRAME_MACHINE_PLACES) == GapKind.BEHAVIOUR
    assert place_kind(outer_width, FRAME_MACHINE_PLACES) == GapKind.MACHINE
    baseline: Form = {"format": 2, "objects": [{"path": "globalThis", "get": [["innerWidth", 300]]}], "values": {}}
    frame: Form = {"format": 2, "objects": [{"path": "globalThis", "get": [["innerWidth", 0]]}], "values": {}}
    assert [d.kind for d in script_differences(baseline, frame, FRAME_MACHINE_PLACES)] == [GapKind.BEHAVIOUR]


def write_157(directory: Any, cases: dict[str, Form]) -> None:
    """Write Chrome 157's top-level page and, for each later case, what of its form differs from the page's."""
    (directory / "157" / "script").mkdir(parents=True)
    first = json.loads((BASELINES_DIRECTORY / "157" / "script" / "page.json").read_text(encoding="utf-8"))
    (directory / "157" / "script" / "page.json").write_text(json.dumps(first), encoding="utf-8")
    for case, form in cases.items():
        text = dumps_script_delta(script_delta(first, form, "page"))
        (directory / "157" / "script" / f"{case}.json").write_text(text, encoding="utf-8")


def test_the_baseline_of_a_later_case_is_made_from_the_first_and_what_differs(tmp_path: Any, chrome_157: Form) -> None:
    frame = copy.deepcopy(chrome_157)
    item(frame, "globalThis", "get", "innerWidth")[1] = 300
    worker = copy.deepcopy(chrome_157)
    item(worker, "globalThis", "get", "innerWidth")[1] = 1
    write_157(tmp_path, {"worker": worker, "same_origin_frame": frame})

    baselines = load_script_baselines(tmp_path)

    assert [(baseline.release, baseline.case) for baseline in baselines] == [
        ("157", "page"),
        ("157", "same_origin_frame"),
        ("157", "worker"),
    ]
    assert baselines[0].form == chrome_157
    assert item(baselines[1].form, "globalThis", "get", "innerWidth") == ["innerWidth", 300]
    assert list(script_differences(frame, baselines[1].form)) == []
    assert list(script_differences(worker, baselines[2].form)) == []


def test_a_later_case_needs_the_first_beside_it_and_must_differ_from_it(tmp_path: Any, chrome_157: Form) -> None:
    write_157(tmp_path, {"worker": chrome_157})
    delta = json.loads((tmp_path / "157" / "script" / "worker.json").read_text())
    (tmp_path / "157" / "script" / "worker.json").write_text(json.dumps({**delta, "differs from": "worker"}))
    with pytest.raises(BaselineError, match="it differs from worker"):
        load_script_baselines(tmp_path)

    (tmp_path / "157" / "script" / "worker.json").write_text(json.dumps({**delta, "gone": ["no such object"]}))
    with pytest.raises(BaselineError, match="no object at no such object"):
        load_script_baselines(tmp_path)

    (tmp_path / "157" / "script" / "page.json").unlink()
    with pytest.raises(BaselineError, match="which is not beside them"):
        load_script_baselines(tmp_path)


def test_baselines_of_an_unknown_case_or_not_of_the_probe_are_refused(tmp_path: Any) -> None:
    (tmp_path / "157" / "script").mkdir(parents=True)
    (tmp_path / "157" / "script" / "frame.json").write_text('{"format": 2, "objects": []}')
    with pytest.raises(BaselineError, match="unknown Recording Case"):
        load_script_baselines(tmp_path)

    (tmp_path / "157" / "script" / "frame.json").rename(tmp_path / "157" / "script" / "page.json")
    (tmp_path / "157" / "script" / "page.json").write_text("[]")
    with pytest.raises(BaselineError, match="not a Normal Form"):
        load_script_baselines(tmp_path)


# The list.

GAP = ScriptGap("157", "page", GapKind.SHAPE, "Navigator.prototype own share", ["wec", ["function", 0]], None)
OTHER_GAP = ScriptGap("156", "page", GapKind.BEHAVIOUR, "history get length", 1, 0)


def test_the_list_reads_back_as_it_was_written_with_one_gap_per_line() -> None:
    text = dumps_known_gaps([GAP, OTHER_GAP])

    assert loads_script_known_gaps(text) == [GAP, OTHER_GAP]
    assert json.loads(text.splitlines()[1].rstrip(",")) == {
        "release": "157",
        "case": "page",
        "kind": "shape",
        "field": "Navigator.prototype own share",
        "baseline": ["wec", ["function", 0]],
        "mitto": None,
    }


@pytest.mark.parametrize(
    "text",
    [
        "not json",
        "{}",
        '[{"release": "157"}]',
        '[{"release": "157", "case": "page", "kind": "odd", "field": "f", "baseline": 1, "mitto": 2}]',
        '[{"release": "157", "case": "page", "kind": "shape", "field": "f", "baseline": 1, "mitto": 2, "x": 3}]',
    ],
)
def test_a_bad_list_is_refused(text: str) -> None:
    with pytest.raises(KnownGapsError):
        loads_script_known_gaps(text)


def test_a_run_reports_what_is_not_listed_and_what_is_gone_with_its_kind() -> None:
    found = mismatches([GAP], [OTHER_GAP])

    report = str(found)
    assert found.unlisted == [GAP]
    assert found.gone == [OTHER_GAP]
    assert "Chrome 157, page, shape, Navigator.prototype own share" in report
    assert "Chrome 156, page, behaviour, history get length" in report
    assert "mitto:    (nothing)" in report


def test_a_difference_names_its_kind() -> None:
    assert ScriptDifference("f", GapKind.PERSONA, 1, 2).kind == "persona"
