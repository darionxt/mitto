// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2017 Google Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/effect_input.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_iterator.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/animation_input_helpers.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/dom/animation/string_keyframe.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/window.h"
#include "mitto/page_messages.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/timing_function.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

constexpr char kOffsetsNotSorted[] =
    "Offsets must be monotonically non-decreasing.";
constexpr char kOffsetOutOfRange[] =
    "Offsets must be null or in the range [0,1].";

// An offset in an iteration, or in a named range of a timeline.
struct ParsedOffset {
  bool IsInTimelineRange() const { return !range_name.empty(); }

  std::u16string range_name;
  double fraction = 0;
};

// A property that an animation can set, and what a keyframe has for it.
struct PropertyValue {
  // As the script wrote it, such as "marginLeft".
  std::u16string name;
  CssPropertyName property;
  std::u16string value;
};

// A frame of the array form, before its values and its easing are parsed. The
// offset may point to a CSSNumericValue, which the handles of the call hold and
// which is read only once no more script runs, as script may change it.
struct ProcessedKeyframe {
  STACK_ALLOCATED();

 public:
  bindings::BaseKeyframe base;
  std::vector<PropertyValue> values;
};

// The process of one call. What script gave it stays alive through the handles
// of the call, as nothing here opens a scope of its own for them.
class KeyframesParser {
  STACK_ALLOCATED();

 public:
  // `rethrow` is a scope of `exception_state` that is around every use.
  KeyframesParser(v8::Isolate* isolate,
                  Document& document,
                  bindings::ExceptionState& exception_state,
                  const bindings::TryRethrowScope& rethrow)
      : isolate_(isolate),
        document_(document),
        context_(document.ElementSheetParserContext()),
        exception_state_(exception_state),
        rethrow_(rethrow) {}
  KeyframesParser(const KeyframesParser&) = delete;
  KeyframesParser& operator=(const KeyframesParser&) = delete;

  // Each gives nullopt if something threw.
  std::optional<KeyframeVector> ParseArrayForm(
      bindings::ScriptIterator iterator);
  std::optional<KeyframeVector> ParseObjectForm(v8::Local<v8::Object> object);

 private:
  using Offset = bindings::DoubleOrTimelineRangeOffsetOrDOMString;

  bool HadException() const {
    return exception_state_.HadException() || rethrow_.HasCaught();
  }

  // Nullopt for an offset that is as good as none, and if it threw.
  std::optional<ParsedOffset> ParseOffset(
      const bindings::TimelineRangeOffset& offset);
  std::optional<ParsedOffset> ParseOffset(const std::u16string& text);
  // One of a union that has these three among its types.
  template <typename Union>
  std::optional<ParsedOffset> ParseOffsetIn(const Union& offset) {
    if (const double* const fraction = std::get_if<double>(&offset)) {
      return ParsedOffset{.fraction = *fraction};
    }
    if (const auto* const in_range =
            std::get_if<bindings::TimelineRangeOffset>(&offset)) {
      return ParseOffset(*in_range);
    }
    return ParseOffset(std::get<std::u16string>(offset));
  }
  // An empty list if it threw.
  std::vector<std::optional<ParsedOffset>> ParseOffsets(
      const bindings::BasePropertyIndexedKeyframe& keyframe);

  // Calls `visit` with each property of `object` that an animation can set, by
  // its name in script and in CSS, in the order of the names. It stops where
  // `visit` returns false, and returns false if that did or something threw.
  template <typename Visitor>
  bool ForEachAnimatableProperty(v8::Local<v8::Object> object, Visitor visit);

  // SetKeyframeValue(): a value that does not parse gives a console warning.
  void SetPropertyValue(StringKeyframe& keyframe,
                        const PropertyValue& property_value);

  v8::Isolate* const isolate_;
  Document& document_;
  const scoped_refptr<const CssParserContext> context_;
  bindings::ExceptionState& exception_state_;
  const bindings::TryRethrowScope& rethrow_;
};

void SetOffset(Keyframe& keyframe, const ParsedOffset& offset) {
  if (offset.IsInTimelineRange()) {
    keyframe.SetTimelineOffset(
        TimelineOffset{.range_name = offset.range_name,
                       .percent = static_cast<float>(100 * offset.fraction)});
  } else {
    keyframe.SetOffset(offset.fraction);
  }
}

std::optional<ParsedOffset> KeyframesParser::ParseOffset(
    const bindings::TimelineRangeOffset& offset) {
  if (!offset.offset) {
    exception_state_.ThrowTypeError(
        "timeline offset must be a range offset pair.  Missing the offset.");
    return std::nullopt;
  }
  const scoped_refptr<const CssValue> value = (*offset.offset)->ToCssValue();
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(value);
  std::optional<double> percentage;
  if (primitive && primitive->IsPercentage()) {
    percentage = primitive->GetValueIfKnown();
  }
  if (!percentage) {
    exception_state_.ThrowTypeError(
        "CSSNumericValue must be a percentage, resolvable at parse time, for "
        "a keyframe offset");
    return std::nullopt;
  }
  ParsedOffset result{.fraction = *percentage / 100};
  if (offset.range_name && *offset.range_name != u"none") {
    result.range_name = *offset.range_name;
  }
  return result;
}

std::optional<ParsedOffset> KeyframesParser::ParseOffset(
    const std::u16string& text) {
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  CssTokenStream stream(text);
  stream.ConsumeWhitespace();
  const CssTokenStream::State start = stream.Save();

  // <number>
  scoped_refptr<const CssPrimitiveValue> value =
      css_parsing_utils::ConsumeNumber(stream, *context_, local_context,
                                       CssValueRange::kAll);
  if (value && stream.AtEnd()) {
    const std::optional<double> number = value->GetValueIfKnown();
    return number ? std::optional(ParsedOffset{.fraction = *number})
                  : std::nullopt;
  }
  stream.Restore(start);

  // <percentage>
  value = css_parsing_utils::ConsumePercent(stream, *context_, local_context,
                                            CssValueRange::kAll);
  if (value && stream.AtEnd()) {
    const std::optional<double> percentage = value->GetValueIfKnown();
    return percentage
               ? std::optional(ParsedOffset{.fraction = *percentage / 100})
               : std::nullopt;
  }
  stream.Restore(start);

  // <timeline-range-name> <percentage>
  const scoped_refptr<const CssIdentifierValue> range_name =
      css_parsing_utils::ConsumeTimelineRangeName(stream, context_->features());
  if (range_name) {
    value = css_parsing_utils::ConsumePercent(stream, *context_, local_context,
                                              CssValueRange::kAll);
    const auto* const literal = DynamicTo<CssNumericLiteralValue>(value.get());
    if (literal && stream.AtEnd()) {
      return ParsedOffset{.range_name = range_name->CssText(),
                          .fraction = *literal->GetValueIfKnown() / 100};
    }
  }

  exception_state_.ThrowTypeError(
      "timeline offset must be of the form [timeline-range-name] "
      "<percentage>");
  return std::nullopt;
}

std::vector<std::optional<ParsedOffset>> KeyframesParser::ParseOffsets(
    const bindings::BasePropertyIndexedKeyframe& keyframe) {
  std::vector<std::optional<ParsedOffset>> offsets;
  if (!keyframe.offset) {
    return offsets;
  }
  const auto* const list =
      std::get_if<std::vector<std::optional<Offset>>>(&*keyframe.offset);
  if (!list) {
    offsets.push_back(ParseOffsetIn(*keyframe.offset));
    return offsets;
  }
  for (const std::optional<Offset>& offset : *list) {
    offsets.push_back(offset ? ParseOffsetIn(*offset) : std::nullopt);
    if (HadException()) {
      return {};
    }
  }
  return offsets;
}

template <typename Visitor>
bool KeyframesParser::ForEachAnimatableProperty(v8::Local<v8::Object> object,
                                                Visitor visit) {
  const v8::Local<v8::Context> context = isolate_->GetCurrentContext();
  v8::Local<v8::Array> keys;
  if (!object->GetOwnPropertyNames(context).ToLocal(&keys)) {
    return false;
  }
  std::vector<std::u16string> names(keys->Length());
  for (uint32_t i = 0; i < names.size(); ++i) {
    v8::Local<v8::Value> key;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !bindings::FromV8String(isolate_, key, &names[i])) {
      return false;
    }
  }
  std::ranges::sort(names);

  for (const std::u16string& name : names) {
    if (name == u"offset" || name == u"float" || name == u"composite" ||
        name == u"easing") {
      continue;
    }
    const CssPropertyId id =
        KeyframeAttributeToCssProperty(name, context_->features());
    // A page can tell that no other property is read.
    if (id == CssPropertyId::kInvalid ||
        (id != CssPropertyId::kVariable &&
         CssProperty::Get(id).IsAnimationAffecting())) {
      continue;
    }
    if (!visit(name, id == CssPropertyId::kVariable ? CssPropertyName(name)
                                                    : CssPropertyName(id))) {
      return false;
    }
  }
  return true;
}

void KeyframesParser::SetPropertyValue(StringKeyframe& keyframe,
                                       const PropertyValue& property_value) {
  if (keyframe.SetPropertyValue(property_value.property, property_value.value,
                                *context_)) {
    return;
  }
  // The console is that of the document's frame.
  Window* const window = document_.DefaultView();
  if (window && !window->LostFrame()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::StrCat({"Invalid keyframe value for property ",
                      base::UTF16ToUTF8(property_value.name), ": ",
                      base::UTF16ToUTF8(property_value.value)}));
  }
}

std::optional<KeyframeVector> KeyframesParser::ParseArrayForm(
    bindings::ScriptIterator iterator) {
  const v8::Local<v8::Context> context = isolate_->GetCurrentContext();

  // 5. All that runs script comes first.
  std::vector<ProcessedKeyframe> processed;
  while (iterator.Next(isolate_)) {
    const v8::Local<v8::Value> value =
        iterator.GetValue(isolate_).ToLocalChecked();
    if (!value->IsObject() && !value->IsNullOrUndefined()) {
      exception_state_.ThrowTypeError(
          "Keyframes must be objects, or null or undefined");
      return std::nullopt;
    }
    ProcessedKeyframe keyframe;
    if (!bindings::FromV8(isolate_, value, exception_state_, &keyframe.base)) {
      return std::nullopt;
    }
    if (value->IsObject()) {
      const v8::Local<v8::Object> object = value.As<v8::Object>();
      const auto read = [&](const std::u16string& name,
                            CssPropertyName property) {
        v8::Local<v8::Value> property_value;
        if (!object->Get(context, bindings::ToV8String(isolate_, name))
                 .ToLocal(&property_value)) {
          return false;
        }
        if (property_value->IsArray()) {
          // The array form takes no lists.
          return true;
        }
        std::u16string text;
        if (!bindings::FromV8String(isolate_, property_value, &text)) {
          return false;
        }
        keyframe.values.push_back({.name = name,
                                   .property = std::move(property),
                                   .value = std::move(text)});
        return true;
      };
      if (!ForEachAnimatableProperty(object, read)) {
        return std::nullopt;
      }
    }
    processed.push_back(std::move(keyframe));
  }
  if (HadException()) {
    return std::nullopt;
  }

  // 6. The offsets are in order,
  std::vector<std::optional<ParsedOffset>> offsets;
  double previous_offset = -std::numeric_limits<double>::infinity();
  for (const ProcessedKeyframe& keyframe : processed) {
    std::optional<ParsedOffset> offset;
    if (keyframe.base.offset) {
      offset = ParseOffsetIn(*keyframe.base.offset);
      if (HadException()) {
        return std::nullopt;
      }
    }
    if (offset && !offset->IsInTimelineRange()) {
      if (offset->fraction < previous_offset) {
        exception_state_.ThrowTypeError(kOffsetsNotSorted);
        return std::nullopt;
      }
      previous_offset = offset->fraction;
    }
    offsets.push_back(std::move(offset));
  }
  // 7. and in the iteration.
  for (const std::optional<ParsedOffset>& offset : offsets) {
    if (offset && !offset->IsInTimelineRange() &&
        (offset->fraction < 0 || offset->fraction > 1)) {
      exception_state_.ThrowTypeError(kOffsetOutOfRange);
      return std::nullopt;
    }
  }

  // 8.
  KeyframeVector keyframes;
  for (size_t i = 0; i < processed.size(); ++i) {
    auto keyframe = std::make_unique<StringKeyframe>();
    if (offsets[i]) {
      SetOffset(*keyframe, *offsets[i]);
    }
    for (const PropertyValue& value : processed[i].values) {
      SetPropertyValue(*keyframe, value);
    }
    if (const std::optional<CompositeOperation> composite =
            CompositeOperationFromName(processed[i].base.composite)) {
      keyframe->SetComposite(*composite);
    }
    scoped_refptr<const TimingFunction> easing = ParseTimingFunction(
        processed[i].base.easing, &document_, exception_state_);
    if (!easing) {
      return std::nullopt;
    }
    keyframe->SetEasing(std::move(easing));
    keyframes.push_back(std::move(keyframe));
  }
  return keyframes;
}

std::optional<KeyframeVector> KeyframesParser::ParseObjectForm(
    v8::Local<v8::Object> object) {
  const v8::Local<v8::Context> context = isolate_->GetCurrentContext();
  bindings::BasePropertyIndexedKeyframe base;
  if (!bindings::FromV8(isolate_, object, exception_state_, &base)) {
    return std::nullopt;
  }
  const std::vector<std::optional<ParsedOffset>> offsets = ParseOffsets(base);
  if (HadException()) {
    return std::nullopt;
  }
  const auto as_list = [](const auto& string_or_list) {
    const auto* const string = std::get_if<std::u16string>(&string_or_list);
    return string ? std::vector<std::u16string>{*string}
                  : std::get<std::vector<std::u16string>>(string_or_list);
  };
  const std::vector<std::u16string> easings = as_list(base.easing);
  const std::vector<std::u16string> composites = as_list(base.composite);

  // 5.2 to 5.4 Each property has keyframes of its own, evenly spaced, and those
  // at the same offset become one.
  std::map<double, std::unique_ptr<StringKeyframe>> by_offset;
  const auto read = [&](const std::u16string& name,
                        const CssPropertyName& property) {
    v8::Local<v8::Value> property_value;
    bindings::DOMStringOrDOMStringSequence string_or_list;
    if (!object->Get(context, bindings::ToV8String(isolate_, name))
             .ToLocal(&property_value) ||
        !bindings::FromV8DOMStringOrDOMStringSequence(
            isolate_, property_value, exception_state_, &string_or_list)) {
      return false;
    }
    std::vector<std::u16string> values = as_list(string_or_list);
    for (size_t i = 0; i < values.size(); ++i) {
      const double offset =
          values.size() == 1 ? 1 : i / static_cast<double>(values.size() - 1);
      std::unique_ptr<StringKeyframe>& keyframe = by_offset[offset];
      if (!keyframe) {
        keyframe = std::make_unique<StringKeyframe>();
      }
      SetPropertyValue(
          *keyframe,
          {.name = name, .property = property, .value = std::move(values[i])});
    }
    return true;
  };
  if (!ForEachAnimatableProperty(object, read)) {
    return std::nullopt;
  }

  // 5.5 to 8. As all exceptions are TypeErrors, a page cannot tell that the
  // steps are not in the standard's order.
  KeyframeVector keyframes;
  double previous_offset = 0;
  for (auto& [computed_offset, keyframe] : by_offset) {
    const size_t i = keyframes.size();
    if (i < offsets.size() && offsets[i]) {
      if (!offsets[i]->IsInTimelineRange()) {
        const double fraction = offsets[i]->fraction;
        if (fraction < previous_offset) {
          exception_state_.ThrowTypeError(kOffsetsNotSorted);
          return std::nullopt;
        }
        previous_offset = fraction;
        if (fraction < 0 || fraction > 1) {
          exception_state_.ThrowTypeError(kOffsetOutOfRange);
          return std::nullopt;
        }
      }
      SetOffset(*keyframe, *offsets[i]);
    }
    if (!easings.empty()) {
      scoped_refptr<const TimingFunction> easing = ParseTimingFunction(
          easings[i % easings.size()], &document_, exception_state_);
      if (!easing) {
        return std::nullopt;
      }
      keyframe->SetEasing(std::move(easing));
    }
    if (!composites.empty()) {
      if (const std::optional<CompositeOperation> composite =
              CompositeOperationFromName(composites[i % composites.size()])) {
        keyframe->SetComposite(*composite);
      }
    }
    keyframes.push_back(std::move(keyframe));
  }

  // 9. Those that no keyframe takes have to parse too.
  for (size_t i = keyframes.size(); i < easings.size(); ++i) {
    if (!ParseTimingFunction(easings[i], &document_, exception_state_)) {
      return std::nullopt;
    }
  }
  return keyframes;
}

}  // namespace

std::optional<KeyframeVector> ParseKeyframesArgument(
    v8::Isolate* isolate,
    Element* target,
    v8::Local<v8::Object> keyframes,
    bindings::ExceptionState& exception_state) {
  if (keyframes.IsEmpty()) {
    return KeyframeVector();
  }

  const bindings::TryRethrowScope rethrow(isolate, exception_state);
  bindings::ScriptIterator iterator = bindings::ScriptIterator::FromIterable(
      isolate, keyframes, bindings::ScriptIterator::Kind::kSync);
  if (rethrow.HasCaught()) {
    return std::nullopt;
  }

  Document& document =
      target
          ? target->GetDocument()
          : Window::From(isolate, isolate->GetCurrentContext())->GetDocument();
  const ComputedStyle* const style =
      target ? target->GetComputedStyle() : nullptr;
  const WritingDirectionMode writing_direction =
      style ? style->GetWritingDirection()
            : WritingDirectionMode(WritingMode::kHorizontalTb,
                                   TextDirection::kLtr);

  KeyframesParser parser(isolate, document, exception_state, rethrow);
  std::optional<KeyframeVector> parsed =
      iterator.IsNull() ? parser.ParseObjectForm(keyframes)
                        : parser.ParseArrayForm(std::move(iterator));
  if (parsed) {
    for (const std::unique_ptr<Keyframe>& keyframe : *parsed) {
      keyframe->SetLogicalPropertyResolutionContext(writing_direction);
    }
  }
  return parsed;
}

}  // namespace mitto
