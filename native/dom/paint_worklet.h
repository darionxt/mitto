// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet.h
// Upstream: third_party/blink/renderer/modules/csspaint/document_paint_definition.h

#ifndef MITTO_DOM_PAINT_WORKLET_H_
#define MITTO_DOM_PAINT_WORKLET_H_

#include <stddef.h>

#include <map>
#include <optional>
#include <string>

#include "mitto/dom/paint_worklet_global_scope.h"
#include "mitto/dom/worklet.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// CSS.paintWorklet, of a window. A Page paints nothing, so that no scope is
// chosen to paint with, and no image waits for a name to be registered.
class PaintWorklet final : public Worklet {
 public:
  // The scopes of the main thread. Chrome has as many on the compositor's
  // thread, which take the modules from the first ones' responses, and only
  // say the same in the console again.
  static constexpr size_t kNumGlobalScopesPerThread = 2;

  explicit PaintWorklet(Window& window);
  ~PaintWorklet() override;

  // One of the scopes has registered `definition` under `name`, which every
  // scope registers alike, or no one may use it any more.
  void RegisterCSSPaintDefinition(const std::u16string& name,
                                  const CSSPaintDefinition& definition,
                                  bindings::ExceptionState& exception_state);

 private:
  // Worklet:
  bool NeedsToCreateGlobalScope(size_t count) const override;
  WorkletGlobalScope* CreateGlobalScope(Window& window,
                                        WorkletScopeFactory& factory) override;

  // The document paint definitions, none where two scopes' differ.
  std::map<std::u16string, std::optional<CSSPaintDefinition>>
      document_definition_map_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAINT_WORKLET_H_
