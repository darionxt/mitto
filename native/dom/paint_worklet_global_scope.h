// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet_global_scope.h
// Upstream: third_party/blink/renderer/modules/csspaint/css_paint_definition.h

#ifndef MITTO_DOM_PAINT_WORKLET_GLOBAL_SCOPE_H_
#define MITTO_DOM_PAINT_WORKLET_GLOBAL_SCOPE_H_

#include <map>
#include <string>
#include <vector>

#include "mitto/css/css_property.h"
#include "mitto/dom/worklet_global_scope.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// What registerPaint() keeps of a class. A Page paints nothing, so that the
// class is never made and its paint() never called, and neither is kept.
struct CSSPaintDefinition {
  CSSPaintDefinition();
  CSSPaintDefinition(const CSSPaintDefinition&);
  CSSPaintDefinition& operator=(const CSSPaintDefinition&);
  ~CSSPaintDefinition();

  friend bool operator==(const CSSPaintDefinition&,
                         const CSSPaintDefinition&) = default;

  // Its inputProperties: those of CSS, and the custom ones.
  std::vector<CssPropertyId> native_invalidation_properties;
  std::vector<std::u16string> custom_invalidation_properties;
  // Its contextOptions' alpha.
  bool alpha = true;
};

class PaintWorkletGlobalScope final : public WorkletGlobalScope {
 public:
  // A new scope of the paint worklet of `window`, on the current isolate.
  static PaintWorkletGlobalScope* Create(
      Window& window,
      WorkletModuleResponsesMap& module_responses_map);

  PaintWorkletGlobalScope(Window& window,
                          WorkletModuleResponsesMap& module_responses_map);
  ~PaintWorkletGlobalScope() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  double DevicePixelRatio() const;
  void RegisterPaint(const std::u16string& name,
                     v8::Local<v8::Function> paint_ctor,
                     bindings::ExceptionState& exception_state);

  // What registerPaint() registered under `name`, or null.
  const CSSPaintDefinition* FindDefinition(const std::u16string& name) const;

 private:
  std::map<std::u16string, CSSPaintDefinition> paint_definitions_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAINT_WORKLET_GLOBAL_SCOPE_H_
