// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/layout_text_control_multi_line.h"

#include "mitto/dom/html_text_area_element.h"

namespace mitto {

LayoutTextControlMultiLine::LayoutTextControlMultiLine(
    HTMLTextAreaElement* element)
    : LayoutBlockFlow(element) {}

const char* LayoutTextControlMultiLine::GetName() const {
  return "LayoutTextControlMultiLine";
}

bool LayoutTextControlMultiLine::IsTextArea() const {
  return true;
}

bool LayoutTextControlMultiLine::CreatesNewFormattingContext() const {
  return true;
}

}  // namespace mitto
