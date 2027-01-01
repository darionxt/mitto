// The answers that a page gets when it asks whether Chrome on Windows can play
// or record a type, which it writes as a MIME type with a codecs parameter,
// such as `video/mp4; codecs="avc1.42E01E, mp4a.40.2"`.

#ifndef MITTO_MEDIA_TYPE_CHECKS_H_
#define MITTO_MEDIA_TYPE_CHECKS_H_

#include <string_view>

#include "mitto/media/mime_util.h"
#include "mitto/media/platform_decoders.h"

namespace mitto::media {

// For HTMLMediaElement.canPlayType().
SupportsType MediaElementSupportsType(std::u16string_view type,
                                      const PlatformDecoders& decoders);

// For MediaSource.isTypeSupported().
bool MediaSourceSupportsType(std::u16string_view type,
                             const PlatformDecoders& decoders);

// For MediaRecorder.isTypeSupported(). It records no HEVC, which Chrome leaves
// to an encoder of the GPU.
bool MediaRecorderSupportsType(std::u16string_view type);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_TYPE_CHECKS_H_
