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

#include "mitto/dom/css_rule_list.h"

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/v8_css_rule_list.h"
#include "mitto/dom/css_rule.h"

namespace mitto {

CSSRuleList::CSSRuleList(Owner& owner) : owner_(&owner) {}

CSSRuleList::~CSSRuleList() = default;

const bindings::WrapperTypeInfo* CSSRuleList::GetWrapperTypeInfo() const {
  return &bindings::V8CSSRuleList::kWrapperTypeInfo;
}

void CSSRuleList::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(owner_);
  visitor->Trace(rules_);
}

uint32_t CSSRuleList::Length() const {
  return base::checked_cast<uint32_t>(owner_->RuleCount());
}

CSSRule* CSSRuleList::Item(uint32_t index) {
  const size_t count = owner_->RuleCount();
  if (index >= count) {
    return nullptr;
  }
  if (rules_.empty()) {
    for (size_t i = 0; i < count; ++i) {
      rules_.push_back(nullptr);
    }
  }
  CHECK_EQ(rules_.size(), count);
  if (!rules_[index]) {
    rules_.set(index, owner_->CreateRuleAt(index));
  }
  return rules_[index];
}

CSSRule* CSSRuleList::ExistingItem(size_t index) const {
  return index < rules_.size() ? rules_[index] : nullptr;
}

void CSSRuleList::DidInsert(size_t index) {
  if (!rules_.empty()) {
    rules_.insert(index, nullptr);
  }
}

void CSSRuleList::DidDelete(size_t index) {
  if (rules_.empty()) {
    return;
  }
  if (CSSRule* const rule = rules_[index]) {
    rule->ClearParent();
  }
  rules_.erase(index);
}

void CSSRuleList::DidClear() {
  for (CSSRule* const rule : rules_.ToVector()) {
    if (rule) {
      rule->ClearParent();
    }
  }
  rules_.clear();
}

}  // namespace mitto
