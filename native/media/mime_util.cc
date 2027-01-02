// Copyright 2012 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/mime_util.h"

#include <stddef.h>
#include <stdint.h>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/enum_set.h"
#include "base/containers/fixed_flat_map.h"
#include "base/notreached.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/media/video_codec_string_parsers.h"

namespace mitto::media {

namespace {

enum class Codec {
  kPCM,
  kMP3,
  kMPEG2AAC,
  kMPEG4AAC,
  kMPEG4XHEAAC,
  kVorbis,
  kOpus,
  kFLAC,
  kIAMF,
  kH264,
  kHEVC,
  kVP8,
  kVP9,
  kAV1,
  kDolbyVision,
};

using CodecSet = base::EnumSet<Codec, Codec::kPCM, Codec::kDolbyVision>;

// A map from codec string to Codec.
constexpr auto kStringToCodecMap =
    base::MakeFixedFlatMap<std::string_view, Codec>({
        // We only allow this for WAV so it isn't ambiguous.
        {"1", Codec::kPCM},
        {"mp3", Codec::kMP3},
        // Following is the list of RFC 6381 compliant audio codec
        // strings:
        //   mp4a.66     - MPEG-2 AAC MAIN
        //   mp4a.67     - MPEG-2 AAC LC
        //   mp4a.68     - MPEG-2 AAC SSR
        //   mp4a.69     - MPEG-2 extension to MPEG-1 (MP3)
        //   mp4a.6B     - MPEG-1 audio (MP3)
        //   mp4a.40.2   - MPEG-4 AAC LC
        //   mp4a.40.02  - MPEG-4 AAC LC (leading 0 in aud-oti for
        //                 compatibility)
        //   mp4a.40.5   - MPEG-4 HE-AAC v1 (AAC LC + SBR)
        //   mp4a.40.05  - MPEG-4 HE-AAC v1 (AAC LC + SBR) (leading 0
        //                 in aud-oti for compatibility)
        //   mp4a.40.29  - MPEG-4 HE-AAC v2 (AAC LC + SBR + PS)
        {"mp4a.66", Codec::kMPEG2AAC},
        {"mp4a.67", Codec::kMPEG2AAC},
        {"mp4a.68", Codec::kMPEG2AAC},
        {"mp4a.69", Codec::kMP3},
        {"mp4a.6B", Codec::kMP3},
        {"mp4a.40.2", Codec::kMPEG4AAC},
        {"mp4a.40.02", Codec::kMPEG4AAC},
        {"mp4a.40.5", Codec::kMPEG4AAC},
        {"mp4a.40.05", Codec::kMPEG4AAC},
        {"mp4a.40.29", Codec::kMPEG4AAC},
        {"mp4a.40.42", Codec::kMPEG4XHEAAC},
        {"vorbis", Codec::kVorbis},
        {"opus", Codec::kOpus},
        {"Opus", Codec::kOpus},
        {"flac", Codec::kFLAC},
        {"fLaC", Codec::kFLAC},
        {"vp8", Codec::kVP8},
        {"vp8.0", Codec::kVP8},
    });

constexpr CodecSet kWavCodecs = {Codec::kPCM};
constexpr CodecSet kOggAudioCodecs = {Codec::kFLAC, Codec::kOpus,
                                      Codec::kVorbis};
constexpr CodecSet kOggCodecs =
    base::Union(kOggAudioCodecs, CodecSet{Codec::kVP8});
constexpr CodecSet kWebmAudioCodecs = {Codec::kOpus, Codec::kVorbis};
constexpr CodecSet kWebmCodecs =
    base::Union(kWebmAudioCodecs,
                CodecSet{Codec::kVP8, Codec::kVP9, Codec::kAV1});
constexpr CodecSet kMp3Codecs = {Codec::kMP3};
constexpr CodecSet kAac = {Codec::kMPEG2AAC, Codec::kMPEG4AAC,
                           Codec::kMPEG4XHEAAC};
constexpr CodecSet kAvcAndAac = base::Union(kAac, CodecSet{Codec::kH264});
constexpr CodecSet kMp4AudioCodecs = base::Union(
    kAac,
    CodecSet{Codec::kFLAC, Codec::kMP3, Codec::kOpus, Codec::kIAMF});
// Only VP9 with valid codec string vp09.xx.xx.xx.xx.xx.xx.xx is supported.
// See ParseVp9CodecID() for details.
constexpr CodecSet kMp4Codecs =
    base::Union(kMp4AudioCodecs,
                CodecSet{Codec::kVP9, Codec::kH264, Codec::kHEVC, Codec::kAV1,
                         Codec::kDolbyVision});
constexpr CodecSet kMkvAudioCodecs =
    base::Union(kAac,
                CodecSet{Codec::kPCM, Codec::kFLAC, Codec::kMP3, Codec::kOpus,
                         Codec::kVorbis});
constexpr CodecSet kMkvCodecs =
    base::Union(kMkvAudioCodecs,
                CodecSet{Codec::kVP8, Codec::kVP9, Codec::kH264, Codec::kHEVC,
                         Codec::kAV1, Codec::kDolbyVision});
constexpr CodecSet kHlsCodecs = {Codec::kH264, Codec::kMP3, Codec::kMPEG4AAC};
constexpr CodecSet kImplicitCodec = {};

// Each media type (https://en.wikipedia.org/wiki/Media_type) and the codecs
// that it may hold. One that implies its codec holds none here, and takes no
// codecs parameter.
constexpr auto kMediaFormats =
    base::MakeFixedFlatMap<std::string_view, CodecSet>({
        {"audio/wav", kWavCodecs},
        {"audio/x-wav", kWavCodecs},
        {"audio/webm", kWebmAudioCodecs},
        {"video/webm", kWebmCodecs},
        {"audio/ogg", kOggAudioCodecs},
        {"video/ogg", kOggCodecs},
        {"application/ogg", kOggCodecs},
        {"audio/flac", kImplicitCodec},
        // Allow "mp3".
        {"audio/mpeg", kMp3Codecs},
        {"audio/mp3", kImplicitCodec},
        {"audio/x-mp3", kImplicitCodec},
        {"audio/mp4", kMp4AudioCodecs},
        {"video/mp4", kMp4Codecs},
        {"audio/matroska", kMkvAudioCodecs},
        {"video/matroska", kMkvCodecs},
        {"audio/x-matroska", kMkvAudioCodecs},
        {"video/x-matroska", kMkvCodecs},
        // AAC / ADTS.
        {"audio/aac", kImplicitCodec},
        // These strings are supported for backwards compatibility only and thus
        // only support the codecs needed for compatibility.
        {"audio/x-m4a", kAac},
        {"video/x-m4v", kAvcAndAac},
        {"video/3gpp", kAvcAndAac},
        {"application/x-mpegurl", kHlsCodecs},
        {"application/vnd.apple.mpegurl", kHlsCodecs},
        {"audio/mpegurl", kHlsCodecs},
        // Not documented by Apple, but unfortunately used extensively by Apple
        // and others for both audio-only and audio+video playlists. See
        // https://crbug.com/675552 for details and examples.
        {"audio/x-mpegurl", kHlsCodecs},
    });

struct ParsedCodec {
  Codec codec;
  // Of a video codec.
  std::optional<VideoType> video;
  // Whether the string is one of a fixed number of *non-RFC compliant* strings
  // (e.g. "avc1"), which say less than they have to.
  bool is_ambiguous = false;
};

// The codec that `mime_type` implies unambiguously, if any.
std::optional<Codec> DefaultCodec(std::string_view mime_type) {
  if (mime_type == "audio/mpeg" || mime_type == "audio/mp3" ||
      mime_type == "audio/x-mp3") {
    return Codec::kMP3;
  }
  if (mime_type == "audio/aac") {
    return Codec::kMPEG4AAC;
  }
  if (mime_type == "audio/flac") {
    return Codec::kFLAC;
  }
  return std::nullopt;
}

std::optional<VideoType> ParseVp9CodecID(std::string_view mime_type,
                                         std::string_view codec_id) {
  if (std::optional<VideoType> result = ParseNewStyleVp9CodecID(codec_id)) {
    // New style (e.g. vp09.00.10.08) is accepted with any mime type (including
    // empty mime type).
    return result;
  }

  // Legacy style (e.g. "vp9") is ambiguous about codec profile, and is only
  // valid with video/webm for legacy reasons.
  if (mime_type == "video/webm") {
    return ParseLegacyVp9CodecID(codec_id);
  }

  return std::nullopt;
}

bool IsValidH264Level(uint32_t level_idc) {
  // Valid levels taken from Table A-1 in ISO/IEC 14496-10.
  // Level_idc represents the standard level represented as decimal number
  // multiplied by ten, e.g. level_idc==32 corresponds to level==3.2
  return ((level_idc >= 10 && level_idc <= 13) ||
          (level_idc >= 20 && level_idc <= 22) ||
          (level_idc >= 30 && level_idc <= 32) ||
          (level_idc >= 40 && level_idc <= 42) ||
          (level_idc >= 50 && level_idc <= 52) ||
          (level_idc >= 60 && level_idc <= 62));
}

// ParseIamfCodecId(), such as of "iamf.001.001.Opus".
bool IsIamfCodecId(std::string_view codec_id) {
  // Reference: Immersive Audio Model and Formats;
  //            v1.0.0
  //            6.3. Codecs Parameter String
  // (https://aomediacodec.github.io/iamf/v1.0.0.html#codecsparameter)
  if (!codec_id.starts_with("iamf")) {
    return false;
  }

  // For test purposes only, just "iamf" is acceptable.
  if (codec_id == "iamf") {
    return true;
  }

  constexpr size_t kMaxIamfCodecIdLength =
      4     // FOURCC string "iamf".
      + 1   // delimiting period.
      + 3   // primary_profile as 3 digit string.
      + 1   // delimiting period.
      + 3   // additional_profile as 3 digit string.
      + 1   // delimiting period.
      + 9;  // The remaining string is one of
            // "opus", "mp4a.40.2", "flac", "ipcm".
  if (codec_id.size() > kMaxIamfCodecIdLength) {
    return false;
  }

  const std::vector<std::string_view> elem = base::SplitStringPiece(
      codec_id, ".", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  if (elem.size() < 4 || elem[0] != "iamf") {
    return false;
  }

  // The primary and the additional profile string should be three digits each,
  // and should be between 0 and 255 inclusive.
  for (const std::string_view profile : {elem[1], elem[2]}) {
    uint32_t value = 0;
    if (profile.size() != 3 || !base::StringToUint(profile, &value) ||
        value > 0xFF) {
      return false;
    }
  }

  // The codec string should be one of "opus", "mp4a", "flac", or "ipcm".
  const std::string codec = base::ToLowerASCII(elem[3]);
  if (codec != "mp4a") {
    return codec == "opus" || codec == "flac" || codec == "ipcm";
  }

  // The fields following "mp4a" should be "40" and "2" to signal AAC-LC.
  return elem.size() == 6 && elem[4] == "40" && elem[5] == "2";
}

// ParseCodecHelper(): what `codec_id` names, whether or not `mime_type` may
// hold it.
std::optional<ParsedCodec> ParseCodec(std::string_view mime_type,
                                      std::string_view codec_id) {
  // Simple codecs can be found in the codec map.
  const auto itr = kStringToCodecMap.find(codec_id);
  if (itr != kStringToCodecMap.end()) {
    ParsedCodec result = {.codec = itr->second};
    if (result.codec == Codec::kVP8) {
      result.video = VideoType{.codec = VideoCodec::kVP8,
                               .profile = VideoCodecProfile::kVP8Any};
    }
    return result;
  }

  // Check codec string against short list of allowed ambiguous codecs.
  // NOTE: avc1/avc3.XXXXXX may be ambiguous handled after ParseAVCCodecId().
  if (codec_id == "avc1" || codec_id == "avc3") {
    return ParsedCodec{.codec = Codec::kH264,
                       .video = VideoType{.codec = VideoCodec::kH264},
                       .is_ambiguous = true};
  }
  if (codec_id == "mp4a.40") {
    return ParsedCodec{.codec = Codec::kMPEG4AAC, .is_ambiguous = true};
  }

  if (std::optional<VideoType> video = ParseVp9CodecID(mime_type, codec_id)) {
    // Original VP9 codec string did not describe the profile.
    return ParsedCodec{
        .codec = Codec::kVP9,
        .video = video,
        .is_ambiguous = video->profile == VideoCodecProfile::kUnknown};
  }
  if (std::optional<VideoType> video = ParseAv1CodecId(codec_id)) {
    return ParsedCodec{.codec = Codec::kAV1, .video = video};
  }
  if (std::optional<VideoType> video = ParseAVCCodecId(codec_id)) {
    return ParsedCodec{.codec = Codec::kH264,
                       .video = video,
                       .is_ambiguous = !IsValidH264Level(video->level)};
  }
  if (std::optional<VideoType> video = ParseHEVCCodecId(codec_id)) {
    return ParsedCodec{.codec = Codec::kHEVC, .video = video};
  }
  if (std::optional<VideoType> video = ParseDolbyVisionCodecId(codec_id)) {
    return ParsedCodec{.codec = Codec::kDolbyVision, .video = video};
  }

  // Chrome hands this parser a C string, which ends at a null character.
  if (IsIamfCodecId(codec_id.substr(0, codec_id.find('\0')))) {
    return ParsedCodec{.codec = Codec::kIAMF};
  }
  return std::nullopt;
}

// ParseCodecStrings() of a type with codecs: what each names, or nothing if
// Chrome does not know one or `mime_type` may not hold it.
std::optional<std::vector<ParsedCodec>> ParseCodecs(
    std::string_view mime_type,
    base::span<const std::string> codecs) {
  const CodecSet* valid_codecs = nullptr;
  if (!mime_type.empty()) {
    const auto format = kMediaFormats.find(mime_type);
    if (format == kMediaFormats.end()) {
      return std::nullopt;
    }
    valid_codecs = &format->second;
  }

  std::vector<ParsedCodec> results;
  for (const std::string& codec_id : codecs) {
    const std::optional<ParsedCodec> result = ParseCodec(mime_type, codec_id);
    if (!result || (valid_codecs && !valid_codecs->Has(result->codec))) {
      return std::nullopt;
    }
    results.push_back(*result);
  }
  return results;
}

// The same of one string of a type's, or of none for an empty one: then the
// codec that the type implies, or nothing for one that implies none.
std::optional<ParsedCodec> ParseOneCodec(std::string_view mime_type,
                                         std::string_view codec_id) {
  if (!codec_id.empty()) {
    const std::string codec(codec_id);
    const std::optional<std::vector<ParsedCodec>> parsed =
        ParseCodecs(mime_type, base::span_from_ref(codec));
    return parsed ? std::optional(parsed->front()) : std::nullopt;
  }
  const std::optional<Codec> implied = DefaultCodec(mime_type);
  return implied ? std::optional(ParsedCodec{.codec = *implied}) : std::nullopt;
}

// IsCodecSupported(), with what AreSupportedCodecs() guesses for an ambiguous
// string: H.264's baseline profile and VP9's profile 0.
SupportsType IsCodecSupported(const ParsedCodec& parsed,
                              const PlatformDecoders& decoders) {
  switch (parsed.codec) {
    case Codec::kPCM:
    case Codec::kMP3:
    case Codec::kMPEG2AAC:
    case Codec::kMPEG4AAC:
    case Codec::kVorbis:
    case Codec::kOpus:
    case Codec::kFLAC:
    case Codec::kIAMF:
    case Codec::kVP8:
    case Codec::kVP9:
    case Codec::kAV1:
      return SupportsType::kSupported;

    case Codec::kMPEG4XHEAAC:
      return decoders.xhe_aac ? SupportsType::kSupported
                              : SupportsType::kNotSupported;

    case Codec::kHEVC:
      return decoders.gpu_profiles.Has(parsed.video->profile)
                 ? SupportsType::kSupported
                 : SupportsType::kNotSupported;

    case Codec::kDolbyVision:
      return SupportsType::kNotSupported;

    case Codec::kH264:
      switch (parsed.video->profile) {
        // Always supported, high 10 by FFmpeg.
        case VideoCodecProfile::kUnknown:
        case VideoCodecProfile::kH264Baseline:
        case VideoCodecProfile::kH264Main:
        case VideoCodecProfile::kH264High:
        case VideoCodecProfile::kH264High10:
          return SupportsType::kSupported;
        default:
          return SupportsType::kMaybeSupported;
      }
  }
  NOTREACHED();
}

}  // namespace

std::vector<std::string> SplitCodecs(std::string_view codecs) {
  std::vector<std::string> result =
      base::SplitString(base::TrimString(codecs, "\"", base::TRIM_ALL), ",",
                        base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);

  // Convert empty or all-whitespace input to 0 results.
  if (result.size() == 1 && result[0].empty()) {
    result.clear();
  }
  return result;
}

SupportsType IsSupportedMediaFormat(std::string_view mime_type,
                                    base::span<const std::string> codecs,
                                    const PlatformDecoders& decoders) {
  DCHECK_EQ(base::ToLowerASCII(mime_type), mime_type);
  if (codecs.empty()) {
    if (!kMediaFormats.contains(mime_type)) {
      return SupportsType::kNotSupported;
    }
    // A type that expects a codecs parameter and implies no codec leaves too
    // much open. Chrome brings a decoder for each codec that a type implies.
    return DefaultCodec(mime_type) ? SupportsType::kSupported
                                   : SupportsType::kMaybeSupported;
  }

  const std::optional<std::vector<ParsedCodec>> parsed_codecs =
      ParseCodecs(mime_type, codecs);
  if (!parsed_codecs) {
    return SupportsType::kNotSupported;
  }

  SupportsType combined_result = SupportsType::kSupported;
  for (const ParsedCodec& parsed : *parsed_codecs) {
    const SupportsType result = IsCodecSupported(parsed, decoders);
    if (result == SupportsType::kNotSupported) {
      return SupportsType::kNotSupported;
    }
    // If any codec is "maybe", return maybe for the combined result. Downgrade
    // to it if we had to guess the meaning of one of the codec strings. Do not
    // downgrade for VP9 because we historically returned "Probably" for the
    // old "vp9" string and cannot change to returning "Maybe" as this will
    // break sites.
    if (result == SupportsType::kMaybeSupported ||
        (parsed.is_ambiguous && parsed.codec != Codec::kVP9)) {
      combined_result = SupportsType::kMaybeSupported;
    }
  }
  return combined_result;
}

std::optional<VideoType> ParseVideoCodecString(std::string_view mime_type,
                                               std::string_view codec_id,
                                               bool allow_ambiguous_matches) {
  const std::optional<ParsedCodec> parsed = ParseOneCodec(mime_type, codec_id);
  if (!parsed || (parsed->is_ambiguous && !allow_ambiguous_matches)) {
    return std::nullopt;
  }
  return parsed->video;
}

std::optional<AudioType> ParseAudioCodecString(std::string_view mime_type,
                                               std::string_view codec_id,
                                               bool allow_ambiguous_matches) {
  const std::optional<ParsedCodec> parsed = ParseOneCodec(mime_type, codec_id);
  if (!parsed || parsed->video ||
      (parsed->is_ambiguous && !allow_ambiguous_matches)) {
    return std::nullopt;
  }
  return AudioType{.xhe_aac = parsed->codec == Codec::kMPEG4XHEAAC,
                   .mp3 = parsed->codec == Codec::kMP3};
}

bool IsAacOrMp3CodecString(std::string_view codec_id) {
  const std::optional<ParsedCodec> parsed = ParseCodec("", codec_id);
  return parsed && !parsed->is_ambiguous &&
         base::Union(kAac, kMp3Codecs).Has(parsed->codec);
}

}  // namespace mitto::media
