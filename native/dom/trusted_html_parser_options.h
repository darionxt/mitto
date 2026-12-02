// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedHTMLParserOptions, as Blink's: options of the unsafe
// HTML-setting methods that a policy's createParserOptions() vetted, which
// hold a copy of the Sanitizer that its callback gave, if any, and whether the
// markup's scripts run. A page reads nothing of it; setHTMLUnsafe(),
// Document.parseHTMLUnsafe() and the unsafe positional and stream methods take
// it (fragment_parser.h, html_stream.h).
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_html_parser_options.h

#ifndef MITTO_DOM_TRUSTED_HTML_PARSER_OPTIONS_H_
#define MITTO_DOM_TRUSTED_HTML_PARSER_OPTIONS_H_

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/sanitizer.h"

namespace mitto {

class TrustedHTMLParserOptions final : public bindings::ScriptWrappable {
 public:
  TrustedHTMLParserOptions(std::optional<SanitizerConfiguration> sanitizer,
                           bool run_scripts);
  ~TrustedHTMLParserOptions() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Blink's EffectiveSanitizer(): the configuration of the Sanitizer that the
  // options name, or none.
  const std::optional<SanitizerConfiguration>& EffectiveSanitizer() const {
    return sanitizer_;
  }
  bool RunScripts() const { return run_scripts_; }

 private:
  const std::optional<SanitizerConfiguration> sanitizer_;
  const bool run_scripts_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_HTML_PARSER_OPTIONS_H_
