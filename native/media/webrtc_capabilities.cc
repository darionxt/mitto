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

#include "mitto/media/webrtc_capabilities.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/extend.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

namespace {

constexpr int kVideoClockRate = 90000;

constexpr auto kAudioCodecs = std::to_array<RtpCodec>({
    {"audio/opus", 48000, 2, "minptime=10;useinbandfec=1"},
    {"audio/red", 48000, 2},
    {"audio/G722", 8000, 1},
    {"audio/PCMU", 8000, 1},
    {"audio/PCMA", 8000, 1},
    {"audio/CN", 8000, 1},
    {"audio/telephone-event", 48000, 1},
    {"audio/telephone-event", 8000, 1},
});

constexpr RtpCodec Video(std::string_view mime_type,
                         std::string_view sdp_fmtp_line = {}) {
  return {mime_type, kVideoClockRate, 0, sdp_fmtp_line};
}

// What InternalEncoderFactory has, after the first its retransmission, of which
// a list has one entry for all.
constexpr auto kSentVideoCodecs = std::to_array<RtpCodec>({
    Video("video/VP8"),
    Video("video/rtx"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "42001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "42001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "42e01f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "42e01f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "4d001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "4d001f"),
    Video("video/AV1", "level-idx=5;profile=0;tier=0"),
    Video("video/VP9", "profile-id=0"),
    Video("video/VP9", "profile-id=2"),
});

// What InternalDecoderFactory has.
constexpr auto kReceivedVideoCodecs = std::to_array<RtpCodec>({
    Video("video/VP8"),
    Video("video/rtx"),
    Video("video/VP9", "profile-id=0"),
    Video("video/VP9", "profile-id=2"),
    Video("video/VP9", "profile-id=1"),
    Video("video/VP9", "profile-id=3"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "42001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "42001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "42e01f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "42e01f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "4d001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "4d001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "f4001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "f4001f"),
    Video("video/AV1", "level-idx=5;profile=0;tier=0"),
    Video("video/AV1", "level-idx=5;profile=1;tier=0"),
});

// What RTCVideoDecoderFactory::GetSupportedFormats() adds for a GPU. The other
// formats that a GPU decodes are among WebRTC's own.
constexpr auto kH264High = std::to_array<RtpCodec>({
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
          "64001f"),
    Video("video/H264",
          "level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
          "64001f"),
});

// The two profiles of H.265 by the width of the largest frame that the GPU
// decodes of each. GetSupportedH265Level() gives these frames the levels 3.1,
// 5, 6 and 6.2 at 30 frames a second, each 30 times as large in `level-id`.
struct H265Codecs {
  int max_width;
  RtpCodec main;
  RtpCodec main_10;
};
constexpr auto kH265Codecs = std::to_array<H265Codecs>({
    {1920,
     Video("video/H265", "level-id=93;profile-id=1;tier-flag=0;tx-mode=SRST"),
     Video("video/H265", "level-id=93;profile-id=2;tier-flag=0;tx-mode=SRST")},
    {4096,
     Video("video/H265", "level-id=150;profile-id=1;tier-flag=0;tx-mode=SRST"),
     Video("video/H265", "level-id=150;profile-id=2;tier-flag=0;tx-mode=SRST")},
    {8192,
     Video("video/H265", "level-id=180;profile-id=1;tier-flag=0;tx-mode=SRST"),
     Video("video/H265", "level-id=180;profile-id=2;tier-flag=0;tx-mode=SRST")},
    {16384,
     Video("video/H265", "level-id=186;profile-id=1;tier-flag=0;tx-mode=SRST"),
     Video("video/H265", "level-id=186;profile-id=2;tier-flag=0;tx-mode=SRST")},
});

constexpr auto kAudioHeaderExtensions = std::to_array<std::string_view>({
    "urn:ietf:params:rtp-hdrext:ssrc-audio-level",
    "http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time",
    "http://www.ietf.org/id/"
    "draft-holmer-rmcat-transport-wide-cc-extensions-01",
    "urn:ietf:params:rtp-hdrext:sdes:mid",
});

constexpr auto kVideoHeaderExtensions = std::to_array<std::string_view>({
    "urn:ietf:params:rtp-hdrext:toffset",
    "http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time",
    "urn:3gpp:video-orientation",
    "http://www.ietf.org/id/"
    "draft-holmer-rmcat-transport-wide-cc-extensions-01",
    "http://www.webrtc.org/experiments/rtp-hdrext/playout-delay",
    "http://www.webrtc.org/experiments/rtp-hdrext/video-content-type",
    "http://www.webrtc.org/experiments/rtp-hdrext/video-timing",
    "http://www.webrtc.org/experiments/rtp-hdrext/color-space",
    "urn:ietf:params:rtp-hdrext:sdes:mid",
    "urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id",
    "urn:ietf:params:rtp-hdrext:sdes:repaired-rtp-stream-id",
});

const H265Codecs& GetH265Codecs(VideoCodecProfile profile,
                                const PlatformDecoders& decoders) {
  const auto codecs = std::ranges::find(
      kH265Codecs, decoders.GetMaxFrame(profile).width, &H265Codecs::max_width);
  CHECK(codecs != kH265Codecs.end());
  return *codecs;
}

}  // namespace

std::vector<RtpCodec> GetRtpCodecs(RtpKind kind,
                                   RtpDirection direction,
                                   const PlatformDecoders& decoders) {
  if (kind == RtpKind::kAudio) {
    return {kAudioCodecs.begin(), kAudioCodecs.end()};
  }

  std::vector<RtpCodec> codecs;
  if (direction == RtpDirection::kSend) {
    base::Extend(codecs, base::span(kSentVideoCodecs));
  } else {
    base::Extend(codecs, base::span(kReceivedVideoCodecs));
    if (decoders.gpu_profiles.Has(VideoCodecProfile::kH264High)) {
      base::Extend(codecs, base::span(kH264High));
    }
    if (decoders.gpu_profiles.Has(VideoCodecProfile::kHEVCMain)) {
      codecs.push_back(
          GetH265Codecs(VideoCodecProfile::kHEVCMain, decoders).main);
    }
    if (decoders.gpu_profiles.Has(VideoCodecProfile::kHEVCMain10)) {
      codecs.push_back(
          GetH265Codecs(VideoCodecProfile::kHEVCMain10, decoders).main_10);
    }
  }
  codecs.push_back(Video("video/red"));
  codecs.push_back(Video("video/ulpfec"));
  if (direction == RtpDirection::kReceive) {
    codecs.push_back(Video("video/flexfec-03", "repair-window=10000000"));
  }
  return codecs;
}

base::span<const std::string_view> GetRtpHeaderExtensions(RtpKind kind) {
  if (kind == RtpKind::kAudio) {
    return kAudioHeaderExtensions;
  }
  return kVideoHeaderExtensions;
}

}  // namespace mitto::media
