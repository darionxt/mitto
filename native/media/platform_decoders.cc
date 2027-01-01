// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/platform_decoders.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/page_messages.h"

namespace mitto::media {

namespace {

// The major version of sec-ch-ua-platform-version that Windows 11 22H2 sends.
constexpr int kWindows11Version22H2 = 15;

}  // namespace

// static
PlatformDecoders PlatformDecoders::Of(const PageStart& start) {
  PlatformDecoders decoders;
  const std::string& version = start.navigator.user_agent_data.platform_version;
  // The standalone program has no Persona, and so none: it runs as on the
  // newest Windows.
  int major = kWindows11Version22H2;
  CHECK(version.empty() ||
        base::StringToInt(
            std::string_view(version).substr(0, version.find('.')), &major));
  decoders.xhe_aac = major >= kWindows11Version22H2;

  const auto decodes = [&start](std::string_view format) {
    return std::ranges::contains(start.gpu.video_formats, format);
  };
  // Direct3D's profile for HEVC Main covers Main Still Picture too. The
  // range extensions count as one profile, of every bit depth and chroma
  // subsampling.
  if (decodes("hevc-main")) {
    decoders.hevc_profiles.Put(VideoCodecProfile::kHEVCMain);
    decoders.hevc_profiles.Put(VideoCodecProfile::kHEVCMainStillPicture);
  }
  if (decodes("hevc-main-10")) {
    decoders.hevc_profiles.Put(VideoCodecProfile::kHEVCMain10);
  }
  if (decodes("hevc-rext")) {
    decoders.hevc_profiles.Put(VideoCodecProfile::kHEVCRext);
  }
  return decoders;
}

}  // namespace mitto::media
