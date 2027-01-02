// Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2021 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2022 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2023 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2015 The WebRTC project authors. All Rights Reserved.
// Copyright 2017 The WebRTC Project Authors. All rights reserved.
// Copyright (c) 2020 The WebRTC project authors. All Rights Reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the file third_party/webrtc/LICENSE of Chromium's source tree. An
// additional intellectual property rights grant can be found in the file
// third_party/webrtc/PATENTS of Chromium's source tree. All contributing
// project authors may be found in the AUTHORS file of third_party/webrtc in
// Chromium's source tree.
//
// Copyright 2013 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/webrtc_codecs.h"

#include <stdint.h>
#include <stdlib.h>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string_view>
#include <utility>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"

namespace mitto::media {

namespace {

// PayloadStringToCodecType(), or nothing for a name that is no codec's.
std::optional<VideoCodec> GetCodec(std::string_view name) {
  if (base::EqualsCaseInsensitiveASCII(name, "VP8")) {
    return VideoCodec::kVP8;
  }
  if (base::EqualsCaseInsensitiveASCII(name, "VP9")) {
    return VideoCodec::kVP9;
  }
  // AV1X is the name that AV1 had before its RTP payload format was done. Only
  // the GPU's decoders are still found by it.
  if (base::EqualsCaseInsensitiveASCII(name, "AV1") ||
      base::EqualsCaseInsensitiveASCII(name, "AV1X")) {
    return VideoCodec::kAV1;
  }
  if (base::EqualsCaseInsensitiveASCII(name, "H264")) {
    return VideoCodec::kH264;
  }
  if (base::EqualsCaseInsensitiveASCII(name, "H265")) {
    return VideoCodec::kHEVC;
  }
  return std::nullopt;
}

// StringToNumber<int>() of the parameter `name`, which is `default_value`
// where the format does not have it, or nothing for what is no number.
std::optional<int> GetNumber(const SdpVideoFormat& format,
                             const std::string& name,
                             int default_value) {
  const auto parameter = format.parameters.find(name);
  if (parameter == format.parameters.end()) {
    return default_value;
  }
  int value = 0;
  if (parameter->second.starts_with('+') ||
      !base::StringToInt(parameter->second, &value)) {
    return std::nullopt;
  }
  return value;
}

// The same of a parameter that has to be one of `values`.
std::optional<int> GetNumberOf(const SdpVideoFormat& format,
                               const std::string& name,
                               int default_value,
                               std::initializer_list<int> values) {
  const std::optional<int> value = GetNumber(format, name, default_value);
  return value && std::ranges::contains(values, *value) ? value : std::nullopt;
}

// Such as "x1xx0000", where "x" stands for either bit.
class BitPattern {
 public:
  explicit consteval BitPattern(std::string_view pattern)
      : mask_(static_cast<uint8_t>(~MaskOf('x', pattern))),
        value_(MaskOf('1', pattern)) {}

  constexpr bool IsMatch(uint8_t value) const {
    return value_ == (value & mask_);
  }

 private:
  // The bits whose character in `pattern` is `c`.
  static consteval uint8_t MaskOf(char c, std::string_view pattern) {
    uint8_t mask = 0;
    for (const char bit : pattern) {
      mask = static_cast<uint8_t>(mask << 1 | (bit == c ? 1 : 0));
    }
    return mask;
  }

  uint8_t mask_;
  uint8_t value_;
};

// From https://tools.ietf.org/html/rfc6184#section-8.1, with the profile that
// Chrome asks the GPU for: the baseline one for 4:4:4 too, and for the
// constrained ones those that they constrain.
struct ProfilePattern {
  uint8_t profile_idc;
  BitPattern profile_iop;
  VideoCodecProfile profile;
};
constexpr auto kH264Profiles = std::to_array<ProfilePattern>({
    {0x42, BitPattern("x1xx0000"), VideoCodecProfile::kH264Baseline},
    {0x4D, BitPattern("1xxx0000"), VideoCodecProfile::kH264Baseline},
    {0x58, BitPattern("11xx0000"), VideoCodecProfile::kH264Baseline},
    {0x42, BitPattern("x0xx0000"), VideoCodecProfile::kH264Baseline},
    {0x58, BitPattern("10xx0000"), VideoCodecProfile::kH264Baseline},
    {0x4D, BitPattern("0x0x0000"), VideoCodecProfile::kH264Main},
    {0x64, BitPattern("00000000"), VideoCodecProfile::kH264High},
    {0x64, BitPattern("00001100"), VideoCodecProfile::kH264High},
    {0xF4, BitPattern("00000000"), VideoCodecProfile::kH264Baseline},
});
constexpr auto kH264Levels = std::to_array<uint8_t>(
    {10, 11, 12, 13, 20, 21, 22, 30, 31, 32, 40, 41, 42, 50, 51, 52});

// ParseSdpForH264ProfileLevelId().
VideoCodecProfile GetH264Profile(const SdpVideoFormat& format) {
  const auto parameter = format.parameters.find("profile-level-id");
  if (parameter == format.parameters.end()) {
    // The constrained baseline profile, of level 3.1.
    return VideoCodecProfile::kH264Baseline;
  }
  // Three bytes in hexadecimal digits, which WebRTC reads as a C string.
  const std::string text =
      parameter->second.substr(0, parameter->second.find('\0'));
  if (text.size() != 6) {
    return VideoCodecProfile::kUnknown;
  }
  // SAFETY: c_str() ends in a NUL. Chromium's own parsers of numbers take less
  // than this one does, such as no sign and no space.
  const auto bytes =
      static_cast<uint32_t>(UNSAFE_BUFFERS(strtol(text.c_str(), nullptr, 16)));
  const auto profile_idc = static_cast<uint8_t>(bytes >> 16);
  const auto profile_iop = static_cast<uint8_t>(bytes >> 8);
  if (!std::ranges::contains(kH264Levels, static_cast<uint8_t>(bytes))) {
    return VideoCodecProfile::kUnknown;
  }
  const auto pattern = std::ranges::find_if(
      kH264Profiles,
      [profile_idc, profile_iop](const ProfilePattern& candidate) {
        return candidate.profile_idc == profile_idc &&
               candidate.profile_iop.IsMatch(profile_iop);
      });
  return pattern == kH264Profiles.end() ? VideoCodecProfile::kUnknown
                                        : pattern->profile;
}

VideoCodecProfile GetVp9Profile(const SdpVideoFormat& format) {
  const std::optional<int> id =
      GetNumberOf(format, "profile-id", 0, {0, 1, 2, 3});
  if (!id) {
    return VideoCodecProfile::kUnknown;
  }
  switch (*id) {
    case 1:
      return VideoCodecProfile::kVP9Profile1;
    case 2:
      return VideoCodecProfile::kVP9Profile2;
    default:
      // Profile 3 too.
      return VideoCodecProfile::kVP9Profile0;
  }
}

// ParseSdpForH265ProfileTierLevel(), which refuses an unknown tier or level
// with the profile.
VideoCodecProfile GetH265Profile(const SdpVideoFormat& format) {
  const std::optional<int> id = GetNumber(format, "profile-id", 1);
  const std::optional<int> tier = GetNumberOf(format, "tier-flag", 0, {0, 1});
  const std::optional<int> level =
      GetNumberOf(format, "level-id", 93,
                  {30, 60, 63, 90, 93, 120, 123, 150, 153, 156, 180, 183, 186});
  // The levels up to 3.1 have no high tier.
  if (!tier || !level || (*level <= 93 && *tier == 1)) {
    return VideoCodecProfile::kUnknown;
  }
  if (id == 1) {
    return VideoCodecProfile::kHEVCMain;
  }
  return id == 2 ? VideoCodecProfile::kHEVCMain10 : VideoCodecProfile::kUnknown;
}

// InternalDecoderFactory::QueryCodecSupport(), but for layers: what WebRTC
// decodes without the GPU. It has OpenH264's profiles and FFmpeg's, libvpx's
// and dav1d's first two.
bool IsDecodedInSoftware(const SdpVideoFormat& format) {
  const std::optional<VideoCodec> codec = GetCodec(format.name);
  if (!codec) {
    return false;
  }
  switch (*codec) {
    case VideoCodec::kVP8:
      return true;
    case VideoCodec::kVP9:
      return GetVp9Profile(format) != VideoCodecProfile::kUnknown;
    case VideoCodec::kAV1:
      return base::EqualsCaseInsensitiveASCII(format.name, "AV1") &&
             GetNumberOf(format, "profile", 0, {0, 1});
    case VideoCodec::kH264: {
      // Its formats have both packetization modes, and the predictive 4:4:4
      // profile, which every other one that WebRTC reads is a subset of or has
      // a format of its own.
      const auto mode = format.parameters.find("packetization-mode");
      return (mode == format.parameters.end() || mode->second == "0" ||
              mode->second == "1") &&
             GetH264Profile(format) != VideoCodecProfile::kUnknown;
    }
    case VideoCodec::kHEVC:
    case VideoCodec::kDolbyVision:
      return false;
  }
}

// VP8SupportsScalabilityMode() and OpenH264's.
constexpr auto kTemporalModes =
    std::to_array<std::string_view>({"L1T1", "L1T2", "L1T3"});
// Those that libvpx's VP9 encoder and libaom have a structure for: all that
// WebRTC knows.
constexpr auto kAllModes = std::to_array<std::string_view>(
    {"L1T1",     "L1T2",  "L1T3",     "L2T1",           "L2T1h", "L2T1_KEY",
     "L2T2",     "L2T2h", "L2T2_KEY", "L2T2_KEY_SHIFT", "L2T3",  "L2T3h",
     "L2T3_KEY", "L3T1",  "L3T1h",    "L3T1_KEY",       "L3T2",  "L3T2h",
     "L3T2_KEY", "L3T3",  "L3T3h",    "L3T3_KEY",       "S2T1",  "S2T1h",
     "S2T2",     "S2T2h", "S2T3",     "S2T3h",          "S3T1",  "S3T1h",
     "S3T2",     "S3T2h", "S3T3",     "S3T3h"});

}  // namespace

SdpVideoFormat::SdpVideoFormat() = default;
SdpVideoFormat::SdpVideoFormat(std::string name,
                               std::map<std::string, std::string> parameters)
    : name(std::move(name)), parameters(std::move(parameters)) {}
SdpVideoFormat::SdpVideoFormat(const SdpVideoFormat&) = default;
SdpVideoFormat::SdpVideoFormat(SdpVideoFormat&&) = default;
SdpVideoFormat& SdpVideoFormat::operator=(const SdpVideoFormat&) = default;
SdpVideoFormat& SdpVideoFormat::operator=(SdpVideoFormat&&) = default;
SdpVideoFormat::~SdpVideoFormat() = default;

VideoCodecProfile GetCodecProfile(const SdpVideoFormat& format) {
  const std::optional<VideoCodec> codec = GetCodec(format.name);
  if (!codec) {
    return VideoCodecProfile::kUnknown;
  }
  switch (*codec) {
    case VideoCodec::kVP8:
      return VideoCodecProfile::kVP8Any;
    case VideoCodec::kVP9:
      return GetVp9Profile(format);
    case VideoCodec::kAV1:
      // Whatever its own parameter says.
      return VideoCodecProfile::kAV1Main;
    case VideoCodec::kH264:
      return GetH264Profile(format);
    case VideoCodec::kHEVC:
      return GetH265Profile(format);
    case VideoCodec::kDolbyVision:
      return VideoCodecProfile::kUnknown;
  }
}

CodecSupport GetDecoderSupport(const SdpVideoFormat& format,
                               bool spatial_scalability,
                               int width,
                               int height,
                               const PlatformDecoders& decoders) {
  // Neither H.264 nor VP8 has layers of several sizes.
  const std::optional<VideoCodec> codec = GetCodec(format.name);
  if (spatial_scalability && codec != VideoCodec::kVP9 &&
      codec != VideoCodec::kAV1) {
    return {};
  }
  // Chrome on Windows leaves VP9's layers to libvpx: its feature
  // D3D11Vp9kSVCHWDecoding is off.
  const bool asks_gpu = !spatial_scalability || codec == VideoCodec::kAV1;
  if (asks_gpu && decoders.GpuDecodes(GetCodecProfile(format), width, height)) {
    return {.is_supported = true, .is_power_efficient = true};
  }
  return {.is_supported = IsDecodedInSoftware(format)};
}

CodecSupport GetEncoderSupport(
    const SdpVideoFormat& format,
    const std::optional<std::string>& scalability_mode) {
  // FuzzyMatchSdpVideoFormat() finds an encoder by its name alone, whatever
  // the parameters are.
  const auto has_name = [&format](std::string_view name) {
    return base::EqualsCaseInsensitiveASCII(format.name, name);
  };
  base::span<const std::string_view> modes;
  if (has_name("VP8") || has_name("H264")) {
    modes = kTemporalModes;
  } else if (has_name("VP9") || has_name("AV1")) {
    modes = kAllModes;
  }
  return {.is_supported = !modes.empty() &&
                          (!scalability_mode ||
                           std::ranges::contains(modes, *scalability_mode))};
}

}  // namespace mitto::media
