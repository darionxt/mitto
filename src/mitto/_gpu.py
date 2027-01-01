# Copyright 2012 The ANGLE Project Authors. All rights reserved.
# Copyright 2002 The ANGLE Project Authors. All rights reserved.
# Use of this source code is governed by a BSD-style license that can be
# found in the file third_party/angle/LICENSE of Chromium's source tree.
#
# Copyright 2019 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""What a Page reads of its Machine's GPU, as Chrome on Windows would work it out from the GPU and its driver.

A Machine names its GPU by the vendor, the device ID and the name that the driver gives. WebGL shows a page more, through
ANGLE on Direct3D 11, and Chrome decodes the video formats that the driver's Direct3D 11 decoder takes. docs/persona.md,
"The GPU", says where the numbers and formats here come from.
"""

from collections.abc import Iterable, Mapping

from mitto._native import PageGpu

__all__ = ["KNOWN_GPUS", "page_gpu"]

# Direct3D 11 gives a vertex shader 4096 constants.
_VERTEX_UNIFORM_VECTORS = 4096

# ANGLE keeps the first of them from shaders on NVIDIA's GPUs, whose drivers can lose it.
# Upstream: third_party/angle/src/libANGLE/renderer/d3d/d3d11/renderer11_utils.cpp
_KEPT_VERTEX_UNIFORM_VECTORS = {"NVIDIA": 1}

_SAMPLES = 8

# Intel's GPUs of its generations 9 to 11 take 16 samples. Those of the generations before and after take 8.
_SAMPLES_OF_INTEL: dict[int, int] = dict.fromkeys(
    (0x1912, 0x1916, 0x5912, 0x5916, 0x5917, 0x3E92, 0x3E9B, 0x9BC5, 0x3EA0, 0x9B41, 0x3185, 0x8A56), 16
)

# What Chrome asks the driver's decoder for, by the names that the start of a Page has for them.
# Upstream: media/gpu/windows/supported_profile_helpers.cc
_H264 = ("h264",)
_HEVC_MAIN = (*_H264, "hevc-main")
_HEVC_MAIN_10 = (*_HEVC_MAIN, "hevc-main-10")
_VP9_PROFILE_0 = (*_HEVC_MAIN_10, "vp9-profile-0")
_VP9 = (*_VP9_PROFILE_0, "vp9-profile-2")
_VP9_AND_AV1 = (*_VP9, "av1-main")
_HEVC_REXT = (*_HEVC_MAIN_10, "hevc-rext", "vp9-profile-0", "vp9-profile-2")
_HEVC_REXT_AND_AV1 = (*_HEVC_REXT, "av1-main")


def _each(vendor: str, device_ids: Iterable[int], formats: tuple[str, ...]) -> dict[tuple[str, int], tuple[str, ...]]:
    return {(vendor, device_id): formats for device_id in device_ids}


# The formats of each GPU that the table has. Chrome's list of driver bugs takes some away from what the driver offers: all
# of them from 0x0166, HEVC from Intel's Haswell, and VP9 from its Skylake.
# Upstream: gpu/config/gpu_driver_bug_list.json
_VIDEO_FORMATS: Mapping[tuple[str, int], tuple[str, ...]] = {
    **_each("Intel", (0x0166,), ()),
    **_each("Intel", (0x0162, 0x0152, 0x0412, 0x0A16, 0x0416), _H264),
    **_each("Intel", (0x1912, 0x1916), _HEVC_MAIN_10),
    **_each("Intel", (0x3185, 0x5912, 0x5916, 0x5917, 0x3E92, 0x3E9B, 0x9BC5, 0x3EA0, 0x9B41), _VP9),
    **_each("Intel", (0x8A56,), _HEVC_REXT),
    **_each("Intel", (0x9A49, 0x4692, 0x4680, 0x46A6, 0x46A8, 0xA7A0, 0xA780, 0x7D55, 0x7D67), _HEVC_REXT_AND_AV1),
    **_each("AMD", (0x67DF,), _HEVC_MAIN_10),
    **_each("AMD", (0x15D8, 0x1636, 0x1638), _VP9),
    **_each("AMD", (0x1681, 0x164E, 0x15BF, 0x73FF, 0x7480, 0x7550), _VP9_AND_AV1),
    **_each("NVIDIA", (0x128B,), _HEVC_MAIN),
    **_each("NVIDIA", (0x1C03,), _VP9_PROFILE_0),
    **_each("NVIDIA", (0x1D01, 0x1C82), _VP9),
    **_each("NVIDIA", (0x1F82, 0x21C4, 0x1F08), _HEVC_REXT),
    **_each(
        "NVIDIA",
        (0x2582, 0x2504, 0x2489, 0x2488, 0x2882, 0x2803, 0x2786, 0x2D05, 0x2F04),
        _HEVC_REXT_AND_AV1,
    ),
}

KNOWN_GPUS = frozenset(_VIDEO_FORMATS)
"""The vendor and device ID of each GPU whose video formats are known."""


def page_gpu(vendor: str, device_id: int, name: str) -> PageGpu:
    """Return what a Page reads of a GPU.

    Args:
        vendor: "Intel", "AMD" or "NVIDIA".
        device_id: The GPU's PCI device ID.
        name: The name that its driver gives it. Of a GPU that mitto does not know, a Page reads 8 samples and the one
            video format that Chrome takes each of these vendors' GPUs to decode.
    """
    return PageGpu(
        # Upstream: third_party/angle/src/libANGLE/Display.cpp
        vendor=f"Google Inc. ({vendor})",
        renderer=_renderer(vendor, device_id, name),
        max_vertex_uniform_vectors=_VERTEX_UNIFORM_VECTORS - _KEPT_VERTEX_UNIFORM_VECTORS.get(vendor, 0),
        max_samples=_SAMPLES_OF_INTEL.get(device_id, _SAMPLES) if vendor == "Intel" else _SAMPLES,
        video_formats=_VIDEO_FORMATS.get((vendor, device_id), _H264),
    )


# Upstream: third_party/angle/src/libANGLE/Context.cpp
# Upstream: third_party/angle/src/libANGLE/renderer/d3d/d3d11/Renderer11.cpp
def _renderer(vendor: str, device_id: int, name: str) -> str:
    """Return ANGLE's name for the GPU on Direct3D 11, whose three parts can have no comma of their own."""
    parts = (vendor, f"{name} (0x{device_id:08X}) Direct3D11 vs_5_0 ps_5_0", "D3D11")
    return f"ANGLE ({', '.join(part.replace(',', '') for part in parts)})"
