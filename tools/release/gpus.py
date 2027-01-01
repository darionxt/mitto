"""The GPUs that a Session's Machine can claim: the share of each, the Machines it goes with, and its weight in the table.

Each GPU goes with Machines whose processors, memory, display width and refresh rate lie in its ranges, and a draw takes
one of those that go with the values drawn before. Drawn by their shares alone, GPUs that go with few Machines would be
drawn too seldom, so their weights are worked out from the other groups of the table, such that Machines drawn whole have
the shares. A GPU of a processor that Windows 11 does not support has a row for each Windows, of which the one for
Windows 11 is light. See docs/persona.md, "The GPU", for where the shares, the ids, the names and the ranges come from.
"""

import itertools
import math
from collections import Counter, defaultdict
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from typing import Any

__all__ = ["FAMILIES", "VENDORS", "Gpu", "GpuFamily", "GpuShareError", "families_apart", "gpu_rows"]

type Range = tuple[int | None, int | None]
"""The least and the most of a value, each None where there is none."""

VENDORS = ("Intel", "AMD", "NVIDIA")
"""The vendors of the table's GPUs. What Firefox counts for others, such as Apple, counts for nothing."""


class GpuShareError(Exception):
    """The GPUs cannot have the shares that the statistics give them."""


@dataclass(frozen=True, slots=True)
class Gpu:
    """One GPU, and the Machines that it goes with.

    Attributes:
        device_id: Its PCI device id.
        name: What its driver calls it on Windows.
        processors: The logical processors of the Machines it goes with.
        memory: Their memory in GiB, as Chrome rounds it.
        display_width: The width of their display in pixels.
        refresh_rate: The refresh rate of their display in hertz.
        before_windows_11: Whether it is part of a processor that Microsoft does not list for Windows 11, so that it goes
            with Windows 10, and with Windows 11 in few Machines.
    """

    device_id: int
    name: str
    processors: Range
    memory: Range
    display_width: Range
    refresh_rate: Range
    before_windows_11: bool = False


@dataclass(frozen=True, slots=True)
class _Row:
    """One row of a GPU, before its weight is known.

    Attributes:
        place: Which GPU it is of, by its place among those that have a share.
        ranges: The Machines that it goes with, by the names of _RANGED.
        part: How much of the GPU's weight it has.
    """

    place: int
    ranges: Mapping[str, Range]
    part: float = 1


@dataclass(frozen=True, slots=True)
class GpuFamily:
    """GPUs that share one share equally.

    Attributes:
        vendor: Who makes them.
        models: The names that the Firefox Public Data Report gives the family, whose shares add up to its own, or none.
        owner_share: The owner's share, in percent of what Firefox leaves without a name of the vendor's GPUs, for a
            family with no such name.
        gpus: The GPUs.
    """

    vendor: str
    models: tuple[str, ...]
    owner_share: float
    gpus: tuple[Gpu, ...]


_ANY = (None, None)
_TO_75_HZ = (None, 75)


def _named(vendor: str, models: str | tuple[str, ...], *gpus: Gpu) -> GpuFamily:
    return GpuFamily(vendor, (models,) if isinstance(models, str) else models, 0, gpus)


def _owners(vendor: str, share: float, *gpus: Gpu) -> GpuFamily:
    return GpuFamily(vendor, (), share, gpus)


FAMILIES = (
    _named(
        "Intel",
        "Ivy Bridge (GT2)",
        Gpu(0x0162, "Intel(R) HD Graphics 4000", (8, 8), (None, 16), (None, 1920), _TO_75_HZ, before_windows_11=True),
        Gpu(0x0166, "Intel(R) HD Graphics 4000", (4, 8), (None, 16), (None, 1920), _TO_75_HZ, before_windows_11=True),
    ),
    _named(
        "Intel",
        "Ivy Bridge (GT1)",
        Gpu(0x0152, "Intel(R) HD Graphics", (4, 4), (None, 16), (None, 1920), _TO_75_HZ, before_windows_11=True),
    ),
    _named(
        "Intel",
        "Haswell (GT2)",
        Gpu(0x0412, "Intel(R) HD Graphics 4600", (4, 8), _ANY, (None, 2560), _TO_75_HZ, before_windows_11=True),
        Gpu(0x0A16, "Intel(R) HD Graphics Family", (4, 4), (None, 16), (None, 1920), _TO_75_HZ, before_windows_11=True),
        Gpu(0x0416, "Intel(R) HD Graphics 4600", (4, 8), _ANY, (None, 2560), _TO_75_HZ, before_windows_11=True),
    ),
    _named(
        "Intel",
        "Skylake (GT2)",
        Gpu(0x1912, "Intel(R) HD Graphics 530", (4, 8), _ANY, _ANY, _TO_75_HZ, before_windows_11=True),
        Gpu(0x1916, "Intel(R) HD Graphics 520", (4, 4), _ANY, _ANY, _TO_75_HZ, before_windows_11=True),
    ),
    _named(
        "Intel",
        ("Kaby Lake (GT2)", "Kaby Lake (GT1.5)"),
        Gpu(0x5912, "Intel(R) HD Graphics 630", (4, 8), _ANY, _ANY, _TO_75_HZ, before_windows_11=True),
        Gpu(0x5916, "Intel(R) HD Graphics 620", (4, 4), _ANY, _ANY, _TO_75_HZ, before_windows_11=True),
        Gpu(0x5917, "Intel(R) UHD Graphics 620", (4, 8), _ANY, _ANY, _TO_75_HZ),
    ),
    _named(
        "Intel",
        "Coffee Lake (GT2)",
        Gpu(0x3E92, "Intel(R) UHD Graphics 630", (12, 12), _ANY, _ANY, _ANY),
        Gpu(0x3E9B, "Intel(R) UHD Graphics 630", (8, 16), _ANY, (1920, None), _ANY),
        Gpu(0x9BC5, "Intel(R) UHD Graphics 630", (12, 20), _ANY, _ANY, _ANY),
        Gpu(0x3EA0, "Intel(R) UHD Graphics 620", (4, 8), _ANY, _ANY, _TO_75_HZ),
        Gpu(0x9B41, "Intel(R) UHD Graphics", (4, 8), _ANY, _ANY, _TO_75_HZ),
    ),
    _named(
        "Intel",
        "gen9lp-geminilake",
        Gpu(0x3185, "Intel(R) UHD Graphics 600", (4, 4), (None, 8), (None, 1920), (None, 60)),
    ),
    _named(
        "Intel",
        "gen11-icelake-gt1",
        Gpu(0x8A56, "Intel(R) UHD Graphics", (4, 8), _ANY, _ANY, _TO_75_HZ),
    ),
    _named(
        "Intel",
        "gen12-tigerlake-gt2",
        Gpu(0x9A49, "Intel(R) Iris(R) Xe Graphics", (8, 8), (4, None), _ANY, _ANY),
    ),
    _named(
        "Intel",
        "gen12-alderlake-gt1",
        Gpu(0x4692, "Intel(R) UHD Graphics 730", (8, 12), (4, None), _ANY, _ANY),
        Gpu(0x4680, "Intel(R) UHD Graphics 770", (16, 24), (8, None), _ANY, _ANY),
    ),
    _named(
        "Intel",
        "gen12-alderlake-gt2",
        Gpu(0x46A6, "Intel(R) Iris(R) Xe Graphics", (16, 20), (8, None), _ANY, _ANY),
        Gpu(0x46A8, "Intel(R) Iris(R) Xe Graphics", (12, 12), (8, None), _ANY, _ANY),
    ),
    _named(
        "Intel",
        "gen12-raptorlake",
        Gpu(0xA7A0, "Intel(R) Iris(R) Xe Graphics", (16, 20), (8, None), _ANY, _ANY),
        Gpu(0xA780, "Intel(R) UHD Graphics 770", (20, 32), (8, None), _ANY, _ANY),
    ),
    # Its processors have 18 and 22 threads, which the table does not have, so 16 stands in for 18.
    _named(
        "Intel",
        "gen12-mtl",
        Gpu(0x7D55, "Intel(R) Arc(TM) Graphics", (16, 22), (8, None), (1920, None), _ANY),
    ),
    _named(
        "Intel",
        "gen12-arl",
        Gpu(0x7D67, "Intel(R) Graphics", (20, 24), (8, None), (1920, None), _ANY),
    ),
    _named(
        "AMD",
        "GFX9-RAVEN",
        Gpu(0x15D8, "AMD Radeon(TM) Vega 8 Graphics", (4, 8), _ANY, _ANY, _TO_75_HZ),
    ),
    _named(
        "AMD",
        "GFX9-RENOIR",
        Gpu(0x1636, "AMD Radeon(TM) Graphics", (4, 16), (4, None), _ANY, _ANY),
        Gpu(0x1638, "AMD Radeon(TM) Graphics", (8, 16), (4, None), _ANY, _ANY),
    ),
    # Two thirds of what Firefox leaves without a name are in processors, and the rest are cards.
    _owners(
        "AMD",
        67,
        Gpu(0x1681, "AMD Radeon(TM) Graphics", (12, 16), (8, None), _ANY, _ANY),
        Gpu(0x164E, "AMD Radeon(TM) Graphics", (12, 32), (8, None), _ANY, _ANY),
        Gpu(0x15BF, "AMD Radeon 780M Graphics", (16, 16), (8, None), _ANY, _ANY),
    ),
    _owners("AMD", 8.25, Gpu(0x67DF, "Radeon RX 580 Series", _ANY, (8, None), (1600, None), _ANY)),
    _owners("AMD", 11.55, Gpu(0x73FF, "AMD Radeon RX 6600", (8, None), (8, None), (1920, None), _ANY)),
    _owners("AMD", 6.6, Gpu(0x7480, "AMD Radeon RX 7600", (8, None), (16, None), (1920, None), _ANY)),
    _owners("AMD", 6.6, Gpu(0x7550, "AMD Radeon RX 9070 XT", (12, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 5, Gpu(0x128B, "NVIDIA GeForce GT 710", _ANY, _ANY, (None, 1920), _TO_75_HZ)),
    _owners("NVIDIA", 3, Gpu(0x1D01, "NVIDIA GeForce GT 1030", _ANY, (4, None), _ANY, _TO_75_HZ)),
    _owners("NVIDIA", 5, Gpu(0x1C82, "NVIDIA GeForce GTX 1050 Ti", _ANY, (8, None), (1600, None), _ANY)),
    _owners("NVIDIA", 7, Gpu(0x1C03, "NVIDIA GeForce GTX 1060 6GB", _ANY, (8, None), (1600, None), _ANY)),
    _owners("NVIDIA", 9, Gpu(0x1F82, "NVIDIA GeForce GTX 1650", _ANY, (8, None), (1600, None), _ANY)),
    _owners("NVIDIA", 6, Gpu(0x21C4, "NVIDIA GeForce GTX 1660 SUPER", (8, None), (8, None), (1920, None), _ANY)),
    _owners("NVIDIA", 8, Gpu(0x1F08, "NVIDIA GeForce RTX 2060", (8, None), (8, None), (1920, None), _ANY)),
    _owners("NVIDIA", 8, Gpu(0x2582, "NVIDIA GeForce RTX 3050", (8, None), (8, None), (1920, None), _ANY)),
    _owners("NVIDIA", 11, Gpu(0x2504, "NVIDIA GeForce RTX 3060", (8, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 4, Gpu(0x2489, "NVIDIA GeForce RTX 3060 Ti", (8, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 3, Gpu(0x2488, "NVIDIA GeForce RTX 3070", (8, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 9, Gpu(0x2882, "NVIDIA GeForce RTX 4060", (12, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 4, Gpu(0x2803, "NVIDIA GeForce RTX 4060 Ti", (12, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 4, Gpu(0x2786, "NVIDIA GeForce RTX 4070", (12, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 6, Gpu(0x2D05, "NVIDIA GeForce RTX 5060", (12, None), (16, None), (1920, None), _ANY)),
    _owners("NVIDIA", 8, Gpu(0x2F04, "NVIDIA GeForce RTX 5070", (12, None), (16, None), (1920, None), _ANY)),
)
"""The families of GPUs. Firefox names a family only from a share of about 1%, and NVIDIA's are all below it."""

# The GPU that a Machine gets that no range fits, such as one with 4 processors, 2 GiB and a display of 144 Hz. It has a
# second row for that, with no ranges and the least weight there is, and both rows together have its share.
_LAST_RESORT = 0xA780

# What Firefox names and the table leaves out: Direct3D's feature level 10.1 is all that Sandy Bridge has, and with it
# WebGL has other limits.
_LEFT_OUT = frozenset({"Sandy Bridge (GT1)", "Sandy Bridge (GT2)"})

# The owner's assumption: of the GPUs from before Windows 11 in computers with Windows 10 or 11, this part is in those with
# Windows 11. It can be put on them though Microsoft does not support it there. No public source counts them.
_ON_WINDOWS_11 = 0.1

# The weight of such a GPU on Windows 11, for its weight on Windows 10. Few Machines of the table have Windows 10 and few
# processors, so these GPUs reach their shares only if some go with Windows 11, and the less the weight there, the fewer
# do. But with less than this, those Machines with Windows 10 and at most 8 processors would have such a GPU more often
# than the computers that Firefox counts, where 7 in 10 do.
_PART_ON_WINDOWS_11 = 0.02

# The names of Windows in Firefox's shares of systems.
_WINDOWS = {10: "Windows 10", 11: "Windows 11"}

# The values of a Machine that a GPU has ranges for, and the group of the table that each is drawn with.
_RANGED = {
    "windows": "platform_version",
    "processors": "processors",
    "memory": "memory",
    "display_width": "display",
    "refresh_rate": "refresh_rate",
}

# A GPU is drawn as often as it should be once it is off by no more than this part of its share, far below what the
# rounding of the weights changes. That takes about 100 steps.
_NEAR_ENOUGH = 1e-7
_MOST_STEPS = 10_000


def families_apart(models: Mapping[str, float]) -> tuple[list[str], list[str]]:
    """Return the names of `models` that no family has, and the names of families that `models` does not have."""
    known = [name for family in FAMILIES for name in family.models]
    return (
        [name for name in models if name not in known and name not in _LEFT_OUT],
        [name for name in known if name not in models],
    )


def gpu_rows(
    vendors: Mapping[str, float],
    models: Mapping[str, float],
    systems: Mapping[str, float],
    groups: Mapping[str, Sequence[Mapping[str, Any]]],
    parts: int,
) -> list[dict[str, Any]]:
    """Return the table's rows of GPUs, with the weights that give whole Machines the shares, the largest weight first.

    Args:
        vendors: The share of each vendor, as Firefox gives it.
        models: The share of each family that Firefox names.
        systems: The share of each system of the computers that Firefox counts the GPUs of.
        groups: The rows of each other group of the table, with their weights.
        parts: What the weights of the GPUs add up to, about.

    Raises:
        GpuShareError: If the shares do not name each vendor and each Windows of the table, or a GPU goes with too few
            Machines for its share.
    """
    shares = _with_the_windows_of_the_table(_shares(vendors, models), systems, groups[_RANGED["windows"]])
    gpus = list(shares)
    rows = [row for place, (_, gpu) in enumerate(gpus) for row in _rows(place, gpu)]
    weights = _corrected(list(shares.values()), gpus, rows, _machines(rows, groups), 1 / parts)
    weighted = [_table_row(*gpus[row.place], row, max(1, round(weights[row.place] * row.part * parts))) for row in rows]
    last_resort = next(place for place, (_, gpu) in enumerate(gpus) if gpu.device_id == _LAST_RESORT)
    return [
        *sorted(weighted, key=lambda row: -row["weight"]),
        _table_row(*gpus[last_resort], _Row(last_resort, {}), 1),
    ]


def _rows(place: int, gpu: Gpu) -> list[_Row]:
    ranges = {name: getattr(gpu, name) for name in _RANGED if name != "windows"}
    if not gpu.before_windows_11:
        return [_Row(place, ranges)]
    return [
        _Row(place, {"windows": (10, 10), **ranges}),
        _Row(place, {"windows": (11, 11), **ranges}, _PART_ON_WINDOWS_11),
    ]


def _table_row(vendor: str, gpu: Gpu, row: _Row, weight: int) -> dict[str, Any]:
    return {
        "gpu_vendor": vendor,
        "gpu_device_id": gpu.device_id,
        "gpu_name": gpu.name,
        "fits": {name: list(ends) for name, ends in row.ranges.items() if ends != _ANY},
        # Marks a row that a draw leaves out once a caller asks for its GPU, unless no other fits.
        **({"rare": True} if row.part < 1 else {}),
        "weight": weight,
    }


def _shares(vendors: Mapping[str, float], models: Mapping[str, float]) -> dict[tuple[str, Gpu], float]:
    """Return the share of each GPU that has one, of all GPUs of the table's vendors.

    What Firefox leaves without a name of a vendor's GPUs goes to the families that have the owner's share of it, or, for a
    vendor with none, to its named families in proportion.
    """
    if not all(vendors.get(vendor, 0) > 0 for vendor in VENDORS):
        raise GpuShareError(f"the shares of vendors have to name {', '.join(VENDORS)}")
    total = sum(vendors[vendor] for vendor in VENDORS)
    shares: dict[tuple[str, Gpu], float] = {}
    for vendor in VENDORS:
        families = [family for family in FAMILIES if family.vendor == vendor]
        named = [sum(models.get(name, 0) for name in family.models) for family in families]
        unnamed = vendors[vendor] - sum(named)
        if unnamed < 0:
            raise GpuShareError(f"the families of {vendor} have a larger share than {vendor}")
        owners = sum(family.owner_share for family in families)
        if not owners and not any(named):
            raise GpuShareError(f"the shares of models name no family of {vendor}")
        for family, share in zip(families, named, strict=True):
            more = unnamed * family.owner_share / owners if owners else unnamed * share / sum(named)
            if share + more > 0:
                each = (share + more) / total / len(family.gpus)
                shares.update(((vendor, gpu), each) for gpu in family.gpus)
    if not any(gpu.device_id == _LAST_RESORT for _, gpu in shares):
        raise GpuShareError(f"the GPU 0x{_LAST_RESORT:04X}, which goes with any Machine, has no share")
    return shares


def _with_the_windows_of_the_table(
    shares: Mapping[tuple[str, Gpu], float],
    systems: Mapping[str, float],
    platform_versions: Sequence[Mapping[str, Any]],
) -> dict[tuple[str, Gpu], float]:
    """Return the shares that the GPUs have among computers with Windows 10 and 11 in the table's proportion.

    Firefox counts more of Windows 10 than the table has, and the GPUs from before Windows 11 are mostly in those
    computers, so their shares are too large for the table. What they lose goes to the other GPUs of their vendor in
    proportion, so that each vendor keeps its share.
    """
    counted = {windows: systems.get(name, 0) for windows, name in _WINDOWS.items()}
    if not all(counted.values()):
        raise GpuShareError(f"the shares of systems have to name {' and '.join(_WINDOWS.values())}")
    weights: Counter[int] = Counter()
    for row in platform_versions:
        weights[row["windows"]] += row["weight"]
    # How much more common each Windows is in the table than in what Firefox counts.
    more = {
        windows: weights[windows] / weights.total() * sum(counted.values()) / share
        for windows, share in counted.items()
    }
    factor = (1 - _ON_WINDOWS_11) * more[10] + _ON_WINDOWS_11 * more[11]
    corrected: dict[tuple[str, Gpu], float] = {}
    for vendor in VENDORS:
        of_the_vendor = {one: share for one, share in shares.items() if one[0] == vendor}
        whole = sum(of_the_vendor.values())
        old = sum(share for (_, gpu), share in of_the_vendor.items() if gpu.before_windows_11)
        if factor * old >= whole:
            raise GpuShareError(f"the GPUs of {vendor} from before Windows 11 have more than its share")
        others = (whole - factor * old) / (whole - old)
        corrected.update(
            (one, share * (factor if one[1].before_windows_11 else others)) for one, share in of_the_vendor.items()
        )
    return corrected


def _machines(rows: Sequence[_Row], groups: Mapping[str, Sequence[Mapping[str, Any]]]) -> dict[tuple[int, ...], float]:
    """Return how large a part of Machines goes with each set of rows, which are given by their places in `rows`."""
    drawn: list[list[tuple[int, float]]] = []
    for name, group in _RANGED.items():
        by_value: Counter[int] = Counter()
        for row in groups[group]:
            by_value[row[name]] += row["weight"]
        # The rows that go with each value, as one bit for each, so that those that go with all values are quick to find.
        drawn.append(
            [
                (
                    sum(1 << place for place, row in enumerate(rows) if _within(value, row.ranges.get(name, _ANY))),
                    weight / by_value.total(),
                )
                for value, weight in by_value.items()
            ]
        )
    by_bits: defaultdict[int, float] = defaultdict(float)
    for values in itertools.product(*drawn):
        fitting = (1 << len(rows)) - 1
        for bits, _ in values:
            fitting &= bits
        by_bits[fitting] += math.prod(share for _, share in values)
    return {tuple(place for place in range(len(rows)) if bits >> place & 1): share for bits, share in by_bits.items()}


def _within(value: int, ends: Range) -> bool:
    least, most = ends
    return (least is None or value >= least) and (most is None or value <= most)


def _corrected(
    shares: Sequence[float],
    gpus: Sequence[tuple[str, Gpu]],
    rows: Sequence[_Row],
    machines: Mapping[tuple[int, ...], float],
    last_resort_weight: float,
) -> list[float]:
    """Return the weight of each GPU with which whole Machines have `shares`, where the weights add up to 1.

    Each step works out how often each GPU is drawn with the weights it has, and makes a weight larger by as much as its
    GPU is drawn too seldom.
    """
    last_resort = next(place for place, (_, gpu) in enumerate(gpus) if gpu.device_id == _LAST_RESORT)
    going = {rows[place].place for fitting in machines for place in fitting}
    for place, (_, gpu) in enumerate(gpus):
        if place not in going:
            raise GpuShareError(f"no Machine goes with {gpu.name} (0x{gpu.device_id:04X})")
    if (with_no_gpu := machines.get((), 0)) >= shares[last_resort]:
        raise GpuShareError(f"{with_no_gpu:.3%} of Machines go with no GPU, more than the share of the one they get")
    weights = list(shares)
    wanted = list(shares)
    drawn = list(shares)
    for _ in range(_MOST_STEPS):
        drawn = [0.0] * len(gpus)
        without_ranges = 0.0
        row_weights = [weights[row.place] * row.part for row in rows]
        for fitting, share in machines.items():
            total = last_resort_weight + sum(row_weights[place] for place in fitting)
            without_ranges += share * last_resort_weight / total
            for place in fitting:
                drawn[rows[place].place] += share * row_weights[place] / total
        wanted[last_resort] = shares[last_resort] - without_ranges
        if wanted[last_resort] <= 0:
            # The weights of the GPUs that another crowds out have come near the one of the row without ranges.
            break
        if all(abs(have - want) <= _NEAR_ENOUGH * want for have, want in zip(drawn, wanted, strict=True)):
            return weights
        weights = [weight * want / have for weight, want, have in zip(weights, wanted, drawn, strict=True)]
        total = sum(weights)
        weights = [weight / total for weight in weights]
    place = max(range(len(gpus)), key=lambda place: shares[place] / drawn[place])
    gpu = gpus[place][1]
    raise GpuShareError(
        f"{gpu.name} (0x{gpu.device_id:04X}) goes with too few Machines for its share of {shares[place]:.3%}:"
        f" {drawn[place]:.3%} get it"
    )
