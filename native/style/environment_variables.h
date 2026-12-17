// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The variables of the user agent that env() reads.
//
// Upstream: third_party/blink/renderer/core/css/style_environment_variables.h
// Upstream: third_party/blink/renderer/core/css/style_environment_variables.cc

#ifndef MITTO_STYLE_ENVIRONMENT_VARIABLES_H_
#define MITTO_STYLE_ENVIRONMENT_VARIABLES_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

// The value of a variable without indices in a desktop window with a title bar
// of its own, whose display has one segment and no cutout, or null if there is
// none of the name there. The variables with indices, which a display with more
// segments has, are none of these.
scoped_refptr<const CssVariableData> EnvironmentVariable(
    std::u16string_view name);

}  // namespace mitto

#endif  // MITTO_STYLE_ENVIRONMENT_VARIABLES_H_
