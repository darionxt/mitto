// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/layout_text_control_inner_editor.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

LayoutTextControlInnerEditor::LayoutTextControlInnerEditor(
    TextControlInnerEditorElement* element)
    : LayoutBlockFlow(element),
      is_multiline_(element->OwnerShadowHost()->HasHTMLTagName(u"textarea")) {}

const char* LayoutTextControlInnerEditor::GetName() const {
  return "LayoutTextControlInnerEditor";
}

bool LayoutTextControlInnerEditor::IsTextControlInnerEditor() const {
  return true;
}

LayoutBlockFlow* LayoutTextControlInnerEditor::AddLine(
    LayoutObject* before_line) {
  auto* const line = To<LayoutBlockFlow>(CreateAnonymousBlock());
  LayoutBlockFlow::AddChild(line, before_line);
  return line;
}

void LayoutTextControlInnerEditor::AddChild(LayoutObject* new_child,
                                            LayoutObject* before_child) {
  if (!is_multiline_) {
    LayoutBlockFlow::AddChild(new_child, before_child);
    return;
  }

  // Of a value "line1\nline2\n", the element has the children
  //
  //   Text "line1", <br>, Text "line2", <br>, <br id="textarea-placeholder-
  //   break">
  //
  // and this has three anonymous blocks: one with "line1" and its <br>, one
  // with "line2" and its <br>, and one with the last <br>. Nothing puts another
  // element in it here, as Blink's editing does for a while.
  if (!before_child) {
    auto* const last_line = DynamicTo<LayoutBlockFlow>(LastChild());
    if (last_line && !last_line->LastChild()->IsBR()) {
      last_line->AddChild(new_child);
      return;
    }
    AddLine(/*before_line=*/nullptr)->AddChild(new_child);
    return;
  }

  DCHECK(FirstChild());
  auto* const before_line = To<LayoutBlockFlow>(before_child->Parent());
  CHECK(before_line->IsAnonymous());

  if (!new_child->IsBR()) {
    before_line->AddChild(new_child, before_child);
    return;
  }
  LayoutBlockFlow* const line = AddLine(before_line);
  before_line->MoveChildrenTo(line, before_line->FirstChild(), before_child,
                              /*before_child=*/nullptr,
                              /*full_remove_insert=*/true);
  line->AddChild(new_child);
}

const LayoutObject* LayoutTextControlInnerEditor::ScrollerForTextOverflow()
    const {
  if (!is_multiline_) {
    return this;
  }
  // Unlike an <input>, a textarea scrolls on its host rather than on the inner
  // editor.
  const LayoutObject* const host = Parent();
  CHECK(host);
  CHECK(host->IsTextArea());
  return host;
}

scoped_refptr<const ComputedStyle>
LayoutTextControlInnerEditor::CreateAnonymousChildStyle(
    EDisplay display) const {
  if (!is_multiline_) {
    return LayoutBlockFlow::CreateAnonymousChildStyle(display);
  }
  // The anonymous blocks are the textarea's lines. text-overflow is not
  // inherited, so hand it to them explicitly.
  const scoped_refptr<const ComputedStyle> style =
      LayoutBlockFlow::CreateAnonymousChildStyle(display);
  ComputedStyleBuilder builder(*style);
  builder.SetTextOverflow(Style().TextOverflow());
  return builder.BuildStyle();
}

void LayoutTextControlInnerEditor::StyleDidChange(
    const ComputedStyle* old_style,
    const ComputedStyle& new_style) {
  LayoutBlockFlow::StyleDidChange(old_style, new_style);

  if (old_style && old_style->UsedUserModify() != new_style.UsedUserModify() &&
      !FirstChild()) {
    // If this has no children and the UserModify state is changed from
    // non-editable to editable, the box height was zero and this box should be
    // relayout to ensure one-line height.
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
  }
}

}  // namespace mitto
