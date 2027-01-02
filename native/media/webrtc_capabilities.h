// Copyright 2017 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2014 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2004 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2023 The WebRTC project authors. All Rights Reserved.
// Copyright 2015 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2015 The WebRTC project authors. All Rights Reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the file third_party/webrtc/LICENSE of Chromium's source tree. An
// additional intellectual property rights grant can be found in the file
// third_party/webrtc/PATENTS of Chromium's source tree. All contributing
// project authors may be found in the AUTHORS file of third_party/webrtc in
// Chromium's source tree.
//
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The codecs and header extensions that WebRTC in Chrome on Windows lists for a
// call, before there is one: RTCRtpSender's and RTCRtpReceiver's
// getCapabilities().
//
// Upstream: third_party/webrtc/api/rtp_parameters.h
// Upstream: third_party/webrtc/api/video_codecs/h265_profile_tier_level.cc
// Upstream: third_party/webrtc/api/video_codecs/sdp_video_format.cc
// Upstream: third_party/webrtc/media/engine/internal_decoder_factory.cc
// Upstream: third_party/webrtc/media/engine/internal_encoder_factory.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/h264/h264.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/vp9/vp9.cc
// Upstream: third_party/webrtc/pc/rtp_parameters_conversion.cc
// Upstream: third_party/webrtc/media/engine/webrtc_video_engine.cc
// Upstream: third_party/webrtc/media/engine/webrtc_voice_engine.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/rtc_video_decoder_factory.cc

#ifndef MITTO_MEDIA_WEBRTC_CAPABILITIES_H_
#define MITTO_MEDIA_WEBRTC_CAPABILITIES_H_

#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "mitto/media/platform_decoders.h"

namespace mitto::media {

enum class RtpKind { kAudio, kVideo };
enum class RtpDirection { kSend, kReceive };

struct RtpCodec {
  // Such as "video/VP8".
  std::string_view mime_type;
  int clock_rate = 0;
  // 0 for a video.
  int channels = 0;
  // Its parameters, in the order of their names. Empty for none.
  std::string_view sdp_fmtp_line;
};

// In WebRTC's order. What the GPU encodes is not among those that Chrome sends,
// as a Machine does not say it.
std::vector<RtpCodec> GetRtpCodecs(RtpKind kind,
                                   RtpDirection direction,
                                   const PlatformDecoders& decoders);

// The URIs of those that WebRTC sends and receives.
base::span<const std::string_view> GetRtpHeaderExtensions(RtpKind kind);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_WEBRTC_CAPABILITIES_H_
