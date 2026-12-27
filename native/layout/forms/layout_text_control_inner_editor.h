// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of the inner editor of an input or a <textarea>. In a <textarea>,
// each line of the value is in an anonymous block of its own, with the <br>
// that ends it.
//
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_inner_editor.h
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control_inner_editor.cc

#ifndef MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_INNER_EDITOR_H_
#define MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_INNER_EDITOR_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

class ComputedStyle;
class TextControlInnerEditorElement;

class LayoutTextControlInnerEditor final : public LayoutBlockFlow {
 public:
  explicit LayoutTextControlInnerEditor(TextControlInnerEditorElement* element);

  const char* GetName() const override;
  bool IsTextControlInnerEditor() const override;

  // Whether it is that of a <textarea>.
  bool IsMultiline() const { return is_multiline_; }

  const LayoutObject* ScrollerForTextOverflow() const override;
  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  scoped_refptr<const ComputedStyle> CreateAnonymousChildStyle(
      EDisplay display) const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  LayoutBlockFlow* AddLine(LayoutObject* before_line);

  const bool is_multiline_;
};

template <>
struct DowncastTraits<LayoutTextControlInnerEditor> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTextControlInnerEditor();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_LAYOUT_TEXT_CONTROL_INNER_EDITOR_H_
