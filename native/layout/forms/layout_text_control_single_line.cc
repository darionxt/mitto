// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/layout_text_control_single_line.h"

#include "mitto/dom/html_input_element.h"

namespace mitto {

LayoutTextControlSingleLine::LayoutTextControlSingleLine(
    HTMLInputElement* element)
    : LayoutBlockFlow(element) {}

const char* LayoutTextControlSingleLine::GetName() const {
  return "LayoutTextControlSingleLine";
}

bool LayoutTextControlSingleLine::IsTextField() const {
  return true;
}

bool LayoutTextControlSingleLine::CreatesNewFormattingContext() const {
  return true;
}

}  // namespace mitto
