// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/font_face.cc

#include "mitto/dom/font_face.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/types/expected.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_font_face.h"
#include "mitto/css/css_at_rule_descriptor_parser.h"
#include "mitto/css/css_font_face_src_value.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unicode_range_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/font_display.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/binary_data_font_face_source.h"
#include "mitto/dom/css_font_face.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/dom/local_font_face_source.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/remote_font_face_source.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/web_font_fetches.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/fonts/unicode_range_set.h"
#include "mitto/page_messages.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/web_fonts/web_font_decoder.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

using fonts::FontSelectionRange;
using fonts::FontSelectionValue;

std::u16string TextOf(const scoped_refptr<const CssValue>& value,
                      std::u16string_view initial) {
  return value ? value->CssText() : std::u16string(initial);
}

std::vector<fonts::UnicodeRange> UnicodeRangesOf(const CssValue* value) {
  std::vector<fonts::UnicodeRange> ranges;
  if (value) {
    for (const scoped_refptr<const CssValue>& item : To<CssValueList>(*value)) {
      const auto& range = To<CssUnicodeRangeValue>(*item);
      ranges.push_back({.from = range.From(), .to = range.To()});
    }
  }
  return ranges;
}

CssValueId KeywordOf(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword ? keyword->value_id() : CssValueId::kInvalid;
}

FontSelectionRange RangeFromAuto(float value) {
  return {.minimum = FontSelectionValue(value),
          .maximum = FontSelectionValue(value)};
}

// https://drafts.csswg.org/css-fonts/#font-prop-desc
// "User agents must swap the computed value of the startpoint and endpoint of
// the range in order to forbid decreasing ranges."
FontSelectionRange RangeBetween(double start, double end) {
  return {.minimum = FontSelectionValue(std::min(start, end)),
          .maximum = FontSelectionValue(std::max(start, end)),
          .is_set_from_auto = false};
}

FontSelectionRange RangeOf(double value) {
  return RangeBetween(value, value);
}

fonts::FontSelectionCapabilities NormalCapabilities() {
  return {.width = RangeFromAuto(fonts::kNormalWidthValue),
          .slope = RangeFromAuto(fonts::kNormalSlopeValue),
          .weight = RangeFromAuto(fonts::kNormalWeightValue)};
}

// Of a keyword of font-stretch, or nullopt for `normal`, which the face keeps.
std::optional<FontSelectionRange> WidthOf(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kUltraCondensed:
      return RangeOf(50);
    case CssValueId::kExtraCondensed:
      return RangeOf(62.5);
    case CssValueId::kCondensed:
      return RangeOf(75);
    case CssValueId::kSemiCondensed:
      return RangeOf(87.5);
    case CssValueId::kSemiExpanded:
      return RangeOf(112.5);
    case CssValueId::kExpanded:
      return RangeOf(125);
    case CssValueId::kExtraExpanded:
      return RangeOf(150);
    case CssValueId::kUltraExpanded:
      return RangeOf(200);
    default:
      return std::nullopt;
  }
}

// `document` has a style engine or a window.
StyleEngine& StyleEngineOf(Document& document) {
  if (StyleEngine* const engine = document.GetStyleEngine()) {
    return *engine;
  }
  Window& window = *document.ExecutionContextWindow();
  return document.EnsureStyleEngine(window.Start(), MediaValuesFor(window));
}

// The two numbers of a range, or nullopt for another list.
std::optional<std::pair<const CssPrimitiveValue*, const CssPrimitiveValue*>>
TwoNumbersOf(const CssValueList& list) {
  if (list.size() != 2) {
    return std::nullopt;
  }
  const auto* const start = DynamicTo<CssPrimitiveValue>(&list.Item(0));
  const auto* const end = DynamicTo<CssPrimitiveValue>(&list.Item(1));
  if (!start || !end) {
    return std::nullopt;
  }
  return std::pair(start, end);
}

}  // namespace

// static
FontFace* FontFace::Create(
    const std::u16string& family,
    const bindings::DOMStringOrArrayBufferOrArrayBufferView& source,
    const bindings::FontFaceDescriptors& descriptors) {
  FontFace* const font_face = bindings::MakeGarbageCollected<FontFace>(
      ExecutionContext::Current(), family, descriptors);
  if (const auto* const text = std::get_if<std::u16string>(&source)) {
    font_face->family_needs_quoting_ =
        base::MakeRefCounted<CssFontFamilyValue>(family)->CssText() != family;
    const scoped_refptr<const CssValue> src =
        font_face->ParseDescriptor(*text, CssPropertyId::kSrc);
    if (!DynamicTo<CssValueList>(src.get())) {
      font_face->SetError(DOMException::Create(
          base::StrCat({u"The source provided ('", *text,
                        u"') could not be parsed as a value list."}),
          u"SyntaxError"));
    }
    font_face->InitCssFontFace(src.get(), font_face->GetDocument());
  } else if (const auto* const buffer =
                 std::get_if<v8::Local<v8::ArrayBuffer>>(&source)) {
    // SAFETY: an ArrayBuffer holds ByteLength() bytes at Data().
    font_face->InitCssFontFace(UNSAFE_BUFFERS(
        base::span(static_cast<const uint8_t*>((*buffer)->Data()),
                   (*buffer)->ByteLength())));
  } else {
    const auto view = std::get<v8::Local<v8::ArrayBufferView>>(source);
    std::vector<uint8_t> bytes(view->ByteLength());
    view->CopyContents(bytes.data(), bytes.size());
    font_face->InitCssFontFace(bytes);
  }
  return font_face;
}

// static
FontFace* FontFace::Create(Document& document,
                           scoped_refptr<const StyleRuleFontFace> rule,
                           uint16_t layer_order) {
  const CssPropertyValueSet& descriptors = rule->Descriptors();
  const auto value_of = [&descriptors](CssPropertyId id) {
    return base::WrapRefCounted(
        descriptors.GetPropertyCssValue(CssPropertyName(id)));
  };
  const scoped_refptr<const CssValue> family =
      value_of(CssPropertyId::kFontFamily);
  const auto* const family_name = DynamicTo<CssFontFamilyValue>(family.get());
  const scoped_refptr<const CssValue> src = value_of(CssPropertyId::kSrc);
  if (!family_name || !DynamicTo<CssValueList>(src.get())) {
    return nullptr;
  }

  FontFace* const font_face = bindings::MakeGarbageCollected<FontFace>(
      document.ExecutionContextWindow(), std::move(rule), layer_order);
  font_face->family_ = family_name->Value();
  for (const CssPropertyId id :
       {CssPropertyId::kFontStyle, CssPropertyId::kFontWeight,
        CssPropertyId::kFontStretch, CssPropertyId::kUnicodeRange,
        CssPropertyId::kFontVariant, CssPropertyId::kFontFeatureSettings,
        CssPropertyId::kFontVariationSettings, CssPropertyId::kFontDisplay,
        CssPropertyId::kAscentOverride, CssPropertyId::kDescentOverride,
        CssPropertyId::kLineGapOverride, CssPropertyId::kSizeAdjust}) {
    if (!font_face->SetDescriptorValue(value_of(id), id)) {
      return nullptr;
    }
  }
  if (!font_face->GetFontSelectionCapabilities().IsValid()) {
    return nullptr;
  }
  font_face->InitCssFontFace(src.get(), &document);
  return font_face;
}

FontFace::FontFace(ExecutionContext& context,
                   const std::u16string& family,
                   const bindings::FontFaceDescriptors& descriptors)
    : context_(&context), family_(family) {
  SetDescriptor(descriptors.style, CssPropertyId::kFontStyle);
  SetDescriptor(descriptors.weight, CssPropertyId::kFontWeight);
  SetDescriptor(descriptors.width.value_or(descriptors.stretch),
                CssPropertyId::kFontStretch);
  SetDescriptor(descriptors.unicode_range, CssPropertyId::kUnicodeRange);
  SetDescriptor(descriptors.variant, CssPropertyId::kFontVariant);
  SetDescriptor(descriptors.feature_settings,
                CssPropertyId::kFontFeatureSettings);
  if (bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(
              bindings::RuntimeFeature::kFontVariationSettingsDescriptor)) {
    SetDescriptor(descriptors.variation_settings,
                  CssPropertyId::kFontVariationSettings);
  }
  SetDescriptor(descriptors.display, CssPropertyId::kFontDisplay);
  SetDescriptor(descriptors.ascent_override, CssPropertyId::kAscentOverride);
  SetDescriptor(descriptors.descent_override, CssPropertyId::kDescentOverride);
  SetDescriptor(descriptors.line_gap_override, CssPropertyId::kLineGapOverride);
  SetDescriptor(descriptors.size_adjust, CssPropertyId::kSizeAdjust);
}

FontFace::FontFace(ExecutionContext* context,
                   scoped_refptr<const StyleRuleFontFace> rule,
                   uint16_t layer_order)
    : context_(context), rule_(std::move(rule)), layer_order_(layer_order) {}

FontFace::~FontFace() = default;

const bindings::WrapperTypeInfo* FontFace::GetWrapperTypeInfo() const {
  return &bindings::V8FontFace::kWrapperTypeInfo;
}

void FontFace::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(context_);
  visitor->Trace(css_font_face_);
  visitor->Trace(error_);
  visitor->Trace(callbacks_);
  visitor->Trace(loaded_);
}

std::u16string FontFace::Family() const {
  return family_needs_quoting_
             ? base::MakeRefCounted<CssFontFamilyValue>(family_)->CssText()
             : family_;
}

std::u16string FontFace::Style() const {
  return TextOf(style_, u"normal");
}

std::u16string FontFace::Weight() const {
  return TextOf(weight_, u"normal");
}

std::u16string FontFace::Stretch() const {
  return TextOf(stretch_, u"normal");
}

std::u16string FontFace::UnicodeRange() const {
  return TextOf(unicode_range_, u"U+0-10FFFF");
}

std::u16string FontFace::Variant() const {
  return TextOf(variant_, u"normal");
}

std::u16string FontFace::FeatureSettings() const {
  return TextOf(feature_settings_, u"normal");
}

std::u16string FontFace::VariationSettings() const {
  return TextOf(variation_settings_, u"normal");
}

std::u16string FontFace::Display() const {
  return TextOf(display_, u"auto");
}

std::u16string FontFace::AscentOverride() const {
  return TextOf(ascent_override_, u"normal");
}

std::u16string FontFace::DescentOverride() const {
  return TextOf(descent_override_, u"normal");
}

std::u16string FontFace::LineGapOverride() const {
  return TextOf(line_gap_override_, u"normal");
}

std::u16string FontFace::SizeAdjust() const {
  return TextOf(size_adjust_, u"100%");
}

void FontFace::SetFamily(const std::u16string& value,
                         bindings::ExceptionState& exception_state) {
  if (family_ == value) {
    return;
  }
  family_ = value;
  InvalidateFontFaceOnDescriptorUpdate();
}

void FontFace::SetStyle(const std::u16string& value,
                        bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kFontStyle, exception_state);
}

void FontFace::SetWeight(const std::u16string& value,
                         bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kFontWeight, exception_state);
}

void FontFace::SetStretch(const std::u16string& value,
                          bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kFontStretch, exception_state);
}

void FontFace::SetUnicodeRange(const std::u16string& value,
                               bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kUnicodeRange, exception_state);
}

void FontFace::SetVariant(const std::u16string& value,
                          bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kFontVariant, &exception_state);
}

void FontFace::SetFeatureSettings(const std::u16string& value,
                                  bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kFontFeatureSettings, exception_state);
}

void FontFace::SetVariationSettings(const std::u16string& value,
                                    bindings::ExceptionState& exception_state) {
  ChangeDescriptor(value, CssPropertyId::kFontVariationSettings,
                   exception_state);
}

void FontFace::SetDisplay(const std::u16string& value,
                          bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kFontDisplay, &exception_state);
}

void FontFace::SetAscentOverride(const std::u16string& value,
                                 bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kAscentOverride, &exception_state);
}

void FontFace::SetDescentOverride(const std::u16string& value,
                                  bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kDescentOverride, &exception_state);
}

void FontFace::SetLineGapOverride(const std::u16string& value,
                                  bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kLineGapOverride, &exception_state);
}

void FontFace::SetSizeAdjust(const std::u16string& value,
                             bindings::ExceptionState& exception_state) {
  SetDescriptor(value, CssPropertyId::kSizeAdjust, &exception_state);
}

std::u16string FontFace::Status() const {
  switch (status_) {
    case LoadStatus::kUnloaded:
      return u"unloaded";
    case LoadStatus::kLoading:
      return u"loading";
    case LoadStatus::kLoaded:
      return u"loaded";
    case LoadStatus::kError:
      return u"error";
  }
  NOTREACHED();
}

v8::Local<v8::Promise> FontFace::Loaded() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (HasContextGone(isolate)) {
    return v8::Local<v8::Promise>();
  }
  if (!loaded_) {
    loaded_ = bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
        isolate);
    if (status_ == LoadStatus::kLoaded) {
      loaded_->Resolve(isolate, ToV8(isolate));
    } else if (status_ == LoadStatus::kError) {
      loaded_->Reject(isolate, error_->ToV8(isolate));
    }
  }
  return loaded_->Promise(isolate);
}

v8::Local<v8::Promise> FontFace::Load() {
  if (status_ == LoadStatus::kUnloaded) {
    css_font_face_->Load();
  }
  DidBeginImperativeLoad();
  return Loaded();
}

void FontFace::AddCallback(LoadFontCallback& callback) {
  if (status_ == LoadStatus::kLoaded) {
    callback.NotifyLoaded(*this);
  } else if (status_ == LoadStatus::kError) {
    callback.NotifyError(*this);
  } else {
    callbacks_.push_back(&callback);
  }
}

void FontFace::LoadWithCallback(LoadFontCallback& callback) {
  if (status_ == LoadStatus::kUnloaded) {
    css_font_face_->Load();
  }
  AddCallback(callback);
}

void FontFace::DidBeginImperativeLoad() {
  Document* const document = GetDocument();
  if (document && document->GetRenderBlockingResourceManager()) {
    document->GetRenderBlockingResourceManager()->AddImperativeFontLoading(
        *this);
  }
}

void FontFace::RunCallbacks() {
  // No other comes, now that the load has ended. The list may be all that keeps
  // one alive.
  for (LoadFontCallback* const callback : callbacks_.ToVector()) {
    if (status_ == LoadStatus::kLoaded) {
      callback->NotifyLoaded(*this);
    } else {
      callback->NotifyError(*this);
    }
  }
  callbacks_.clear();
}

fonts::FontSelectionCapabilities FontFace::GetFontSelectionCapabilities()
    const {
  fonts::FontSelectionCapabilities capabilities = NormalCapabilities();

  if (stretch_) {
    if (const auto* const list = DynamicTo<CssValueList>(stretch_.get())) {
      const auto range = TwoNumbersOf(*list);
      if (!range || !range->first->IsPercentage() ||
          !range->second->IsPercentage()) {
        return NormalCapabilities();
      }
      capabilities.width =
          RangeBetween(Compute(*range->first), Compute(*range->second));
    } else if (DynamicTo<CssPrimitiveValue>(stretch_.get())) {
      capabilities.width = RangeOf(static_cast<float>(Compute(*stretch_)));
    } else if (const auto width = WidthOf(KeywordOf(*stretch_))) {
      capabilities.width = *width;
    }
  }

  if (style_) {
    if (const auto* const oblique =
            DynamicTo<CssFontStyleRangeValue>(style_.get())) {
      const CssValueList& angles = oblique->ObliqueValues();
      capabilities.slope =
          RangeBetween(Compute(angles.First()), Compute(angles.Last()));
    } else {
      switch (KeywordOf(*style_)) {
        case CssValueId::kNormal:
          capabilities.slope = RangeOf(fonts::kNormalSlopeValue);
          break;
        case CssValueId::kOblique:
        case CssValueId::kItalic:
          capabilities.slope = RangeOf(fonts::kItalicSlopeValue);
          break;
        default:
          break;
      }
    }
  }

  if (weight_) {
    if (const auto* const list = DynamicTo<CssValueList>(weight_.get())) {
      const auto range = TwoNumbersOf(*list);
      if (!range || !range->first->IsNumber() || !range->second->IsNumber()) {
        return NormalCapabilities();
      }
      const double start = Compute(*range->first);
      const double end = Compute(*range->second);
      if (start < 1 || end > 1000) {
        return NormalCapabilities();
      }
      capabilities.weight = RangeBetween(start, end);
    } else if (DynamicTo<CssPrimitiveValue>(weight_.get())) {
      const float weight = static_cast<float>(Compute(*weight_));
      if (weight < 1 || weight > 1000) {
        return NormalCapabilities();
      }
      capabilities.weight = RangeOf(weight);
    } else {
      switch (KeywordOf(*weight_)) {
        case CssValueId::kNormal:
          capabilities.weight = RangeOf(fonts::kNormalWeightValue);
          break;
        case CssValueId::kBold:
          capabilities.weight = RangeOf(fonts::kBoldWeightValue);
          break;
        default:
          break;
      }
    }
  }

  return capabilities;
}

float FontFace::GetSizeAdjust() const {
  return static_cast<float>(Compute(*size_adjust_) / 100);
}

fonts::FontMetricsOverride FontFace::GetFontMetricsOverride() const {
  const auto override_of = [this](const scoped_refptr<const CssValue>& value) {
    return value ? std::optional(static_cast<float>(Compute(*value) / 100))
                 : std::nullopt;
  };
  return {.ascent_override = override_of(ascent_override_),
          .descent_override = override_of(descent_override_),
          .line_gap_override = override_of(line_gap_override_)};
}

std::vector<fonts::FontSetting<int>> FontFace::GetFontFeatureSettings() const {
  if (!feature_settings_ || !DynamicTo<CssValueList>(feature_settings_.get())) {
    return {};
  }
  return style_builder_converter::ConvertFontFeatureSettings(
      LengthResolver(), *feature_settings_);
}

std::vector<fonts::FontSetting<float>> FontFace::GetFontVariationSettings()
    const {
  if (!variation_settings_ ||
      !DynamicTo<CssValueList>(variation_settings_.get())) {
    return {};
  }
  return style_builder_converter::ConvertFontVariationSettings(
      LengthResolver(), *variation_settings_);
}

void FontFace::SetLoadStatus(LoadStatus status) {
  status_ = status;
  DCHECK(status_ != LoadStatus::kError || error_);
  if (Document* const document = GetDocument()) {
    WebFontFetches& fetches = StyleEngineOf(*document).GetWebFontFetches();
    if (status_ == LoadStatus::kLoading) {
      fetches.KeepWhileLoading(*this);
    } else {
      fetches.DidEndLoad(*this);
    }
  }
  ExecutionContext* const context = GetExecutionContext();
  if (!context ||
      (status_ != LoadStatus::kLoaded && status_ != LoadStatus::kError)) {
    return;
  }
  if (loaded_) {
    PostTaskInContext(
        context, TaskType::kDOMManipulation,
        base::BindOnce(
            [](const cppgc::Persistent<FontFace>& font_face) {
              v8::Isolate* const isolate = v8::Isolate::GetCurrent();
              if (font_face->status_ == LoadStatus::kLoaded) {
                font_face->loaded_->Resolve(isolate, font_face->ToV8(isolate));
              } else {
                font_face->loaded_->Reject(isolate,
                                           font_face->error_->ToV8(isolate));
              }
            },
            cppgc::Persistent<FontFace>(this)));
  }
  // Blink posts this in any case, but a callback comes only before the end.
  if (!callbacks_.empty()) {
    PostTaskInContext(context, TaskType::kDOMManipulation,
                      base::BindOnce(&FontFace::RunCallbacks,
                                     cppgc::Persistent<FontFace>(this)));
  }
}

void FontFace::SetError(DOMException* error) {
  if (!error_) {
    error_ = error ? error
                   : DOMException::Create(u"A network error occurred.",
                                          u"NetworkError");
  }
  SetLoadStatus(LoadStatus::kError);
}

ExecutionContext* FontFace::GetExecutionContext() const {
  return context_ && context_->HasContext() ? context_.Get() : nullptr;
}

Document* FontFace::GetDocument() const {
  ExecutionContext* const context = GetExecutionContext();
  return context && context->IsWindow()
             ? &static_cast<Window*>(context)->GetDocument()
             : nullptr;
}

scoped_refptr<const CssValue> FontFace::ParseDescriptor(
    std::u16string_view text,
    CssPropertyId id) const {
  scoped_refptr<const CssParserContext> parser_context;
  if (const Document* const document = GetDocument()) {
    // Its URLs go with the document's referrer and policy as they are now, and
    // not with the default policy as those of a style element's sheet do.
    CssParserContext::Options options =
        document->MakeCssParserContext(CssParserMode::kCssFontFaceRuleMode)
            ->options();
    options.referrer = base::MakeRefCounted<CssReferrer>(
        document->OutgoingReferrer(), document->GetReferrerPolicy());
    parser_context = base::MakeRefCounted<CssParserContext>(std::move(options));
  } else {
    CssParserContext::Options options;
    options.features =
        bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
    options.mode = CssParserMode::kCssFontFaceRuleMode;
    parser_context = base::MakeRefCounted<CssParserContext>(std::move(options));
  }
  CssTokenStream stream(text);
  return ParseFontFaceDescriptor(id, stream, *parser_context);
}

void FontFace::SetDescriptor(const std::u16string& text,
                             CssPropertyId id,
                             bindings::ExceptionState* exception_state) {
  scoped_refptr<const CssValue> value = ParseDescriptor(text, id);
  if (value && SetDescriptorValue(std::move(value), id)) {
    return;
  }
  const std::u16string message =
      base::StrCat({u"Failed to set '", text, u"' as a property value."});
  if (exception_state) {
    exception_state->ThrowDOMException("SyntaxError",
                                       base::UTF16ToUTF8(message));
  } else {
    SetError(DOMException::Create(message, u"SyntaxError"));
  }
}

void FontFace::ChangeDescriptor(const std::u16string& text,
                                CssPropertyId id,
                                bindings::ExceptionState& exception_state) {
  const scoped_refptr<const CssValue> old_value = ValueOf(id);
  SetDescriptor(text, id, &exception_state);
  if (AreOneCssValue(old_value.get(), ValueOf(id).get())) {
    return;
  }
  if (id == CssPropertyId::kUnicodeRange) {
    css_font_face_->UpdateRanges(UnicodeRangesOf(unicode_range_.get()));
  }
  InvalidateFontFaceOnDescriptorUpdate();
}

bool FontFace::SetDescriptorValue(scoped_refptr<const CssValue> value,
                                  CssPropertyId id) {
  switch (id) {
    case CssPropertyId::kUnicodeRange:
      if (value && !DynamicTo<CssValueList>(value.get())) {
        return false;
      }
      break;
    case CssPropertyId::kAscentOverride:
    case CssPropertyId::kDescentOverride:
    case CssPropertyId::kLineGapOverride:
      if (value && KeywordOf(*value) == CssValueId::kNormal) {
        value = nullptr;
      }
      break;
    case CssPropertyId::kSizeAdjust:
      if (value && To<CssPrimitiveValue>(*value).GetValueIfKnown() == 100.0) {
        value = nullptr;
      }
      break;
    default:
      break;
  }
  ValueOf(id) = std::move(value);
  if (id == CssPropertyId::kFontDisplay && css_font_face_) {
    css_font_face_->SetDisplay(FontDisplayFromCssValue(display_.get()));
  }
  return true;
}

scoped_refptr<const CssValue>& FontFace::ValueOf(CssPropertyId id) {
  switch (id) {
    case CssPropertyId::kFontStyle:
      return style_;
    case CssPropertyId::kFontWeight:
      return weight_;
    case CssPropertyId::kFontStretch:
      return stretch_;
    case CssPropertyId::kUnicodeRange:
      return unicode_range_;
    case CssPropertyId::kFontVariant:
      return variant_;
    case CssPropertyId::kFontFeatureSettings:
      return feature_settings_;
    case CssPropertyId::kFontVariationSettings:
      return variation_settings_;
    case CssPropertyId::kFontDisplay:
      return display_;
    case CssPropertyId::kAscentOverride:
      return ascent_override_;
    case CssPropertyId::kDescentOverride:
      return descent_override_;
    case CssPropertyId::kLineGapOverride:
      return line_gap_override_;
    case CssPropertyId::kSizeAdjust:
      return size_adjust_;
    default:
      NOTREACHED();
  }
}

void FontFace::InitCssFontFace(const CssValue* src, Document* document) {
  css_font_face_ = bindings::MakeGarbageCollected<CssFontFace>(
      *this, UnicodeRangesOf(unicode_range_.get()));
  if (error_) {
    return;
  }
  // A worker has no style engine, whose fonts are the Machine's, and fetches no
  // font.
  if (!document) {
    return;
  }
  // The parser of a rule has said so.
  if (!rule_) {
    document->DidNameFontSource();
  }
  StyleEngine& engine = StyleEngineOf(*document);
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(*src)) {
    const auto& source = To<CssFontFaceSrcValue>(*item);
    if (source.IsLocal()) {
      css_font_face_->AddSource(
          *bindings::MakeGarbageCollected<LocalFontFaceSource>(
              engine.GetFontCache().GetLocalFont(source.LocalName())));
    } else if (source.IsSupportedFormat()) {
      auto* const remote_source =
          bindings::MakeGarbageCollected<RemoteFontFaceSource>(
              *document, *css_font_face_,
              FontDisplayFromCssValue(display_.get()));
      // Only the value of a rule lives longer than its face.
      if (Resource* const resource =
              rule_ ? engine.GetWebFontFetches().Fetch(*document, source)
                    : FetchWebFont(*document, source)) {
        remote_source->SetResource(*resource);
      }
      css_font_face_->AddSource(*remote_source);
    }
  }
}

void FontFace::InitCssFontFace(base::span<const uint8_t> data) {
  css_font_face_ = bindings::MakeGarbageCollected<CssFontFace>(
      *this, UnicodeRangesOf(unicode_range_.get()));
  if (error_) {
    return;
  }
  const auto file = fonts::DecodeWebFont(data);
  scoped_refptr<const fonts::FontCustomPlatformData> font;
  if (file.has_value()) {
    font = fonts::FontCustomPlatformData::Create(file.value());
  } else if (ExecutionContext* const context = GetExecutionContext();
             context && !file.error().empty()) {
    context->AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::StrCat({"OTS parsing error: ", file.error()}));
  }
  if (font) {
    SetLoadStatus(LoadStatus::kLoaded);
  } else {
    SetError(DOMException::Create(u"Invalid font data in ArrayBuffer.",
                                  u"SyntaxError"));
  }
  css_font_face_->AddSource(
      *bindings::MakeGarbageCollected<BinaryDataFontFaceSource>(
          std::move(font)));
}

void FontFace::InvalidateFontFaceOnDescriptorUpdate() {
  Document* const document = GetDocument();
  StyleEngine* const engine = document ? document->GetStyleEngine() : nullptr;
  if (!engine) {
    return;
  }
  FontFaceCache& cache = engine->GetFontFaceCache();
  if (!cache.RemoveFontFace(*this, /*css_connected=*/false)) {
    return;
  }
  cache.AddFontFace(*this, /*css_connected=*/false);
  engine->FontsNeedUpdate(fonts::FontInvalidationReason::kGeneralInvalidation);
}

CssFixedLengthResolver FontFace::LengthResolver() const {
  const Document* const document = GetDocument();
  return CssFixedLengthResolver(
      (document ? MediaValuesFor(*document->ExecutionContextWindow())
                : MediaValues())
          .LengthSizes());
}

double FontFace::Compute(const CssValue& value) const {
  const auto& number = To<CssPrimitiveValue>(value);
  const std::optional<double> known = number.GetValueIfKnown();
  return known ? *known : number.ComputeValueInCanonicalUnit(LengthResolver());
}

bool FontFace::HasContextGone(v8::Isolate* isolate) {
  if (!context_) {
    return true;
  }
  v8::Local<v8::Context> context;
  return !ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context) ||
         bindings::IsContextGone(isolate, context);
}

}  // namespace mitto
