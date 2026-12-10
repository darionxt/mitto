// Copyright (C) 2004, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov <ap@nypop.com>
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
// A decoder and encoder of one of the Encoding Standard's encodings, as Blink's
// TextCodec is: it keeps what a stream leaves of a sequence from one call to
// the next, and the registry makes one for each encoding
// (text_encoding_registry.h). TextDecoder decodes with it. A document encodes
// the query of a URL it resolves and the data of a form it submits with its
// encoding, and writes what UnencodableHandling says for a character that the
// encoding lacks. TextEncoder encodes UTF-8 alone (text_codec_utf8.h).
//
// Upstream: third_party/blink/renderer/platform/wtf/text/text_codec.h
// Upstream: third_party/blink/renderer/platform/wtf/text/text_codec.cc

#ifndef MITTO_ENCODING_TEXT_CODEC_H_
#define MITTO_ENCODING_TEXT_CODEC_H_

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/functional/function_ref.h"

namespace mitto {

// Whether a call ends the stream, as Blink's FlushBehavior says.
enum class FlushBehavior {
  // More bytes may come.
  kDoNotFlush,
  // The end of a fetch's body, which the UTF-16 decoder does not take as the
  // end, as Blink's does not.
  kFetchEof,
  // The end of the data.
  kDataEof,
};

// What an encoder writes for a character that its encoding lacks, as Blink's
// UnencodableHandling says.
enum class UnencodableHandling {
  // An XML character reference: U+06DE is "&#1758;".
  kXmlCharRef,
  // The same, with its characters escaped as a URL's query escapes them:
  // U+06DE is "%26%231758%3B".
  kUrlEncodedCharRef,
  // A CSS escape (https://www.w3.org/TR/css-syntax-3/#escaping), with a
  // space after it: U+06DE is "\6de ".
  kCssEscape,
  // None, for UTF-8 and UTF-16, which encode every character.
  kNone,
};

// U+FFFD, which a decoder gives for each error unless it stops at one.
inline constexpr char16_t kReplacementCharacter = 0xFFFD;

class TextCodec {
 public:
  TextCodec() = default;
  TextCodec(const TextCodec&) = delete;
  TextCodec& operator=(const TextCodec&) = delete;
  virtual ~TextCodec() = default;

  // Decodes `data`, after what earlier calls left of a sequence. With
  // `stop_on_error` it stops at the first error, and gives what it decoded
  // before it. Either way, an error sets `saw_error`.
  virtual std::u16string Decode(base::span<const uint8_t> data,
                                FlushBehavior flush,
                                bool stop_on_error,
                                bool& saw_error) = 0;

  // Encodes `text`, with what `handling` says for each character that the
  // encoding lacks. Encoders keep nothing from one call to the next.
  virtual std::string Encode(std::u16string_view text,
                             UnencodableHandling handling) = 0;

  // What `handling` gives for `code_point`, which must not be kNone.
  static std::string GetUnencodableReplacement(int32_t code_point,
                                               UnencodableHandling handling);
};

// What each codec gives the registry: the labels of its encodings, each with
// its encoding's canonical name, and a function that makes a decoder of an
// encoding from its canonical name.
using EncodingNameRegistrar =
    base::FunctionRef<void(std::string_view alias,
                           std::string_view canonical_name)>;
using NewTextCodecFunction =
    std::unique_ptr<TextCodec> (*)(std::string_view canonical_name);
using TextCodecRegistrar =
    base::FunctionRef<void(std::string_view canonical_name,
                           NewTextCodecFunction function)>;

// Appends a code point, as two code units if it is beyond the Basic
// Multilingual Plane, as WTF's StringBuilder::Append(UChar32) does.
void AppendCodePoint(std::u16string& result, int32_t code_point);

}  // namespace mitto

#endif  // MITTO_ENCODING_TEXT_CODEC_H_
