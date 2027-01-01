"""Tests of what a Page reads of its Machine's GPU, which need no native library."""

import pytest

from mitto._gpu import KNOWN_GPUS, page_gpu
from mitto._machine import load_table
from mitto._native import PageGpu

# The names of page_messages.cc, in its order.
VIDEO_FORMATS = ("h264", "hevc-main", "hevc-main-10", "hevc-rext", "vp9-profile-0", "vp9-profile-2", "av1-main")


def table_gpus() -> list[tuple[str, int, str]]:
    """Return the vendor, device ID and name of each GPU of the table."""
    rows = load_table()["groups"]["gpu"]["rows"]
    return sorted({(str(row["gpu_vendor"]), int(row["gpu_device_id"]), str(row["gpu_name"])) for row in rows})


def test_a_page_reads_angles_strings_and_limits_for_its_gpu() -> None:
    assert page_gpu("Intel", 0x3E92, "Intel(R) UHD Graphics 630") == PageGpu(
        vendor="Google Inc. (Intel)",
        renderer="ANGLE (Intel, Intel(R) UHD Graphics 630 (0x00003E92) Direct3D11 vs_5_0 ps_5_0, D3D11)",
        max_vertex_uniform_vectors=4096,
        max_samples=16,
        video_formats=("h264", "hevc-main", "hevc-main-10", "vp9-profile-0", "vp9-profile-2"),
    )
    assert page_gpu("NVIDIA", 0x1F82, "NVIDIA GeForce GTX 1650") == PageGpu(
        vendor="Google Inc. (NVIDIA)",
        renderer="ANGLE (NVIDIA, NVIDIA GeForce GTX 1650 (0x00001F82) Direct3D11 vs_5_0 ps_5_0, D3D11)",
        max_vertex_uniform_vectors=4095,
        max_samples=8,
        video_formats=("h264", "hevc-main", "hevc-main-10", "hevc-rext", "vp9-profile-0", "vp9-profile-2"),
    )


def test_a_comma_in_the_drivers_name_is_not_in_the_renderer() -> None:
    renderer = page_gpu("AMD", 0x15BF, "Radeon, of a kind").renderer

    assert renderer == "ANGLE (AMD, Radeon of a kind (0x000015BF) Direct3D11 vs_5_0 ps_5_0, D3D11)"


def test_the_video_formats_of_each_gpu_of_the_table_are_known() -> None:
    # A family that Firefox names no longer leaves the table, and may come back.
    assert {(vendor, device_id) for vendor, device_id, _ in table_gpus()} <= KNOWN_GPUS


@pytest.mark.parametrize(("vendor", "device_id", "name"), table_gpus(), ids=str)
def test_each_gpu_of_the_table_has_what_the_start_of_a_page_takes(vendor: str, device_id: int, name: str) -> None:
    gpu = page_gpu(vendor, device_id, name)

    assert gpu.max_samples in (8, 16)
    assert list(gpu.video_formats) == [one for one in VIDEO_FORMATS if one in gpu.video_formats]
    # Chrome decodes H.264 on each GPU but the one whose decoder it does not use at all.
    assert ("h264" in gpu.video_formats) == (device_id != 0x0166)


@pytest.mark.parametrize("vendor", ["Intel", "AMD", "NVIDIA"])
def test_a_gpu_outside_the_table_has_8_samples_and_decodes_h264(vendor: str) -> None:
    # Another vendor has a GPU with this ID, whose samples and formats are its own.
    device_id = 0x1912 if vendor != "Intel" else 0x2882

    gpu = page_gpu(vendor, device_id, "A later GPU")

    assert gpu.max_samples == 8
    assert gpu.video_formats == ("h264",)
