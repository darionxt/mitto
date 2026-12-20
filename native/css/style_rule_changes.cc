// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
//               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
//               2001-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Smith (catfish.man@gmail.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2010 Daniel Bates (dbates@intudata.com)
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
// Copyright (C) 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/style_rule_changes.h"

#include <utility>

#include "base/check.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto {

namespace {

// CSSSelectorList::Renest(): `selectors` with `new_parent` wherever its &, in
// parentheses too, means `old_parent`. Returns `selectors` itself if none does.
scoped_refptr<const CssSelectorList> Renest(
    const scoped_refptr<const CssSelectorList>& selectors,
    const CssSelectorList& old_parent,
    const scoped_refptr<const CssSelectorList>& new_parent) {
  std::vector<CssComplexSelector> complexes = selectors->complexes;
  bool changed = false;
  for (CssComplexSelector& complex : complexes) {
    for (CssCompoundSelector& compound : complex.compounds) {
      for (CssSimpleSelector& simple : compound.simples) {
        if (!simple.selector_list) {
          continue;
        }
        scoped_refptr<const CssSelectorList> list =
            simple.pseudo_type != CssPseudoType::kParent
                ? Renest(simple.selector_list, old_parent, new_parent)
            : simple.selector_list == &old_parent ? new_parent
                                                  : simple.selector_list;
        if (list != simple.selector_list) {
          simple.selector_list = std::move(list);
          changed = true;
        }
      }
    }
  }
  if (!changed) {
    return selectors;
  }
  return base::MakeRefCounted<CssSelectorList>(std::move(complexes));
}

// StyleRuleBase::Clone() for a rule in a style rule whose selectors were
// `old_parent` and are `new_parent`.
scoped_refptr<const StyleRuleBase> Renest(
    const scoped_refptr<const StyleRuleBase>& rule,
    const CssSelectorList& old_parent,
    const scoped_refptr<const CssSelectorList>& new_parent) {
  if (const auto* style_rule = DynamicTo<StyleRule>(rule)) {
    scoped_refptr<const CssSelectorList> selectors =
        Renest(style_rule->Selectors(), old_parent, new_parent);
    return selectors == style_rule->Selectors()
               ? rule
               : WithSelectors(*style_rule, std::move(selectors));
  }
  if (const auto* declarations = DynamicTo<StyleRuleNestedDeclarations>(rule)) {
    const StyleRule& inner = declarations->InnerStyleRule();
    // Those in @scope have selectors of their own.
    if (inner.Selectors() != &old_parent) {
      return rule;
    }
    return base::MakeRefCounted<StyleRuleNestedDeclarations>(
        declarations->NestingType(),
        base::MakeRefCounted<StyleRule>(
            new_parent, base::WrapRefCounted(&inner.Properties())));
  }
  if (const auto* scope = DynamicTo<StyleRuleScope>(rule)) {
    // The & of its limit and of the rules in it is the scope's root.
    if (!scope->Start()) {
      return rule;
    }
    const scoped_refptr<const CssSelectorList> start =
        base::WrapRefCounted(scope->Start());
    scoped_refptr<const CssSelectorList> new_start =
        Renest(start, old_parent, new_parent);
    return new_start == start
               ? rule
               : base::MakeRefCounted<StyleRuleScope>(
                     std::move(new_start), base::WrapRefCounted(scope->Limit()),
                     scope->ChildRules());
  }
  StyleRuleList child_rules = ChildRulesOf(*rule);
  if (child_rules.empty()) {
    return rule;
  }
  for (scoped_refptr<const StyleRuleBase>& child_rule : child_rules) {
    child_rule = Renest(child_rule, old_parent, new_parent);
  }
  return WithChildRules(*rule, std::move(child_rules));
}

// The keyword of a system descriptor, which names its algorithm, or
// CssValueId::kSymbolic for none.
CssValueId CounterStyleSystem(const CssValue* system) {
  if (!system) {
    return CssValueId::kSymbolic;
  }
  // "fixed" and "extends" have a value after them.
  return CssValuePair::Is(*system)
             ? To<CssIdentifierValue>(To<CssValuePair>(*system).First())
                   .value_id()
             : To<CssIdentifierValue>(*system).value_id();
}

// StyleRuleCounterStyle::HasValidSymbols():
// https://drafts.csswg.org/css-counter-styles-3/#counter-style-symbols
bool HasValidSymbols(const CssValue* system,
                     const CssValue* symbols,
                     const CssValue* additive_symbols) {
  const size_t symbol_count =
      symbols ? To<CssValueList>(*symbols).values().size() : 0;
  switch (CounterStyleSystem(system)) {
    case CssValueId::kCyclic:
    case CssValueId::kFixed:
    case CssValueId::kSymbolic:
      return symbol_count > 0;
    case CssValueId::kAlphabetic:
    case CssValueId::kNumeric:
      return symbol_count > 1;
    case CssValueId::kAdditive:
      return additive_symbols &&
             !To<CssValueList>(*additive_symbols).values().empty();
    case CssValueId::kExtends:
      return !symbols && !additive_symbols;
    default:
      // Those of Chrome's own styles.
      return true;
  }
}

}  // namespace

const StyleRuleList& ChildRulesOf(const StyleRuleBase& rule) {
  if (StyleRule::Is(rule)) {
    return To<StyleRule>(rule).ChildRules();
  }
  if (StyleRuleGroup::Is(rule)) {
    return To<StyleRuleGroup>(rule).ChildRules();
  }
  static const base::NoDestructor<StyleRuleList> kNone;
  return *kNone;
}

scoped_refptr<const StyleRuleBase> WithChildRules(const StyleRuleBase& rule,
                                                  StyleRuleList child_rules) {
  switch (rule.type()) {
    case StyleRuleBase::Type::kStyle: {
      const auto& style_rule = To<StyleRule>(rule);
      return base::MakeRefCounted<StyleRule>(
          style_rule.Selectors(),
          base::WrapRefCounted(&style_rule.Properties()),
          std::move(child_rules));
    }
    case StyleRuleBase::Type::kMedia:
      // Its queries are the same objects in another set.
      return base::MakeRefCounted<StyleRuleMedia>(
          std::make_unique<MediaQuerySet>(
              To<StyleRuleMedia>(rule).MediaQueries().Queries()),
          std::move(child_rules));
    case StyleRuleBase::Type::kSupports: {
      const auto& supports = To<StyleRuleSupports>(rule);
      return base::MakeRefCounted<StyleRuleSupports>(
          supports.ConditionText(), supports.ConditionIsSupported(),
          std::move(child_rules));
    }
    case StyleRuleBase::Type::kStartingStyle:
      return base::MakeRefCounted<StyleRuleStartingStyle>(
          std::move(child_rules));
    case StyleRuleBase::Type::kLayerBlock:
      return base::MakeRefCounted<StyleRuleLayerBlock>(
          To<StyleRuleLayerBlock>(rule).Name(), std::move(child_rules));
    case StyleRuleBase::Type::kContainer:
      return base::MakeRefCounted<StyleRuleContainer>(
          base::WrapRefCounted(
              &To<StyleRuleContainer>(rule).ContainerQueries()),
          std::move(child_rules));
    case StyleRuleBase::Type::kScope: {
      const auto& scope = To<StyleRuleScope>(rule);
      return base::MakeRefCounted<StyleRuleScope>(
          base::WrapRefCounted(scope.Start()),
          base::WrapRefCounted(scope.Limit()), std::move(child_rules));
    }
    case StyleRuleBase::Type::kFunction: {
      const auto& function = To<StyleRuleFunction>(rule);
      return base::MakeRefCounted<StyleRuleFunction>(
          function.Name(), function.Parameters(), function.ReturnType(),
          std::move(child_rules));
    }
    case StyleRuleBase::Type::kPage: {
      const auto& page = To<StyleRulePage>(rule);
      return base::MakeRefCounted<StyleRulePage>(
          page.Selector(), base::WrapRefCounted(&page.Properties()),
          std::move(child_rules));
    }
    default:
      CHECK(!StyleRuleGroup::Is(rule));
      return base::WrapRefCounted(&rule);
  }
}

const CssPropertyValueSet& DeclarationsOf(const StyleRuleBase& rule) {
  switch (rule.type()) {
    case StyleRuleBase::Type::kStyle:
      return To<StyleRule>(rule).Properties();
    case StyleRuleBase::Type::kNestedDeclarations:
      return To<StyleRuleNestedDeclarations>(rule)
          .InnerStyleRule()
          .Properties();
    case StyleRuleBase::Type::kFontFace:
      return To<StyleRuleFontFace>(rule).Descriptors();
    case StyleRuleBase::Type::kKeyframe:
      return To<StyleRuleKeyframe>(rule).Properties();
    case StyleRuleBase::Type::kPage:
      return To<StyleRulePage>(rule).Properties();
    case StyleRuleBase::Type::kPageMargin:
      return To<StyleRulePageMargin>(rule).Properties();
    case StyleRuleBase::Type::kPositionTry:
      return To<StyleRulePositionTry>(rule).Properties();
    case StyleRuleBase::Type::kFunctionDeclarations:
      return To<StyleRuleFunctionDeclarations>(rule).Descriptors();
    default:
      NOTREACHED();
  }
}

scoped_refptr<const StyleRuleBase> WithDeclarations(
    const StyleRuleBase& rule,
    scoped_refptr<const CssPropertyValueSet> declarations) {
  switch (rule.type()) {
    case StyleRuleBase::Type::kStyle: {
      const auto& style_rule = To<StyleRule>(rule);
      return base::MakeRefCounted<StyleRule>(style_rule.Selectors(),
                                             std::move(declarations),
                                             style_rule.ChildRules());
    }
    case StyleRuleBase::Type::kNestedDeclarations: {
      const auto& nested = To<StyleRuleNestedDeclarations>(rule);
      return base::MakeRefCounted<StyleRuleNestedDeclarations>(
          nested.NestingType(),
          base::MakeRefCounted<StyleRule>(nested.InnerStyleRule().Selectors(),
                                          std::move(declarations)));
    }
    case StyleRuleBase::Type::kFontFace:
      return base::MakeRefCounted<StyleRuleFontFace>(std::move(declarations));
    case StyleRuleBase::Type::kKeyframe:
      return base::MakeRefCounted<StyleRuleKeyframe>(
          To<StyleRuleKeyframe>(rule).Keys(), std::move(declarations));
    case StyleRuleBase::Type::kPage: {
      const auto& page = To<StyleRulePage>(rule);
      return base::MakeRefCounted<StyleRulePage>(
          page.Selector(), std::move(declarations), page.ChildRules());
    }
    case StyleRuleBase::Type::kPageMargin:
      return base::MakeRefCounted<StyleRulePageMargin>(
          To<StyleRulePageMargin>(rule).Id(), std::move(declarations));
    case StyleRuleBase::Type::kPositionTry:
      return base::MakeRefCounted<StyleRulePositionTry>(
          To<StyleRulePositionTry>(rule).Name(), std::move(declarations));
    case StyleRuleBase::Type::kFunctionDeclarations:
      return base::MakeRefCounted<StyleRuleFunctionDeclarations>(
          std::move(declarations));
    default:
      NOTREACHED();
  }
}

scoped_refptr<const StyleRule> WithSelectors(
    const StyleRule& rule,
    scoped_refptr<const CssSelectorList> selectors) {
  StyleRuleList child_rules = rule.ChildRules();
  for (scoped_refptr<const StyleRuleBase>& child_rule : child_rules) {
    child_rule = Renest(child_rule, *rule.Selectors(), selectors);
  }
  return base::MakeRefCounted<StyleRule>(
      std::move(selectors), base::WrapRefCounted(&rule.Properties()),
      std::move(child_rules));
}

scoped_refptr<const StyleRuleImport> WithMediaQueries(
    const StyleRuleImport& rule,
    std::unique_ptr<const MediaQuerySet> media_queries) {
  StyleRuleImport::Prelude prelude;
  prelude.href = rule.Href();
  prelude.modifiers = rule.Modifiers();
  prelude.layer = rule.LayerName();
  prelude.supports_text = rule.SupportsText();
  prelude.is_supported = rule.IsSupported();
  prelude.media_queries = std::move(media_queries);
  return base::MakeRefCounted<StyleRuleImport>(std::move(prelude));
}

scoped_refptr<const StyleRuleMedia> WithMediaQueries(
    const StyleRuleMedia& rule,
    std::unique_ptr<const MediaQuerySet> media_queries) {
  return base::MakeRefCounted<StyleRuleMedia>(std::move(media_queries),
                                              rule.ChildRules());
}

scoped_refptr<const StyleRulePage> WithSelector(const StyleRulePage& rule,
                                                CssPageSelector selector) {
  return base::MakeRefCounted<StyleRulePage>(
      std::move(selector), base::WrapRefCounted(&rule.Properties()),
      rule.ChildRules());
}

scoped_refptr<const StyleRuleKeyframe> WithKeys(
    const StyleRuleKeyframe& rule,
    std::vector<CssKeyframeOffset> keys) {
  return base::MakeRefCounted<StyleRuleKeyframe>(
      std::move(keys), base::WrapRefCounted(&rule.Properties()));
}

scoped_refptr<const StyleRuleKeyframes> WithName(const StyleRuleKeyframes& rule,
                                                 std::u16string name) {
  return base::MakeRefCounted<StyleRuleKeyframes>(
      std::move(name), rule.IsVendorPrefixed(), rule.Keyframes());
}

scoped_refptr<const StyleRuleKeyframes> WithKeyframes(
    const StyleRuleKeyframes& rule,
    std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes) {
  return base::MakeRefCounted<StyleRuleKeyframes>(
      rule.Name(), rule.IsVendorPrefixed(), std::move(keyframes));
}

scoped_refptr<const StyleRuleCounterStyle> WithName(
    const StyleRuleCounterStyle& rule,
    std::u16string name) {
  return base::MakeRefCounted<StyleRuleCounterStyle>(
      std::move(name), base::WrapRefCounted(&rule.Descriptors()));
}

scoped_refptr<const StyleRuleCounterStyle> WithDescriptor(
    const StyleRuleCounterStyle& rule,
    CssPropertyId id,
    scoped_refptr<const CssValue> value) {
  const auto descriptor = [&rule](CssPropertyId id) {
    return rule.Descriptors().GetPropertyCssValue(CssPropertyName(id));
  };
  // StyleRuleCounterStyle::NewValueInvalidOrEqual().
  if (const CssValue* const old_value = descriptor(id);
      old_value && *old_value == *value) {
    return nullptr;
  }
  const CssValue* const system = descriptor(CssPropertyId::kSystem);
  bool is_valid = true;
  if (id == CssPropertyId::kSystem) {
    is_valid = CounterStyleSystem(system) == CounterStyleSystem(value.get());
  } else if (id == CssPropertyId::kSymbols) {
    is_valid = HasValidSymbols(system, value.get(),
                               descriptor(CssPropertyId::kAdditiveSymbols));
  } else if (id == CssPropertyId::kAdditiveSymbols) {
    is_valid = HasValidSymbols(system, descriptor(CssPropertyId::kSymbols),
                               value.get());
  }
  if (!is_valid) {
    return nullptr;
  }
  const scoped_refptr<MutableCssPropertyValueSet> descriptors =
      rule.Descriptors().MutableCopy();
  descriptors->SetLonghandProperty(CssPropertyValue(
      CssPropertyName(id), std::move(value), /*important=*/false));
  return base::MakeRefCounted<StyleRuleCounterStyle>(rule.Name(), descriptors);
}

scoped_refptr<const StyleRuleFontFeatureValues> WithFamilies(
    const StyleRuleFontFeatureValues& rule,
    std::vector<std::u16string> families) {
  return base::MakeRefCounted<StyleRuleFontFeatureValues>(std::move(families),
                                                          rule.Aliases());
}

scoped_refptr<const StyleRuleFontFeatureValues> WithAliases(
    const StyleRuleFontFeatureValues& rule,
    CssFontFeatureType type,
    CssFontFeatureAliases aliases) {
  CssFontFeatureAliasesByType all = rule.Aliases();
  all[type] =
      base::MakeRefCounted<base::RefCountedData<CssFontFeatureAliases>>(
          std::move(aliases));
  return base::MakeRefCounted<StyleRuleFontFeatureValues>(rule.Families(),
                                                          std::move(all));
}

}  // namespace mitto
