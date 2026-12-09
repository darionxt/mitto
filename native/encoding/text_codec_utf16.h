// Copyright (C) 2004, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2006, 2008, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// UTF-16LE and UTF-16BE, as Blink's TextCodecUtf16 decodes and encodes them:
// in decoding, a lone surrogate gives U+FFFD, and a byte or a lead surrogate
// that a call leaves waits for the next, or gives U+FFFD at the end of the
// data. The encoder writes each code unit as it is, a lone surrogate too.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/text_codec_utf16.h
// Upstream: third_party/blink/renderer/platform/wtf/text/text_codec_utf16.cc

#ifndef MITTO_ENCODING_TEXT_CODEC_UTF16_H_
#define MITTO_ENCODING_TEXT_CODEC_UTF16_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "mitto/encoding/text_codec.h"

namespace mitto {

class TextCodecUtf16 final : public TextCodec {
 public:
  static bool IsSupported(std::string_view canonical_name);
  static void RegisterEncodingNames(EncodingNameRegistrar registrar);
  static void RegisterCodecs(TextCodecRegistrar registrar);

  explicit TextCodecUtf16(bool little_endian);
  ~TextCodecUtf16() override;

  std::u16string Decode(base::span<const uint8_t> data,
                        FlushBehavior flush,
                        bool stop_on_error,
                        bool& saw_error) override;
  std::string Encode(std::u16string_view text,
                     UnencodableHandling handling) override;

 private:
  const bool little_endian_;
  bool have_lead_byte_ = false;
  bool have_lead_surrogate_ = false;
  uint8_t lead_byte_ = 0;
  char16_t lead_surrogate_ = 0;
};

}  // namespace mitto

#endif  // MITTO_ENCODING_TEXT_CODEC_UTF16_H_
