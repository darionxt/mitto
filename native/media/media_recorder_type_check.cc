// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What MediaRecorderHandler::CanSupportMimeType() makes of a type, with the
// encoders that Chrome brings and Windows' AAC.
//
// Upstream: third_party/blink/renderer/modules/mediarecorder/media_recorder.cc
// Upstream: third_party/blink/renderer/modules/mediarecorder/media_recorder_handler.cc

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/content_type.h"
#include "mitto/media/type_checks.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

namespace {

// In WebM and Matroska, where what follows the first "." and the case of a
// codec string do not matter. HEVC, which Matroska takes, is left out: see
// type_checks.h.
constexpr auto kVideoCodecs = std::to_array<std::string_view>(
    {"vp8", "vp9", "h264", "avc1", "avc3", "av01",
     // The wrong AV1 codecs string, which Chrome still takes.
     "av1", "opus", "pcm"});
constexpr auto kAudioCodecs = std::to_array<std::string_view>({"opus", "pcm"});
// In MP4, where the whole string and its case do.
constexpr auto kVideoCodecsForMp4 = std::to_array<std::string_view>(
    {"avc1", "avc3", "mp4a.40.2", "vp9", "av01", "opus"});
constexpr auto kAudioCodecsForMp4 =
    std::to_array<std::string_view>({"mp4a.40.2", "opus"});

// CanSupportMimeTypeForCodec() of MP4. Chrome takes AAC from Windows' encoder,
// which every edition has but the N ones.
bool CanRecordInMp4(std::string_view codec_id, bool video) {
  if (!video) {
    return std::ranges::contains(kAudioCodecsForMp4, codec_id);
  }
  if (std::ranges::contains(kVideoCodecsForMp4, codec_id)) {
    return true;
  }
  // Chrome's encoders take these profiles of H.264, and AV1's main one.
  const std::optional<VideoType> parsed =
      ParseVideoCodecString("video/mp4", codec_id);
  return parsed && (parsed->profile == VideoCodecProfile::kH264Baseline ||
                    parsed->profile == VideoCodecProfile::kH264Main ||
                    parsed->profile == VideoCodecProfile::kH264Extended ||
                    parsed->profile == VideoCodecProfile::kH264High ||
                    parsed->profile == VideoCodecProfile::kAV1Main);
}

// The same of WebM and Matroska.
bool CanRecordInWebm(std::string_view codec_id, bool video) {
  const std::string_view name = codec_id.substr(0, codec_id.find('.'));
  const base::span<const std::string_view> codecs =
      video ? base::span<const std::string_view>(kVideoCodecs)
            : base::span<const std::string_view>(kAudioCodecs);
  return std::ranges::any_of(codecs, [name](std::string_view codec) {
    return base::EqualsCaseInsensitiveASCII(name, codec);
  });
}

}  // namespace

bool MediaRecorderSupportsType(std::u16string_view type) {
  const ContentType content_type(type);
  const std::u16string mime_type = content_type.GetType();
  // An empty type means that the recorder can choose its preferred codecs.
  if (mime_type.empty()) {
    return true;
  }

  // MP4's types are only taken in lower case.
  const bool mp4 = mime_type == u"video/mp4" || mime_type == u"audio/mp4";
  const std::u16string lower = base::ToLowerASCII(mime_type);
  if (!mp4 && lower != u"video/webm" && lower != u"video/matroska" &&
      lower != u"video/x-matroska" && lower != u"audio/webm" &&
      lower != u"audio/matroska" && lower != u"audio/x-matroska") {
    return false;
  }

  const bool video = lower.starts_with(u"video/");
  return std::ranges::all_of(
      SplitCodecs(base::UTF16ToUTF8(content_type.Codecs())),
      [mp4, video](const std::string& codec_id) {
        return mp4 ? CanRecordInMp4(codec_id, video)
                   : CanRecordInWebm(codec_id, video);
      });
}

}  // namespace mitto::media
