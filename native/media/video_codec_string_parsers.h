// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The codec strings of a type's codecs parameter that name a video codec with
// its profile and level, such as "avc1.42E01E". Each returns nothing for a
// string that is not of its codec or that Chrome refuses.
//
// What a string says of its chroma subsampling and its bit depth is only held
// to the values that Chrome takes, which refuse a string, and so are its
// colors, which are kept too, as decodingInfo() compares them with those that
// it is asked for.
//
// Upstream: media/base/video_codec_string_parsers.cc
// Upstream: media/base/video_color_space.cc

#ifndef MITTO_MEDIA_VIDEO_CODEC_STRING_PARSERS_H_
#define MITTO_MEDIA_VIDEO_CODEC_STRING_PARSERS_H_

#include <optional>
#include <string_view>

#include "mitto/media/video_codecs.h"

namespace mitto::media {

// Such as "vp09.00.10.08".
std::optional<VideoType> ParseNewStyleVp9CodecID(std::string_view codec_id);

// "vp9" and "vp9.0", which name no profile.
std::optional<VideoType> ParseLegacyVp9CodecID(std::string_view codec_id);

// Such as "av01.0.04M.08".
std::optional<VideoType> ParseAv1CodecId(std::string_view codec_id);

// Such as "avc1.42E01E" and "avc3.42E01E".
std::optional<VideoType> ParseAVCCodecId(std::string_view codec_id);

// Such as "hvc1.1.6.L93.B0" and "hev1.1.6.L93.B0".
std::optional<VideoType> ParseHEVCCodecId(std::string_view codec_id);

// Such as "dvh1.05.06", of Dolby Vision.
std::optional<VideoType> ParseDolbyVisionCodecId(std::string_view codec_id);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_VIDEO_CODEC_STRING_PARSERS_H_
