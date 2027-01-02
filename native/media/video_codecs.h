// Copyright 2012 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The video codecs that Chrome's media stack names, and their profiles: those
// that it can tell apart in a type of a page's and has a decoder or an encoder
// for. Theora's are left out, as Chrome on Windows has no container for it, so
// that its codec strings read like unknown ones here. Dolby Vision's strings
// are known, but not its profiles, as no decoder there takes one.
//
// Upstream: media/base/video_codecs.h
// Upstream: media/base/media_types.h
// Upstream: media/base/video_color_space.h

#ifndef MITTO_MEDIA_VIDEO_CODECS_H_
#define MITTO_MEDIA_VIDEO_CODECS_H_

#include <stdint.h>

namespace mitto::media {

enum class VideoCodec { kH264, kVP8, kVP9, kHEVC, kAV1, kDolbyVision };

// The order of H.264's matters: the constraints of a codec string lower its
// profile to an earlier one.
enum class VideoCodecProfile {
  // Of a codec string that names no profile, such as "vp9", and of Dolby
  // Vision.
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

// The colors of a video, by the numbers of ITU-T H.273's tables, which codec
// strings write too. Every codec string has BT.709's where it says nothing.
struct VideoColorSpace {
  static constexpr int kUnspecified = 2;
  // Primaries.
  static constexpr int kPrimariesBT709 = 1;
  static constexpr int kPrimariesBT2020 = 9;
  static constexpr int kPrimariesSMPTEST431_2 = 11;
  // Transfer functions.
  static constexpr int kTransferBT709 = 1;
  static constexpr int kTransferSMPTEST2084 = 16;
  static constexpr int kTransferAribStdB67 = 18;
  // Matrix coefficients.
  static constexpr int kMatrixBT709 = 1;

  bool IsSpecified() const {
    return primaries != kUnspecified && transfer != kUnspecified &&
           matrix != kUnspecified;
  }

  int primaries = kPrimariesBT709;
  int transfer = kTransferBT709;
  int matrix = kMatrixBT709;

  friend bool operator==(const VideoColorSpace&,
                         const VideoColorSpace&) = default;
};

// What a codec string says of a video.
struct VideoType {
  VideoCodec codec = VideoCodec::kH264;
  VideoCodecProfile profile = VideoCodecProfile::kUnknown;
  // As the codec writes it, such as 31 for H.264's level 3.1, or 0 for none.
  uint32_t level = 0;
  // Of VP9 and AV1, the only ones whose strings are read for it.
  VideoColorSpace color_space;

  friend bool operator==(const VideoType&, const VideoType&) = default;
};

}  // namespace mitto::media

#endif  // MITTO_MEDIA_VIDEO_CODECS_H_
