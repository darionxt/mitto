// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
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
// One source of a font in the src descriptor of @font-face: a url() or a
// local().
//
// Upstream: third_party/blink/renderer/core/css/css_font_face_src_value.h
// Upstream: third_party/blink/renderer/core/css/css_font_face_src_value.cc

#ifndef MITTO_CSS_CSS_FONT_FACE_SRC_VALUE_H_
#define MITTO_CSS_CSS_FONT_FACE_SRC_VALUE_H_

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssFontFaceSrcValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFontFaceSrc;
  }

  static scoped_refptr<const CssFontFaceSrcValue> CreateLocal(
      std::u16string name);
  // `format` is empty for no format(), and `technologies` are the keywords of
  // tech(), without those that come twice.
  static scoped_refptr<const CssFontFaceSrcValue> Create(
      scoped_refptr<const CssUriValue> url,
      std::u16string format,
      std::vector<CssValueId> technologies);

  bool IsLocal() const { return !url_; }
  // Of local().
  const std::u16string& LocalName() const { return local_name_; }
  // Of url(), or null.
  const CssUriValue* Url() const { return url_.get(); }
  const std::u16string& Format() const { return format_; }
  const std::vector<CssValueId>& Technologies() const { return technologies_; }
  // Whether Chrome would load a url() at all. The parser has refused any format
  // that it does not know.
  bool IsSupportedFormat() const;

  std::u16string CssText() const override;

 private:
  template <typename T, typename... Args>
  friend scoped_refptr<T> base::MakeRefCounted(Args&&... args);

  CssFontFaceSrcValue(std::u16string local_name,
                      scoped_refptr<const CssUriValue> url,
                      std::u16string format,
                      std::vector<CssValueId> technologies);
  ~CssFontFaceSrcValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::u16string local_name_;
  const scoped_refptr<const CssUriValue> url_;
  const std::u16string format_;
  const std::vector<CssValueId> technologies_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_FONT_FACE_SRC_VALUE_H_
