// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2010, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2006, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/media_list.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_media_list.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/css_style_sheet.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// https://drafts.csswg.org/cssom/#parse-a-media-query: null if `medium` is no
// query or more than one.
scoped_refptr<const MediaQuery> ParseOneQuery(const std::u16string& medium) {
  const std::unique_ptr<const MediaQuerySet> queries = ParseMediaText(medium);
  return queries->Queries().size() == 1 ? queries->Queries().front() : nullptr;
}

// Whether a query is the same as `query`: their texts are.
auto IsSameAs(const MediaQuery& query) {
  return
      [text = query.CssText()](const scoped_refptr<const MediaQuery>& other) {
        return other->CssText() == text;
      };
}

}  // namespace

MediaList::MediaList(Owner& owner, CSSRule* rule)
    : owner_(&owner), rule_(rule) {}

MediaList::~MediaList() = default;

const bindings::WrapperTypeInfo* MediaList::GetWrapperTypeInfo() const {
  return &bindings::V8MediaList::kWrapperTypeInfo;
}

void MediaList::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(owner_);
  visitor->Trace(rule_);
}

std::u16string MediaList::MediaText() const {
  return owner_->MediaQueries().MediaText();
}

void MediaList::SetMediaText(const std::u16string& text) {
  owner_->SetMediaQueries(ParseMediaText(text));
}

uint32_t MediaList::Length() const {
  return base::checked_cast<uint32_t>(owner_->MediaQueries().Queries().size());
}

std::optional<std::u16string> MediaList::Item(uint32_t index) const {
  const auto& queries = owner_->MediaQueries().Queries();
  return index < queries.size() ? std::optional(queries[index]->CssText())
                                : std::nullopt;
}

void MediaList::AppendMedium(const std::u16string& medium) {
  const CSSStyleSheet::RuleMutationScope scope(rule_ ? rule_->ParentStyleSheet()
                                                     : nullptr);
  scoped_refptr<const MediaQuery> added = ParseOneQuery(medium);
  std::vector<scoped_refptr<const MediaQuery>> queries =
      owner_->MediaQueries().Queries();
  if (!added || std::ranges::any_of(queries, IsSameAs(*added))) {
    return;
  }
  queries.push_back(std::move(added));
  owner_->SetMediaQueries(std::make_unique<MediaQuerySet>(std::move(queries)));
}

void MediaList::DeleteMedium(const std::u16string& medium,
                             bindings::ExceptionState& exception_state) {
  const CSSStyleSheet::RuleMutationScope scope(rule_ ? rule_->ParentStyleSheet()
                                                     : nullptr);
  const scoped_refptr<const MediaQuery> deleted = ParseOneQuery(medium);
  if (!deleted) {
    return;
  }
  std::vector<scoped_refptr<const MediaQuery>> queries =
      owner_->MediaQueries().Queries();
  if (std::erase_if(queries, IsSameAs(*deleted)) == 0) {
    exception_state.ThrowDOMException(
        "NotFoundError",
        base::StrCat({"Failed to delete '", base::UTF16ToUTF8(medium), "'."}));
    return;
  }
  owner_->SetMediaQueries(std::make_unique<MediaQuerySet>(std::move(queries)));
}

std::unique_ptr<const MediaQuerySet> ParseMediaText(
    const std::u16string& text) {
  return ParseMediaQuerySet(
      text, MediaQueryFeatures::From(
                bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
                    ->features()));
}

}  // namespace mitto
