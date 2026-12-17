// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2008, 2012, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The rules of a style sheet as the parser makes them. A rule does not change
// once it is parsed, and is shared.
//
// Upstream: third_party/blink/renderer/core/css/style_rule.h
// Upstream: third_party/blink/renderer/core/css/style_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_position_try_rule.h
// Upstream: third_party/blink/renderer/core/css/css_position_try_rule.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_counter_style.h
// Upstream: third_party/blink/renderer/core/css/style_rule_font_feature_values.h
// Upstream: third_party/blink/renderer/core/css/style_rule_font_feature_values.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_font_palette_values.h
// Upstream: third_party/blink/renderer/core/css/style_rule_function_declarations.h
// Upstream: third_party/blink/renderer/core/css/style_rule_import.h
// Upstream: third_party/blink/renderer/core/css/style_rule_keyframe.h
// Upstream: third_party/blink/renderer/core/css/style_rule_namespace.h
// Upstream: third_party/blink/renderer/core/css/style_rule_nested_declarations.h
// Upstream: third_party/blink/renderer/core/css/style_rule_view_transition.h
// Upstream: third_party/blink/renderer/core/css/style_scope.h

#ifndef MITTO_CSS_STYLE_RULE_H_
#define MITTO_CSS_STYLE_RULE_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/container_query.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/media_query.h"

namespace mitto {

class StyleRuleBase;

using StyleRuleList = std::vector<scoped_refptr<const StyleRuleBase>>;

// The name of a cascade layer, split at its dots, or one empty part for an
// anonymous layer. Around it may be other layers, which it does not name.
using CssLayerName = std::vector<std::u16string>;

class StyleRuleBase : public base::RefCounted<StyleRuleBase> {
 public:
  // The order of the groups below matters to the Is() of their base classes.
  enum class Type : uint8_t {
    kStyle,
    kNestedDeclarations,
    kImport,
    kNamespace,
    kLayerStatement,
    kFontFace,
    kKeyframes,
    kKeyframe,
    kPageMargin,
    kProperty,
    kCounterStyle,
    kFontFeatureValues,
    kFontFeature,
    kFontPaletteValues,
    kViewTransition,
    kPositionTry,
    kFunctionDeclarations,

    // StyleRuleGroup.
    kMedia,
    kSupports,
    kStartingStyle,
    kLayerBlock,
    kPage,
    kContainer,
    kScope,
    kFunction,
  };

  StyleRuleBase(const StyleRuleBase&) = delete;
  StyleRuleBase& operator=(const StyleRuleBase&) = delete;

  Type type() const { return type_; }

 protected:
  friend class base::RefCounted<StyleRuleBase>;
  explicit StyleRuleBase(Type type);
  virtual ~StyleRuleBase();

 private:
  const Type type_;
};

// Whether a rule is a `T`, and the rule as one. Each class says what it takes
// in its Is().
template <typename T>
const T& To(const StyleRuleBase& rule) {
  CHECK(T::Is(rule));
  return static_cast<const T&>(rule);
}
template <typename T>
const T* DynamicTo(const scoped_refptr<const StyleRuleBase>& rule) {
  return rule && T::Is(*rule) ? static_cast<const T*>(rule.get()) : nullptr;
}

// A selector list and the declarations for what it matches:
// https://drafts.csswg.org/css-syntax/#style-rules
class StyleRule final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kStyle;
  }

  StyleRule(scoped_refptr<const CssSelectorList> selectors,
            scoped_refptr<const CssPropertyValueSet> properties,
            StyleRuleList child_rules = {});

  const scoped_refptr<const CssSelectorList>& Selectors() const {
    return selectors_;
  }
  const CssPropertyValueSet& Properties() const { return *properties_; }
  // https://drafts.csswg.org/css-nesting/
  const StyleRuleList& ChildRules() const { return child_rules_; }

 private:
  ~StyleRule() override;

  const scoped_refptr<const CssSelectorList> selectors_;
  const scoped_refptr<const CssPropertyValueSet> properties_;
  const StyleRuleList child_rules_;
};

// The declarations after a nested rule, or of a group rule in a style rule:
// https://drafts.csswg.org/css-nesting/#nested-declarations-rule
class StyleRuleNestedDeclarations final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kNestedDeclarations;
  }

  StyleRuleNestedDeclarations(CssNestingType nesting_type,
                              scoped_refptr<const StyleRule> style_rule);

  // In what they are nested.
  CssNestingType NestingType() const { return nesting_type_; }
  // The rule they act as: one with the selectors of the rule around them.
  const StyleRule& InnerStyleRule() const { return *style_rule_; }

 private:
  ~StyleRuleNestedDeclarations() override;

  const CssNestingType nesting_type_;
  const scoped_refptr<const StyleRule> style_rule_;
};

// https://drafts.csswg.org/css-cascade-5/#at-import
class StyleRuleImport final : public StyleRuleBase {
 public:
  struct Prelude {
    Prelude();
    Prelude(Prelude&&);
    Prelude& operator=(Prelude&&);
    ~Prelude();

    std::u16string href;
    CssUrlRequestModifiers modifiers;
    // Empty for an import in no layer.
    CssLayerName layer;
    // What is in the parentheses of supports(), and whether it is true.
    std::optional<std::u16string> supports_text;
    bool is_supported = true;
    // Never null.
    std::unique_ptr<const MediaQuerySet> media_queries;
  };

  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kImport;
  }

  explicit StyleRuleImport(Prelude prelude);

  const std::u16string& Href() const { return prelude_.href; }
  const CssUrlRequestModifiers& Modifiers() const { return prelude_.modifiers; }
  const CssLayerName& LayerName() const { return prelude_.layer; }
  const std::optional<std::u16string>& SupportsText() const {
    return prelude_.supports_text;
  }
  bool IsSupported() const { return prelude_.is_supported; }
  const MediaQuerySet& MediaQueries() const { return *prelude_.media_queries; }

 private:
  ~StyleRuleImport() override;

  const Prelude prelude_;
};

// https://drafts.csswg.org/css-namespaces/#declaration
class StyleRuleNamespace final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kNamespace;
  }

  StyleRuleNamespace(std::optional<std::u16string> prefix, std::u16string uri);

  // Nullopt for the default namespace.
  const std::optional<std::u16string>& Prefix() const { return prefix_; }
  const std::u16string& Uri() const { return uri_; }

 private:
  ~StyleRuleNamespace() override;

  const std::optional<std::u16string> prefix_;
  const std::u16string uri_;
};

// https://drafts.csswg.org/css-cascade-5/#layer-empty
class StyleRuleLayerStatement final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kLayerStatement;
  }

  explicit StyleRuleLayerStatement(std::vector<CssLayerName> names);

  const std::vector<CssLayerName>& Names() const { return names_; }

 private:
  ~StyleRuleLayerStatement() override;

  const std::vector<CssLayerName> names_;
};

// https://drafts.csswg.org/css-fonts/#font-face-rule
class StyleRuleFontFace final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFontFace;
  }

  explicit StyleRuleFontFace(
      scoped_refptr<const CssPropertyValueSet> descriptors);

  // Its descriptors, as the properties of the same names.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }

 private:
  ~StyleRuleFontFace() override;

  const scoped_refptr<const CssPropertyValueSet> descriptors_;
};

// One selector of a keyframe: a part of the animation, or of a range of a view
// timeline. https://drafts.csswg.org/css-animations-2/#keyframe-selectors
struct CssKeyframeOffset {
  bool operator==(const CssKeyframeOffset&) const = default;

  // The range's name, such as kEntry, or kInvalid for the whole animation.
  CssValueId range = CssValueId::kInvalid;
  // From 0 to 1, but in a range it may be any number.
  double fraction = 0;
};

// One rule in @keyframes.
class StyleRuleKeyframe final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kKeyframe;
  }

  // `keys` is not empty.
  StyleRuleKeyframe(std::vector<CssKeyframeOffset> keys,
                    scoped_refptr<const CssPropertyValueSet> properties);

  const std::vector<CssKeyframeOffset>& Keys() const { return keys_; }
  const CssPropertyValueSet& Properties() const { return *properties_; }

 private:
  ~StyleRuleKeyframe() override;

  const std::vector<CssKeyframeOffset> keys_;
  const scoped_refptr<const CssPropertyValueSet> properties_;
};

// https://drafts.csswg.org/css-animations/#keyframes
class StyleRuleKeyframes final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kKeyframes;
  }

  StyleRuleKeyframes(std::u16string name,
                     bool is_vendor_prefixed,
                     std::vector<scoped_refptr<const StyleRuleKeyframe>> rules);

  const std::u16string& Name() const { return name_; }
  // Whether it was written as @-webkit-keyframes.
  bool IsVendorPrefixed() const { return is_vendor_prefixed_; }
  const std::vector<scoped_refptr<const StyleRuleKeyframe>>& Keyframes() const {
    return keyframes_;
  }

 private:
  ~StyleRuleKeyframes() override;

  const std::u16string name_;
  const bool is_vendor_prefixed_;
  const std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes_;
};

// A margin box in @page, such as @top-left:
// https://drafts.csswg.org/css-page-3/#margin-at-rules
class StyleRulePageMargin final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kPageMargin;
  }

  StyleRulePageMargin(CssAtRuleId id,
                      scoped_refptr<const CssPropertyValueSet> properties);

  // Which margin.
  CssAtRuleId Id() const { return id_; }
  const CssPropertyValueSet& Properties() const { return *properties_; }

 private:
  ~StyleRulePageMargin() override;

  const CssAtRuleId id_;
  const scoped_refptr<const CssPropertyValueSet> properties_;
};

// https://drafts.css-houdini.org/css-properties-values-api-1/#at-property-rule
class StyleRuleProperty final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kProperty;
  }

  StyleRuleProperty(std::u16string name,
                    scoped_refptr<const CssPropertyValueSet> descriptors,
                    CssSyntaxDefinition syntax,
                    bool inherits);

  const std::u16string& Name() const { return name_; }
  // Its descriptors, as the properties of the same names.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }
  // What its syntax and inherits descriptors say.
  const CssSyntaxDefinition& Syntax() const { return syntax_; }
  bool Inherits() const { return inherits_; }

 private:
  ~StyleRuleProperty() override;

  const std::u16string name_;
  const scoped_refptr<const CssPropertyValueSet> descriptors_;
  const CssSyntaxDefinition syntax_;
  const bool inherits_;
};

// https://drafts.csswg.org/css-counter-styles/#the-counter-style-rule
class StyleRuleCounterStyle final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kCounterStyle;
  }

  StyleRuleCounterStyle(std::u16string name,
                        scoped_refptr<const CssPropertyValueSet> descriptors);

  const std::u16string& Name() const { return name_; }
  // Its descriptors, as the properties of the same names.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }

 private:
  ~StyleRuleCounterStyle() override;

  const std::u16string name_;
  const scoped_refptr<const CssPropertyValueSet> descriptors_;
};

// Which features of a font a block of @font-feature-values names.
enum class CssFontFeatureType {
  kStylistic,
  kStyleset,
  kCharacterVariant,
  kSwash,
  kOrnaments,
  kAnnotation,
};

// A name for the indexes of a font's features.
struct CssFontFeatureAlias {
  CssFontFeatureAlias(std::u16string name, std::vector<uint32_t> indexes);
  CssFontFeatureAlias(const CssFontFeatureAlias&);
  CssFontFeatureAlias& operator=(const CssFontFeatureAlias&);
  CssFontFeatureAlias(CssFontFeatureAlias&&);
  CssFontFeatureAlias& operator=(CssFontFeatureAlias&&);
  ~CssFontFeatureAlias();

  std::u16string name;
  std::vector<uint32_t> indexes;
};
using CssFontFeatureAliases = std::vector<CssFontFeatureAlias>;

// One block in @font-feature-values, such as @styleset:
// https://drafts.csswg.org/css-fonts/#font-feature-values-syntax
class StyleRuleFontFeature final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFontFeature;
  }

  StyleRuleFontFeature(CssFontFeatureType feature_type,
                       CssFontFeatureAliases aliases);

  CssFontFeatureType FeatureType() const { return feature_type_; }
  // As written: a name may be there more than once.
  const CssFontFeatureAliases& Aliases() const { return aliases_; }

 private:
  ~StyleRuleFontFeature() override;

  const CssFontFeatureType feature_type_;
  const CssFontFeatureAliases aliases_;
};

// https://drafts.csswg.org/css-fonts/#font-feature-values
class StyleRuleFontFeatureValues final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFontFeatureValues;
  }

  StyleRuleFontFeatureValues(
      std::vector<std::u16string> families,
      const std::vector<scoped_refptr<const StyleRuleFontFeature>>& features);

  const std::vector<std::u16string>& Families() const { return families_; }
  // What all the blocks of the type say, with each name once, where it first
  // was, and the indexes that it had last. Blink's order is that of its hash
  // table.
  const CssFontFeatureAliases& Aliases(CssFontFeatureType type) const;

 private:
  ~StyleRuleFontFeatureValues() override;

  const std::vector<std::u16string> families_;
  std::map<CssFontFeatureType, CssFontFeatureAliases> aliases_;
};

// https://drafts.csswg.org/css-fonts/#font-palette-values
class StyleRuleFontPaletteValues final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFontPaletteValues;
  }

  StyleRuleFontPaletteValues(
      std::u16string name,
      scoped_refptr<const CssPropertyValueSet> descriptors);

  const std::u16string& Name() const { return name_; }
  // Its descriptors, as the properties of the same names.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }

 private:
  ~StyleRuleFontPaletteValues() override;

  const std::u16string name_;
  const scoped_refptr<const CssPropertyValueSet> descriptors_;
};

// https://drafts.csswg.org/css-view-transitions-2/#view-transition-atrule
class StyleRuleViewTransition final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kViewTransition;
  }

  explicit StyleRuleViewTransition(
      scoped_refptr<const CssPropertyValueSet> descriptors);

  // Its descriptors, as the properties of the same names.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }

 private:
  ~StyleRuleViewTransition() override;

  const scoped_refptr<const CssPropertyValueSet> descriptors_;
};

// https://drafts.csswg.org/css-anchor-position-1/#fallback-rule
class StyleRulePositionTry final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kPositionTry;
  }

  StyleRulePositionTry(std::u16string name,
                       scoped_refptr<const CssPropertyValueSet> properties);

  const std::u16string& Name() const { return name_; }
  const CssPropertyValueSet& Properties() const { return *properties_; }

 private:
  ~StyleRulePositionTry() override;

  const std::u16string name_;
  const scoped_refptr<const CssPropertyValueSet> properties_;
};

// The declarations of @function, or of a group rule in it, up to the next rule:
// https://drafts.csswg.org/css-mixins-1/#cssfunctiondeclarations
class StyleRuleFunctionDeclarations final : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFunctionDeclarations;
  }

  explicit StyleRuleFunctionDeclarations(
      scoped_refptr<const CssPropertyValueSet> descriptors);

  // Its custom properties and the result descriptor.
  const CssPropertyValueSet& Descriptors() const { return *descriptors_; }

 private:
  ~StyleRuleFunctionDeclarations() override;

  const scoped_refptr<const CssPropertyValueSet> descriptors_;
};

// A rule that holds others.
class StyleRuleGroup : public StyleRuleBase {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() >= Type::kMedia;
  }

  const StyleRuleList& ChildRules() const { return child_rules_; }

 protected:
  StyleRuleGroup(Type type, StyleRuleList child_rules);
  ~StyleRuleGroup() override;

 private:
  const StyleRuleList child_rules_;
};

// https://drafts.csswg.org/css-conditional-3/#at-media
class StyleRuleMedia final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kMedia;
  }

  StyleRuleMedia(std::unique_ptr<const MediaQuerySet> media_queries,
                 StyleRuleList child_rules);

  const MediaQuerySet& MediaQueries() const { return *media_queries_; }

 private:
  ~StyleRuleMedia() override;

  const std::unique_ptr<const MediaQuerySet> media_queries_;
};

// https://drafts.csswg.org/css-conditional-3/#at-supports
class StyleRuleSupports final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kSupports;
  }

  StyleRuleSupports(std::u16string condition_text,
                    bool condition_is_supported,
                    StyleRuleList child_rules);

  // As written, but with each run of white space as one space.
  const std::u16string& ConditionText() const { return condition_text_; }
  bool ConditionIsSupported() const { return condition_is_supported_; }

 private:
  ~StyleRuleSupports() override;

  const std::u16string condition_text_;
  const bool condition_is_supported_;
};

// https://drafts.csswg.org/css-transitions-2/#defining-before-change-style
class StyleRuleStartingStyle final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kStartingStyle;
  }

  explicit StyleRuleStartingStyle(StyleRuleList child_rules);

 private:
  ~StyleRuleStartingStyle() override;
};

// https://drafts.csswg.org/css-cascade-5/#layer-block
class StyleRuleLayerBlock final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kLayerBlock;
  }

  StyleRuleLayerBlock(CssLayerName name, StyleRuleList child_rules);

  const CssLayerName& Name() const { return name_; }

 private:
  ~StyleRuleLayerBlock() override;

  const CssLayerName name_;
};

// Which pages a page rule is for:
// https://drafts.csswg.org/css-page-3/#page-selectors
struct CssPageSelector {
  // The page type, or nullopt for any.
  std::optional<std::u16string> page_type;
  // kFirstPage, kLeftPage or kRightPage, or kUnknown for none.
  CssPseudoType pseudo_type = CssPseudoType::kUnknown;
};

// https://drafts.csswg.org/css-page-3/#at-page-rule
// Its child rules are those of its margins.
class StyleRulePage final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kPage;
  }

  StyleRulePage(CssPageSelector selector,
                scoped_refptr<const CssPropertyValueSet> properties,
                StyleRuleList child_rules);

  const CssPageSelector& Selector() const { return selector_; }
  const CssPropertyValueSet& Properties() const { return *properties_; }

 private:
  ~StyleRulePage() override;

  const CssPageSelector selector_;
  const scoped_refptr<const CssPropertyValueSet> properties_;
};

// https://drafts.csswg.org/css-conditional-5/#container-rule
class StyleRuleContainer final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kContainer;
  }

  StyleRuleContainer(scoped_refptr<const ContainerQuerySet> queries,
                     StyleRuleList child_rules);

  const ContainerQuerySet& ContainerQueries() const { return *queries_; }

 private:
  ~StyleRuleContainer() override;

  const scoped_refptr<const ContainerQuerySet> queries_;
};

// https://drafts.csswg.org/css-cascade-6/#scope-atrule
class StyleRuleScope final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kScope;
  }

  StyleRuleScope(scoped_refptr<const CssSelectorList> start,
                 scoped_refptr<const CssSelectorList> limit,
                 StyleRuleList child_rules);

  // What the scopes' roots match, or null for the parent of the element that
  // the style sheet is of.
  const CssSelectorList* Start() const { return start_.get(); }
  // What ends them, or null.
  const CssSelectorList* Limit() const { return limit_.get(); }

 private:
  ~StyleRuleScope() override;

  const scoped_refptr<const CssSelectorList> start_;
  const scoped_refptr<const CssSelectorList> limit_;
};

// A parameter of @function.
struct CssFunctionParameter {
  CssFunctionParameter(std::u16string name,
                       CssSyntaxDefinition type,
                       scoped_refptr<const CssVariableData> default_value);
  CssFunctionParameter(const CssFunctionParameter&);
  CssFunctionParameter& operator=(const CssFunctionParameter&);
  CssFunctionParameter(CssFunctionParameter&&);
  CssFunctionParameter& operator=(CssFunctionParameter&&);
  ~CssFunctionParameter();

  std::u16string name;
  CssSyntaxDefinition type;
  // Null for none.
  scoped_refptr<const CssVariableData> default_value;
};

// https://drafts.csswg.org/css-mixins-1/#function-rule
// Its child rules are StyleRuleFunctionDeclarations and conditional group
// rules.
class StyleRuleFunction final : public StyleRuleGroup {
 public:
  static bool Is(const StyleRuleBase& rule) {
    return rule.type() == Type::kFunction;
  }

  StyleRuleFunction(std::u16string name,
                    std::vector<CssFunctionParameter> parameters,
                    CssSyntaxDefinition return_type,
                    StyleRuleList child_rules);

  const std::u16string& Name() const { return name_; }
  const std::vector<CssFunctionParameter>& Parameters() const {
    return parameters_;
  }
  const CssSyntaxDefinition& ReturnType() const { return return_type_; }

 private:
  ~StyleRuleFunction() override;

  const std::u16string name_;
  const std::vector<CssFunctionParameter> parameters_;
  const CssSyntaxDefinition return_type_;
};

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_RULE_H_
