// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The decoders that Chrome takes from the computer, beside those that it
// brings with it: xHE-AAC from Windows and video from the GPU. Which a page
// finds depends on the Machine alone. Chrome decodes H.264, VP9 and AV1 in
// software too, so what the GPU decodes of those makes a video power efficient
// and plays no further type, but HEVC plays on the GPU alone.
//
// Windows decodes xHE-AAC from Windows 11 22H2 on, as Chrome's source has it:
// Microsoft names the build 22621, whose sec-ch-ua-platform-version is 15.
//
// Upstream: content/renderer/media/render_media_client.cc
// Upstream: gpu/config/gpu_driver_bug_list.json
// Upstream: media/gpu/windows/supported_profile_helpers.cc
// Upstream: media/mojo/services/gpu_mojo_media_client_win.cc

#ifndef MITTO_MEDIA_PLATFORM_DECODERS_H_
#define MITTO_MEDIA_PLATFORM_DECODERS_H_

#include "base/containers/enum_set.h"
#include "mitto/media/video_codecs.h"

namespace mitto {

struct PageStart;

namespace media {

using VideoCodecProfiles = base::EnumSet<VideoCodecProfile,
                                         VideoCodecProfile::kUnknown,
                                         VideoCodecProfile::kAV1Pro>;

struct PlatformDecoders {
  // The size of a frame that is no higher than wide. A GPU takes it turned by
  // 90 degrees too.
  struct FrameSize {
    int width;
    int height;
  };

  // Those of the Machine that `start` speaks of, by its version of Windows and
  // what its GPU decodes.
  static PlatformDecoders Of(const PageStart& start);

  // Whether the GPU decodes `profile` in frames of `width` by `height`.
  bool GpuDecodes(VideoCodecProfile profile, int width, int height) const;
  // The largest frame that the GPU decodes of `profile`, if it does at all.
  FrameSize GetMaxFrame(VideoCodecProfile profile) const;

  // Windows' decoder of xHE-AAC.
  bool xhe_aac = false;
  // What the GPU decodes.
  VideoCodecProfiles gpu_profiles;
  // The largest frame of HEVC Main 10, and of every other profile but those of
  // H.264.
  FrameSize max_main_10_frame = {4096, 4096};
  FrameSize max_frame = {4096, 4096};
  // Whether NVIDIA made it, whose GPUs leave small frames of some codecs to
  // the processor.
  bool is_nvidia = false;
};

}  // namespace media
}  // namespace mitto

#endif  // MITTO_MEDIA_PLATFORM_DECODERS_H_
