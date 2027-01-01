// Copyright 2012 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The video codecs that Chrome's media stack names, and their profiles: those
// that it can tell apart in a type of a page's and has a decoder or an encoder
// for. Theora's and Dolby Vision's are left out, as Chrome on Windows plays
// neither, so that their codec strings read like unknown ones here.
//
// Upstream: media/base/video_codecs.h
// Upstream: media/base/media_types.h

#ifndef MITTO_MEDIA_VIDEO_CODECS_H_
#define MITTO_MEDIA_VIDEO_CODECS_H_

#include <stdint.h>

namespace mitto::media {

enum class VideoCodec { kH264, kVP8, kVP9, kHEVC, kAV1 };

// The order of H.264's matters: the constraints of a codec string lower its
// profile to an earlier one.
enum class VideoCodecProfile {
  // Of a codec string that names no profile, such as "vp9".
  kUnknown,
  kH264Baseline,
  kH264Main,
  kH264Extended,
  kH264High,
  kH264High10,
  kH264High422,
  kH264High444Predictive,
  kH264ScalableBaseline,
  kH264ScalableHigh,
  kH264StereoHigh,
  kH264MultiviewHigh,
  kVP8Any,
  kVP9Profile0,
  kVP9Profile1,
  kVP9Profile2,
  kVP9Profile3,
  kHEVCMain,
  kHEVCMain10,
  kHEVCMainStillPicture,
  kHEVCRext,
  kHEVCHighThroughput,
  kHEVCMultiviewMain,
  kHEVCScalableMain,
  kHEVC3DMain,
  kHEVCScreenExtended,
  kHEVCScalableRext,
  kHEVCHighThroughputScreenExtended,
  kAV1Main,
  kAV1High,
  kAV1Pro,
};

// What a codec string says of a video.
struct VideoType {
  VideoCodec codec = VideoCodec::kH264;
  VideoCodecProfile profile = VideoCodecProfile::kUnknown;
  // As the codec writes it, such as 31 for H.264's level 3.1, or 0 for none.
  uint32_t level = 0;

  friend bool operator==(const VideoType&, const VideoType&) = default;
};

}  // namespace mitto::media

#endif  // MITTO_MEDIA_VIDEO_CODECS_H_
