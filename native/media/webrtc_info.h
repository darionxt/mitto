// Copyright 2021 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What decodingInfo() and encodingInfo() say of a video and a sound of a call:
// whether WebRTC in Chrome on Windows decodes or encodes them, with its own
// codecs or with the GPU's.
//
// Chrome encodes on the GPU too, which no Machine says anything of, so every
// video is encoded in software here.
//
// Upstream: third_party/blink/renderer/modules/media_capabilities/media_capabilities.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/audio_codec_factory.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/webrtc_decoding_info_handler.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/webrtc_encoding_info_handler.cc
// Upstream: media/capabilities/webrtc_video_stats_db.h
// Upstream: media/mojo/services/webrtc_video_perf_history.cc

#ifndef MITTO_MEDIA_WEBRTC_INFO_H_
#define MITTO_MEDIA_WEBRTC_INFO_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/media/decoding_info.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/webrtc_codecs.h"

namespace mitto::media {

struct WebrtcVideo {
  SdpVideoFormat format;
  uint32_t width = 0;
  uint32_t height = 0;
  // Finite and above 0.
  double framerate = 0;
};

// The answers for a video, for the sound of a codec of a name such as "opus",
// or for both. There is at least one of the two.
CapabilitiesInfo GetWebrtcDecodingInfo(
    const std::optional<std::string>& audio_codec,
    const std::optional<WebrtcVideo>& video,
    bool spatial_scalability,
    const PlatformDecoders& decoders);
CapabilitiesInfo GetWebrtcEncodingInfo(
    const std::optional<std::string>& audio_codec,
    const std::optional<WebrtcVideo>& video,
    const std::optional<std::string>& scalability_mode);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_WEBRTC_INFO_H_
