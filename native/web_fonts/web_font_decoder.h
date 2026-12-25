// Copyright (C) 2009 Google Inc. All rights reserved.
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
// The first half of a web font's way into a Page: what a page's server or
// script gives becomes one sfnt that OTS wrote, which mitto::fonts can read.
//
// Blink makes Skia's typeface of the sfnt in the same step, and with a feature
// that Chrome does not ship also reads the patches of a font that loads in
// parts. A Page draws nothing, so this ends at the bytes.
//
// Upstream: third_party/blink/renderer/platform/fonts/web_font_decoder.h

#ifndef MITTO_WEB_FONTS_WEB_FONT_DECODER_H_
#define MITTO_WEB_FONTS_WEB_FONT_DECODER_H_

#include <stdint.h>

#include <string>

#include "base/containers/span.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/types/expected.h"

namespace mitto::fonts {

// Unpacks and sanitizes a font file: TrueType, OpenType, a collection of them,
// WOFF or WOFF2. Of a collection it gives the first font, which is the one that
// Chrome makes its typeface of, so the result never is a collection.
//
// The error is what Chrome adds to "OTS parsing error: " in the console, in
// UTF-8. A file that unpacks to more than 128 MiB is one.
base::expected<scoped_refptr<const base::RefCountedMemory>, std::string>
DecodeWebFont(base::span<const uint8_t> file);

}  // namespace mitto::fonts

#endif  // MITTO_WEB_FONTS_WEB_FONT_DECODER_H_
