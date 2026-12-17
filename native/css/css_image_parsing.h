// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of images: https://drafts.csswg.org/css-images-4/#image-values
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#ifndef MITTO_CSS_CSS_IMAGE_PARSING_H_
#define MITTO_CSS_CSS_IMAGE_PARSING_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// Which images there may be beside url().
struct AllowedImages {
  // Gradients, paint() and the like.
  bool generated = true;
  // A string that is a URL.
  bool string_url = false;
  bool image_set = true;
};

// Each consumes an image with the whitespace after it, or returns null.
scoped_refptr<const CssValue> ConsumeImage(CssTokenStream& stream,
                                           const CssParserContext& context,
                                           CssParserLocalContext& local_context,
                                           AllowedImages allowed = {});
scoped_refptr<const CssValue> ConsumeImageOrNone(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_IMAGE_PARSING_H_
