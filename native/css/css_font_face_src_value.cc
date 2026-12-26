// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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

#include "mitto/css/css_font_face_src_value.h"

#include <utility>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_url_data.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {

// static
scoped_refptr<const CssFontFaceSrcValue> CssFontFaceSrcValue::CreateLocal(
    std::u16string name) {
  return base::MakeRefCounted<CssFontFaceSrcValue>(
      std::move(name), nullptr, std::u16string(), std::vector<CssValueId>());
}

// static
scoped_refptr<const CssFontFaceSrcValue> CssFontFaceSrcValue::Create(
    scoped_refptr<const CssUriValue> url,
    std::u16string format,
    std::vector<CssValueId> technologies) {
  CHECK(url);
  return base::MakeRefCounted<CssFontFaceSrcValue>(
      std::u16string(), std::move(url), std::move(format),
      std::move(technologies));
}

CssFontFaceSrcValue::CssFontFaceSrcValue(std::u16string local_name,
                                         scoped_refptr<const CssUriValue> url,
                                         std::u16string format,
                                         std::vector<CssValueId> technologies)
    : CssValue(Type::kFontFaceSrc),
      local_name_(std::move(local_name)),
      url_(std::move(url)),
      format_(std::move(format)),
      technologies_(std::move(technologies)) {}

CssFontFaceSrcValue::~CssFontFaceSrcValue() = default;

bool CssFontFaceSrcValue::IsSupportedFormat() const {
  if (!format_.empty()) {
    return true;
  }
  // Old sheets name a font for Internet Explorer without a format.
  const GURL& url = url_->UrlData().ResolvedUrl();
  return url.SchemeIs(url::kDataScheme) ||
         !base::EndsWith(url.possibly_invalid_spec(), ".eot",
                         base::CompareCase::INSENSITIVE_ASCII);
}

std::u16string CssFontFaceSrcValue::CssText() const {
  std::u16string text;
  if (IsLocal()) {
    text = u"local(";
    SerializeString(local_name_, text);
    text += u')';
  } else {
    text = url_->CssText();
  }
  if (!format_.empty()) {
    // A string even where it was a keyword:
    // https://github.com/w3c/csswg-drafts/issues/6328#issuecomment-971823790
    text += u" format(";
    SerializeString(format_, text);
    text += u')';
  }
  if (!technologies_.empty()) {
    text += u" tech(";
    for (size_t i = 0; i < technologies_.size(); ++i) {
      if (i > 0) {
        text += u", ";
      }
      // The keywords of the color formats have capitals.
      text += base::ToLowerASCII(
          base::ASCIIToUTF16(CssValueName(technologies_[i])));
    }
    text += u')';
  }
  return text;
}

bool CssFontFaceSrcValue::EqualsSameType(const CssValue& other) const {
  const auto& source = To<CssFontFaceSrcValue>(other);
  // Blink leaves out the technologies.
  return local_name_ == source.local_name_ && format_ == source.format_ &&
         CssValuesEquivalent(url_.get(), source.url_.get());
}

}  // namespace mitto
