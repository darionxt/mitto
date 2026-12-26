// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_font_feature_values_rule.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_font_feature_values_map.h"
#include "mitto/bindings/v8_css_font_feature_values_rule.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/xpath_util.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// The text of @font-feature-values' prelude.
std::u16string FamiliesText(const std::vector<std::u16string>& families) {
  std::u16string text;
  for (const std::u16string& family : families) {
    base::StrAppend(
        &text, {text.empty() ? u"" : u", ",
                base::MakeRefCounted<CssFontFamilyValue>(family)->CssText()});
  }
  return text;
}

// StringView::StripWhiteSpace().
std::u16string_view StripWhiteSpace(std::u16string_view text) {
  while (!text.empty() && xpath::IsSpaceOrNewline(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && xpath::IsSpaceOrNewline(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

std::vector<v8::Local<v8::Value>> IndexesToV8(
    v8::Isolate* isolate,
    const std::vector<uint32_t>& indexes) {
  std::vector<v8::Local<v8::Value>> values;
  values.reserve(indexes.size());
  for (const uint32_t index : indexes) {
    values.push_back(v8::Integer::NewFromUnsigned(isolate, index));
  }
  return values;
}

class IterationSource final : public bindings::PairIterationSource {
 public:
  IterationSource(const CSSFontFeatureValuesMap& map,
                  CssFontFeatureAliases aliases)
      : map_(&map), aliases_(std::move(aliases)), next_(aliases_.begin()) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(map_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    if (next_ == aliases_.end()) {
      return false;
    }
    const auto& [name, indexes] = *next_++;
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8String(isolate, name);
    }
    if (kind != bindings::PairIterationKind::kKey) {
      *value = bindings::ToV8Array(isolate, IndexesToV8(isolate, indexes));
    }
    return true;
  }

 private:
  // Keeps the map, and so its wrapper, as long as the iterator, as Blink's
  // FontFeatureValuesMapIterationSource does.
  const cppgc::Member<const CSSFontFeatureValuesMap> map_;
  const CssFontFeatureAliases aliases_;
  CssFontFeatureAliases::const_iterator next_;
};

}  // namespace

CSSFontFeatureValuesRule::CSSFontFeatureValuesRule(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

CSSFontFeatureValuesRule::~CSSFontFeatureValuesRule() = default;

const bindings::WrapperTypeInfo* CSSFontFeatureValuesRule::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSFontFeatureValuesRule::kWrapperTypeInfo;
}

void CSSFontFeatureValuesRule::Trace(cppgc::Visitor* visitor) const {
  CSSRule::Trace(visitor);
  for (const cppgc::Member<CSSFontFeatureValuesMap>& map : maps_) {
    visitor->Trace(map);
  }
}

std::u16string CSSFontFeatureValuesRule::FontFamily() const {
  return FamiliesText(To<StyleRuleFontFeatureValues>(Rule()).Families());
}

void CSSFontFeatureValuesRule::SetFontFamily(const std::u16string& text) {
  // Blink does not parse the text: a comma in a string parts families too.
  std::vector<std::u16string> families;
  for (const std::u16string_view part : base::SplitStringPiece(
           text, u",", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const std::u16string_view family = StripWhiteSpace(part);
    if (!family.empty()) {
      families.emplace_back(family);
    }
  }
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  ReplaceRule(WithFamilies(To<StyleRuleFontFeatureValues>(Rule()),
                           std::move(families)));
}

std::u16string CSSFontFeatureValuesRule::CssText() const {
  static constexpr std::pair<CssFontFeatureType, std::u16string_view>
      kBlocks[] = {
          {CssFontFeatureType::kAnnotation, u"annotation"},
          {CssFontFeatureType::kOrnaments, u"ornaments"},
          {CssFontFeatureType::kStylistic, u"stylistic"},
          {CssFontFeatureType::kSwash, u"swash"},
          {CssFontFeatureType::kCharacterVariant, u"character-variant"},
          {CssFontFeatureType::kStyleset, u"styleset"},
      };
  std::u16string text =
      base::StrCat({u"@font-feature-values ", FontFamily(), u" { "});
  for (const auto& [type, name] : kBlocks) {
    const CssFontFeatureAliases& aliases = Aliases(type);
    if (aliases.empty()) {
      continue;
    }
    base::StrAppend(&text, {u"@", name, u" { "});
    for (const auto& [alias, indexes] : aliases) {
      SerializeIdentifier(alias, text);
      text += u':';
      for (const uint32_t index : indexes) {
        base::StrAppend(&text, {u" ", base::NumberToString16(index)});
      }
      text += u"; ";
    }
    text += u"} ";
  }
  return text + u"}";
}

const CssFontFeatureAliases& CSSFontFeatureValuesRule::Aliases(
    CssFontFeatureType type) const {
  return To<StyleRuleFontFeatureValues>(Rule()).Aliases(type);
}

void CSSFontFeatureValuesRule::SetAliases(CssFontFeatureType type,
                                          CssFontFeatureAliases aliases) {
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  ReplaceRule(WithAliases(To<StyleRuleFontFeatureValues>(Rule()), type,
                          std::move(aliases)));
}

CSSFontFeatureValuesMap* CSSFontFeatureValuesRule::MapOf(
    CssFontFeatureType type) {
  cppgc::Member<CSSFontFeatureValuesMap>& map =
      maps_[static_cast<size_t>(type)];
  if (!map) {
    map = bindings::MakeGarbageCollected<CSSFontFeatureValuesMap>(*this, type);
  }
  return map.Get();
}

CSSFontFeatureValuesMap::CSSFontFeatureValuesMap(CSSFontFeatureValuesRule& rule,
                                                 CssFontFeatureType type)
    : rule_(&rule), type_(type) {}

CSSFontFeatureValuesMap::~CSSFontFeatureValuesMap() = default;

const bindings::WrapperTypeInfo* CSSFontFeatureValuesMap::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSFontFeatureValuesMap::kWrapperTypeInfo;
}

void CSSFontFeatureValuesMap::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(rule_);
}

void CSSFontFeatureValuesMap::Set(
    const std::u16string& name,
    const std::variant<uint32_t, std::vector<uint32_t>>& indexes) {
  const uint32_t* const index = std::get_if<uint32_t>(&indexes);
  std::vector<uint32_t> list =
      index ? std::vector{*index} : std::get<std::vector<uint32_t>>(indexes);
  CssFontFeatureAliases aliases = Aliases();
  aliases.Set(name, std::move(list));
  rule_->SetAliases(type_, std::move(aliases));
}

size_t CSSFontFeatureValuesMap::size() const {
  return Aliases().size();
}

bool CSSFontFeatureValuesMap::GetMapEntry(
    const std::u16string& key,
    std::vector<v8::Local<v8::Value>>& value) const {
  const std::vector<uint32_t>* const indexes = Aliases().Find(key);
  if (!indexes) {
    return false;
  }
  value = IndexesToV8(v8::Isolate::GetCurrent(), *indexes);
  return true;
}

bool CSSFontFeatureValuesMap::Has(const std::u16string& key) const {
  return Aliases().Find(key) != nullptr;
}

bool CSSFontFeatureValuesMap::DeleteForBinding(const std::u16string& key) {
  CssFontFeatureAliases aliases = Aliases();
  const bool is_deleted = aliases.Erase(key);
  rule_->SetAliases(type_, std::move(aliases));
  return is_deleted;
}

void CSSFontFeatureValuesMap::ClearForBinding() {
  rule_->SetAliases(type_, {});
}

bindings::PairIterationSource* CSSFontFeatureValuesMap::CreateIterationSource()
    const {
  return bindings::MakeGarbageCollected<IterationSource>(*this, Aliases());
}

const CssFontFeatureAliases& CSSFontFeatureValuesMap::Aliases() const {
  return rule_->Aliases(type_);
}

}  // namespace mitto
