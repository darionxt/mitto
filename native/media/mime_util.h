// Copyright 2012 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which containers and codecs Chrome on Windows plays, by a MIME type and the
// codec strings of its codecs parameter: the rules that canPlayType() and
// MediaSource.isTypeSupported() go by.
//
// The codecs whose strings Chrome knows but has no decoder for on Windows,
// AC-3, E-AC-3, AC-4, DTS, MPEG-H, Dolby Vision and Theora, are left out, as
// an unknown codec string gives a page the same answer. So are the checks of
// encrypted media.
//
// Upstream: media/base/mime_util.cc
// Upstream: media/base/mime_util_internal.cc
// Upstream: media/base/mime_util_internal.h
// Upstream: media/base/supported_types.cc
// Upstream: media/base/audio_codecs.cc

#ifndef MITTO_MEDIA_MIME_UTIL_H_
#define MITTO_MEDIA_MIME_UTIL_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

enum class SupportsType {
  kNotSupported,
  // The type names too little to say, or a codec that Chrome plays at times.
  kMaybeSupported,
  kSupported,
};

// The codec strings of the codecs parameter `codecs`, between commas and
// trimmed, empty ones among them, or none for an empty parameter.
std::vector<std::string> SplitCodecs(std::string_view codecs);

// Whether Chrome plays `mime_type`, in lower case, with `codecs`. An empty
// `mime_type` takes codecs of any container, as Chrome's does.
SupportsType IsSupportedMediaFormat(std::string_view mime_type,
                                    base::span<const std::string> codecs,
                                    const PlatformDecoders& decoders);

// The video that `codec_id` names in `mime_type`, in lower case, or in any
// container for an empty one. Nothing for an audio codec, for a string that
// Chrome does not know, or not in that container, and for one that says too
// little, such as "avc1".
std::optional<VideoType> ParseVideoCodecString(std::string_view mime_type,
                                               std::string_view codec_id);

// Whether `codec_id` names AAC, of any kind, or MP3.
bool IsAacOrMp3CodecString(std::string_view codec_id);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_MIME_UTIL_H_
