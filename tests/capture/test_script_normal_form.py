"""Tests of the Normal Form of a Script Fingerprint, of the raw record a recording session keeps, and of the check that
none of the recording machine's values shows in a Normal Form."""

import json
from collections import defaultdict
from pathlib import Path

import pytest

from tools.capture.probe import FORMAT, STYLE, TEXT, RecordValue, dumps_record, read_record
from tools.capture.script_delta import dumps_script_delta, read_script_delta, with_script_delta
from tools.capture.script_normal_form import (
    CROSS_SITE_HOST_PLACEHOLDER,
    DATE_STRINGS,
    DATE_TIME_FORMAT,
    FRAME_MACHINE_PLACES,
    MACHINE_PLACES,
    MEDIA_AGREEMENT,
    MEDIA_KEYWORDS,
    PORT_PLACEHOLDER,
    RUN_PLACEHOLDER,
    RUN_PLACES,
    SAME_SITE_HOST_PLACEHOLDER,
    SNAPPED_WIDTHS,
    TIME_ZONE_OFFSETS,
    WORKER_MACHINE_PLACES,
    Computed,
    Getter,
    Place,
    Styled,
    dumps_script_raw_record,
    machine_values,
    machine_values_shown,
    read_script_raw_record,
    script_normal_form,
)
from tools.capture.script_page import SCRIPT_DIRECTORY, SCRIPT_RUNS, TOP_LEVEL_PAGE
from tools.parity import BASELINES_DIRECTORY, load_baselines

_PAGE_URL = "https://capture.test:8448/script/page"
_STYLE_KEY = f"{STYLE}<div>, where nothing is rendered"


def record_of(values: dict[Place, RecordValue], *, kept: bool = True) -> dict[str, RecordValue]:
    """Return a record that holds each value at its place, with a value that no Normal Form hides beside each, unless
    kept is false."""
    getters: defaultdict[str, list[RecordValue]] = defaultdict(list)
    computed: dict[str, RecordValue] = {}
    for place, value in values.items():
        if isinstance(place, Getter):
            assert place.name is not None
            getters[place.path].append([place.name, value])
            continue
        if isinstance(place, Styled):
            style = computed.setdefault(_STYLE_KEY, {"value": {}})
            assert isinstance(style, dict)
            properties = style["value"]
            assert isinstance(properties, dict)
            properties[place.name] = value
            continue
        if not place.keys:
            computed[place.key] = {"value": value}
            continue
        entry = computed.setdefault(place.key, {"value": {}})
        assert isinstance(entry, dict)
        inner = entry["value"]
        for key in place.keys[:-1]:
            assert isinstance(inner, dict)
            inner = inner.setdefault(key, {})
        assert isinstance(inner, dict)
        inner[place.keys[-1]] = value
    objects: list[RecordValue] = []
    for path, items in getters.items():
        if kept:
            items.append(["kept", "a value of Chrome's"])
        objects.append({"path": path, "kind": "instance", "get": items})
    if kept:
        computed["Number: toLocaleString() of 1234567.891"] = {"value": "1,234,567.891"}
        style = computed.get(_STYLE_KEY)
        if isinstance(style, dict) and isinstance(style["value"], dict):
            style["value"]["color"] = "rgb(0, 0, 0)"
    return {"format": FORMAT, "objects": objects, "values": computed, "reports": []}


def machine_record(seed: int) -> dict[str, RecordValue]:
    """Return a record with a value of its own at each place of the machine, which another seed changes."""
    return record_of({place: f"value {seed} of {place}" for place in MACHINE_PLACES})


def getters_of(record: dict[str, RecordValue], path: str) -> dict[str, RecordValue]:
    objects = record["objects"]
    assert isinstance(objects, list)
    for entry in objects:
        assert isinstance(entry, dict)
        if entry["path"] == path:
            items = entry["get"]
            assert isinstance(items, list)
            return {str(item[0]): item[1] for item in items if isinstance(item, list)}
    raise AssertionError(f"no {path}")


# What the Normal Form hides


def test_each_value_of_the_machine_becomes_machine_in_its_place() -> None:
    form = script_normal_form(machine_record(1), _PAGE_URL)

    assert [value for _, value in machine_values(form)] == ["<machine>"] * len(MACHINE_PLACES)
    assert getters_of(form, "navigator")["kept"] == "a value of Chrome's"
    values = form["values"]
    assert isinstance(values, dict)
    assert values["Number: toLocaleString() of 1234567.891"] == {"value": "1,234,567.891"}


def test_two_machines_have_the_same_normal_form() -> None:
    assert script_normal_form(machine_record(1), _PAGE_URL) == script_normal_form(machine_record(2), _PAGE_URL)


def test_each_value_that_changes_from_run_to_run_becomes_run() -> None:
    record = record_of(
        {
            Getter("performance", "timeOrigin"): 1794491014910.5,
            Getter("performance.memory", "usedJSHeapSize"): 10_000_000,
            Getter("document", "lastModified"): "11/12/2026 21:43:35",
            Getter("navigation.currentEntry", "key"): "e7df647a-d6e8-40df-ad21-900f5bd43441",
            Getter("performance.timing", "navigationStart"): 1794491014910,
            Getter("performance.timing", "loadEventEnd"): 1794491015000,
        }
    )

    form = script_normal_form(record, _PAGE_URL)

    assert getters_of(form, "performance") == {"timeOrigin": RUN_PLACEHOLDER, "kept": "a value of Chrome's"}
    assert getters_of(form, "performance.memory")["usedJSHeapSize"] == RUN_PLACEHOLDER
    assert getters_of(form, "document")["lastModified"] == RUN_PLACEHOLDER
    assert getters_of(form, "navigation.currentEntry")["key"] == RUN_PLACEHOLDER
    # Each getter of performance.timing, this test's own value too.
    assert set(getters_of(form, "performance.timing").values()) == {RUN_PLACEHOLDER}


def test_the_heap_limit_of_performance_memory_is_the_machines_and_its_figures_are_the_runs() -> None:
    record = record_of(
        {
            Getter("performance.memory", "jsHeapSizeLimit"): 4_294_705_152,
            Getter("performance.memory", "totalJSHeapSize"): 12_345_678,
        }
    )

    assert getters_of(script_normal_form(record, _PAGE_URL), "performance.memory") == {
        "jsHeapSizeLimit": "<machine>",
        "totalJSHeapSize": RUN_PLACEHOLDER,
        "kept": "a value of Chrome's",
    }


def test_a_getter_that_threw_at_a_place_of_the_machine_or_of_a_run_stays_as_it_is() -> None:
    failure: RecordValue = ["throws", "TypeError: Not implemented."]
    record = record_of(
        {
            Getter("navigator", "hardwareConcurrency"): failure,
            Getter("navigator", "deviceMemory"): 8,
            Getter("performance", "timeOrigin"): failure,
        }
    )

    form = script_normal_form(record, _PAGE_URL)

    assert getters_of(form, "navigator")["hardwareConcurrency"] == failure
    assert getters_of(form, "navigator")["deviceMemory"] == "<machine>"
    assert getters_of(form, "performance")["timeOrigin"] == failure
    assert script_normal_form(record_of({Getter("navigator", "hardwareConcurrency"): 8}), _PAGE_URL) != form


def test_a_place_that_a_record_lacks_or_that_threw_is_left_as_it_is() -> None:
    record = record_of({})
    values = record["values"]
    assert isinstance(values, dict)
    values[DATE_TIME_FORMAT] = {"throws": "TypeError: Not implemented."}
    values[DATE_STRINGS] = {"value": "not an object"}
    values[TIME_ZONE_OFFSETS] = {"timeout": True}

    assert script_normal_form(record, _PAGE_URL) == record


def test_the_record_itself_stays_as_it_was() -> None:
    record = machine_record(1)
    text = json.dumps(record)

    script_normal_form(record, _PAGE_URL)

    assert json.dumps(record) == text


def test_the_places_of_the_machine_and_of_the_run_are_each_named_once() -> None:
    places = [*MACHINE_PLACES, *RUN_PLACES]

    assert len(set(places)) == len(places)
    assert all(place.name is not None for place in MACHINE_PLACES if isinstance(place, Getter))


def test_machine_values_come_in_the_order_of_their_places() -> None:
    record = record_of(
        {
            Computed(DATE_TIME_FORMAT, ("timeZone",)): "Europe/Berlin",
            Getter("globalThis", "innerWidth"): 1280,
            Getter("screen", "width"): 1536,
        }
    )

    assert list(machine_values(record)) == [
        (Getter("globalThis", "innerWidth"), 1280),
        (Getter("screen", "width"), 1536),
        (Computed(DATE_TIME_FORMAT, ("timeZone",)), "Europe/Berlin"),
    ]


def test_a_place_is_written_as_where_it_is_in_the_record() -> None:
    assert str(Getter("screen.orientation", "type")) == "screen.orientation.type"
    assert str(Getter("performance.timing", None)) == "performance.timing"
    assert str(Computed(DATE_STRINGS, ("winter", "toString"))) == f'{DATE_STRINGS}["winter"]["toString"]'
    assert str(Styled("outline-width")) == 'getComputedStyle(): ...["outline-width"]'


# The page's origin


def location_record(port: str) -> dict[str, RecordValue]:
    origin = "https://capture.test" + (f":{port}" if port else "")
    return record_of(
        {
            Getter("location", "href"): f"{origin}/script/page",
            Getter("location", "origin"): origin,
            Getter("location", "host"): origin.removeprefix("https://"),
            Getter("location", "hostname"): "capture.test",
            Getter("location", "port"): port,
            Getter("location", "pathname"): "/script/page",
            Getter("document", "domain"): "capture.test",
        }
    )


def test_the_pages_origin_name_and_port_go_behind_placeholders() -> None:
    form = script_normal_form(location_record("8448"), _PAGE_URL)

    assert getters_of(form, "location") == {
        "href": "<origin>/script/page",
        "origin": "<origin>",
        "host": "<authority>",
        "hostname": "<host>",
        "port": PORT_PLACEHOLDER,
        "pathname": "/script/page",
        "kept": "a value of Chrome's",
    }
    assert getters_of(form, "document")["domain"] == "<host>"


def test_a_longer_name_or_port_is_not_the_pages() -> None:
    record = record_of(
        {
            Getter("a", "other_origin_of_the_site"): "https://other.capture.test:8448/x",
            Getter("a", "other_port"): "https://capture.test:84480/x",
            Getter("a", "longer_name"): "capture.tests",
            Getter("a", "in_a_sentence"): "Failed to reach capture.test:8448.",
        }
    )

    assert getters_of(script_normal_form(record, _PAGE_URL), "a") == {
        "other_origin_of_the_site": "https://other.capture.test:8448/x",
        "other_port": "https://<host>:84480/x",
        "longer_name": "capture.tests",
        "in_a_sentence": "Failed to reach <authority>.",
        "kept": "a value of Chrome's",
    }


def test_the_other_origin_of_the_site_and_the_other_site_have_placeholders_of_their_own() -> None:
    record = record_of(
        {
            Getter("location", "href"): "https://cross-site.test:8448/script/cross-site-frame/frame",
            Getter("location", "host"): "cross-site.test:8448",
            Getter("location", "hostname"): "cross-site.test",
            Getter("location", "port"): "8448",
            Getter("document", "referrer"): "https://capture.test:8448/",
            Getter("document", "domain"): "cross-site.test",
            Getter("a", "same_site"): "https://same-site.capture.test:8448/x",
            Getter("a", "same_site_host"): "same-site.capture.test",
        }
    )

    form = script_normal_form(record, _PAGE_URL)

    assert getters_of(form, "location") == {
        "href": "<cross-site-origin>/script/cross-site-frame/frame",
        "host": "<cross-site-authority>",
        "hostname": CROSS_SITE_HOST_PLACEHOLDER,
        "port": PORT_PLACEHOLDER,
        "kept": "a value of Chrome's",
    }
    assert getters_of(form, "document") == {
        "referrer": "<origin>/",
        "domain": CROSS_SITE_HOST_PLACEHOLDER,
        "kept": "a value of Chrome's",
    }
    assert getters_of(form, "a") == {
        "same_site": "<same-site-origin>/x",
        "same_site_host": SAME_SITE_HOST_PLACEHOLDER,
        "kept": "a value of Chrome's",
    }


# Where the probe runs


def test_a_frame_keeps_its_own_viewport_and_hides_the_rest_of_the_machine() -> None:
    record = machine_record(1)

    form = script_normal_form(record, _PAGE_URL, FRAME_MACHINE_PLACES)

    kept = {str(place) for place in MACHINE_PLACES if place not in FRAME_MACHINE_PLACES}
    assert kept == {
        "globalThis.innerWidth",
        "globalThis.innerHeight",
        "visualViewport.width",
        "visualViewport.height",
        'viewport.segments["0"].width',
        'viewport.segments["0"].height',
        'viewport.segments["0"].right',
        'viewport.segments["0"].bottom',
        f'{MEDIA_KEYWORDS}["orientation"]',
        f'{MEDIA_AGREEMENT}["width = innerWidth"]',
        f'{MEDIA_AGREEMENT}["height = innerHeight"]',
        f'{MEDIA_AGREEMENT}["aspect-ratio = innerWidth / innerHeight"]',
    }
    assert getters_of(form, "globalThis")["innerWidth"] == "value 1 of globalThis.innerWidth"
    assert getters_of(form, "globalThis")["outerWidth"] == "<machine>"
    assert [value for _, value in machine_values(form, FRAME_MACHINE_PLACES)] == ["<machine>"] * len(
        FRAME_MACHINE_PLACES
    )


def test_a_worker_has_the_processors_the_memory_the_network_windows_and_the_time_zone_of_the_machine() -> None:
    paths = {
        place.path if isinstance(place, Getter) else place.key if isinstance(place, Computed) else place.name
        for place in WORKER_MACHINE_PLACES
    }

    assert paths == {
        "navigator",
        "navigator.connection",
        "navigator.userAgentData.getHighEntropyValues()",
        DATE_TIME_FORMAT,
        'new Intl.DateTimeFormat(undefined, {hour: "numeric"}).resolvedOptions()',
        TIME_ZONE_OFFSETS,
        DATE_STRINGS,
    }
    assert set(WORKER_MACHINE_PLACES) < set(MACHINE_PLACES)
    assert Getter("navigator", "maxTouchPoints") not in WORKER_MACHINE_PLACES


# The style that the fourth step read


def test_a_snapped_width_is_machine_in_each_style_and_the_rest_of_each_style_stays() -> None:
    order = f"{STYLE}the properties in order"
    hr = f"{STYLE}<hr>, where it differs from <div>"
    record = record_of({Styled("border-top-width"): "1.6px", Styled("outline-width"): "2.4px"})
    values = record["values"]
    assert isinstance(values, dict)
    values[order] = {"value": ["border-top-width", "color"]}
    values[hr] = {"value": {"border-top-width": "0.8px", "color": "rgb(128, 128, 128)"}}
    values["CSS.supports(): x"] = {"value": {"border-top-width": "1.6px"}}

    form = script_normal_form(record, _PAGE_URL)

    form_values = form["values"]
    assert isinstance(form_values, dict)
    assert form_values[_STYLE_KEY] == {
        "value": {"border-top-width": "<machine>", "outline-width": "<machine>", "color": "rgb(0, 0, 0)"}
    }
    assert form_values[hr] == {"value": {"border-top-width": "<machine>", "color": "rgb(128, 128, 128)"}}
    assert form_values[order] == values[order]
    assert form_values["CSS.supports(): x"] == values["CSS.supports(): x"]


def test_a_frame_hides_the_snapped_widths_and_a_worker_has_no_style() -> None:
    styled = {place for place in MACHINE_PLACES if isinstance(place, Styled)}

    assert {place.name for place in styled} == set(SNAPPED_WIDTHS)
    assert styled <= set(FRAME_MACHINE_PLACES)
    assert not styled & set(WORKER_MACHINE_PLACES)


def test_a_width_of_text_is_not_looked_in_for_a_number_of_the_machine() -> None:
    raw = record_of({Getter("navigator.connection", "rtt"): 100})
    form = script_normal_form(raw, _PAGE_URL)
    values = form["values"]
    assert isinstance(values, dict)
    values[f"{TEXT}the widths in device pixels in serif"] = {"value": {"16": [100, 107.203125]}}
    values["matchMedia(): x"] = {"value": 100}

    assert machine_values_shown(raw, form) == (1, ['values["matchMedia(): x"]["value"]'])


def test_each_run_hides_the_places_of_the_machine_where_its_probe_runs() -> None:
    places = {run.case: run.machine_places for run in SCRIPT_RUNS}

    assert places == {
        "page": MACHINE_PLACES,
        "same_origin_frame": FRAME_MACHINE_PLACES,
        "srcdoc_frame": FRAME_MACHINE_PLACES,
        "cross_site_frame": FRAME_MACHINE_PLACES,
        "worker": WORKER_MACHINE_PLACES,
    }


def test_the_normal_form_does_not_depend_on_the_pages_port() -> None:
    first = script_normal_form(location_record("8448"), "https://capture.test:8448/script/page")
    second = script_normal_form(location_record("50123"), "https://capture.test:50123/script/page")

    assert getters_of(first, "location") == getters_of(second, "location")


def test_a_page_at_its_schemes_own_port_has_no_port_to_hide() -> None:
    form = script_normal_form(location_record(""), "https://capture.test/script/page")

    assert getters_of(form, "location")["host"] == "<authority>"
    assert getters_of(form, "location")["port"] == ""


@pytest.mark.parametrize("url", ["https://capture.test:443/script/page", "http://capture.test:80/script/page"])
def test_a_port_that_is_the_schemes_own_is_left_out_as_a_page_leaves_it_out(url: str) -> None:
    scheme = url.partition(":")[0]
    record = record_of(
        {
            Getter("location", "origin"): f"{scheme}://capture.test",
            Getter("location", "href"): f"{scheme}://capture.test/script/page",
            Getter("location", "port"): "",
        }
    )

    assert getters_of(script_normal_form(record, url), "location") == {
        "origin": "<origin>",
        "href": "<origin>/script/page",
        "port": "",
        "kept": "a value of Chrome's",
    }


def test_a_page_with_no_origin_keeps_its_strings() -> None:
    record = location_record("8448")

    assert getters_of(script_normal_form(record, None), "location") == getters_of(record, "location")


def test_an_address_with_no_origin_is_refused() -> None:
    with pytest.raises(ValueError, match="has no origin"):
        script_normal_form(location_record("8448"), "about:blank")


# The values of the machine that a Normal Form shows


def leaky_record() -> dict[str, RecordValue]:
    return record_of(
        {
            Getter("globalThis", "innerWidth"): 1371,
            Getter("globalThis", "devicePixelRatio"): 1.25,
            Getter("navigator", "hardwareConcurrency"): 8,
            Computed(DATE_TIME_FORMAT, ("timeZone",)): "Europe/Berlin",
            Computed(TIME_ZONE_OFFSETS): [-60, -60, -60, -120, -120, -120, -120, -120, -120, -120, -60, -60],
            Computed("matchMedia(): the keywords that match", ("prefers-color-scheme",)): ["dark"],
        }
    )


def test_a_normal_form_shows_none_of_the_values_it_hides() -> None:
    raw = leaky_record()

    sought, shown = machine_values_shown(raw, script_normal_form(raw, _PAGE_URL))

    # The width, the zone, its offsets and the one of them of 100 or more. A small number, a scale and a keyword could be
    # anything's.
    assert (sought, shown) == (4, [])


def test_a_value_of_the_machine_that_another_place_holds_shows() -> None:
    raw = leaky_record()
    form = script_normal_form(raw, _PAGE_URL)
    objects = form["objects"]
    assert isinstance(objects, list)
    objects.append({"path": "document.body", "kind": "instance", "own": [["width", "w-c", 1371]], "get": [["x", 1371]]})
    objects.append({"path": "Intl", "kind": "instance", "calls": [["f", ["throws", "RangeError: Europe/Berlin?"]]]})
    values = form["values"]
    assert isinstance(values, dict)
    values["offsets"] = {"value": [-60, -60, -60, -120, -120, -120, -120, -120, -120, -120, -60, -60]}

    _, shown = machine_values_shown(raw, form)

    # Not the number among the own properties, where an interface's constants are.
    assert shown == ["document.body get x", "Intl calls f", 'values["offsets"]["value"]']


def test_a_place_whose_value_the_case_decides_is_not_looked_in() -> None:
    raw = record_of({Getter("globalThis", "screenY"): 150, Computed(MEDIA_KEYWORDS, ("orientation",)): ["portrait"]})
    form = record_of(
        {
            Getter("globalThis", "screenY"): "<machine>",
            Getter("globalThis", "innerHeight"): 150,
            Computed(MEDIA_KEYWORDS, ("orientation",)): "<machine>",
        }
    )
    places = (Getter("globalThis", "screenY"), Computed(MEDIA_KEYWORDS, ("orientation",)))

    assert machine_values_shown(raw, form, places) == (1, ["globalThis get innerHeight"])
    assert machine_values_shown(raw, form, places, (Getter("globalThis", "innerHeight"),)) == (1, [])


def test_what_shows_is_named_by_its_place_and_never_by_its_value() -> None:
    raw = leaky_record()
    form = record_of({Getter("screen", "availWidth"): 1371})

    _, shown = machine_values_shown(raw, form)

    assert shown == ["screen get availWidth"]
    assert "1371" not in " ".join(shown)


# The raw record


def test_a_raw_record_reads_back_as_it_was_written() -> None:
    record = machine_record(1)

    text = dumps_script_raw_record(_PAGE_URL, ["127.0.0.1"], record)
    raw = read_script_raw_record(text)

    assert (raw.url, raw.peers, raw.record) == (_PAGE_URL, ("127.0.0.1",), record)
    # The record in it is written as a Baseline is, a line for each property.
    assert text.count("\n") > dumps_record(record).count("\n")


@pytest.mark.parametrize("text", ["[]", '{"url": "x", "peers": []}', '{"url": 1, "peers": [], "record": {}}'])
def test_what_is_no_raw_record_is_refused(text: str) -> None:
    with pytest.raises(ValueError, match="not a raw record"):
        read_script_raw_record(text)


# The Baselines


def test_the_wires_parity_checks_do_not_read_a_baseline_of_a_script_fingerprint(tmp_path: Path) -> None:
    path = tmp_path / "157" / SCRIPT_DIRECTORY / "page.json"
    path.parent.mkdir(parents=True)
    path.write_text(dumps_record(script_normal_form(machine_record(1), _PAGE_URL)), encoding="utf-8")

    assert load_baselines(tmp_path) == []


_SCRIPT_BASELINES = sorted(BASELINES_DIRECTORY.glob(f"*/{SCRIPT_DIRECTORY}/*.json"))
_RUNS = {run.case: run for run in SCRIPT_RUNS}


def test_the_budgets_are_the_owners() -> None:
    budgets = {run.case: run.budget for run in SCRIPT_RUNS}

    assert budgets == {
        "page": 1_500_000,
        "same_origin_frame": 50_000,
        "srcdoc_frame": 50_000,
        "cross_site_frame": 50_000,
        "worker": 250_000,
    }


@pytest.mark.parametrize("path", _SCRIPT_BASELINES, ids=lambda path: path.relative_to(BASELINES_DIRECTORY).as_posix())
def test_each_baseline_of_a_script_fingerprint_is_a_normal_form_within_its_budget(path: Path) -> None:
    """The first case's file is its Normal Form, and a later case's what of its Normal Form differs from the first's."""
    text = path.read_text(encoding="utf-8")
    run = _RUNS[path.stem]
    if run == TOP_LEVEL_PAGE:
        form = read_record(text)
        assert dumps_record(form) == text
    else:
        delta = read_script_delta(text)
        assert dumps_script_delta(delta) == text
        first = path.with_name(f"{TOP_LEVEL_PAGE.case}.json").read_text(encoding="utf-8")
        form = with_script_delta(read_record(first), delta)

    assert len(text.encode()) <= run.budget
    assert all(value == "<machine>" for _, value in machine_values(form, run.machine_places))
    assert "capture.test" not in text
    assert "cross-site.test" not in text
