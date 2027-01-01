// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's media_recorder_handler_unittest.cc that ask whether a
// type can be recorded, for a computer whose GPU encodes no HEVC.
//
// Upstream: third_party/blink/renderer/modules/mediarecorder/media_recorder_handler_unittest.cc

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/type_checks.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

bool CanSupportMimeType(std::string_view type, std::string_view codecs) {
  const std::string text =
      codecs.empty() ? std::string(type)
                     : base::StrCat({type, "; codecs=\"", codecs, "\""});
  return MediaRecorderSupportsType(base::UTF8ToUTF16(text));
}

constexpr const char* kGoodMp4VideoCodecs[] = {
    "avc1", "avc3", "vp9", "av01",
    // H.264's baseline, main, extended and high profiles.
    "avc1.420034", "avc3.420034", "avc1.4D001E", "avc3.4D001E", "avc1.58A01E",
    "avc3.58A01E", "avc1.640028", "avc3.640028",
    // AV1's main profile.
    "av01.0.19M.08"};

}  // namespace

TEST(MediaRecorderHandlerTest, CanSupportMimeType) {
  EXPECT_FALSE(CanSupportMimeType("video/mpeg", ""));
  // The recorder chooses.
  EXPECT_TRUE(CanSupportMimeType("", ""));

  for (const char* type :
       {"video/webm", "video/matroska", "video/x-matroska", "video/WEBM",
        "audio/webm", "audio/matroska", "audio/x-matroska"}) {
    SCOPED_TRACE(type);
    EXPECT_TRUE(CanSupportMimeType(type, ""));
  }

  for (const char* codecs : {"vp8", "vp9,opus", "VP9,opus", "H264", "AV01,opus",
                             "avc1", "avc3", "avc1.42E01E", "avc3.42E01E"}) {
    SCOPED_TRACE(codecs);
    EXPECT_TRUE(CanSupportMimeType("video/webm", codecs));
  }
  for (const char* codecs : {"daala", "hev1.1.6.L93.B0", "hvc1.1.6.L93.B0"}) {
    SCOPED_TRACE(codecs);
    EXPECT_FALSE(CanSupportMimeType("video/webm", codecs));
  }

  EXPECT_TRUE(CanSupportMimeType("audio/webm", "opus"));
  EXPECT_TRUE(CanSupportMimeType("audio/webm", "OpUs"));
  EXPECT_TRUE(CanSupportMimeType("audio/webm", "pcm"));
  EXPECT_FALSE(CanSupportMimeType("audio/webm", "vorbis"));
}

TEST(MediaRecorderHandlerTest, CanSupportMimeTypeForMp4) {
  constexpr std::string_view kAudioCodecs = "mp4a.40.2, opus";
  EXPECT_TRUE(CanSupportMimeType("video/mp4", kAudioCodecs));
  EXPECT_TRUE(CanSupportMimeType("audio/mp4", kAudioCodecs));
  EXPECT_FALSE(CanSupportMimeType("AUDIO/mp4", kAudioCodecs));

  for (const char* codec : kGoodMp4VideoCodecs) {
    SCOPED_TRACE(codec);
    const std::string video_first = base::StrCat({codec, ",", kAudioCodecs});
    const std::string audio_first = base::StrCat({kAudioCodecs, ",", codec});
    EXPECT_TRUE(CanSupportMimeType("video/mp4", codec));
    EXPECT_TRUE(CanSupportMimeType("video/mp4", video_first));
    EXPECT_TRUE(CanSupportMimeType("video/mp4", audio_first));
    EXPECT_FALSE(CanSupportMimeType("video/MP4", codec));
    EXPECT_FALSE(CanSupportMimeType("audio/mp4", codec));
    EXPECT_FALSE(CanSupportMimeType("audio/mp4", video_first));
    EXPECT_FALSE(CanSupportMimeType("audio/mp4", audio_first));
  }

  for (const char* codec :
       {"h264", "vp8", "av1", "avc11", "avc31", "aVc1", "aVc3", "avc1.123456",
        "avc3.123456",
        // H.264's high 10 profile, and AV1's high and professional ones.
        "avc1.6E0028", "av01.1.19M.08", "av01.2.19H.08.0.000.09.16.09.1"}) {
    SCOPED_TRACE(codec);
    EXPECT_FALSE(CanSupportMimeType("video/mp4", codec));
  }
  for (const char* codec : {"mp4a", "mp4a.40", "mP4a.40.2", "aac", "pcm"}) {
    SCOPED_TRACE(codec);
    EXPECT_FALSE(CanSupportMimeType("audio/mp4", codec));
  }
}

}  // namespace mitto::media
