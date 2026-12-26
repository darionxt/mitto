// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet_global_scope.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_object_parser.cc

#include "mitto/dom/paint_worklet_global_scope.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_messages.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_paint_worklet_global_scope.h"
#include "mitto/dom/callback_method_retriever.h"
#include "mitto/dom/paint_worklet.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace {

// V8ObjectParser::ParseCSSPropertyList(): the inputProperties of
// `constructor`, of which a name that no property has is dropped.
bool ParseInputProperties(v8::Isolate* isolate,
                          v8::Local<v8::Function> constructor,
                          CSSPaintDefinition& definition,
                          bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> list;
  if (!GetClassProperty(isolate, constructor, "inputProperties", &list,
                        exception_state)) {
    return false;
  }
  if (list->IsNullOrUndefined()) {
    return true;
  }
  std::vector<std::u16string> names;
  if (!ToStringSequence(isolate, list, &names, exception_state)) {
    return false;
  }
  const bindings::RuntimeFeatureSet& features =
      bindings::PerIsolateData::From(isolate)->features();
  for (std::u16string& name : names) {
    const CssPropertyId id = CssPropertyIdFromName(name, features);
    if (id == CssPropertyId::kVariable) {
      definition.custom_invalidation_properties.push_back(std::move(name));
    } else if (id != CssPropertyId::kInvalid) {
      definition.native_invalidation_properties.push_back(id);
    }
  }
  return true;
}

// ParsePaintRenderingContext2DSettings(): the contextOptions of `constructor`,
// a PaintRenderingContext2DSettings, whose one member is alpha.
bool ParseContextOptions(v8::Isolate* isolate,
                         v8::Local<v8::Function> constructor,
                         CSSPaintDefinition& definition,
                         bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> options;
  if (!GetClassProperty(isolate, constructor, "contextOptions", &options,
                        exception_state)) {
    return false;
  }
  if (options->IsNullOrUndefined()) {
    return true;
  }
  if (!options->IsObject()) {
    exception_state.ThrowTypeError(bindings::ExceptionMessages::ValueNotOfType(
        "PaintRenderingContext2DSettings"));
    return false;
  }
  v8::Local<v8::Value> alpha;
  if (!GetClassProperty(isolate, options.As<v8::Object>(), "alpha", &alpha,
                        exception_state)) {
    return false;
  }
  if (!alpha->IsUndefined()) {
    definition.alpha = alpha->BooleanValue(isolate);
  }
  return true;
}

}  // namespace

CSSPaintDefinition::CSSPaintDefinition() = default;
CSSPaintDefinition::CSSPaintDefinition(const CSSPaintDefinition&) = default;
CSSPaintDefinition& CSSPaintDefinition::operator=(const CSSPaintDefinition&) =
    default;
CSSPaintDefinition::~CSSPaintDefinition() = default;

// static
PaintWorkletGlobalScope* PaintWorkletGlobalScope::Create(
    Window& window,
    WorkletModuleResponsesMap& module_responses_map) {
  return bindings::MakeGarbageCollected<PaintWorkletGlobalScope>(
      window, module_responses_map);
}

PaintWorkletGlobalScope::PaintWorkletGlobalScope(
    Window& window,
    WorkletModuleResponsesMap& module_responses_map)
    : WorkletGlobalScope(window, module_responses_map) {}

PaintWorkletGlobalScope::~PaintWorkletGlobalScope() = default;

const bindings::WrapperTypeInfo* PaintWorkletGlobalScope::GetWrapperTypeInfo()
    const {
  return &bindings::V8PaintWorkletGlobalScope::kWrapperTypeInfo;
}

double PaintWorkletGlobalScope::DevicePixelRatio() const {
  return GetWindow().DevicePixelRatio();
}

void PaintWorkletGlobalScope::RegisterPaint(
    const std::u16string& name,
    v8::Local<v8::Function> paint_ctor,
    bindings::ExceptionState& exception_state) {
  if (name.empty()) {
    exception_state.ThrowTypeError("The empty string is not a valid name.");
    return;
  }
  if (paint_definitions_.contains(name)) {
    exception_state.ThrowDOMException(
        "InvalidModificationError",
        base::StrCat({"A class with name:'", base::UTF16ToUTF8(name),
                      "' is already registered."}));
    return;
  }
  if (!paint_ctor->IsConstructor()) {
    exception_state.ThrowTypeError(
        "The provided callback is not a constructor.");
    return;
  }
  v8::Isolate* const isolate = exception_state.GetIsolate();
  CSSPaintDefinition definition;
  // Not inputArguments, which Blink reads only with its feature
  // CSSPaintAPIArguments, an experimental one.
  if (!ParseInputProperties(isolate, paint_ctor, definition, exception_state) ||
      !ParseContextOptions(isolate, paint_ctor, definition, exception_state)) {
    return;
  }
  v8::Local<v8::Object> prototype;
  v8::Local<v8::Function> paint;
  if (!GetPrototypeObject(isolate, paint_ctor, &prototype, exception_state) ||
      !GetMethodOrThrow(isolate, prototype, "paint", &paint, exception_state)) {
    return;
  }
  // The getters that ran may have registered the name, which this replaces.
  const CSSPaintDefinition& registered =
      paint_definitions_.insert_or_assign(name, std::move(definition))
          .first->second;
  GetWindow().PaintWorklet()->RegisterCSSPaintDefinition(name, registered,
                                                         exception_state);
}

const CSSPaintDefinition* PaintWorkletGlobalScope::FindDefinition(
    const std::u16string& name) const {
  const auto it = paint_definitions_.find(name);
  return it == paint_definitions_.end() ? nullptr : &it->second;
}

}  // namespace mitto
