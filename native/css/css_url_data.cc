// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/css/css_url_data.h"

#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_serialization.h"
#include "mitto/encoding/url_with_encoding.h"

namespace mitto {

CssUrlRequestModifiers::CssUrlRequestModifiers() = default;
CssUrlRequestModifiers::CssUrlRequestModifiers(const CssUrlRequestModifiers&) =
    default;
CssUrlRequestModifiers& CssUrlRequestModifiers::operator=(
    const CssUrlRequestModifiers&) = default;
CssUrlRequestModifiers::~CssUrlRequestModifiers() = default;

void CssUrlRequestModifiers::AppendCssText(std::u16string& append_to) const {
  if (cross_origin != CrossOrigin::kNotSet) {
    append_to += cross_origin == CrossOrigin::kAnonymous
                     ? u" cross-origin(anonymous)"
                     : u" cross-origin(use-credentials)";
  }
  if (integrity) {
    append_to += u" integrity(";
    SerializeString(*integrity, append_to);
    append_to += u")";
  }
  if (referrer_policy) {
    append_to += u" referrer-policy(";
    append_to += base::ASCIIToUTF16(CssValueName(*referrer_policy));
    append_to += u")";
  }
}

CssReferrer::CssReferrer(std::string referrer, FetchReferrerPolicy policy)
    : referrer(std::move(referrer)), policy(policy) {}

CssReferrer::~CssReferrer() = default;

CssUrlData::CssUrlData(std::u16string unresolved_url,
                       GURL resolved_url,
                       scoped_refptr<const CssReferrer> referrer,
                       bool is_from_origin_clean_style_sheet,
                       CssUrlRequestModifiers modifiers)
    : unresolved_url_(std::move(unresolved_url)),
      resolved_url_(std::move(resolved_url)),
      referrer_(std::move(referrer)),
      is_local_(unresolved_url_.starts_with(u'#')),
      potentially_dangling_markup_(
          resolved_url_.parsed_for_possibly_invalid_spec()
              .potentially_dangling_markup),
      is_from_origin_clean_style_sheet_(is_from_origin_clean_style_sheet),
      modifiers_(std::move(modifiers)) {}

CssUrlData::CssUrlData(const CssUrlData&) = default;
CssUrlData& CssUrlData::operator=(const CssUrlData&) = default;
CssUrlData::CssUrlData(CssUrlData&&) = default;
CssUrlData& CssUrlData::operator=(CssUrlData&&) = default;
CssUrlData::~CssUrlData() = default;

bool CssUrlData::operator==(const CssUrlData& other) const {
  if (is_local_ != other.is_local_) {
    return false;
  }
  if (is_local_) {
    return unresolved_url_ == other.unresolved_url_;
  }
  if (modifiers_ != other.modifiers_) {
    return false;
  }
  const std::string& url = resolved_url_.possibly_invalid_spec();
  const std::string& other_url = other.resolved_url_.possibly_invalid_spec();
  if (url.empty() && other_url.empty()) {
    return unresolved_url_ == other.unresolved_url_;
  }
  return url == other_url;
}

CssUrlData CssUrlData::MakeResolved(const GURL& base_url,
                                    std::string_view encoding) const {
  if (unresolved_url_.empty()) {
    return *this;
  }
  GURL resolved = ResolveCssUrl(base_url, unresolved_url_, encoding);
  CssUrlData result(unresolved_url_, resolved, /*referrer=*/nullptr,
                    is_from_origin_clean_style_sheet_, modifiers_);
  if (is_local_) {
    return result;
  }
  result.potentially_dangling_markup_ |= potentially_dangling_markup_;
  if (!result.potentially_dangling_markup_) {
    result.unresolved_url_ =
        base::UTF8ToUTF16(result.resolved_url_.possibly_invalid_spec());
  }
  return result;
}

CssUrlData CssUrlData::MakeComputed() const {
  const std::string& resolved_url = resolved_url_.possibly_invalid_spec();
  CssUrlData result = *this;
  if (!unresolved_url_.empty() && !is_local_ && !resolved_url.empty() &&
      !potentially_dangling_markup_) {
    result.unresolved_url_ = base::UTF8ToUTF16(resolved_url);
    result.referrer_ = nullptr;
  }
  return result;
}

CssUrlData CssUrlData::MakeWithoutReferrer() const {
  CssUrlData result = *this;
  result.referrer_ = nullptr;
  return result;
}

void CssUrlData::ReResolveUrl(const GURL& base_url, std::string_view encoding) {
  if (!unresolved_url_.empty()) {
    resolved_url_ = ResolveCssUrl(base_url, unresolved_url_, encoding);
  }
}

std::u16string CssUrlData::CssText() const {
  std::u16string text = u"url(";
  SerializeString(unresolved_url_, text);
  modifiers_.AppendCssText(text);
  text += u")";
  return text;
}

GURL ResolveCssUrl(const GURL& base_url,
                   std::u16string_view url,
                   std::string_view encoding) {
  return ResolveUrlKeepingFailure(base_url, url, encoding);
}

}  // namespace mitto
