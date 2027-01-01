// Copyright 2021 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/webrtc_info.h"

#include <algorithm>
#include <array>
#include <string_view>

#include "base/check.h"
#include "base/numerics/checked_math.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"

namespace mitto::media {

namespace {

// What Chrome's audio factories have, by their names in lower case.
constexpr auto kAudioCodecs =
    std::to_array<std::string_view>({"opus", "g722", "pcmu", "pcma"});

// What an answer needs of a video beside whether it plays.
struct VideoFeatures {
  VideoCodecProfile profile = VideoCodecProfile::kUnknown;
  int pixels = 0;
  int frames_per_second = 0;
};

// WebrtcVideoPerfHistory::GetPerfInfo() of a profile that has had no call:
// smooth, unless Chrome takes the video for one that there cannot be.
bool IsSmooth(const VideoFeatures& features) {
  constexpr int kMaxPixels = 10 * 3840 * 2160;
  constexpr int kMaxFramesPerSecond = 1000;
  return features.pixels > 0 && features.pixels <= kMaxPixels &&
         features.profile != VideoCodecProfile::kUnknown &&
         features.frames_per_second > 0 &&
         features.frames_per_second <= kMaxFramesPerSecond;
}

// OnWebrtcSupportInfo().
CapabilitiesInfo GetInfo(CodecSupport support, const VideoFeatures& features) {
  const bool asks_browser = support.is_supported && features.pixels != 0 &&
                            !support.is_power_efficient;
  return {.supported = support.is_supported,
          .smooth = asks_browser ? IsSmooth(features) : support.is_supported,
          .power_efficient = support.is_power_efficient,
          .asks_browser = asks_browser};
}

// The answer for a sound, which is power efficient whenever Chrome has its
// codec.
CodecSupport GetAudioSupport(const std::optional<std::string>& codec) {
  const bool is_supported =
      !codec || std::ranges::contains(kAudioCodecs, base::ToLowerASCII(*codec));
  return {.is_supported = is_supported, .is_power_efficient = is_supported};
}

}  // namespace

CapabilitiesInfo GetWebrtcDecodingInfo(
    const std::optional<std::string>& audio_codec,
    const std::optional<WebrtcVideo>& video,
    bool spatial_scalability,
    const PlatformDecoders& decoders) {
  CHECK(audio_codec || video);
  CodecSupport support = GetAudioSupport(audio_codec);
  VideoFeatures features;
  if (video) {
    const int width = SideOfSize(video->width);
    const int height = SideOfSize(video->height);
    features = {.profile = GetCodecProfile(video->format),
                .pixels = base::CheckMul(width, height).ValueOrDefault(0),
                .frames_per_second = base::ClampRound(video->framerate)};
    if (support.is_supported) {
      support = GetDecoderSupport(video->format, spatial_scalability, width,
                                  height, decoders);
    }
  }
  return GetInfo(support, features);
}

CapabilitiesInfo GetWebrtcEncodingInfo(
    const std::optional<std::string>& audio_codec,
    const std::optional<WebrtcVideo>& video,
    const std::optional<std::string>& scalability_mode) {
  CHECK(audio_codec || video);
  CodecSupport support = GetAudioSupport(audio_codec);
  VideoFeatures features;
  if (video) {
    features = {.profile = GetCodecProfile(video->format),
                // Chrome multiplies these as they are, so a product can wrap.
                .pixels = static_cast<int>(video->width * video->height),
                .frames_per_second = base::ClampRound(video->framerate)};
    if (support.is_supported) {
      support = GetEncoderSupport(video->format, scalability_mode);
    }
  }
  return GetInfo(support, features);
}

}  // namespace mitto::media
