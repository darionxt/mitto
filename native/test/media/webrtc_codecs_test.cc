// Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2021 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2023 The WebRTC project authors. All Rights Reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the file third_party/webrtc/LICENSE of Chromium's source tree. An
// additional intellectual property rights grant can be found in the file
// third_party/webrtc/PATENTS of Chromium's source tree. All contributing
// project authors may be found in the AUTHORS file of third_party/webrtc in
// Chromium's source tree.
//
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of WebRTC's factories of decoders and encoders and of its parsers
// of H.264's and H.265's parameters, and those of Chrome's factory of the GPU's
// decoders, without what makes a codec, which there are none of here, and
// without the levels, tiers and profiles that the parsers here check and do not
// keep.
//
// Upstream: third_party/webrtc/media/engine/internal_decoder_factory_unittest.cc
// Upstream: third_party/webrtc/media/engine/internal_encoder_factory_unittest.cc
// Upstream: third_party/webrtc/api/video_codecs/test/h264_profile_level_id_unittest.cc
// Upstream: third_party/webrtc/api/video_codecs/test/h265_profile_tier_level_unittest.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/rtc_video_decoder_factory_test.cc

#include "mitto/media/webrtc_codecs.h"

#include <map>
#include <optional>
#include <string>
#include <utility>

#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

// "11" for a format that the GPU has, "10" for one of WebRTC's own and "00"
// for none.
std::string Digits(CodecSupport support) {
  return std::string(support.is_supported ? "1" : "0") +
         (support.is_power_efficient ? "1" : "0");
}

std::string Decoder(const SdpVideoFormat& format,
                    const PlatformDecoders& decoders,
                    bool spatial_scalability = false,
                    int width = 1280,
                    int height = 720) {
  return Digits(
      GetDecoderSupport(format, spatial_scalability, width, height, decoders));
}

// Without a GPU.
std::string SoftwareDecoder(const SdpVideoFormat& format,
                            bool spatial_scalability = false) {
  return Decoder(format, PlatformDecoders(), spatial_scalability);
}

std::string Encoder(const std::string& name,
                    const std::optional<std::string>& scalability_mode) {
  return Digits(GetEncoderSupport(SdpVideoFormat(name, {}), scalability_mode));
}

VideoCodecProfile H264Profile(const std::string& profile_level_id) {
  return GetCodecProfile(
      SdpVideoFormat("H264", {{"profile-level-id", profile_level_id}}));
}

VideoCodecProfile H265Profile(std::map<std::string, std::string> parameters) {
  return GetCodecProfile(SdpVideoFormat("H265", std::move(parameters)));
}

}  // namespace

TEST(InternalDecoderFactoryTest, QueryCodecSupportNoReferenceScaling) {
  EXPECT_EQ("10", SoftwareDecoder({"VP8", {}}));
  EXPECT_EQ("10", SoftwareDecoder({"VP9", {{"profile-id", "0"}}}));
  EXPECT_EQ("10", SoftwareDecoder({"VP9", {{"profile-id", "1"}}}));
  EXPECT_EQ("10", SoftwareDecoder({"AV1", {{"profile", "0"}}}));
  EXPECT_EQ("10", SoftwareDecoder({"AV1", {{"profile", "1"}}}));
  EXPECT_EQ("10", SoftwareDecoder({"H264", {}}));
  // At current stage since internal H.265 decoder is not implemented,
  EXPECT_EQ("00", SoftwareDecoder({"H265", {}}));
  // Names count in any case, and a name that is no codec's for nothing.
  EXPECT_EQ("10", SoftwareDecoder({"vp8", {}}));
  EXPECT_EQ("00", SoftwareDecoder({"AV1X", {}}));
  EXPECT_EQ("00", SoftwareDecoder({"theora", {}}));
  EXPECT_EQ("00", SoftwareDecoder({"", {}}));
  EXPECT_EQ("00", SoftwareDecoder({"VP9", {{"profile-id", "4"}}}));
  EXPECT_EQ("00", SoftwareDecoder({"VP9", {{"profile-id", "zero"}}}));
  EXPECT_EQ("00", SoftwareDecoder({"AV1", {{"profile", "2"}}}));
}

TEST(InternalDecoderFactoryTest, QueryCodecSupportH264Profiles) {
  for (const char* profile_level_id :
       {"42e01f", "42001f", "4d001f", "640c1f", "64001f"}) {
    SCOPED_TRACE(profile_level_id);
    EXPECT_EQ("10", SoftwareDecoder(
                        {"H264", {{"profile-level-id", profile_level_id}}}));
  }
  EXPECT_EQ("00", SoftwareDecoder({"H264", {{"profile-level-id", "ff0000"}}}));
  for (const char* mode : {"0", "1"}) {
    SCOPED_TRACE(mode);
    EXPECT_EQ("10", SoftwareDecoder({"H264",
                                     {{"profile-level-id", "42e01f"},
                                      {"packetization-mode", mode}}}));
  }
  EXPECT_EQ("00", SoftwareDecoder({"H264",
                                   {{"profile-level-id", "42e01f"},
                                    {"packetization-mode", "2"}}}));
}

TEST(InternalDecoderFactoryTest, QueryCodecSupportReferenceScaling) {
  // VP9 and AV1 support for spatial layers.
  EXPECT_EQ("10", SoftwareDecoder({"VP9", {}}, /*spatial_scalability=*/true));
  EXPECT_EQ("10", SoftwareDecoder({"AV1", {}}, /*spatial_scalability=*/true));
  // Invalid config even though VP8 and H264 are supported.
  EXPECT_EQ("00", SoftwareDecoder({"H264", {}}, /*spatial_scalability=*/true));
  EXPECT_EQ("00", SoftwareDecoder({"VP8", {}}, /*spatial_scalability=*/true));
}

TEST(RTCVideoDecoderFactoryTest, QueryCodecSupportReturnsExpectedResults) {
  const PlatformDecoders decoders = {
      .gpu_profiles = {
          VideoCodecProfile::kVP9Profile0, VideoCodecProfile::kAV1Main,
          VideoCodecProfile::kH264Baseline, VideoCodecProfile::kH264Main,
          VideoCodecProfile::kHEVCMain}};
  // VP8 and H.264's high profile are WebRTC's own there.
  EXPECT_EQ("10", Decoder({"VP8", {}}, decoders));
  EXPECT_EQ("10",
            Decoder({"H264", {{"profile-level-id", "64001f"}}}, decoders));
  // VP9, H264 & AV1 decode should be supported without reference scaling.
  EXPECT_EQ("11", Decoder({"VP9", {}}, decoders));
  EXPECT_EQ("11", Decoder({"AV1", {}}, decoders));
  EXPECT_EQ("11", Decoder({"AV1X", {}}, decoders));
  EXPECT_EQ("11", Decoder({"H264",
                           {{"level-asymmetry-allowed", "1"},
                            {"packetization-mode", "1"},
                            {"profile-level-id", "42001f"}}},
                          decoders));
  // AV1 decode should be supported with reference scaling. VP9's goes to
  // libvpx, and H.264 and H.265 have none.
  EXPECT_EQ("11", Decoder({"AV1", {}}, decoders, /*spatial_scalability=*/true));
  EXPECT_EQ("10", Decoder({"VP9", {}}, decoders, /*spatial_scalability=*/true));
  EXPECT_EQ("00",
            Decoder({"H264", {}}, decoders, /*spatial_scalability=*/true));
  EXPECT_EQ("00",
            Decoder({"H265", {}}, decoders, /*spatial_scalability=*/true));
  // Absurdly high resolution should NOT be power efficient.
  EXPECT_EQ("10", Decoder({"VP9", {}}, decoders, /*spatial_scalability=*/false,
                          8192, 8192));
  // H265 decode should be supported with main profile explicitly configured.
  EXPECT_EQ("11", Decoder({"H265", {}}, decoders));
  EXPECT_EQ("11", Decoder({"H265", {{"profile-id", "1"}}}, decoders));
  EXPECT_EQ("00", Decoder({"H265", {{"profile-id", "2"}}}, decoders));
  EXPECT_EQ("00", Decoder({"H265", {}}, decoders,
                          /*spatial_scalability=*/false, 8192, 8192));
}

TEST(InternalEncoderFactoryTest, QueryCodecSupportNoScalabilityMode) {
  for (const char* name : {"VP8", "VP9", "AV1", "H264", "h264"}) {
    SCOPED_TRACE(name);
    EXPECT_EQ("10", Encoder(name, std::nullopt));
  }
  // At current stage H.265 is not supported by internal encoder factory.
  for (const char* name : {"H265", "AV1X", "theora", ""}) {
    SCOPED_TRACE(name);
    EXPECT_EQ("00", Encoder(name, std::nullopt));
  }
}

TEST(InternalEncoderFactoryTest, QueryCodecSupportWithScalabilityMode) {
  // VP8 and VP9 supported for singles spatial layers.
  EXPECT_EQ("10", Encoder("VP8", "L1T2"));
  EXPECT_EQ("10", Encoder("VP9", "L1T3"));
  // VP9 support for spatial layers, and AV1's.
  EXPECT_EQ("10", Encoder("VP9", "L3T3"));
  EXPECT_EQ("10", Encoder("AV1", "L2T1"));
  // Invalid scalability modes even though VP8 and H264 are supported.
  EXPECT_EQ("00", Encoder("H264", "L2T2"));
  EXPECT_EQ("00", Encoder("VP8", "L3T3"));
  // None that there is, and one in another case.
  for (const char* mode : {"", "L4T1", "l1t1", "L1T1 "}) {
    SCOPED_TRACE(mode);
    EXPECT_EQ("00", Encoder("AV1", mode));
  }
}

TEST(H264ProfileLevelId, TestParsingInvalid) {
  for (const char* profile_level_id :
       {// Malformed strings.
        "", " 42e01f", "4242e01f", "e01f", "gggggg",
        // Invalid level.
        "42e000", "42e00f", "42e0ff",
        // Invalid profile.
        "42e11f", "58601f", "64e01f"}) {
    SCOPED_TRACE(profile_level_id);
    EXPECT_EQ(VideoCodecProfile::kUnknown, H264Profile(profile_level_id));
  }
}

TEST(H264ProfileLevelId, TestParsingProfiles) {
  // Constrained baseline, then baseline, which the GPU has one profile for.
  for (const char* profile_level_id :
       {"42e01f", "42C02A", "4de01f", "58f01f", "42e00b", "42f00b", "42a01f",
        "58A01F"}) {
    SCOPED_TRACE(profile_level_id);
    EXPECT_EQ(VideoCodecProfile::kH264Baseline, H264Profile(profile_level_id));
  }
  EXPECT_EQ(VideoCodecProfile::kH264Main, H264Profile("4D401f"));
  EXPECT_EQ(VideoCodecProfile::kH264High, H264Profile("64001f"));
  EXPECT_EQ(VideoCodecProfile::kH264High, H264Profile("640c1f"));
  EXPECT_EQ(VideoCodecProfile::kH264High, H264Profile("640c34"));
}

TEST(H264ProfileLevelId, TestParseSdpProfileLevelIdEmpty) {
  EXPECT_EQ(VideoCodecProfile::kH264Baseline, GetCodecProfile({"H264", {}}));
}

TEST(H265ProfileTierLevel, TestParseSdpProfileTierLevel) {
  EXPECT_EQ(VideoCodecProfile::kHEVCMain, H265Profile({}));
  EXPECT_EQ(VideoCodecProfile::kHEVCMain,
            H265Profile({{"profile-id", "1"}, {"tier-flag", "0"}}));
  EXPECT_EQ(VideoCodecProfile::kHEVCMain10, H265Profile({{"profile-id", "2"}}));
  EXPECT_EQ(VideoCodecProfile::kHEVCMain, H265Profile({{"level-id", "180"}}));
  EXPECT_EQ(VideoCodecProfile::kHEVCMain, H265Profile({{"profile-id", "1"},
                                                       {"tier-flag", "0"},
                                                       {"level-id", "153"}}));
  // The high tier starts at level 4.
  EXPECT_EQ(VideoCodecProfile::kHEVCMain,
            H265Profile({{"tier-flag", "1"}, {"level-id", "120"}}));
  EXPECT_EQ(VideoCodecProfile::kUnknown,
            H265Profile(
                {{"profile-id", "1"}, {"tier-flag", "1"}, {"level-id", "93"}}));
  EXPECT_EQ(VideoCodecProfile::kUnknown, H265Profile({{"profile-id", "1"},
                                                      {"tier-flag", "4"},
                                                      {"level-id", "180"}}));
  EXPECT_EQ(VideoCodecProfile::kUnknown, H265Profile({{"level-id", "94"}}));
  EXPECT_EQ(VideoCodecProfile::kUnknown, H265Profile({{"profile-id", "12"}}));
}

}  // namespace mitto::media
