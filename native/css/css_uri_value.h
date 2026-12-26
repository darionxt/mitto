// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A <url> as a value of its own, such as an SVG reference in clip-path.
//
// Upstream: third_party/blink/renderer/core/css/css_uri_value.h
// Upstream: third_party/blink/renderer/core/css/css_uri_value.cc

#ifndef MITTO_CSS_CSS_URI_VALUE_H_
#define MITTO_CSS_CSS_URI_VALUE_H_

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssUriValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kUri; }

  explicit CssUriValue(CssUrlData url_data, bool is_registered_image = false);
  // One that an attribute of the element of the name `initiator` stands for.
  CssUriValue(CssUrlData url_data, std::u16string initiator);

  const CssUrlData& UrlData() const { return url_data_; }
  // Whether a registered custom property has it as an <image>, for which Blink
  // has a CSSImageValue, and not as a <url>. For any other property that takes
  // images this is false, as the property alone says it.
  bool is_registered_image() const { return is_registered_image_; }
  // CSSImageValue::SetInitiator(): what the fetch of it says that it is for, or
  // empty for CSS.
  const std::u16string& Initiator() const { return initiator_; }

  // See CssUrlData::MakeResolved().
  scoped_refptr<const CssUriValue> ComputedCssValue(
      const GURL& base_url,
      std::string_view encoding) const;

  // For ReResolveUrls(), below.
  void ReResolveUrl(const GURL& base_url, std::string_view encoding) const;

  std::u16string CssText() const override;

 private:
  ~CssUriValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  // As in Blink, the one part of a value that changes: each declaration that
  // shares the value then has the new URL.
  mutable CssUrlData url_data_;
  const bool is_registered_image_ = false;
  const std::u16string initiator_;
};

// CSSValue::ReResolveUrl(): resolves the url() that `value` is, or those that
// are items of it if it is a list, against another base URL. As in Blink, the
// images that other values hold, such as those of image-set(), keep their URLs.
void ReResolveUrls(const CssValue& value,
                   const GURL& base_url,
                   std::string_view encoding);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_URI_VALUE_H_
