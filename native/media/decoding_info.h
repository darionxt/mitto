// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What decodingInfo() says of a video and a sound that a page would play from
// a file or through a MediaSource. webrtc_info.h has the same of a call.
//
// Chrome keeps how smoothly each profile that it knows has played each kind of
// video. A new one has played none, for which it takes all to be smooth, and
// power efficient where it does not ask the GPU, but for what it decrypts.
//
// Upstream: third_party/blink/renderer/modules/media_capabilities/media_capabilities.cc
// Upstream: media/base/supported_types.cc
// Upstream: media/mojo/services/video_decode_perf_history.cc

#ifndef MITTO_MEDIA_DECODING_INFO_H_
#define MITTO_MEDIA_DECODING_INFO_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"

namespace mitto::media {

// The MediaCapabilitiesInfo that a page gets.
struct CapabilitiesInfo {
  bool supported = false;
  bool smooth = false;
  bool power_efficient = false;
  // Whether Chrome asks its browser how such a video has played, so that the
  // page's promise waits for a task.
  bool asks_browser = false;

  friend bool operator==(const CapabilitiesInfo&,
                         const CapabilitiesInfo&) = default;
};

enum class HdrMetadataType {
  kNone,
  kSmpteSt2086,
  kSmpteSt2094_10,
  kSmpteSt2094_40,
};

// A type, in lower case, and its codecs parameter as written, or an empty
// string for none.
struct StreamType {
  std::u16string mime_type;
  std::u16string codec;
};

struct VideoStream {
  StreamType type;
  uint32_t width = 0;
  uint32_t height = 0;
  // What the configuration asks for beside its codec string: a gamut and a
  // transfer function, which count only if it has both.
  VideoColorSpace color_space = {.primaries = VideoColorSpace::kUnspecified,
                                 .transfer = VideoColorSpace::kUnspecified};
  HdrMetadataType hdr_metadata = HdrMetadataType::kNone;
};

// A configuration for a file or a MediaSource, which has at least one of the
// streams.
struct DecodingQuery {
  DecodingQuery();
  DecodingQuery(const DecodingQuery&);
  DecodingQuery& operator=(const DecodingQuery&);
  ~DecodingQuery();

  bool is_media_source = false;
  // Whether it names a key system.
  bool is_encrypted = false;
  std::optional<StreamType> audio;
  std::optional<VideoStream> video;
};

// Whether Chrome plays what `query` asks for. Of a codec string that it cannot
// read it writes `console_warning`, which is left alone otherwise. Encrypted
// Dolby Vision passes, as Chrome on Windows leaves it to the key system.
bool CanDecode(const DecodingQuery& query,
               const PlatformDecoders& decoders,
               std::string& console_warning);

// How it plays a `query` that CanDecode() says yes to, and for an encrypted one
// a key system too that decrypts in software. It asks the GPU for a page alone,
// `asks_gpu`, and not for a worker.
CapabilitiesInfo GetDecodingInfo(const DecodingQuery& query,
                                 const PlatformDecoders& decoders,
                                 bool asks_gpu);

// The length of a side of gfx::Size, which takes an int.
int SideOfSize(uint32_t length);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_DECODING_INFO_H_
