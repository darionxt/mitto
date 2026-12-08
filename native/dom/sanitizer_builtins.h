// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Sanitizer API's built-in configurations, as Blink's SanitizerBuiltins
// gives them: the safe default, which Blink's script generates from
// builtins_default_config.json, the unsafe default, which keeps all, the
// baseline that removeUnsafe() removes, from builtins_baseline_config.json,
// and the elements that a configuration may not replace with their children.
// Each is made once for the process and never changes.
//
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_builtins.h
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_builtins.cc

#ifndef MITTO_DOM_SANITIZER_BUILTINS_H_
#define MITTO_DOM_SANITIZER_BUILTINS_H_

#include "mitto/dom/sanitizer.h"

namespace mitto {

class SanitizerBuiltins {
 public:
  SanitizerBuiltins() = delete;

  static const SanitizerConfiguration& DefaultSafe();
  static const SanitizerConfiguration& DefaultUnsafe();
  static const SanitizerConfiguration& Baseline();
  // https://html.spec.whatwg.org/#built-in-non-replaceable-elements-list
  static const SanitizerNameSet& NonReplaceableElements();
};

}  // namespace mitto

#endif  // MITTO_DOM_SANITIZER_BUILTINS_H_
