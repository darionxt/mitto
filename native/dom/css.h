// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The CSS namespace: a static method for each of its members that has
// behaviour, which the bindings call, as Blink calls its CSS class and the
// classes that its partial namespaces name with [ImplementedAs]. Those of a
// partial namespace come here too, each beside the others of its file, so
// that a member gets its behaviour from a method here and its name in the
// namespace's entry in native/bindings/interfaces.gni. Its other members are
// Known Gaps.
//
// Upstream: third_party/blink/renderer/core/highlight/css_highlight_registry.cc

#ifndef MITTO_DOM_CSS_H_
#define MITTO_DOM_CSS_H_

namespace mitto {

class HighlightRegistry;

class CSS final {
 public:
  CSS() = delete;

  // CSS.highlights, of the partial namespace of the CSS Custom Highlight API:
  // the current window's registry, as Blink's
  // CSSHighlightRegistry::highlights() gives it.
  static HighlightRegistry* Highlights();
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_H_
