// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of an input with a text field.
//
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_single_line.h
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_single_line.cc

#ifndef MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_SINGLE_LINE_H_
#define MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_SINGLE_LINE_H_

#include "mitto/layout/layout_block_flow.h"

namespace mitto {

class HTMLInputElement;

class LayoutTextControlSingleLine final : public LayoutBlockFlow {
 public:
  explicit LayoutTextControlSingleLine(HTMLInputElement* element);

  const char* GetName() const override;
  bool IsTextField() const override;
  bool CreatesNewFormattingContext() const override;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_SINGLE_LINE_H_
