// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/decoding_info.h"

#include <algorithm>
#include <string_view>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/mime_util.h"
#include "mitto/media/type_checks.h"

namespace mitto::media {

namespace {

// CheckMseSupport(): a stream's own source buffer, whose type has one codec
// string or none.
bool HasStreamParserFor(const StreamType& type) {
  const std::string codec = PrintableAscii(type.codec);
  return HasStreamParser(PrintableAscii(type.mime_type),
                         codec.empty() ? base::span<const std::string>()
                                       : base::span_from_ref(codec));
}

// What Chrome writes to the console of a `type` whose codec string it cannot
// read, or whose string `is_ambiguous`.
std::string GetCodecWarning(std::string_view kind,
                            const StreamType& type,
                            bool is_ambiguous) {
  const std::string text =
      base::StrCat({base::UTF16ToUTF8(type.mime_type),
                    "; codecs=", base::UTF16ToUTF8(type.codec)});
  return is_ambiguous
             ? base::StrCat(
                   {"Invalid (ambiguous) ", kind, " codec string: ", text})
             : base::StrCat({"Failed to parse ", kind, " contentType: ", text});
}

// IsAudioCodecValid(), with the type that it finds.
std::optional<AudioType> ReadAudioType(const StreamType& type,
                                       std::string& console_warning) {
  const std::string mime_type = PrintableAscii(type.mime_type);
  const std::string codec = PrintableAscii(type.codec);
  const std::optional<AudioType> audio =
      ParseAudioCodecString(mime_type, codec);
  if (!audio) {
    console_warning =
        GetCodecWarning("audio", type,
                        ParseAudioCodecString(mime_type, codec,
                                              /*allow_ambiguous_matches=*/true)
                            .has_value());
  }
  return audio;
}

// IsVideoCodecValid(), with the type that it finds.
std::optional<VideoType> ReadVideoType(const StreamType& type,
                                       std::string& console_warning) {
  const std::string mime_type = PrintableAscii(type.mime_type);
  const std::string codec = PrintableAscii(type.codec);
  const std::optional<VideoType> video =
      ParseVideoCodecString(mime_type, codec);
  if (!video) {
    console_warning =
        GetCodecWarning("video", type,
                        ParseVideoCodecString(mime_type, codec,
                                              /*allow_ambiguous_matches=*/true)
                            .has_value());
  }
  return video;
}

// IsDecoderSupportedHdrMetadata(), of a video whose transfer function is
// `transfer`.
bool IsSupportedHdrMetadata(HdrMetadataType metadata, int transfer) {
  switch (metadata) {
    case HdrMetadataType::kNone:
      return true;
    case HdrMetadataType::kSmpteSt2086:
      return transfer == VideoColorSpace::kTransferSMPTEST2084;
    case HdrMetadataType::kSmpteSt2094_10:
    case HdrMetadataType::kSmpteSt2094_40:
      return false;
  }
}

// IsDecoderSupportedVideoType(), but for the video's colors and its HDR
// metadata: what Chrome decodes itself, or has found the GPU to.
bool IsSupportedVideoType(const VideoType& type,
                          const PlatformDecoders& decoders) {
  switch (type.codec) {
    case VideoCodec::kH264:
    case VideoCodec::kVP8:
    case VideoCodec::kVP9:
    case VideoCodec::kAV1:
      return true;
    case VideoCodec::kHEVC:
      return decoders.gpu_profiles.Has(type.profile);
    case VideoCodec::kDolbyVision:
      return false;
  }
}

// IsVideoConfigurationSupported().
bool IsSupportedVideo(const VideoStream& stream,
                      const VideoType& type,
                      const PlatformDecoders& decoders) {
  VideoColorSpace color_space = type.color_space;
  if (stream.color_space.IsSpecified()) {
    // Only VP9's and AV1's codec strings say something of their colors, which
    // are BT.709's where a string leaves them out.
    const bool has_colors =
        type.color_space.IsSpecified() &&
        (type.codec == VideoCodec::kVP9 || type.codec == VideoCodec::kAV1);
    if (has_colors &&
        (stream.color_space.transfer != type.color_space.transfer ||
         stream.color_space.primaries != type.color_space.primaries)) {
      return false;
    }
    color_space = stream.color_space;
  }
  return IsSupportedHdrMetadata(stream.hdr_metadata, color_space.transfer) &&
         IsSupportedVideoType(type, decoders);
}

}  // namespace

DecodingQuery::DecodingQuery() = default;
DecodingQuery::DecodingQuery(const DecodingQuery&) = default;
DecodingQuery& DecodingQuery::operator=(const DecodingQuery&) = default;
DecodingQuery::~DecodingQuery() = default;

bool CanDecode(const DecodingQuery& query,
               const PlatformDecoders& decoders,
               std::string& console_warning) {
  CHECK(query.audio || query.video);
  if (query.is_media_source &&
      ((query.audio && !HasStreamParserFor(*query.audio)) ||
       (query.video && !HasStreamParserFor(query.video->type)))) {
    return false;
  }

  // Both strings have to be read before either is looked at further.
  std::optional<AudioType> audio;
  if (query.audio) {
    audio = ReadAudioType(*query.audio, console_warning);
    if (!audio) {
      return false;
    }
  }
  std::optional<VideoType> video;
  if (query.video) {
    video = ReadVideoType(query.video->type, console_warning);
    if (!video) {
      return false;
    }
  }

  if (audio && audio->xhe_aac && !decoders.xhe_aac) {
    return false;
  }
  if (!video) {
    return true;
  }
  // The build flag ENABLE_PLATFORM_ENCRYPTED_DOLBY_VISION decides this, which
  // Chrome's build for Windows alone has. Its feature, on by default there,
  // kPlatformEncryptedDolbyVision, is the key system's to ask. As Chrome for
  // macOS is built without either, only the source vouches for this answer.
  // IsDolbyVisionVideoCodec() looks at the string, and for these two alone.
  const std::u16string& codec = query.video->type.codec;
  if (query.is_encrypted &&
      (codec.starts_with(u"dvh1.") || codec.starts_with(u"dvhe."))) {
    return true;
  }
  return IsSupportedVideo(*query.video, *video, decoders);
}

CapabilitiesInfo GetDecodingInfo(const DecodingQuery& query,
                                 const PlatformDecoders& decoders,
                                 bool asks_gpu) {
  // A sound is always smooth and power efficient.
  CapabilitiesInfo info = {.supported = true,
                           .smooth = true,
                           .power_efficient = true,
                           .asks_browser = query.video.has_value()};
  if (!query.video) {
    return info;
  }
  // VideoDecodePerfHistory::AssessStats(), of a video that no one has played
  // yet: Chrome decrypts it in software, the one way that ClearKey has, and
  // does not ask the GPU.
  if (query.is_encrypted) {
    info.power_efficient = false;
    return info;
  }
  if (!asks_gpu) {
    return info;
  }
  const VideoStream& stream = *query.video;
  const std::optional<VideoType> type = ParseVideoCodecString(
      PrintableAscii(stream.type.mime_type), PrintableAscii(stream.type.codec));
  CHECK(type);
  info.power_efficient = decoders.GpuDecodes(
      type->profile, SideOfSize(stream.width), SideOfSize(stream.height));
  // Chrome has no decoder of its own for HEVC, and says that it does not play
  // a size that the GPU leaves to it. It does not correct `smooth`.
  if (!info.power_efficient && type->codec == VideoCodec::kHEVC) {
    info.supported = false;
  }
  return info;
}

int SideOfSize(uint32_t length) {
  return std::max(static_cast<int>(length), 0);
}

}  // namespace mitto::media
