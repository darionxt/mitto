// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// An image that a style holds, such as that of background-image or of
// list-style-image. The Runtime draws none, so what a style has of it is its
// value.
//
// Upstream: third_party/blink/renderer/core/style/style_image.h

#ifndef MITTO_STYLE_STYLE_IMAGE_H_
#define MITTO_STYLE_STYLE_IMAGE_H_

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class ComputedStyle;
class StyleResolverState;

class StyleImage : public base::RefCounted<StyleImage> {
 public:
  // The image of `value`, with its lengths, its angles and its colors worked
  // out but for currentcolor; null for none.
  static scoped_refptr<const StyleImage> Create(StyleResolverState& state,
                                                const CssValue& value);

  StyleImage(const StyleImage&) = delete;
  StyleImage& operator=(const StyleImage&) = delete;

  bool operator==(const StyleImage& other) const;

  // What Create() made of the value that a declaration has. Each url() in it is
  // the declaration's own.
  const CssValue& Value() const { return *value_; }

  // The value where currentcolor is that of `style`.
  scoped_refptr<const CssValue> ComputedValue(const ComputedStyle& style) const;

  // Whether the image is a url(). One that is made of others does not count, as
  // Blink has it.
  bool MayContainUrl() const;

 private:
  friend class base::RefCounted<StyleImage>;

  explicit StyleImage(scoped_refptr<const CssValue> value);
  ~StyleImage();

  const scoped_refptr<const CssValue> value_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_IMAGE_H_
