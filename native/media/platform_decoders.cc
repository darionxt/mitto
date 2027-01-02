// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/platform_decoders.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/page_messages.h"

namespace mitto::media {

namespace {

// The major version of sec-ch-ua-platform-version that Windows 11 22H2 sends.
constexpr int kWindows11Version22H2 = 15;
// Those of Windows 10 1703, build 15063, and 1709, which Chrome calls RS3.
constexpr int kWindows10Version1703 = 4;
constexpr int kWindows10Version1709 = 5;

// GetMinResolutionForVendor(): the smallest width and height of a frame.
int GetMinLength(VideoCodecProfile profile, bool is_nvidia) {
  if (is_nvidia) {
    if (profile >= VideoCodecProfile::kVP9Profile0 &&
        profile <= VideoCodecProfile::kVP9Profile3) {
      return 128;
    }
    if (profile >= VideoCodecProfile::kAV1Main &&
        profile <= VideoCodecProfile::kAV1Pro) {
      return 128;
    }
    if (profile >= VideoCodecProfile::kHEVCMain &&
        profile <= VideoCodecProfile::kHEVCHighThroughputScreenExtended) {
      return 144;
    }
  }
  return 64;
}

// Chrome asks the driver for the largest frame, which a Machine does not say.
// Every GPU that decodes a codec decodes it at 4K, and many go beyond.
constexpr int kMaxLongSide = 4096;
constexpr int kMaxShortSide = 2160;

}  // namespace

// static
PlatformDecoders PlatformDecoders::Of(const PageStart& start) {
  PlatformDecoders decoders;
  const std::string& version = start.navigator.user_agent_data.platform_version;
  // The standalone program has no Persona, and so none: it runs as on the
  // newest Windows.
  int major = kWindows11Version22H2;
  CHECK(version.empty() ||
        base::StringToInt(
            std::string_view(version).substr(0, version.find('.')), &major));
  decoders.xhe_aac = major >= kWindows11Version22H2;

  const auto decodes = [&start](std::string_view format) {
    return std::ranges::contains(start.gpu.video_formats, format);
  };
  // Direct3D has no profiles of H.264, so Chrome counts the common ones.
  if (decodes("h264")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kH264Baseline);
    decoders.gpu_profiles.Put(VideoCodecProfile::kH264Main);
    decoders.gpu_profiles.Put(VideoCodecProfile::kH264High);
  }
  // Its profile for HEVC Main covers Main Still Picture too. The range
  // extensions count as one profile, of every bit depth and chroma
  // subsampling.
  if (decodes("hevc-main")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kHEVCMain);
    decoders.gpu_profiles.Put(VideoCodecProfile::kHEVCMainStillPicture);
  }
  if (decodes("hevc-main-10")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kHEVCMain10);
  }
  if (decodes("hevc-rext")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kHEVCRext);
  }
  // disable_accelerated_vp9_decode, which Chrome's list of GPU bugs sets for
  // each Windows before 1703. 1709 has trouble with profile 2 alone.
  const bool accelerates_vp9 = major >= kWindows10Version1703;
  if (accelerates_vp9 && decodes("vp9-profile-0")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kVP9Profile0);
  }
  if (accelerates_vp9 && major != kWindows10Version1709 &&
      decodes("vp9-profile-2")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kVP9Profile2);
  }
  if (decodes("av1-main")) {
    decoders.gpu_profiles.Put(VideoCodecProfile::kAV1Main);
  }
  decoders.is_nvidia = start.gpu.vendor == "Google Inc. (NVIDIA)";
  return decoders;
}

bool PlatformDecoders::GpuDecodes(VideoCodecProfile profile,
                                  int width,
                                  int height) const {
  const int min_length = GetMinLength(profile, is_nvidia);
  const auto [short_side, long_side] = std::minmax(width, height);
  return gpu_profiles.Has(profile) && short_side >= min_length &&
         short_side <= kMaxShortSide && long_side <= kMaxLongSide;
}

}  // namespace mitto::media
