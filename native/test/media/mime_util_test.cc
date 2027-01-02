// Copyright 2023 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of media/base's mime_util_unittest.cc and audio_codecs_unittest.cc
// that are of the codecs here, without those of Android's decoders, and what
// the codecs of a Machine's Windows and of its GPU change.
//
// Upstream: media/base/audio_codecs_unittest.cc
// Upstream: media/base/mime_util_unittest.cc

#include "mitto/media/mime_util.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"
#include "mitto/page_messages.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

// What Chrome plays by its own decoders alone.
SupportsType Supports(std::string_view mime_type,
                      const std::vector<std::string>& codecs) {
  return IsSupportedMediaFormat(mime_type, codecs, PlatformDecoders());
}

bool IsSupportedMediaMimeType(std::string_view mime_type) {
  return Supports(mime_type, {}) != SupportsType::kNotSupported;
}

// Whether either of the two that take a stream's own codec string knows
// `codec_id` in `mime_type`, where Chrome takes one that says too little.
bool IsAudio(std::string_view mime_type,
             std::string_view codec_id,
             bool allow_ambiguous_matches = false) {
  return ParseAudioCodecString(mime_type, codec_id, allow_ambiguous_matches)
      .has_value();
}
bool IsVideo(std::string_view mime_type,
             std::string_view codec_id,
             bool allow_ambiguous_matches = false) {
  return ParseVideoCodecString(mime_type, codec_id, allow_ambiguous_matches)
      .has_value();
}

// Whether ParseIamfCodecId() takes `codec_id`.
bool IsIamf(const std::string& codec_id) {
  return Supports("audio/mp4", {codec_id}) == SupportsType::kSupported;
}

}  // namespace

TEST(MimeUtilTest, CommonMediaMimeType) {
  for (const char* mime_type : {"audio/webm",
                                "video/webm",
                                "audio/wav",
                                "audio/x-wav",
                                "audio/flac",
                                "audio/ogg",
                                "application/ogg",
                                "video/ogg",
                                "application/x-mpegurl",
                                "application/vnd.apple.mpegurl",
                                "audio/mpegurl",
                                "audio/x-mpegurl",
                                "audio/mp4",
                                "audio/mp3",
                                "audio/x-mp3",
                                "audio/mpeg",
                                "video/mp4",
                                "audio/matroska",
                                "video/matroska",
                                "audio/x-m4a",
                                "video/x-m4v",
                                "audio/aac",
                                "video/3gpp"}) {
    SCOPED_TRACE(mime_type);
    EXPECT_TRUE(IsSupportedMediaMimeType(mime_type));
  }

  for (const char* mime_type :
       {// Always an unsupported mime type, even when the parsers are compiled
        // in. MediaSource handles reporting support separately in order to not
        // taint the src= support response.
        "video/mp2t", "video/mp3", "video/unknown", "audio/unknown",
        "unknown/unknown", ""}) {
    SCOPED_TRACE(mime_type);
    EXPECT_FALSE(IsSupportedMediaMimeType(mime_type));
  }
}

TEST(MimeUtilTest, SplitCodecs) {
  const struct {
    const char* original;
    std::vector<std::string> split_results;
  } tests[] = {
      {"\"bogus\"", {"bogus"}},
      {"0", {"0"}},
      {"avc1.42E01E, mp4a.40.2", {"avc1.42E01E", "mp4a.40.2"}},
      {"\"mp4v.20.240, mp4a.40.2\"", {"mp4v.20.240", "mp4a.40.2"}},
      {"mp4v.20.8, samr", {"mp4v.20.8", "samr"}},
      {"\"theora, vorbis\"", {"theora", "vorbis"}},
      {"", {}},
      {"\"\"", {}},
      {"\"   \"", {}},
      {",", {"", ""}},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.original);
    EXPECT_TRUE(SplitCodecs(test.original) == test.split_results);
  }
}

TEST(MimeUtilTest, ParseVideoCodecString) {
  // With a MIME type that may hold the codec, and with none.
  for (const bool any_container : {false, true}) {
    const std::string_view mp4 = any_container ? "" : "video/mp4";
    const std::string_view webm = any_container ? "" : "video/webm";

    std::optional<VideoType> result = ParseVideoCodecString(mp4, "avc3.42E01E");
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodec::kH264, result->codec);
    EXPECT_EQ(VideoCodecProfile::kH264Baseline, result->profile);
    EXPECT_EQ(30u, result->level);

    result = ParseVideoCodecString(webm, "vp09.00.10.08");
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodec::kVP9, result->codec);
    EXPECT_EQ(VideoCodecProfile::kVP9Profile0, result->profile);
    EXPECT_EQ(10u, result->level);

    // With the REC601 color space.
    result = ParseVideoCodecString(webm, "vp09.02.10.10.01.06.06.06");
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodecProfile::kVP9Profile2, result->profile);
    EXPECT_EQ(6, result->color_space.primaries);
    EXPECT_EQ(6, result->color_space.transfer);
    EXPECT_EQ(6, result->color_space.matrix);

    result = ParseVideoCodecString(webm, "vp8");
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodec::kVP8, result->codec);
    EXPECT_EQ(VideoCodecProfile::kVP8Any, result->profile);
    EXPECT_EQ(0u, result->level);

    // An ambiguous AVC string, an audio codec and a made up one.
    EXPECT_FALSE(ParseVideoCodecString(mp4, "avc3"));
    EXPECT_FALSE(ParseVideoCodecString(webm, "opus"));
    EXPECT_FALSE(ParseVideoCodecString(webm, "bogus"));
    EXPECT_FALSE(ParseVideoCodecString(webm, ""));
  }
  EXPECT_FALSE(ParseVideoCodecString("video/ogg", "theora"));
  EXPECT_FALSE(ParseVideoCodecString("video/webm", "avc1.42E01E"));
}

TEST(MimeUtilTest, ParseVideoCodecString_Ambiguous) {
  EXPECT_TRUE(IsVideo("video/mp4", "avc3", /*allow_ambiguous_matches=*/true));
  // The old string names no profile, and a file plays all the same.
  EXPECT_FALSE(IsVideo("video/webm", "vp9"));
  EXPECT_TRUE(IsVideo("video/webm", "vp9", /*allow_ambiguous_matches=*/true));
  for (const char* codec_id : {"opus", "bogus", ""}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(
        IsVideo("video/webm", codec_id, /*allow_ambiguous_matches=*/true));
  }
}

TEST(MimeUtilTest, ParseAudioCodecString) {
  EXPECT_TRUE(IsAudio("audio/webm", "opus"));
  // AAC is ambiguous for "mp4a.40", and xHE-AAC is not.
  std::optional<AudioType> result =
      ParseAudioCodecString("audio/mp4", "mp4a.40.2");
  ASSERT_TRUE(result);
  EXPECT_FALSE(result->xhe_aac);
  result = ParseAudioCodecString("audio/mp4", "mp4a.40.42");
  ASSERT_TRUE(result);
  EXPECT_TRUE(result->xhe_aac);
  EXPECT_FALSE(IsAudio("audio/mp4", "mp4a.40"));
  EXPECT_TRUE(
      IsAudio("audio/mp4", "mp4a.40", /*allow_ambiguous_matches=*/true));

  // Valid empty codec string. Codec unambiguously implied by mime type.
  EXPECT_TRUE(IsAudio("audio/flac", ""));
  EXPECT_TRUE(IsAudio("audio/mpeg", ""));
  // Valid audio codec should still be allowed with video mime type.
  EXPECT_TRUE(IsAudio("video/webm", "opus"));
  // Video codec is not valid for audio API, and a made up one for neither.
  EXPECT_FALSE(IsAudio("audio/webm", "vp09.00.10.08"));
  EXPECT_FALSE(IsAudio("audio/webm", "bogus"));
}

TEST(MimeUtilTest, DolbyVision) {
  // Chrome knows it in MP4, but not in WebM, and has no decoder for it on
  // Windows.
  const std::optional<VideoType> result =
      ParseVideoCodecString("video/mp4", "dvh1.05.07");
  ASSERT_TRUE(result);
  EXPECT_EQ(VideoCodec::kDolbyVision, result->codec);
  EXPECT_FALSE(IsVideo("video/webm", "dvh1.05.07"));
  EXPECT_EQ(SupportsType::kNotSupported, Supports("video/mp4", {"dvh1.05.07"}));
}

TEST(MimeUtilTest, IsAacOrMp3CodecString) {
  for (const char* codec_id :
       {"mp4a.40.2", "mp4a.40.42", "mp4a.67", "mp3", "mp4a.69", "mp4a.6B"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_TRUE(IsAacOrMp3CodecString(codec_id));
  }
  // "mp4a.40" is ambiguous.
  for (const char* codec_id :
       {"", "mp4a.40", "opus", "flac", "avc1.42E01E", "bogus"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(IsAacOrMp3CodecString(codec_id));
  }
}

TEST(ParseIamfCodecIdTest, IamfCodecIds) {
  for (const char* codec_id :
       {"iamf", "iamf.000.000.opus", "iamf.000.000.Opus",
        "iamf.000.000.mp4a.40.2", "iamf.000.000.flac", "iamf.000.000.fLaC",
        "iamf.000.000.ipcm", "iamf.001.001.ipcm", "iamf.000.001.ipcm",
        "iamf.001.000.ipcm", "iamf.001.002.ipcm", "iamf.255.255.ipcm"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_TRUE(IsIamf(codec_id));
  }
  for (const char* codec_id :
       {"", "iamf.000.000.mp4a", "iamf.000.000.mp4a.30.5",
        "iamf.000.000.mp4a.40.5", "iamf.000.000.000.mp4a.40.2",
        "iamf.256.000.Opus", "iamf.000.256.Opus", "iamf.00.000.ipcm",
        "iamf.000.00.ipcm", "iamd.000.000.ipcm", "ia.000.000.ipcm",
        "iamfhvc1.000.000.opus"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(IsIamf(codec_id));
  }
}

TEST(MimeUtilTest, AmbiguousCodecs) {
  // Too little to be sure, but for VP9, whose old string stays "probably".
  EXPECT_EQ(SupportsType::kMaybeSupported, Supports("video/mp4", {"avc1"}));
  EXPECT_EQ(SupportsType::kMaybeSupported, Supports("audio/mp4", {"mp4a.40"}));
  EXPECT_EQ(SupportsType::kMaybeSupported,
            Supports("video/mp4", {"avc1.42E01E", "mp4a.40"}));
  EXPECT_EQ(SupportsType::kSupported, Supports("video/webm", {"vp9"}));
  EXPECT_EQ(SupportsType::kNotSupported, Supports("video/mp4", {"vp9"}));
  // No such level of H.264, then a profile that Chrome is not sure of.
  EXPECT_EQ(SupportsType::kMaybeSupported,
            Supports("video/mp4", {"avc1.42E0FF"}));
  EXPECT_EQ(SupportsType::kMaybeSupported,
            Supports("video/mp4", {"avc1.7A001E"}));
  // One codec that Chrome does not play is enough, and so is an empty one.
  EXPECT_EQ(SupportsType::kNotSupported,
            Supports("video/mp4", {"avc1.42E01E", "ec-3"}));
  EXPECT_EQ(SupportsType::kNotSupported,
            Supports("video/mp4", {"avc1.42E01E", ""}));
  // A type that implies its codec takes none.
  EXPECT_EQ(SupportsType::kSupported, Supports("audio/aac", {}));
  EXPECT_EQ(SupportsType::kNotSupported, Supports("audio/aac", {"mp4a.40.2"}));
}

TEST(PlatformDecodersTest, WindowsAndItsGpu) {
  // By no Persona, by Windows 10, by Windows 11 21H2, by 22H2 and by 24H2.
  const struct {
    const char* platform_version;
    bool xhe_aac;
  } kVersions[] = {{"", true},
                   {"10.0.0", false},
                   {"14.0.0", false},
                   {"15.0.0", true},
                   {"19.0.0", true}};
  for (const auto& expected : kVersions) {
    SCOPED_TRACE(expected.platform_version);
    PageStart start;
    start.navigator.user_agent_data.platform_version =
        expected.platform_version;
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    EXPECT_EQ(expected.xhe_aac, decoders.xhe_aac);
    EXPECT_TRUE(decoders.gpu_profiles.empty());
    EXPECT_EQ(
        expected.xhe_aac ? SupportsType::kSupported
                         : SupportsType::kNotSupported,
        IsSupportedMediaFormat(
            "audio/mp4", std::vector<std::string>{"mp4a.40.42"}, decoders));
  }

  const struct {
    std::vector<std::string> video_formats;
    VideoCodecProfiles gpu_profiles;
  } kGpus[] = {
      // What Chrome decodes in software too.
      {{"h264", "vp9-profile-0", "vp9-profile-2", "av1-main"},
       {VideoCodecProfile::kH264Baseline, VideoCodecProfile::kH264Main,
        VideoCodecProfile::kH264High, VideoCodecProfile::kVP9Profile0,
        VideoCodecProfile::kVP9Profile2, VideoCodecProfile::kAV1Main}},
      {{"hevc-main"},
       {VideoCodecProfile::kHEVCMain,
        VideoCodecProfile::kHEVCMainStillPicture}},
      {{"h264", "hevc-main", "hevc-main-10", "hevc-rext"},
       {VideoCodecProfile::kH264Baseline, VideoCodecProfile::kH264Main,
        VideoCodecProfile::kH264High, VideoCodecProfile::kHEVCMain,
        VideoCodecProfile::kHEVCMainStillPicture,
        VideoCodecProfile::kHEVCMain10, VideoCodecProfile::kHEVCRext}},
  };
  for (const auto& expected : kGpus) {
    PageStart start;
    start.gpu.video_formats = expected.video_formats;
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    EXPECT_TRUE(decoders.gpu_profiles == expected.gpu_profiles);
    EXPECT_EQ(expected.gpu_profiles.Has(VideoCodecProfile::kHEVCMain)
                  ? SupportsType::kSupported
                  : SupportsType::kNotSupported,
              IsSupportedMediaFormat(
                  "video/mp4", std::vector<std::string>{"hvc1.1.6.L93.B0"},
                  decoders));
  }
}

TEST(PlatformDecodersTest, Vp9ByWindows) {
  using enum VideoCodecProfile;
  // By Windows 10 1607, 1703, 1709 and 1803.
  const struct {
    const char* platform_version;
    VideoCodecProfiles gpu_profiles;
  } kCases[] = {{"3.0.0", {kAV1Main}},
                {"4.0.0", {kVP9Profile0, kVP9Profile2, kAV1Main}},
                {"5.0.0", {kVP9Profile0, kAV1Main}},
                {"6.0.0", {kVP9Profile0, kVP9Profile2, kAV1Main}}};
  for (const auto& expected : kCases) {
    SCOPED_TRACE(expected.platform_version);
    PageStart start;
    start.navigator.user_agent_data.platform_version =
        expected.platform_version;
    start.gpu.video_formats = {"vp9-profile-0", "vp9-profile-2", "av1-main"};
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    EXPECT_TRUE(decoders.gpu_profiles == expected.gpu_profiles);
    // Chrome decodes it in software all the same.
    EXPECT_EQ(
        SupportsType::kSupported,
        IsSupportedMediaFormat(
            "video/webm", std::vector<std::string>{"vp09.02.10.10"}, decoders));
  }
}

TEST(PlatformDecodersTest, SmallestFrames) {
  using enum VideoCodecProfile;
  // By the makers of GPUs, the smallest frame of each codec.
  const struct {
    const char* vendor;
    VideoCodecProfile profile;
    int min_length;
  } kCases[] = {
      {"Google Inc. (NVIDIA)", kH264Main, 64},
      {"Google Inc. (NVIDIA)", kVP9Profile0, 128},
      {"Google Inc. (NVIDIA)", kVP9Profile2, 128},
      {"Google Inc. (NVIDIA)", kAV1Main, 128},
      {"Google Inc. (NVIDIA)", kHEVCMain, 144},
      {"Google Inc. (NVIDIA)", kHEVCMain10, 144},
      {"Google Inc. (Intel)", kVP9Profile0, 64},
      {"Google Inc. (AMD)", kHEVCMain, 64},
  };
  for (const auto& expected : kCases) {
    SCOPED_TRACE(expected.vendor);
    PageStart start;
    start.gpu.vendor = expected.vendor;
    start.gpu.video_formats = {"h264",          "hevc-main",     "hevc-main-10",
                               "vp9-profile-0", "vp9-profile-2", "av1-main"};
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    const int least = expected.min_length;
    EXPECT_TRUE(decoders.GpuDecodes(expected.profile, least, least));
    EXPECT_FALSE(decoders.GpuDecodes(expected.profile, least - 1, 1080));
    EXPECT_FALSE(decoders.GpuDecodes(expected.profile, 1920, least - 1));
    // A profile that it does not decode at all.
    EXPECT_FALSE(decoders.GpuDecodes(kVP9Profile1, 1920, 1080));
  }
}

TEST(PlatformDecodersTest, LargestFrames) {
  using enum VideoCodecProfile;
  using FrameSize = PlatformDecoders::FrameSize;
  // What each GPU decodes is a beginning of this list.
  const std::string kVideoFormats[] = {"h264", "hevc-main", "hevc-main-10",
                                       "vp9-profile-0", "av1-main"};
  // The largest frame of HEVC Main, which is VP9's and AV1's too, and that of
  // Main 10.
  const struct {
    const char* gpu;
    const char* vendor;
    size_t formats;
    FrameSize main;
    FrameSize main_10;
  } kCases[] = {
      {"Skylake", "Google Inc. (Intel)", 3, {8192, 8192}, {4096, 4096}},
      {"Kaby Lake", "Google Inc. (Intel)", 4, {8192, 8192}, {8192, 8192}},
      {"Alder Lake", "Google Inc. (Intel)", 5, {16384, 16384}, {16384, 16384}},
      {"GT 710", "Google Inc. (NVIDIA)", 2, {1920, 1080}, {}},
      {"RTX 3060", "Google Inc. (NVIDIA)", 5, {8192, 8192}, {8192, 8192}},
      {"RX 580", "Google Inc. (AMD)", 3, {4096, 4096}, {4096, 4096}},
      {"Cezanne", "Google Inc. (AMD)", 4, {8192, 4352}, {8192, 4352}},
      {"RX 6600", "Google Inc. (AMD)", 5, {8192, 4352}, {8192, 4352}},
  };
  for (const auto& expected : kCases) {
    PageStart start;
    start.gpu.vendor = expected.vendor;
    start.gpu.video_formats =
        base::ToVector(base::span(kVideoFormats).first(expected.formats));
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    const std::pair<VideoCodecProfile, FrameSize> frames[] = {
        {kH264Main, {4096, 4096}},       {kHEVCMain, expected.main},
        {kHEVCMain10, expected.main_10}, {kVP9Profile0, expected.main},
        {kAV1Main, expected.main},
    };
    for (const auto& [profile, frame] :
         base::span(frames).first(expected.formats)) {
      SCOPED_TRACE(
          base::StrCat({expected.gpu, ", ",
                        base::NumberToString(static_cast<int>(profile))}));
      const auto [width, height] = frame;
      EXPECT_TRUE(decoders.GpuDecodes(profile, width, height));
      EXPECT_FALSE(decoders.GpuDecodes(profile, width + 1, height));
      EXPECT_FALSE(decoders.GpuDecodes(profile, width, height + 1));
      // Turned by 90 degrees.
      EXPECT_TRUE(decoders.GpuDecodes(profile, height, width));
    }
  }
}

}  // namespace mitto::media
