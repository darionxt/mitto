// The answers that a page gets when it asks whether Chrome on Windows can play
// or record a type, which it writes as a MIME type with a codecs parameter,
// such as `video/mp4; codecs="avc1.42E01E, mp4a.40.2"`, and what decodingInfo()
// shares with them.

#ifndef MITTO_MEDIA_TYPE_CHECKS_H_
#define MITTO_MEDIA_TYPE_CHECKS_H_

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "mitto/media/mime_util.h"
#include "mitto/media/platform_decoders.h"

namespace mitto::media {

// For HTMLMediaElement.canPlayType().
SupportsType MediaElementSupportsType(std::u16string_view type,
                                      const PlatformDecoders& decoders);

// For MediaSource.isTypeSupported().
bool MediaSourceSupportsType(std::u16string_view type,
                             const PlatformDecoders& decoders);

// StreamParserFactory::IsTypeSupported(): whether a MediaSource surely takes
// `mime_type`, in lower case, with `codecs`, by their patterns alone.
bool HasStreamParser(std::string_view mime_type,
                     base::span<const std::string> codecs);

// WTF's String::Ascii(): a question mark for what is no printable ASCII, and
// for control characters, which SplitCodecs() would trim.
std::string PrintableAscii(std::u16string_view text);

// For MediaRecorder.isTypeSupported(). It records no HEVC, which Chrome leaves
// to an encoder of the GPU.
bool MediaRecorderSupportsType(std::u16string_view type);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_TYPE_CHECKS_H_
