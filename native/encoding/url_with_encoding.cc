// Copyright (C) 2004, 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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

#include "mitto/encoding/url_with_encoding.h"

#include <memory>
#include <utility>

#include "mitto/encoding/text_codec.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "url/url_canon.h"
#include "url/url_canon_stdstring.h"
#include "url/url_util.h"

namespace mitto {

namespace {

// Blink's KURLCharsetConverter: the query in the document's encoding.
class EncodingCharsetConverter final : public url::CharsetConverter {
 public:
  explicit EncodingCharsetConverter(std::string_view encoding)
      : encoding_(encoding) {}

  void ConvertFromUtf16(std::u16string_view input,
                        url::CanonOutput* output) override {
    // TextEncoding::Encode() gives nothing for an empty string.
    if (input.empty()) {
      return;
    }
    output->Append(NewTextCodec(encoding_)->Encode(
        input, UnencodableHandling::kUrlEncodedCharRef));
  }

 private:
  const std::string encoding_;
};

// GURL::Resolve(), with the converter. An invalid base counts as none, as
// Blink's null KURL does: only an absolute URL resolves, its query still in
// the encoding. `spec` keeps what the canonicalizer wrote, whether or not it
// resolves, as KURL::Init() keeps it.
bool Resolve(const GURL& base,
             std::u16string_view relative,
             std::string_view encoding,
             std::string& spec,
             url::Parsed& parsed) {
  // UTF-8 needs no converter, and UTF-16 encodes as UTF-8, as Blink's
  // IsUnicodeEncoding() has it.
  std::unique_ptr<EncodingCharsetConverter> converter;
  if (!encoding.empty() &&
      ClosestByteBasedEquivalent(encoding) != kUtf8EncodingName) {
    converter = std::make_unique<EncodingCharsetConverter>(encoding);
  }
  const std::string_view base_spec =
      base.is_valid() ? std::string_view(base.spec()) : std::string_view();
  const url::Parsed base_parsed =
      base.is_valid() ? base.parsed_for_possibly_invalid_spec() : url::Parsed();
  url::StdStringCanonOutput output(&spec);
  const bool resolved = url::ResolveRelative(base_spec, base_parsed, relative,
                                             converter.get(), &output, &parsed);
  output.Complete();
  return resolved;
}

}  // namespace

GURL ResolveUrlWithEncoding(const GURL& base,
                            std::u16string_view relative,
                            std::string_view encoding) {
  std::string spec;
  url::Parsed parsed;
  if (!Resolve(base, relative, encoding, spec, parsed)) {
    return GURL();
  }
  return GURL(std::move(spec), parsed, /*is_valid=*/true);
}

GURL ResolveUrlKeepingFailure(const GURL& base,
                              std::u16string_view relative,
                              std::string_view encoding) {
  std::string spec;
  url::Parsed parsed;
  const bool resolved = Resolve(base, relative, encoding, spec, parsed);
  return GURL(std::move(spec), parsed, resolved);
}

std::string UnresolvedUrlSpec(const GURL& base,
                              std::u16string_view relative,
                              std::string_view encoding) {
  std::string spec;
  url::Parsed parsed;
  if (Resolve(base, relative, encoding, spec, parsed)) {
    return std::string();
  }
  return spec;
}

}  // namespace mitto
