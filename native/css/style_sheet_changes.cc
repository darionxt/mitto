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

#include "mitto/css/style_sheet_changes.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"

namespace mitto {

namespace {

// Where an index into the whole list is: in which of the sheet's lists, and at
// which index there.
enum class Section {
  kPreImportLayerStatements,
  kImports,
  kNamespaces,
  kChildRules,
};
struct Position {
  Section section;
  size_t index;
};

Position PositionOf(const StyleSheetRules& rules, size_t index) {
  if (index < rules.pre_import_layer_statements.size()) {
    return {Section::kPreImportLayerStatements, index};
  }
  index -= rules.pre_import_layer_statements.size();
  if (index < rules.import_rules.size()) {
    return {Section::kImports, index};
  }
  index -= rules.import_rules.size();
  if (index < rules.namespace_rules.size()) {
    return {Section::kNamespaces, index};
  }
  index -= rules.namespace_rules.size();
  CHECK_LT(index, rules.child_rules.size());
  return {Section::kChildRules, index};
}

// Inserts `rule` if it is a `T`, and returns whether it is.
template <typename T>
bool InsertOfType(std::vector<scoped_refptr<const T>>& list,
                  size_t index,
                  const scoped_refptr<const StyleRuleBase>& rule) {
  const T* const typed = DynamicTo<T>(rule);
  if (!typed) {
    return false;
  }
  list.insert(list.begin() + index, base::WrapRefCounted(typed));
  return true;
}

}  // namespace

size_t RuleCount(const StyleSheetRules& rules) {
  return rules.pre_import_layer_statements.size() + rules.import_rules.size() +
         rules.namespace_rules.size() + rules.child_rules.size();
}

scoped_refptr<const StyleRuleBase> RuleAt(const StyleSheetRules& rules,
                                          size_t index) {
  const Position position = PositionOf(rules, index);
  switch (position.section) {
    case Section::kPreImportLayerStatements:
      return rules.pre_import_layer_statements[position.index];
    case Section::kImports:
      return rules.import_rules[position.index];
    case Section::kNamespaces:
      return rules.namespace_rules[position.index];
    case Section::kChildRules:
      return rules.child_rules[position.index];
  }
}

std::optional<size_t> ImportIndexAt(const StyleSheetRules& rules,
                                    size_t index) {
  const Position position = PositionOf(rules, index);
  if (position.section != Section::kImports) {
    return std::nullopt;
  }
  return position.index;
}

bool InsertRule(StyleSheetRules& rules,
                size_t index,
                scoped_refptr<const StyleRuleBase> rule) {
  CHECK_LE(index, RuleCount(rules));
  // With no @import and no @namespace after them, the @layer statements are
  // rules like any other, which others may come before.
  auto& statements = rules.pre_import_layer_statements;
  if (rules.import_rules.empty() && rules.namespace_rules.empty()) {
    rules.child_rules.insert(rules.child_rules.begin(), statements.begin(),
                             statements.end());
    statements.clear();
  }

  if (index < statements.size() ||
      (index == statements.size() && StyleRuleLayerStatement::Is(*rule))) {
    return InsertOfType(statements, index, rule);
  }
  index -= statements.size();

  if (index < rules.import_rules.size() ||
      (index == rules.import_rules.size() && StyleRuleImport::Is(*rule))) {
    return InsertOfType(rules.import_rules, index, rule);
  }
  if (StyleRuleImport::Is(*rule)) {
    return false;
  }
  index -= rules.import_rules.size();

  if (index < rules.namespace_rules.size() ||
      (index == rules.namespace_rules.size() &&
       StyleRuleNamespace::Is(*rule))) {
    if (!rules.child_rules.empty() ||
        !InsertOfType(rules.namespace_rules, index, rule)) {
      return false;
    }
    // Of two rules for one prefix, the one that was added last counts,
    // wherever it is.
    const auto& name_space = To<StyleRuleNamespace>(*rule);
    rules.namespaces.Add(name_space.Prefix(), name_space.Uri());
    return true;
  }
  if (StyleRuleNamespace::Is(*rule)) {
    return false;
  }
  index -= rules.namespace_rules.size();

  rules.child_rules.insert(rules.child_rules.begin() + index, std::move(rule));
  return true;
}

bool DeleteRule(StyleSheetRules& rules, size_t index) {
  const Position position = PositionOf(rules, index);
  const auto erase = [&position](auto& list) {
    list.erase(list.begin() + position.index);
  };
  switch (position.section) {
    case Section::kPreImportLayerStatements:
      erase(rules.pre_import_layer_statements);
      return true;
    case Section::kImports:
      erase(rules.import_rules);
      return true;
    case Section::kNamespaces:
      if (!rules.child_rules.empty()) {
        return false;
      }
      erase(rules.namespace_rules);
      return true;
    case Section::kChildRules:
      erase(rules.child_rules);
      return true;
  }
}

void ReplaceRule(StyleSheetRules& rules,
                 const StyleRuleBase& old_rule,
                 scoped_refptr<const StyleRuleBase> new_rule) {
  const auto is_old_rule = [&old_rule](const auto& rule) {
    return rule.get() == &old_rule;
  };
  if (StyleRuleImport::Is(old_rule)) {
    const auto import = std::ranges::find_if(rules.import_rules, is_old_rule);
    CHECK(import != rules.import_rules.end());
    *import = base::WrapRefCounted(&To<StyleRuleImport>(*new_rule));
    return;
  }
  const auto rule = std::ranges::find_if(rules.child_rules, is_old_rule);
  CHECK(rule != rules.child_rules.end());
  *rule = std::move(new_rule);
}

}  // namespace mitto
