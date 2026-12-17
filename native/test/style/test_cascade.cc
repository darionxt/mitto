// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/test/style/test_cascade.h"

#include <stddef.h>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/fonts/font_table.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/length.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_cascade.h"
#include "mitto/style/style_color.h"
#include "mitto/test/css/css_test_helpers.h"

// The numbers of the test font, as tools/fonts/sample.py makes them.
extern "C" {
extern const uint8_t mitto_fonts_sample[];
extern const uint64_t mitto_fonts_sample_size;
}

namespace mitto {

namespace {

class TestElement final : public StyleResolverState::ElementContext {
 public:
  std::optional<double> ContainerWidth() const override { return 300; }
  std::optional<double> ContainerHeight() const override { return 200; }
  double SiblingIndex() const override { return 2; }
  double SiblingCount() const override { return 5; }
  double RandomBaseValue(const CssRandomKey& key) const override { return 0.5; }
  bool SupportsBaseAppearance(AppearanceValue appearance) const override {
    return false;
  }
  bool IsFileSelectorButton() const override { return false; }
};

std::string PixelsText(float pixels) {
  return base::NumberToString(pixels) + "px";
}

std::string LengthText(const Length& length) {
  if (length.IsAuto()) {
    return "auto";
  }
  CHECK(length.IsFixed());
  return PixelsText(length.Pixels());
}

std::string ColorText(const StyleColor& color, const ComputedStyle& style) {
  return base::UTF16ToUTF8(
      color.Resolve(style.GetCurrentColor()).SerializeAsCssColor());
}

}  // namespace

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

TestCascade::TestCascade(const CascadeOptions& options)
    : parent_style_(options.parent_style), root_style_(options.root_style) {
  static constexpr TestElement kElement;
  const ComputedStyle& parent_style =
      parent_style_ ? *parent_style_ : TestInitialStyle();
  state_.emplace(StyleResolverState::Options{
      .features = bindings::RuntimeFeatureSet::Stable(),
      .font_cache = TestFontCache(),
      .element = kElement,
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
      {.properties =
           ParseTestDeclarations(base::UTF8ToUTF16(declarations),
                                 options.origin == CascadeOrigin::kUserAgent
                                     ? CssParserMode::kUaSheetMode
                                     : CssParserMode::kHtmlStandardMode),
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
  const CssProperty* property = &CssProperty::Get(CssPropertyIdFromName(
      base::ASCIIToUTF16(name), bindings::RuntimeFeatureSet::Stable()));
  if (property->Has(CssProperty::kSurrogate)) {
    property = &CssProperty::Get(ResolveSurrogate(
        *property, style->GetWritingMode(), style->Direction()));
  }
  switch (property->id) {
    case CssPropertyId::kColor:
      return ColorText(style->Color(), *style);
    case CssPropertyId::kBackgroundColor:
      return ColorText(style->BackgroundColor(), *style);
    case CssPropertyId::kFontSize:
      return PixelsText(style->GetFontDescription().computed_size);
    case CssPropertyId::kWidth:
      return LengthText(style->Width());
    case CssPropertyId::kHeight:
      return LengthText(style->Height());
    case CssPropertyId::kMinWidth:
      return LengthText(style->MinWidth());
    case CssPropertyId::kMinHeight:
      return LengthText(style->MinHeight());
    case CssPropertyId::kTop:
      return LengthText(style->Top());
    case CssPropertyId::kRight:
      return LengthText(style->Right());
    case CssPropertyId::kBottom:
      return LengthText(style->Bottom());
    case CssPropertyId::kLeft:
      return LengthText(style->Left());
    case CssPropertyId::kMarginTop:
      return LengthText(style->MarginTop());
    case CssPropertyId::kMarginRight:
      return LengthText(style->MarginRight());
    case CssPropertyId::kMarginBottom:
      return LengthText(style->MarginBottom());
    case CssPropertyId::kMarginLeft:
      return LengthText(style->MarginLeft());
    case CssPropertyId::kPaddingTop:
      return LengthText(style->PaddingTop());
    case CssPropertyId::kPaddingRight:
      return LengthText(style->PaddingRight());
    case CssPropertyId::kPaddingBottom:
      return LengthText(style->PaddingBottom());
    case CssPropertyId::kPaddingLeft:
      return LengthText(style->PaddingLeft());
    default:
      NOTREACHED() << name;
  }
}

}  // namespace mitto
