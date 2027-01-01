// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The decoders that Chrome takes from the computer, beside those that it
// brings with it: xHE-AAC from Windows and HEVC from the GPU. Which a page
// finds depends on the Machine alone. Chrome decodes H.264, VP9 and AV1 in
// software too, so what the GPU decodes of those changes no type that a page
// asks for.
//
// Windows decodes xHE-AAC from Windows 11 22H2 on, as Chrome's source has it:
// Microsoft names the build 22621, whose sec-ch-ua-platform-version is 15.
//
// Upstream: content/renderer/media/render_media_client.cc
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
  // Those of the Machine that `start` speaks of, by its version of Windows and
  // what its GPU decodes.
  static PlatformDecoders Of(const PageStart& start);

  // Windows' decoder of xHE-AAC.
  bool xhe_aac = false;
  // The profiles of HEVC that the GPU decodes, which Chrome has no decoder of
  // its own for.
  VideoCodecProfiles hevc_profiles;
};

}  // namespace media
}  // namespace mitto

#endif  // MITTO_MEDIA_PLATFORM_DECODERS_H_
