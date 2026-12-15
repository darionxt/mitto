// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2007, 2012 Apple Inc. All rights reserved.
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
// The namespaces that a style sheet's @namespace rules declare, which the type
// and attribute selectors of its rules name:
// https://drafts.csswg.org/css-namespaces/
//
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.h
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.cc

#ifndef MITTO_CSS_CSS_NAMESPACES_H_
#define MITTO_CSS_CSS_NAMESPACES_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace mitto {

class CssNamespaces {
 public:
  CssNamespaces();
  CssNamespaces(const CssNamespaces&) = delete;
  CssNamespaces& operator=(const CssNamespaces&) = delete;
  ~CssNamespaces();

  // StyleSheetContents::ParserAddNamespace(): declares `uri` as the namespace
  // of `prefix`, or as the default one without a prefix. The last rule for a
  // prefix counts.
  void Add(const std::optional<std::u16string>& prefix, std::u16string uri);

  // The namespace of a type selector without a prefix, "*" for any.
  std::u16string_view DefaultNamespace() const { return default_namespace_; }
  // NamespaceURIFromPrefix(), or nullopt for a prefix that no rule declares.
  std::optional<std::u16string_view> UriFromPrefix(
      std::u16string_view prefix) const;

 private:
  std::u16string default_namespace_ = u"*";
  std::map<std::u16string, std::u16string, std::less<>> uris_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_NAMESPACES_H_
