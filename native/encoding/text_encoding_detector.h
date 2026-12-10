// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2008, 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Chrome's detector of a document's encoding, for a document that names none:
// Compact Encoding Detection, which Chromium keeps in third_party/ced, run as
// Blink's TextEncodingDetector runs it.
//
// Upstream: third_party/blink/renderer/platform/text/text_encoding_detector.h
// Upstream: third_party/blink/renderer/platform/text/text_encoding_detector.cc

#ifndef MITTO_ENCODING_TEXT_ENCODING_DETECTOR_H_
#define MITTO_ENCODING_TEXT_ENCODING_DETECTOR_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"

class GURL;

namespace mitto {

// Detects the encoding of `bytes`, with `hint_encoding_name`, the encoding of a
// parent frame or empty, and the top-level domain of `hint_url` as hints. The
// browser's language, `hint_user_language`, counts only for a local file, so
// that a page decodes alike everywhere. Sets `detected_encoding` to the
// canonical name of what it detected, or empty if it detected nothing the
// registry knows, and returns whether to use it: not if it detected UTF-8,
// unless the document is a local file, so that sites keep labelling UTF-8.
bool DetectTextEncoding(base::span<const uint8_t> bytes,
                        std::string_view hint_encoding_name,
                        const GURL& hint_url,
                        std::string_view hint_user_language,
                        std::string& detected_encoding);

}  // namespace mitto

#endif  // MITTO_ENCODING_TEXT_ENCODING_DETECTOR_H_
