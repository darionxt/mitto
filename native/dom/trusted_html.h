// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedHTML: HTML that a policy made, which converts to its
// string. fromLiteral() is behind TrustedTypesFromLiteral, which is not on for
// stable, so a page has none.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_html.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_html.cc

#ifndef MITTO_DOM_TRUSTED_HTML_H_
#define MITTO_DOM_TRUSTED_HTML_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class TrustedHTML final : public bindings::ScriptWrappable {
 public:
  explicit TrustedHTML(std::u16string data);
  ~TrustedHTML() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The string it holds, as Blink's toString() gives it.
  const std::u16string& Data() const { return data_; }

  // The members of the interface.
  const std::u16string& ToString() const { return data_; }
  const std::u16string& ToJSON() const { return data_; }

 private:
  const std::u16string data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_HTML_H_
