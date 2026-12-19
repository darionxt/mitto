// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2010, 2012 Apple Inc. All rights reserved.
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
// MediaList: the media queries of a style sheet, of @media or of @import, which
// a page reads and changes.
//
// Upstream: third_party/blink/renderer/core/css/media_list.h
// Upstream: third_party/blink/renderer/core/css/media_list.cc

#ifndef MITTO_DOM_MEDIA_LIST_H_
#define MITTO_DOM_MEDIA_LIST_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/media_query.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSRule;

// https://drafts.csswg.org/cssom/#the-medialist-interface
class MediaList final : public bindings::ScriptWrappable {
 public:
  // What the queries are of, as Blink's MediaQuerySetOwner.
  class Owner : public cppgc::GarbageCollectedMixin {
   public:
    virtual const MediaQuerySet& MediaQueries() const = 0;
    virtual void SetMediaQueries(
        std::unique_ptr<const MediaQuerySet> queries) = 0;
  };

  // `rule` is the rule that `owner` is, or null for a sheet.
  MediaList(Owner& owner, CSSRule* rule);
  ~MediaList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  const MediaQuerySet& Queries() const { return owner_->MediaQueries(); }

  // The members of the interface.
  std::u16string MediaText() const;
  void SetMediaText(const std::u16string& text);
  uint32_t Length() const;
  std::optional<std::u16string> Item(uint32_t index) const;
  void AppendMedium(const std::u16string& medium);
  void DeleteMedium(const std::u16string& medium,
                    bindings::ExceptionState& exception_state);

 private:
  const cppgc::Member<Owner> owner_;
  const cppgc::Member<CSSRule> rule_;
};

// The media queries that `text` is, with the features of the current isolate's
// Page.
std::unique_ptr<const MediaQuerySet> ParseMediaText(const std::u16string& text);

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_LIST_H_
