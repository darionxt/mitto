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
#include <vector>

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
    EXPECT_TRUE(decoders.hevc_profiles.empty());
    EXPECT_EQ(
        expected.xhe_aac ? SupportsType::kSupported
                         : SupportsType::kNotSupported,
        IsSupportedMediaFormat(
            "audio/mp4", std::vector<std::string>{"mp4a.40.42"}, decoders));
  }

  const struct {
    std::vector<std::string> video_formats;
    VideoCodecProfiles hevc_profiles;
  } kGpus[] = {
      {{"h264", "vp9-profile-0", "av1-main"}, {}},
      {{"hevc-main"},
       {VideoCodecProfile::kHEVCMain,
        VideoCodecProfile::kHEVCMainStillPicture}},
      {{"h264", "hevc-main", "hevc-main-10", "hevc-rext"},
       {VideoCodecProfile::kHEVCMain, VideoCodecProfile::kHEVCMainStillPicture,
        VideoCodecProfile::kHEVCMain10, VideoCodecProfile::kHEVCRext}},
  };
  for (const auto& expected : kGpus) {
    PageStart start;
    start.gpu.video_formats = expected.video_formats;
    const PlatformDecoders decoders = PlatformDecoders::Of(start);
    EXPECT_TRUE(decoders.hevc_profiles == expected.hevc_profiles);
    EXPECT_EQ(expected.hevc_profiles.empty() ? SupportsType::kNotSupported
                                             : SupportsType::kSupported,
              IsSupportedMediaFormat(
                  "video/mp4", std::vector<std::string>{"hvc1.1.6.L93.B0"},
                  decoders));
  }
}

}  // namespace mitto::media
