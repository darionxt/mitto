// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/highlight/css_highlight_registry.cc

#include "mitto/dom/css.h"

#include "mitto/dom/highlight_registry.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
HighlightRegistry* CSS::Highlights() {
  // The window of the current realm, the namespace object's, as Blink's
  // ScriptState gives it, which a saved CSS of another window keeps.
  return HighlightRegistry::From(Window::Current());
}

}  // namespace mitto
