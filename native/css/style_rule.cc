// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2006, 2008, 2012, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/style_rule.h"

#include <utility>

#include "base/check.h"

namespace mitto {

StyleRuleBase::StyleRuleBase(Type type) : type_(type) {}
StyleRuleBase::~StyleRuleBase() = default;

StyleRule::StyleRule(scoped_refptr<const CssSelectorList> selectors,
                     scoped_refptr<const CssPropertyValueSet> properties,
                     StyleRuleList child_rules)
    : StyleRuleBase(Type::kStyle),
      selectors_(std::move(selectors)),
      properties_(std::move(properties)),
      child_rules_(std::move(child_rules)) {
  CHECK(selectors_);
  CHECK(properties_);
}
StyleRule::~StyleRule() = default;

StyleRuleNestedDeclarations::StyleRuleNestedDeclarations(
    CssNestingType nesting_type,
    scoped_refptr<const StyleRule> style_rule)
    : StyleRuleBase(Type::kNestedDeclarations),
      nesting_type_(nesting_type),
      style_rule_(std::move(style_rule)) {
  CHECK(style_rule_);
}
StyleRuleNestedDeclarations::~StyleRuleNestedDeclarations() = default;

StyleRuleImport::Prelude::Prelude() = default;
StyleRuleImport::Prelude::Prelude(Prelude&&) = default;
StyleRuleImport::Prelude& StyleRuleImport::Prelude::operator=(Prelude&&) =
    default;
StyleRuleImport::Prelude::~Prelude() = default;

StyleRuleImport::StyleRuleImport(Prelude prelude)
    : StyleRuleBase(Type::kImport), prelude_(std::move(prelude)) {
  CHECK(prelude_.media_queries);
}
StyleRuleImport::~StyleRuleImport() = default;

StyleRuleNamespace::StyleRuleNamespace(std::optional<std::u16string> prefix,
                                       std::u16string uri)
    : StyleRuleBase(Type::kNamespace),
      prefix_(std::move(prefix)),
      uri_(std::move(uri)) {}
StyleRuleNamespace::~StyleRuleNamespace() = default;

StyleRuleLayerStatement::StyleRuleLayerStatement(
    std::vector<CssLayerName> names)
    : StyleRuleBase(Type::kLayerStatement), names_(std::move(names)) {}
StyleRuleLayerStatement::~StyleRuleLayerStatement() = default;

StyleRuleFontFace::StyleRuleFontFace(
    scoped_refptr<const CssPropertyValueSet> descriptors)
    : StyleRuleBase(Type::kFontFace), descriptors_(std::move(descriptors)) {
  CHECK(descriptors_);
}
StyleRuleFontFace::~StyleRuleFontFace() = default;

StyleRuleKeyframe::StyleRuleKeyframe(
    std::vector<CssKeyframeOffset> keys,
    scoped_refptr<const CssPropertyValueSet> properties)
    : StyleRuleBase(Type::kKeyframe),
      keys_(std::move(keys)),
      properties_(std::move(properties)) {
  CHECK(!keys_.empty());
  CHECK(properties_);
}
StyleRuleKeyframe::~StyleRuleKeyframe() = default;

StyleRuleKeyframes::StyleRuleKeyframes(
    std::u16string name,
    bool is_vendor_prefixed,
    std::vector<scoped_refptr<const StyleRuleKeyframe>> rules)
    : StyleRuleBase(Type::kKeyframes),
      name_(std::move(name)),
      is_vendor_prefixed_(is_vendor_prefixed),
      keyframes_(std::move(rules)) {}
StyleRuleKeyframes::~StyleRuleKeyframes() = default;

StyleRulePageMargin::StyleRulePageMargin(
    CssAtRuleId id,
    scoped_refptr<const CssPropertyValueSet> properties)
    : StyleRuleBase(Type::kPageMargin),
      id_(id),
      properties_(std::move(properties)) {
  CHECK(properties_);
}
StyleRulePageMargin::~StyleRulePageMargin() = default;

StyleRuleProperty::StyleRuleProperty(
    std::u16string name,
    scoped_refptr<const CssPropertyValueSet> descriptors,
    CssSyntaxDefinition syntax,
    bool inherits)
    : StyleRuleBase(Type::kProperty),
      name_(std::move(name)),
      descriptors_(std::move(descriptors)),
      syntax_(std::move(syntax)),
      inherits_(inherits) {
  CHECK(descriptors_);
}
StyleRuleProperty::~StyleRuleProperty() = default;

StyleRuleUnparsed::StyleRuleUnparsed(CssAtRuleId id)
    : StyleRuleBase(Type::kUnparsed), id_(id) {}
StyleRuleUnparsed::~StyleRuleUnparsed() = default;

StyleRuleGroup::StyleRuleGroup(Type type, StyleRuleList child_rules)
    : StyleRuleBase(type), child_rules_(std::move(child_rules)) {}
StyleRuleGroup::~StyleRuleGroup() = default;

StyleRuleMedia::StyleRuleMedia(
    std::unique_ptr<const MediaQuerySet> media_queries,
    StyleRuleList child_rules)
    : StyleRuleGroup(Type::kMedia, std::move(child_rules)),
      media_queries_(std::move(media_queries)) {
  CHECK(media_queries_);
}
StyleRuleMedia::~StyleRuleMedia() = default;

StyleRuleSupports::StyleRuleSupports(std::u16string condition_text,
                                     bool condition_is_supported,
                                     StyleRuleList child_rules)
    : StyleRuleGroup(Type::kSupports, std::move(child_rules)),
      condition_text_(std::move(condition_text)),
      condition_is_supported_(condition_is_supported) {}
StyleRuleSupports::~StyleRuleSupports() = default;

StyleRuleStartingStyle::StyleRuleStartingStyle(StyleRuleList child_rules)
    : StyleRuleGroup(Type::kStartingStyle, std::move(child_rules)) {}
StyleRuleStartingStyle::~StyleRuleStartingStyle() = default;

StyleRuleLayerBlock::StyleRuleLayerBlock(CssLayerName name,
                                         StyleRuleList child_rules)
    : StyleRuleGroup(Type::kLayerBlock, std::move(child_rules)),
      name_(std::move(name)) {}
StyleRuleLayerBlock::~StyleRuleLayerBlock() = default;

StyleRulePage::StyleRulePage(
    CssPageSelector selector,
    scoped_refptr<const CssPropertyValueSet> properties,
    StyleRuleList child_rules)
    : StyleRuleGroup(Type::kPage, std::move(child_rules)),
      selector_(std::move(selector)),
      properties_(std::move(properties)) {
  CHECK(properties_);
}
StyleRulePage::~StyleRulePage() = default;

}  // namespace mitto
