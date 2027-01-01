"""Tests of the script that writes the table a Session's Machine is drawn from. They need no native library or network."""

import dataclasses
import itertools
import json
import urllib.parse
from collections import Counter, defaultdict
from fractions import Fraction
from pathlib import Path
from typing import Any

import pytest

from tools.release.gpus import FAMILIES, VENDORS
from tools.release.machines import (
    STATISTICS,
    STATISTICS_PATH,
    TABLE_PATH,
    MachineTableError,
    Source,
    approximated_device_memory,
    display_shares,
    dumps_statistics,
    dumps_table,
    groups_but_the_gpu,
    logical_processors,
    read_statistics,
    table_data,
)
from tools.release.time_zones import TIME_ZONES_PATH, dumps_time_zones, windows_time_zones

REPOSITORY = Path(__file__).parents[2]

SOURCES = (
    STATISTICS.windows_versions,
    STATISTICS.css_displays,
    STATISTICS.pixel_displays,
    STATISTICS.memory,
    STATISTICS.processor_cores,
    STATISTICS.gpu_vendors,
    STATISTICS.gpu_models,
)


def rows(data: dict[str, Any], group: str) -> list[dict[str, Any]]:
    return data["groups"][group]["rows"]


def test_the_table_is_byte_for_byte_what_the_statistics_write() -> None:
    assert dumps_table(table_data()).encode() == TABLE_PATH.read_bytes()


def test_the_statistics_are_byte_for_byte_what_they_write(tmp_path: Path) -> None:
    path = tmp_path / "statistics.json"
    path.write_text(dumps_statistics(STATISTICS), encoding="utf-8", newline="\n")

    assert path.read_bytes() == STATISTICS_PATH.read_bytes()
    assert read_statistics(path) == STATISTICS


def test_the_table_is_json_with_one_line_for_each_row() -> None:
    text = dumps_table(table_data())
    data = table_data()

    assert json.loads(text) == data
    assert text.count('"weight"') == sum(len(group["rows"]) for group in data["groups"].values())
    assert text.count("\n") == len(text.splitlines())


# Cases of third_party/blink/common/device_memory/approximated_device_memory_unittest.cc, none of them Android's.
@pytest.mark.parametrize(
    ("mib", "gib"),
    [
        (128, 2),
        (2048, 2),
        (3000, 2),
        (5120, 4),
        (8192, 8),
        (16384, 16),
        (32768, 32),
        (64385, 32),
    ],
)
def test_the_memory_is_rounded_as_chrome_on_a_desktop_rounds_it(mib: int, gib: int) -> None:
    assert approximated_device_memory(mib) == gib


@pytest.mark.parametrize(("gb", "gib"), [(3, 2), (7, 8), (64, 32)])
def test_each_size_of_memory_of_the_firefox_report_counts_as_what_chrome_sends(gb: int, gib: int) -> None:
    memory = Source("", "", {f"{gb}GB": 1.0, "Other": 5.0})
    groups = groups_but_the_gpu(dataclasses.replace(STATISTICS, memory=memory))

    assert groups["memory"]["rows"] == [{"memory": gib, "weight": 1_000_000}]


def test_a_memory_that_is_no_size_is_an_error() -> None:
    with pytest.raises(MachineTableError, match="'lots' is no size of memory"):
        table_data(dataclasses.replace(STATISTICS, memory=Source("", "", {"lots": 1.0})))


def test_shares_that_do_not_name_windows_10_and_11_are_an_error() -> None:
    with pytest.raises(MachineTableError, match="Win11 and Win10"):
        table_data(dataclasses.replace(STATISTICS, windows_versions=Source("", "", {"Win11": 100.0})))


def test_a_display_is_split_between_scales_by_the_sizes_they_give_in_css_pixels() -> None:
    shares = display_shares({"1920x1080": 30.0, "1536x864": 10.0, "800x600": 9.0}, {"1920x1080": 50.0, "Other": 9.0})

    assert {(display.width, display.height, display.scale): share for display, share in shares.items()} == {
        (1920, 1080, Fraction(1)): pytest.approx(37.5),
        (1920, 1080, Fraction(5, 4)): pytest.approx(12.5),
    }


def test_a_size_in_css_pixels_that_two_displays_give_is_shared_by_their_shares() -> None:
    # 1280x720 is 1920x1080 at 150% and 2560x1440 at 200%.
    shares = display_shares({"1280x720": 4.0, "2560x1440": 6.0}, {"1920x1080": 30.0, "2560x1440": 10.0})

    assert {(display.width, display.scale): share for display, share in shares.items()} == {
        (1920, Fraction(3, 2)): pytest.approx(30.0),
        (2560, Fraction(1)): pytest.approx(10.0 * 6 / 7),
        (2560, Fraction(2)): pytest.approx(10.0 * 1 / 7),
    }


def test_a_display_whose_sizes_in_css_pixels_none_names_is_at_100_percent() -> None:
    shares = display_shares({"1920x1080": 30.0}, {"1024x768": 1.0})

    assert {(display.width, display.scale): share for display, share in shares.items()} == {(1024, Fraction(1)): 1.0}


def test_each_windows_has_the_same_displays_and_windows_at_the_same_weights() -> None:
    displays = rows(table_data(), "display")
    by_windows = {
        windows: [
            (row["window_state"], row["display_width"], row["display_height"], row["scale"], row["weight"])
            for row in displays
            if row["windows"] == windows
        ]
        for windows in (10, 11)
    }

    assert by_windows[10] == by_windows[11]
    assert sum(weight for *_, weight in by_windows[11]) == pytest.approx(1_000_000, abs=len(by_windows[11]))
    without_weights = [{name: value for name, value in row.items() if name != "weight"} for row in displays]
    assert {
        "windows": 11,
        "display_width": 1920,
        "display_height": 1080,
        "scale": 1.25,
        "work_area_x": 0,
        "work_area_y": 0,
        "work_area_width": 1536,
        "work_area_height": 864 - 48,
        "window_state": "maximised",
        "window_x": 0,
        "window_y": 0,
        "window_width": 1536,
        "window_height": 864 - 48,
        "viewport_width": 1536,
        "viewport_height": 864 - 48 - 86,
    } in without_weights
    assert {
        "windows": 10,
        "display_width": 1920,
        "display_height": 1080,
        "scale": 1.25,
        "work_area_x": 0,
        "work_area_y": 0,
        "work_area_width": 1536,
        "work_area_height": 864 - 40,
        "window_state": "normal",
        "window_x": 10,
        "window_y": 10,
        "window_width": 1050,
        "window_height": 864 - 40 - 20,
        "viewport_width": 1050 - 14,
        "viewport_height": 864 - 40 - 20 - 95,
    } in without_weights


def test_the_table_credits_each_source_and_says_its_licence() -> None:
    data = table_data()

    assert data["licence"] == "CC-BY-SA-3.0"
    for source in SOURCES:
        assert f"{source.credit}, {source.url}, under CC BY-SA 3.0" in data["credits"]
    assert any("https://creativecommons.org/licenses/by-sa/3.0/" in line for line in data["credits"])


def test_the_notice_that_goes_with_the_table_names_the_site_of_each_source() -> None:
    notice = (REPOSITORY / "MACHINE_TABLE_NOTICE").read_text(encoding="utf-8")

    for source in SOURCES:
        assert f"https://{urllib.parse.urlsplit(source.url).netloc}/" in notice


@pytest.mark.parametrize(("cores", "processors"), [(8, 16), (10, 16), (14, 20)])
def test_cores_count_as_logical_processors_by_the_owners_rule(cores: int, processors: int) -> None:
    assert logical_processors(cores) == processors


def test_more_cores_than_chrome_on_windows_counts_are_an_error() -> None:
    with pytest.raises(MachineTableError, match="33 cores give more logical processors"):
        logical_processors(33)


def test_the_processors_add_up_the_cores_that_give_the_same_and_leave_out_other() -> None:
    cores = Source("Firefox, CPU Cores", "https://example.test/", {"8": 40.0, "10": 40.0, "Other": 20.0})
    groups = groups_but_the_gpu(dataclasses.replace(STATISTICS, processor_cores=cores))

    assert groups["processors"]["rows"] == [{"processors": 16, "weight": 1_000_000}]


def test_a_number_of_cores_that_is_no_number_is_an_error() -> None:
    cores = Source("Firefox, CPU Cores", "https://example.test/", {"four": 100.0})

    with pytest.raises(MachineTableError, match="'four' is no number of processor cores"):
        table_data(dataclasses.replace(STATISTICS, processor_cores=cores))


# The GPU, whose weights follow from the other groups'


def drawn_gpus(data: dict[str, Any]) -> tuple[dict[int, float], float]:
    """Return how often a whole Machine has each GPU, by its id, worked out from every Machine that the table can draw,
    and how often it has one by the row that goes with any Machine.
    """
    # What a GPU has ranges for, and the group of each.
    groups = {
        "processors": "processors",
        "memory": "memory",
        "display_width": "display",
        "refresh_rate": "refresh_rate",
    }
    values: list[list[tuple[int, float]]] = []
    for name, group in groups.items():
        weights: Counter[int] = Counter()
        for row in rows(data, group):
            weights[row[name]] += row["weight"]
        values.append([(value, weight / weights.total()) for value, weight in weights.items()])
    drawn: defaultdict[int, float] = defaultdict(float)
    by_the_last_row = 0.0
    for machine in itertools.product(*values):
        held = dict(zip(groups, machine, strict=True))
        fitting = [
            row
            for row in rows(data, "gpu")
            if all(
                (least is None or held[name][0] >= least) and (most is None or held[name][0] <= most)
                for name, (least, most) in row["fits"].items()
            )
        ]
        total = sum(row["weight"] for row in fitting)
        for row in fitting:
            share = row["weight"] / total
            for _, part in machine:
                share *= part
            drawn[row["gpu_device_id"]] += share
            if not row["fits"]:
                by_the_last_row += share
    return drawn, by_the_last_row


@pytest.mark.parametrize("no_longer_named", [(), ("gen9lp-geminilake",)], ids=["saved", "without-gemini-lake"])
def test_whole_machines_have_the_shares_of_vendors_and_families(no_longer_named: tuple[str, ...]) -> None:
    vendors = STATISTICS.gpu_vendors.shares
    # Firefox may stop naming a family, as docs/releasing.md says, and its GPUs then have no share.
    models = defaultdict(float, STATISTICS.gpu_models.shares)
    for name in no_longer_named:
        models.pop(name, None)
    of_ours = sum(vendors[vendor] for vendor in VENDORS)
    drawn, _ = drawn_gpus(table_data(dataclasses.replace(STATISTICS, gpu_models=Source("", "", dict(models)))))

    assert sum(drawn.values()) == pytest.approx(1)
    for vendor in VENDORS:
        families = [family for family in FAMILIES if family.vendor == vendor]
        of_the_vendor = sum(drawn[gpu.device_id] for family in families for gpu in family.gpus)
        named = sum(models[name] for family in families for name in family.models)
        assert of_the_vendor == pytest.approx(vendors[vendor] / of_ours, abs=0.0001)
        for family in families:
            if not family.models:
                share = (vendors[vendor] - named) * family.owner_share / 100
            elif any(not other.models for other in families):
                share = sum(models[name] for name in family.models)
            else:
                share = vendors[vendor] * sum(models[name] for name in family.models) / named
            each = [drawn[gpu.device_id] for gpu in family.gpus]
            assert each == [pytest.approx(share / of_ours / len(each), abs=0.0001)] * len(each), family


def test_few_machines_go_with_no_gpu() -> None:
    _, by_the_last_row = drawn_gpus(table_data())

    # When a refresh makes this fail, more Machines have a GPU outside its ranges: look at those in tools/release/gpus.py.
    assert by_the_last_row < 0.004


def test_the_owners_shares_of_a_vendor_are_whole() -> None:
    for vendor in VENDORS:
        shares = [family.owner_share for family in FAMILIES if family.vendor == vendor]
        assert sum(shares) == pytest.approx(100 if any(shares) else 0)


def test_a_family_that_firefox_no_longer_names_leaves_the_table() -> None:
    models = {name: share for name, share in STATISTICS.gpu_models.shares.items() if name != "gen9lp-geminilake"}
    data = table_data(dataclasses.replace(STATISTICS, gpu_models=Source("", "", models)))

    assert 0x3185 not in {row["gpu_device_id"] for row in rows(data, "gpu")}
    assert sum(share for device, share in drawn_gpus(data)[0].items() if device < 0x1002) > 0


@pytest.mark.parametrize(
    ("field", "shares", "message"),
    [
        ("gpu_vendors", {"Intel": 60.0, "AMD": 20.0}, "the shares of vendors have to name Intel, AMD, NVIDIA"),
        ("gpu_models", {"GFX9-RENOIR": 5.0}, "the shares of models name no family of Intel"),
        ("gpu_models", {"gen12-raptorlake": 5.0, "GFX9-RENOIR": 20.0}, "the families of AMD have a larger share"),
        ("gpu_models", {"Skylake (GT2)": 20.0}, "the GPU 0xA780, which goes with any Machine, has no share"),
        (
            "gpu_models",
            {**STATISTICS.gpu_models.shares, "gen12-arl": 12.0},
            r"Intel\(R\) Graphics \(0x7D67\) goes with too few",
        ),
        ("memory", {"2GB": 100.0}, "no Machine goes with"),
        ("memory", {"2GB": 97.0, "8GB": 2.0, "32GB": 1.0}, "of Machines go with no GPU"),
    ],
    ids=[
        "no-nvidia",
        "no-family-of-intel",
        "families-beyond-amd",
        "no-last-resort",
        "too-few-machines",
        "no-machine",
        "no-gpu",
    ],
)
def test_gpus_that_cannot_have_their_shares_are_an_error(field: str, shares: dict[str, float], message: str) -> None:
    changed: dict[str, Any] = {field: Source("", "", shares)}

    with pytest.raises(MachineTableError, match=message):
        table_data(dataclasses.replace(STATISTICS, **changed))


def test_the_time_zones_are_the_first_of_each_region_of_icus_table() -> None:
    table = """windowsZones:table(nofallback){
    mapTimezones{
        "Eastern Standard Time"{
            001{"America/New_York"}
            CA{"America/Toronto America/Iqaluit"}
            US{
                "America/New_York America/Detroit America/Indiana/Petersburg America/"
                "Indiana/Vincennes"
            }
        }
        "UTC"{
            001{"Etc/UTC"}
            ZZ{"Etc/UTC Etc/GMT"}
        }
    }
}
"""

    assert windows_time_zones(table) == ["America/New_York", "America/Toronto", "UTC"]


def test_the_time_zones_have_one_line_for_each_zone_and_their_licence() -> None:
    listed = json.loads(TIME_ZONES_PATH.read_text(encoding="utf-8"))

    assert TIME_ZONES_PATH.read_text(encoding="utf-8") == dumps_time_zones(listed["source"], listed["time_zones"])
    assert listed["licence"] == "Unicode-3.0"
    assert listed["time_zones"] == sorted(set(listed["time_zones"]))
