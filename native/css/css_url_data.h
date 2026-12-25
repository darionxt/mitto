// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
//
// What a <url> holds: the URL as written and as resolved, and the request
// modifiers after it.
// https://drafts.csswg.org/css-values-5/#urls
//
// Upstream: third_party/blink/renderer/core/css/css_url_data.h
// Upstream: third_party/blink/renderer/core/css/css_url_data.cc
// Upstream: third_party/blink/renderer/platform/weborigin/referrer.h

#ifndef MITTO_CSS_CSS_URL_DATA_H_
#define MITTO_CSS_CSS_URL_DATA_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "url/gurl.h"

namespace mitto {

enum class FetchReferrerPolicy;

// Referrer, which the fetches of what a style sheet names go with.
struct CssReferrer : public base::RefCounted<CssReferrer> {
  CssReferrer(std::string referrer, FetchReferrerPolicy policy);
  CssReferrer(const CssReferrer&) = delete;
  CssReferrer& operator=(const CssReferrer&) = delete;

  // The URL of a fetched sheet, that of the document as it was when the sheet
  // was made, or kClientReferrer for one with none.
  const std::string referrer;
  // That of the sheet's response, or of the document for an inline sheet.
  const FetchReferrerPolicy policy;

 private:
  friend class base::RefCounted<CssReferrer>;
  ~CssReferrer();
};

// https://drafts.csswg.org/css-values-5/#request-url-modifiers
struct CssUrlRequestModifiers {
  enum class CrossOrigin {
    kNotSet,
    kAnonymous,
    kUseCredentials,
  };

  CssUrlRequestModifiers();
  CssUrlRequestModifiers(const CssUrlRequestModifiers&);
  CssUrlRequestModifiers& operator=(const CssUrlRequestModifiers&);
  ~CssUrlRequestModifiers();

  bool operator==(const CssUrlRequestModifiers&) const = default;

  bool IsEmpty() const {
    return cross_origin == CrossOrigin::kNotSet && !integrity &&
           !referrer_policy;
  }
  // Appends each modifier after a space, as url() holds them.
  void AppendCssText(std::u16string& append_to) const;

  CrossOrigin cross_origin = CrossOrigin::kNotSet;
  std::optional<std::u16string> integrity;
  // The policy's keyword.
  std::optional<CssValueId> referrer_policy;
};

class CssUrlData {
 public:
  // `resolved_url` is what `unresolved_url` resolved to, which may have failed.
  // `referrer` is null for none.
  CssUrlData(std::u16string unresolved_url,
             GURL resolved_url,
             scoped_refptr<const CssReferrer> referrer,
             bool is_from_origin_clean_style_sheet,
             CssUrlRequestModifiers modifiers);
  CssUrlData(const CssUrlData&);
  CssUrlData& operator=(const CssUrlData&);
  CssUrlData(CssUrlData&&);
  CssUrlData& operator=(CssUrlData&&);
  ~CssUrlData();

  // Whether both name the same, whatever the referrers.
  bool operator==(const CssUrlData& other) const;

  const std::u16string& UnresolvedUrl() const { return unresolved_url_; }
  const GURL& ResolvedUrl() const { return resolved_url_; }
  // The 'local url flag', which a URL of a fragment alone has: it stays
  // relative. https://drafts.csswg.org/css-values/#local-urls
  bool IsLocal() const { return is_local_; }
  // Null for none.
  const CssReferrer* Referrer() const { return referrer_.get(); }
  bool IsFromOriginCleanStyleSheet() const {
    return is_from_origin_clean_style_sheet_;
  }
  // Whether the URL as written held both a newline and a "<", which the fetch
  // of one blocks.
  bool IsPotentiallyDanglingMarkup() const {
    return potentially_dangling_markup_;
  }
  const CssUrlRequestModifiers& Modifiers() const { return modifiers_; }

  // A copy for a computed value: resolved against `base_url` again, in the
  // encoding of that name unless it is empty, and written that way, but for a
  // local URL and for one that could be dangling markup, which must stay
  // recognizable as such. It has no referrer, as in Blink.
  CssUrlData MakeResolved(const GURL& base_url,
                          std::string_view encoding) const;

  // The same with what the URL resolved to already, if it did.
  CssUrlData MakeComputed() const;

  // The same without a referrer, as a value has that script takes from one
  // place to another.
  CssUrlData MakeWithoutReferrer() const;

  // Resolves the URL against another document's base.
  void ReResolveUrl(const GURL& base_url, std::string_view encoding);

  std::u16string CssText() const;

 private:
  std::u16string unresolved_url_;
  GURL resolved_url_;
  scoped_refptr<const CssReferrer> referrer_;
  bool is_local_;
  // The URL that this one was made of may have had it, and `resolved_url_` not.
  bool potentially_dangling_markup_;
  bool is_from_origin_clean_style_sheet_;
  CssUrlRequestModifiers modifiers_;
};

// `url` resolved against `base_url`, with its query in the encoding of that
// name unless it is empty. One that does not resolve is not valid, and holds
// what the canonicalizer made of it, as Blink's KURL does.
GURL ResolveCssUrl(const GURL& base_url,
                   std::u16string_view url,
                   std::string_view encoding);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_URL_DATA_H_
