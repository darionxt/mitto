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
// The rules of a style sheet as one list, as CSSStyleSheet.cssRules has them,
// and what the CSSOM changes of it.
//
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.cc

#ifndef MITTO_CSS_STYLE_SHEET_CHANGES_H_
#define MITTO_CSS_STYLE_SHEET_CHANGES_H_

#include <stddef.h>

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"

namespace mitto {

size_t RuleCount(const StyleSheetRules& rules);
// The rule at `index`, which is one's.
scoped_refptr<const StyleRuleBase> RuleAt(const StyleSheetRules& rules,
                                          size_t index);
// Which of `rules.import_rules` the one at `index` is, or nullopt for a rule of
// another type.
std::optional<size_t> ImportIndexAt(const StyleSheetRules& rules, size_t index);

// StyleSheetContents::WrapperInsertRule(): puts `rule` before that at `index`,
// or after the last one, and returns whether one of its type may be there:
// https://drafts.csswg.org/cssom/#insert-a-css-rule
bool InsertRule(StyleSheetRules& rules,
                size_t index,
                scoped_refptr<const StyleRuleBase> rule);
// StyleSheetContents::WrapperDeleteRule(): takes out the rule at `index`, and
// returns whether it may go. An @namespace rule goes only from a sheet with no
// rules after it, and what it declared stays.
bool DeleteRule(StyleSheetRules& rules, size_t index);
// Puts `new_rule` in place of `old_rule`, one of the sheet's of the same type,
// which is not an @namespace rule or an @layer statement: nothing changes
// those.
void ReplaceRule(StyleSheetRules& rules,
                 const StyleRuleBase& old_rule,
                 scoped_refptr<const StyleRuleBase> new_rule);

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_SHEET_CHANGES_H_
