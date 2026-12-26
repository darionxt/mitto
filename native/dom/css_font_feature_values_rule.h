// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_font_feature_values_rule.h
// Upstream: third_party/blink/renderer/core/css/css_font_feature_values_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_font_feature_values_map.h
// Upstream: third_party/blink/renderer/core/css/css_font_feature_values_map.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_font_feature_values.cc

#ifndef MITTO_DOM_CSS_FONT_FEATURE_VALUES_RULE_H_
#define MITTO_DOM_CSS_FONT_FEATURE_VALUES_RULE_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string>
#include <variant>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class PairIterationSource;
}  // namespace bindings

class CSSFontFeatureValuesMap;

// https://drafts.csswg.org/css-fonts/#cssfontfeaturevaluesrule
class CSSFontFeatureValuesRule final : public CSSRule {
 public:
  explicit CSSFontFeatureValuesRule(scoped_refptr<const StyleRuleBase> rule);
  ~CSSFontFeatureValuesRule() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Each map is the same object on each read.
  std::u16string FontFamily() const;
  void SetFontFamily(const std::u16string& text);
  CSSFontFeatureValuesMap* Annotation() {
    return MapOf(CssFontFeatureType::kAnnotation);
  }
  CSSFontFeatureValuesMap* Ornaments() {
    return MapOf(CssFontFeatureType::kOrnaments);
  }
  CSSFontFeatureValuesMap* Stylistic() {
    return MapOf(CssFontFeatureType::kStylistic);
  }
  CSSFontFeatureValuesMap* Swash() {
    return MapOf(CssFontFeatureType::kSwash);
  }
  CSSFontFeatureValuesMap* CharacterVariant() {
    return MapOf(CssFontFeatureType::kCharacterVariant);
  }
  CSSFontFeatureValuesMap* Styleset() {
    return MapOf(CssFontFeatureType::kStyleset);
  }

  // CSSRule:
  std::u16string CssText() const override;

  const CssFontFeatureAliases& Aliases(CssFontFeatureType type) const;
  void SetAliases(CssFontFeatureType type, CssFontFeatureAliases aliases);

 private:
  CSSFontFeatureValuesMap* MapOf(CssFontFeatureType type);

  static constexpr size_t kTypeCount =
      static_cast<size_t>(CssFontFeatureType::kAnnotation) + 1;

  // By type, each null until it is first read.
  std::array<cppgc::Member<CSSFontFeatureValuesMap>, kTypeCount> maps_;
};

// The names that a rule gives the indexes of one type of feature:
// https://drafts.csswg.org/css-fonts/#cssfontfeaturevaluesmap
class CSSFontFeatureValuesMap final : public bindings::ScriptWrappable {
 public:
  CSSFontFeatureValuesMap(CSSFontFeatureValuesRule& rule,
                          CssFontFeatureType type);
  ~CSSFontFeatureValuesMap() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its own set(), and its maplike's.
  void Set(const std::u16string& name,
           const std::variant<uint32_t, std::vector<uint32_t>>& indexes);
  size_t size() const;
  bool GetMapEntry(const std::u16string& key,
                   std::vector<v8::Local<v8::Value>>& value) const;
  bool Has(const std::u16string& key) const;
  bool DeleteForBinding(const std::u16string& key);
  void ClearForBinding();
  // Of what the map has now: as in Blink, a later change is not seen.
  bindings::PairIterationSource* CreateIterationSource() const;

 private:
  const CssFontFeatureAliases& Aliases() const;

  const cppgc::Member<CSSFontFeatureValuesRule> rule_;
  const CssFontFeatureType type_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_FONT_FEATURE_VALUES_RULE_H_
