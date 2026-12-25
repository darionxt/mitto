// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/test/style/test_cascade.h"

#include <stddef.h>

#include <ranges>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/fonts/font_table.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/style_cascade.h"
#include "mitto/test/css/css_test_helpers.h"

// The numbers of the test font, as tools/fonts/sample.py makes them.
extern "C" {
extern const uint8_t mitto_fonts_sample[];
extern const uint64_t mitto_fonts_sample_size;
}

namespace mitto {

namespace {}  // namespace

fonts::FontCache& TestFontCache() {
  static const base::NoDestructor<fonts::FontTable> table(
      // SAFETY: embed_data.py gives the number of the bytes beside them.
      UNSAFE_BUFFERS(base::span(&mitto_fonts_sample[0],
                                static_cast<size_t>(mitto_fonts_sample_size))));
  static base::NoDestructor<fonts::FontCache> cache(
      *table, std::vector<std::string>{"en"});
  return *cache;
}

const ComputedStyle& TestInitialStyle() {
  static const base::NoDestructor<scoped_refptr<const ComputedStyle>> style([] {
    ComputedStyleBuilder builder(ComputedStyle::Initial());
    FontBuilder(builder, TestFontCache(), /*quirks_mode=*/false)
        .CreateInitialFont();
    return builder.BuildStyle();
  }());
  return **style;
}

scoped_refptr<const ComputedStyle> TestStyle(std::string_view declarations) {
  TestCascade cascade;
  cascade.Add(declarations);
  cascade.Apply();
  return cascade.Style();
}

std::string ComputedValueText(std::string_view property,
                              const ComputedStyle& style,
                              CssValuePhase phase,
                              const bindings::RuntimeFeatureSet& features) {
  const CssPropertyId id =
      CssPropertyIdFromName(base::ASCIIToUTF16(property), features);
  CHECK(id != CssPropertyId::kInvalid) << property;
  const scoped_refptr<const CssValue> value = ComputedValue(id, style, phase);
  return value ? base::UTF16ToUTF8(value->CssText()) : std::string();
}

TestElement::TestElement(const CascadeOptions& options,
                         const bindings::RuntimeFeatureSet& features)
    : functions_(
          ParseStyleSheet(
              base::UTF8ToUTF16(options.functions),
              MakeTestParserContext(CssParserMode::kHtmlStandardMode, features))
              ->child_rules) {
  for (const auto& [name, value] : options.attributes) {
    attributes_.emplace(base::UTF8ToUTF16(name), base::UTF8ToUTF16(value));
  }
}

TestElement::~TestElement() = default;

std::optional<double> TestElement::ContainerWidth() const {
  return 300;
}

std::optional<double> TestElement::ContainerHeight() const {
  return 200;
}

double TestElement::SiblingIndex(const Node* value_tree) const {
  return 2;
}

double TestElement::SiblingCount(const Node* value_tree) const {
  return 5;
}

double TestElement::RandomBaseValue(const CssRandomKey& key) const {
  random_keys_.push_back(base::UTF16ToUTF8(key.ua_ident()));
  return 0.5;
}

bool TestElement::SupportsBaseAppearance(AppearanceValue appearance) const {
  return false;
}

bool TestElement::IsFileSelectorButton() const {
  return false;
}

const Node* TestElement::Document() const {
  return nullptr;
}

const std::u16string* TestElement::FindAttribute(
    std::u16string_view name) const {
  // As an HTML element in an HTML document does.
  const auto found = attributes_.find(base::ToLowerASCII(name));
  return found == attributes_.end() ? nullptr : &found->second;
}

TestElement::FunctionMatch TestElement::FindFunction(std::u16string_view name,
                                                     const Node* tree) const {
  // The last of two with the same name counts.
  for (const scoped_refptr<const StyleRuleBase>& rule :
       std::views::reverse(functions_)) {
    const auto* const function = DynamicTo<StyleRuleFunction>(rule.get());
    if (function && function->Name() == name) {
      return {.function = function};
    }
  }
  return {};
}

bool TestElement::MatchesMediaQueries(const MediaQuerySet& queries) const {
  MediaValues values;
  values.viewport_width = 800;
  values.viewport_height = 600;
  return MediaQueryEvaluator(values).Eval(queries);
}

bool TestElement::MatchesContainerQueries(
    const ContainerQuerySet& queries) const {
  return false;
}

TestCascade::TestCascade(const CascadeOptions& options)
    : features_(
          bindings::RuntimeFeatureSet::FromSwitches(options.enabled_features,
                                                    options.disabled_features)
              .value()),
      parent_style_(options.parent_style),
      root_style_(options.root_style),
      element_(options, features_) {
  const ComputedStyle& parent_style =
      parent_style_ ? *parent_style_ : TestInitialStyle();
  state_.emplace(StyleResolverState::Options{
      .features = features_,
      .font_cache = TestFontCache(),
      .element = element_,
      .initial_style = TestInitialStyle(),
      .parent_style = parent_style,
      .layout_parent_style = parent_style,
      .root_style = root_style_.get(),
      .viewport_size = {800, 600},
      .is_root_element = !root_style_,
      .quirks_mode = options.quirks_mode,
      .prefers_dark = options.prefers_dark,
  });
}

TestCascade::~TestCascade() = default;

void TestCascade::Add(std::string_view declarations,
                      const AddOptions& options) {
  match_result_.AddMatchedProperties(
      {.properties = ParseInlineStyleDeclaration(
           base::UTF8ToUTF16(declarations),
           *MakeTestParserContext(options.origin == CascadeOrigin::kUserAgent
                                      ? CssParserMode::kUaSheetMode
                                      : CssParserMode::kHtmlStandardMode,
                                  features_)),
       .origin = options.origin,
       .layer_order = options.layer_order});
}

void TestCascade::Add(std::string_view declarations, CascadeOrigin origin) {
  Add(declarations, AddOptions{.origin = origin});
}

void TestCascade::Add(std::string_view name,
                      std::string_view value,
                      CascadeOrigin origin) {
  Add(base::StrCat({name, ":", value}), origin);
}

void TestCascade::Apply() {
  StyleCascade(match_result_, *state_).Apply();
}

scoped_refptr<const ComputedStyle> TestCascade::Style() const {
  return state_->builder().BuildStyle();
}

std::string TestCascade::ComputedValue(std::string_view name) const {
  const scoped_refptr<const ComputedStyle> style = Style();
  if (name.starts_with("--")) {
    const CssVariableData* const data =
        style->GetVariableData(base::ASCIIToUTF16(name));
    return data ? base::UTF16ToUTF8(data->Serialize()) : std::string(kNoValue);
  }
  return ComputedValueText(name, *style, CssValuePhase::kResolvedValue,
                           features_);
}

}  // namespace mitto
