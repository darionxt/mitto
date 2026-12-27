// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a <textarea>, which scrolls its text itself, where that of an
// input lets the inner editor do it.
//
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_multi_line.h
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_multi_line.cc

#ifndef MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_MULTI_LINE_H_
#define MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_MULTI_LINE_H_

#include "mitto/layout/layout_block_flow.h"

namespace mitto {

class HTMLTextAreaElement;

class LayoutTextControlMultiLine final : public LayoutBlockFlow {
 public:
  explicit LayoutTextControlMultiLine(HTMLTextAreaElement* element);

  const char* GetName() const override;
  bool IsTextArea() const override;
  bool CreatesNewFormattingContext() const override;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_MULTI_LINE_H_
