// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet.cc
// Upstream: third_party/blink/renderer/modules/csspaint/document_paint_definition.cc

#include "mitto/dom/paint_worklet.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/window.h"

namespace mitto {

PaintWorklet::PaintWorklet(Window& window) : Worklet(window) {}

PaintWorklet::~PaintWorklet() = default;

void PaintWorklet::RegisterCSSPaintDefinition(
    const std::u16string& name,
    const CSSPaintDefinition& definition,
    bindings::ExceptionState& exception_state) {
  const auto [it, inserted] =
      document_definition_map_.try_emplace(name, definition);
  std::optional<CSSPaintDefinition>& existing = it->second;
  if (inserted || !existing || *existing == definition) {
    return;
  }
  existing.reset();
  exception_state.ThrowDOMException(
      "NotSupportedError",
      base::StrCat({"A class with name:'", base::UTF16ToUTF8(name),
                    "' was registered with a different definition."}));
}

bool PaintWorklet::NeedsToCreateGlobalScope(size_t count) const {
  return count < kNumGlobalScopesPerThread;
}

WorkletGlobalScope* PaintWorklet::CreateGlobalScope(
    Window& window,
    WorkletScopeFactory& factory) {
  return factory.CreatePaintWorkletGlobalScope(window, ModuleResponsesMap());
}

}  // namespace mitto
