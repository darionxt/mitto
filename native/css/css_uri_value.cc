// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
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
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_uri_value.cc
// Upstream: third_party/blink/renderer/core/css/css_value.cc
// Upstream: third_party/blink/renderer/core/css/css_value_list.cc

#include "mitto/css/css_uri_value.h"

#include <utility>

#include "mitto/css/css_value_list.h"

namespace mitto {

CssUriValue::CssUriValue(CssUrlData url_data, bool is_registered_image)
    : CssValue(Type::kUri),
      url_data_(std::move(url_data)),
      is_registered_image_(is_registered_image) {}

CssUriValue::CssUriValue(CssUrlData url_data, std::u16string initiator)
    : CssValue(Type::kUri),
      url_data_(std::move(url_data)),
      initiator_(std::move(initiator)) {}

CssUriValue::~CssUriValue() = default;

scoped_refptr<const CssUriValue> CssUriValue::ComputedCssValue(
    const GURL& base_url,
    std::string_view encoding) const {
  return base::MakeRefCounted<CssUriValue>(
      url_data_.MakeResolved(base_url, encoding), is_registered_image_);
}

void CssUriValue::ReResolveUrl(const GURL& base_url,
                               std::string_view encoding) const {
  url_data_.ReResolveUrl(base_url, encoding);
}

std::u16string CssUriValue::CssText() const {
  return url_data_.CssText();
}

bool CssUriValue::EqualsSameType(const CssValue& other) const {
  const auto& other_uri = To<CssUriValue>(other);
  return url_data_ == other_uri.url_data_ &&
         is_registered_image_ == other_uri.is_registered_image_;
}

void ReResolveUrls(const CssValue& value,
                   const GURL& base_url,
                   std::string_view encoding) {
  if (const auto* const uri = DynamicTo<CssUriValue>(&value)) {
    uri->ReResolveUrl(base_url, encoding);
  } else if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      ReResolveUrls(*item, base_url, encoding);
    }
  }
}

}  // namespace mitto
