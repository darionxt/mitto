// (C) 1999-2003 Lars Knoll (knoll@kde.org)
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
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.cc

#include "mitto/css/css_namespaces.h"

#include <utility>

namespace mitto {

CssNamespaces::CssNamespaces() = default;
CssNamespaces::CssNamespaces(CssNamespaces&&) = default;
CssNamespaces& CssNamespaces::operator=(CssNamespaces&&) = default;
CssNamespaces::~CssNamespaces() = default;

void CssNamespaces::Add(const std::optional<std::u16string>& prefix,
                        std::u16string uri) {
  auto shared = base::MakeRefCounted<base::RefCountedData<std::u16string>>(
      std::move(uri));
  if (prefix) {
    uris_.insert_or_assign(*prefix, std::move(shared));
  } else {
    default_namespace_ = std::move(shared);
  }
}

CssNamespaceUri CssNamespaces::UriFromPrefix(std::u16string_view prefix) const {
  const auto uri = uris_.find(prefix);
  return uri == uris_.end() ? nullptr : uri->second;
}

}  // namespace mitto
