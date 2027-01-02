// Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2021 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2022 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2023 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
// Copyright (c) 2015 The WebRTC project authors. All Rights Reserved.
// Copyright 2017 The WebRTC Project Authors. All rights reserved.
// Copyright (c) 2020 The WebRTC project authors. All Rights Reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the file third_party/webrtc/LICENSE of Chromium's source tree. An
// additional intellectual property rights grant can be found in the file
// third_party/webrtc/PATENTS of Chromium's source tree. All contributing
// project authors may be found in the AUTHORS file of third_party/webrtc in
// Chromium's source tree.
//
// Copyright 2013 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The video formats that WebRTC in Chrome on Windows has codecs for, by the
// names and parameters that a session description writes them with.
//
// Upstream: third_party/webrtc/api/video_codecs/sdp_video_format.cc
// Upstream: third_party/webrtc/api/video_codecs/h264_profile_level_id.cc
// Upstream: third_party/webrtc/api/video_codecs/vp9_profile.cc
// Upstream: third_party/webrtc/api/video_codecs/av1_profile.cc
// Upstream: third_party/webrtc/api/video_codecs/h265_profile_tier_level.cc
// Upstream: third_party/webrtc/api/video_codecs/video_codec.cc
// Upstream: third_party/webrtc/api/video_codecs/video_encoder_factory_template.h
// Upstream: third_party/webrtc/media/engine/internal_decoder_factory.cc
// Upstream: third_party/webrtc/media/engine/internal_encoder_factory.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/av1/av1_svc_config.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/h264/h264.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/vp8/vp8_scalability.cc
// Upstream: third_party/webrtc/modules/video_coding/codecs/vp9/vp9.cc
// Upstream: third_party/webrtc/modules/video_coding/svc/create_scalability_structure.cc
// Upstream: third_party/webrtc/modules/video_coding/svc/scalability_mode_util.cc
// Upstream: third_party/webrtc/rtc_base/string_to_number.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/rtc_video_decoder_factory.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/video_codec_factory.cc
// Upstream: third_party/blink/renderer/platform/webrtc/webrtc_video_utils.cc

#ifndef MITTO_MEDIA_WEBRTC_CODECS_H_
#define MITTO_MEDIA_WEBRTC_CODECS_H_

#include <map>
#include <optional>
#include <string>

#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

// Such as H264 with profile-level-id=42e01f and packetization-mode=1. Names
// are compared in any case, and those of parameters as written.
struct SdpVideoFormat {
  SdpVideoFormat();
  SdpVideoFormat(std::string name,
                 std::map<std::string, std::string> parameters);
  SdpVideoFormat(const SdpVideoFormat&);
  SdpVideoFormat(SdpVideoFormat&&);
  SdpVideoFormat& operator=(const SdpVideoFormat&);
  SdpVideoFormat& operator=(SdpVideoFormat&&);
  ~SdpVideoFormat();

  std::string name;
  std::map<std::string, std::string> parameters;
};

struct CodecSupport {
  bool is_supported = false;
  bool is_power_efficient = false;
};

// WebRtcVideoFormatToMediaVideoCodecProfile(): the profile that Chrome asks
// the GPU for, or kUnknown for a codec that it does not know or a parameter
// that it cannot read.
VideoCodecProfile GetCodecProfile(const SdpVideoFormat& format);

// Whether the GPU decodes `format` in frames of `width` by `height`, or else
// WebRTC itself. `spatial_scalability` is for layers of several sizes.
CodecSupport GetDecoderSupport(const SdpVideoFormat& format,
                               bool spatial_scalability,
                               int width,
                               int height,
                               const PlatformDecoders& decoders);

// Whether WebRTC encodes `format`, in layers as `scalability_mode` names them,
// such as "L1T3", if it is given.
CodecSupport GetEncoderSupport(
    const SdpVideoFormat& format,
    const std::optional<std::string>& scalability_mode);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_WEBRTC_CODECS_H_
