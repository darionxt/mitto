// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Typed OM's value of an image: the url() of a property that takes one.
// Every other image, such as a gradient, is a CSSStyleValue of its text. No
// image loads, so nothing can draw one on a canvas.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_style_image_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_url_image_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_url_image_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_IMAGE_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_IMAGE_VALUE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_style_value.h"

namespace mitto {

// https://drafts.css-houdini.org/css-typed-om-1/#imagevalue-objects
class CSSImageValue final : public CSSStyleValue {
 public:
  explicit CSSImageValue(scoped_refptr<const CssUriValue> url);
  ~CSSImageValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSStyleValue:
  scoped_refptr<const CssValue> ToCssValue() const override;

 private:
  const scoped_refptr<const CssUriValue> url_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_IMAGE_VALUE_H_
