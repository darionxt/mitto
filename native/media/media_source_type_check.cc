// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// What MediaSource::IsTypeSupportedInternal() makes of a type: one that an
// element plays and that a stream parser takes, or MPEG-2 TS.
//
// Upstream: media/filters/stream_parser_factory.cc
// Upstream: third_party/blink/renderer/modules/mediasource/media_source.cc
// Upstream: third_party/blink/renderer/platform/wtf/text/wtf_string.cc

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_span.h"
#include "base/strings/pattern.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/content_type.h"
#include "mitto/media/type_checks.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

namespace {

// Each pattern of a codec string that a stream parser takes: those of WebM, of
// MP4 and of MPEG-2 TS. The strings themselves are checked elsewhere.
constexpr auto kVideoWebMCodecs = std::to_array<std::string_view>(
    {"vp8", "vp9", "vp09.*", "vorbis", "opus", "Opus", "av01.*"});
constexpr auto kAudioWebMCodecs =
    std::to_array<std::string_view>({"vorbis", "opus", "Opus"});
constexpr auto kVideoMP4Codecs = std::to_array<std::string_view>(
    {"flac", "fLaC", "opus", "Opus", "vp09.*", "avc1.*", "avc3.*", "hev1.*",
     "hvc1.*", "dva1.*", "dvav.*", "dvh1.*", "dvhe.*", "dav1.*", "mp4a.40.*",
     "mp4a.67", "av01.*", "iamf", "iamf.*"});
constexpr auto kAudioMP4Codecs = std::to_array<std::string_view>(
    {"flac", "fLaC", "opus", "Opus", "mp4a.40.*", "mp4a.67", "iamf", "iamf.*"});
constexpr auto kVideoMP2TCodecs = std::to_array<std::string_view>(
    {"avc1.*", "avc3.*", "mp4a.69", "mp4a.6B", "mp4a.40.*", "mp4a.67"});

struct SupportedType {
  std::string_view type;
  // Empty for a type that has to come without codecs, as it implies its own.
  base::raw_span<const std::string_view> codecs;
};

constexpr SupportedType kSupportedTypes[] = {
    {"video/webm", kVideoWebMCodecs},
    {"audio/webm", kAudioWebMCodecs},
    {"audio/mpeg", {}},
    {"video/mp4", kVideoMP4Codecs},
    {"audio/mp4", kAudioMP4Codecs},
    {"audio/aac", {}},
    {"video/mp2t", kVideoMP2TCodecs},
};

// ValidateMP4ACodecID(): whether an MPEG-4 audio codec string names an object
// type that Chrome supports: AAC LC, SBR, PS or xHE.
bool IsSupportedMpeg4Audio(std::string_view codec_id) {
  // From RFC 6381 section 3.3 (ISO Base Media File Format Name Space):
  // When the first element of a ['codecs' parameter value] is 'mp4a' ...,
  // the second element is a hexadecimal representation of the MP4 Registration
  // Authority ObjectTypeIndication (OTI). One of the OTI values for 'mp4a' is
  // 40 (identifying MPEG-4 audio). For this value, the third element
  // identifies the audio ObjectTypeIndication (OTI) ... expressed as a decimal
  // number.
  const std::vector<std::string_view> tokens = base::SplitStringPiece(
      codec_id, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  int audio_object_type = 0;
  return tokens.size() == 3 &&
         base::StringToInt(tokens[2], &audio_object_type) &&
         (audio_object_type == 2 || audio_object_type == 5 ||
          audio_object_type == 29 || audio_object_type == 42);
}

// IsMp2tCodecSupported(), of MPEG-2 TS: H.264, AAC or MP3.
bool IsMp2tCodecSupported(std::string_view codec_id) {
  if (const std::optional<VideoType> video =
          ParseVideoCodecString("", codec_id)) {
    return video->codec == VideoCodec::kH264;
  }
  return IsAacOrMp3CodecString(codec_id);
}

}  // namespace

bool HasStreamParser(std::string_view mime_type,
                     base::span<const std::string> codecs) {
  const auto* const supported =
      std::ranges::find(kSupportedTypes, mime_type, &SupportedType::type);
  if (supported == std::ranges::end(kSupportedTypes)) {
    return false;
  }
  if (codecs.empty() || supported->codecs.empty()) {
    return codecs.empty() && supported->codecs.empty();
  }
  return std::ranges::all_of(codecs, [&](const std::string& codec_id) {
    const auto pattern = std::ranges::find_if(
        supported->codecs, [&codec_id](std::string_view one) {
          return base::MatchPattern(codec_id, one);
        });
    return pattern != supported->codecs.end() &&
           (*pattern != "mp4a.40.*" || IsSupportedMpeg4Audio(codec_id));
  });
}

std::string PrintableAscii(std::u16string_view text) {
  std::string ascii(text.size(), '?');
  std::ranges::transform(text, ascii.begin(), [](char16_t c) {
    return c && (c < 0x20 || c > 0x7f) ? '?' : static_cast<char>(c);
  });
  return ascii;
}

bool MediaSourceSupportsType(std::u16string_view type,
                             const PlatformDecoders& decoders) {
  const ContentType content_type(type);
  const std::u16string mime_type = content_type.GetType();
  const std::u16string codecs = content_type.Codecs();

  // Mime util doesn't include the mp2t container in order to prevent codec
  // support leaking into HtmlMediaElement.canPlayType.
  if (mime_type == u"video/mp2t") {
    return std::ranges::all_of(SplitCodecs(PrintableAscii(codecs)),
                               &IsMp2tCodecSupported);
  }

  // Note: MediaSource.isTypeSupported() returning true implies that
  // HTMLMediaElement.canPlayType() will return "maybe" or "probably" since it
  // does not make sense for a MediaSource to support a type the
  // HTMLMediaElement knows it cannot play.
  if (MediaElementSupportsType(type, decoders) == SupportsType::kNotSupported) {
    return false;
  }

  // For incompletely specified mime-type and codec combinations, we also return
  // false, complying with the non-normative guidance being incubated for the
  // MSE v2 codec switching feature at
  // https://github.com/WICG/media-source/tree/codec-switching.
  if (!base::IsStringASCII(mime_type)) {
    return false;
  }
  return HasStreamParser(
      base::ToLowerASCII(base::UTF16ToASCII(mime_type)),
      SplitCodecs(base::IsStringASCII(codecs) ? base::UTF16ToASCII(codecs)
                                              : std::string()));
}

}  // namespace mitto::media
