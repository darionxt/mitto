// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedScriptURL: a script's URL that a policy made, which
// converts to its string. fromLiteral() is behind TrustedTypesFromLiteral,
// which is not on for stable, so a page has none.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script_url.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script_url.cc

#ifndef MITTO_DOM_TRUSTED_SCRIPT_URL_H_
#define MITTO_DOM_TRUSTED_SCRIPT_URL_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class TrustedScriptURL final : public bindings::ScriptWrappable {
 public:
  explicit TrustedScriptURL(std::u16string data);
  ~TrustedScriptURL() override;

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

#endif  // MITTO_DOM_TRUSTED_SCRIPT_URL_H_
