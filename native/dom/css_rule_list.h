// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2012 Apple Computer, Inc.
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
// CSSRuleList: the rules in a sheet or in another rule, which it wraps as a
// page asks for them, each in the same object as long as it is there.
//
// Upstream: third_party/blink/renderer/core/css/css_rule_list.h

#ifndef MITTO_DOM_CSS_RULE_LIST_H_
#define MITTO_DOM_CSS_RULE_LIST_H_

#include <stddef.h>
#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSRule;

// https://drafts.csswg.org/cssom/#the-cssrulelist-interface
class CSSRuleList final : public bindings::ScriptWrappable {
 public:
  // What holds the rules, and tells the list of each change of them.
  class Owner : public cppgc::GarbageCollectedMixin {
   public:
    virtual size_t RuleCount() const = 0;
    // Wraps the rule at `index`, which is one's.
    virtual CSSRule* CreateRuleAt(size_t index) = 0;
  };

  explicit CSSRuleList(Owner& owner);
  ~CSSRuleList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint32_t Length() const;
  CSSRule* Item(uint32_t index);

  // The wrapper of the rule at `index`, or null if it has none yet.
  CSSRule* ExistingItem(size_t index) const;

  // What the owner tells: a rule came to be at `index`.
  void DidInsert(size_t index);
  // The rule at `index` went. Its wrapper lives on, in no sheet and no rule.
  void DidDelete(size_t index);
  // Every rule went.
  void DidClear();

 private:
  const cppgc::Member<Owner> owner_;
  // Null for each rule that no page asked for, and empty before the first.
  HeapVector<CSSRule> rules_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_RULE_LIST_H_
