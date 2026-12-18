// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/style_environment_variables.cc

#include "mitto/style/environment_variables.h"

namespace mitto {

scoped_refptr<const CssVariableData> EnvironmentVariable(
    std::u16string_view name) {
  static constexpr struct {
    std::u16string_view name;
    std::u16string_view value;
  } kVariables[] = {
      {u"safe-area-inset-top", u"0px"},
      {u"safe-area-inset-left", u"0px"},
      {u"safe-area-inset-bottom", u"0px"},
      {u"safe-area-inset-right", u"0px"},
      {u"safe-area-max-inset-top", u"0px"},
      {u"safe-area-max-inset-left", u"0px"},
      {u"safe-area-max-inset-bottom", u"0px"},
      {u"safe-area-max-inset-right", u"0px"},
      {u"keyboard-inset-top", u"0px"},
      {u"keyboard-inset-left", u"0px"},
      {u"keyboard-inset-bottom", u"0px"},
      {u"keyboard-inset-right", u"0px"},
      {u"keyboard-inset-width", u"0px"},
      {u"keyboard-inset-height", u"0px"},
      {u"preferred-text-scale", u"1"},
  };
  for (const auto& variable : kVariables) {
    if (variable.name == name) {
      return CssVariableData::Create(
          variable.value, /*is_animation_tainted=*/false,
          /*is_attr_tainted=*/false, /*has_references=*/false);
    }
  }
  return nullptr;
}

}  // namespace mitto
