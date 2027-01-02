// Copyright 2014 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/clear_key.h"

#include <algorithm>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/mime_util.h"
#include "mitto/media/type_checks.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

namespace {

constexpr std::u16string_view kRequired = u"required";
constexpr std::u16string_view kNotAllowed = u"not-allowed";

// ClearKeyKeySystemInfo::IsSupportedInitDataType().
bool IsSupportedInitDataType(std::u16string_view init_data_type) {
  return init_data_type == u"cenc" || init_data_type == u"webm" ||
         init_data_type == u"keyids";
}

// GetEncryptionSchemeConfigRule(): a page that names none gets cenc.
bool IsSupportedEncryptionScheme(
    const std::optional<std::u16string>& encryption_scheme) {
  return !encryption_scheme || encryption_scheme == u"cenc" ||
         encryption_scheme == u"cbcs" || encryption_scheme == u"cbcs-1-9";
}

// ToAudioEmeCodec(), of what WebM and MP4 hold: a key system knows each codec
// but MP3.
bool IsEncryptedAudioCodec(std::string_view mime_type,
                           std::string_view codec_id) {
  const std::optional<AudioType> type = ParseAudioCodecString(
      mime_type, codec_id, /*allow_ambiguous_matches=*/true);
  return type && !type->mp3;
}

// ToVideoEmeCodec(), of the same.
bool IsEncryptedVideoCodec(std::string_view mime_type,
                           std::string_view codec_id) {
  const std::optional<VideoType> type = ParseVideoCodecString(
      mime_type, codec_id, /*allow_ambiguous_matches=*/true);
  if (!type) {
    return false;
  }
  switch (type->codec) {
    case VideoCodec::kH264:
    case VideoCodec::kVP8:
    case VideoCodec::kAV1:
      return true;
    case VideoCodec::kVP9:
      return type->profile != VideoCodecProfile::kVP9Profile1 &&
             type->profile != VideoCodecProfile::kVP9Profile3;
    case VideoCodec::kHEVC:
      return type->profile == VideoCodecProfile::kHEVCMain ||
             type->profile == VideoCodecProfile::kHEVCMain10;
    case VideoCodec::kDolbyVision:
      return false;
  }
}

// GetSupportedCapabilities() of a stream, with IsSupportedContentType() and
// KeySystemsImpl::GetContentTypeConfigRule().
bool IsSupportedCapability(const KeySystemCapability& capability,
                           bool is_video,
                           const PlatformDecoders& decoders) {
  const std::string mime_type = PrintableAscii(capability.type.mime_type);
  const bool has_codecs_of_key_systems =
      is_video ? mime_type == "video/webm" || mime_type == "video/mp4"
               : mime_type == "audio/webm" || mime_type == "audio/mp4";
  // Without a key system a codec may have what is no ASCII, where the parser
  // does not look at it.
  if (!has_codecs_of_key_systems ||
      !base::IsStringASCII(capability.type.codec)) {
    return false;
  }
  const std::vector<std::string> codecs =
      SplitCodecs(base::UTF16ToASCII(capability.type.codec));
  return IsSupportedMediaFormat(mime_type, codecs, decoders) ==
             SupportsType::kSupported &&
         std::ranges::all_of(
             codecs,
             [&](const std::string& codec_id) {
               return is_video ? IsEncryptedVideoCodec(mime_type, codec_id)
                               : IsEncryptedAudioCodec(mime_type, codec_id);
             }) &&
         capability.robustness.empty() &&
         IsSupportedEncryptionScheme(capability.encryption_scheme);
}

}  // namespace

KeySystemConfiguration::KeySystemConfiguration() = default;
KeySystemConfiguration::KeySystemConfiguration(const KeySystemConfiguration&) =
    default;
KeySystemConfiguration::KeySystemConfiguration(KeySystemConfiguration&&) =
    default;
KeySystemConfiguration& KeySystemConfiguration::operator=(
    const KeySystemConfiguration&) = default;
KeySystemConfiguration& KeySystemConfiguration::operator=(
    KeySystemConfiguration&&) = default;
KeySystemConfiguration::~KeySystemConfiguration() = default;

std::optional<KeySystemConfiguration> SelectClearKeyConfiguration(
    const KeySystemConfiguration& candidate,
    const PlatformDecoders& decoders) {
  if (!candidate.init_data_type.empty() &&
      !IsSupportedInitDataType(candidate.init_data_type)) {
    return std::nullopt;
  }
  if (candidate.distinctive_identifier == kRequired ||
      candidate.persistent_state == kRequired) {
    return std::nullopt;
  }
  if (!std::ranges::all_of(candidate.session_types,
                           [](const std::u16string& session_type) {
                             return session_type == u"temporary";
                           })) {
    return std::nullopt;
  }
  if ((candidate.video &&
       !IsSupportedCapability(*candidate.video, /*is_video=*/true, decoders)) ||
      (candidate.audio &&
       !IsSupportedCapability(*candidate.audio, /*is_video=*/false,
                              decoders))) {
    return std::nullopt;
  }

  KeySystemConfiguration configuration = candidate;
  configuration.distinctive_identifier = kNotAllowed;
  configuration.persistent_state = kNotAllowed;
  return configuration;
}

}  // namespace mitto::media
