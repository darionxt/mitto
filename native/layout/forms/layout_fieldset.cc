// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/forms/layout_fieldset.h"

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

LayoutFieldset::LayoutFieldset(Element* element) : LayoutBlockFlow(element) {
  SetChildrenInline(false);
}

const char* LayoutFieldset::GetName() const {
  return "LayoutFieldset";
}

bool LayoutFieldset::IsFieldset() const {
  return true;
}

bool LayoutFieldset::CreatesNewFormattingContext() const {
  return true;
}

LayoutBox* LayoutFieldset::ContentLayoutBox() {
  return FindAnonymousFieldsetContentBox();
}

bool LayoutFieldset::RespectsCSSOverflow() const {
  return false;
}

LayoutBlock* LayoutFieldset::FindAnonymousFieldsetContentBox() const {
  LayoutObject* const first_child = FirstChild();
  if (!first_child) {
    return nullptr;
  }
  if (first_child->IsAnonymous()) {
    return To<LayoutBlock>(first_child);
  }
  LayoutObject* const last_child = first_child->NextSibling();
  DCHECK(!last_child || !last_child->NextSibling());
  return last_child && last_child->IsAnonymous() ? To<LayoutBlock>(last_child)
                                                 : nullptr;
}

void LayoutFieldset::AddChild(LayoutObject* new_child,
                              LayoutObject* before_child) {
  // https://html.spec.whatwg.org/C/#the-fieldset-and-legend-elements
  // > * If the element has a rendered legend, then that element is expected
  // >   to be the first child box.
  // > * The anonymous fieldset content box is expected to appear after the
  // >   rendered legend and is expected to contain the content (including
  // >   the '::before' and '::after' pseudo-elements) of the fieldset
  // >   element except for the rendered legend, if there is one.
  if (new_child->IsRenderedLegendCandidate() && !FindInFlowLegend()) {
    LayoutBlockFlow::AddChild(new_child, FirstChild());
    return;
  }

  LayoutBlock* const fieldset_content = FindAnonymousFieldsetContentBox();
  // The box has it from the moment that it is in the tree.
  CHECK(fieldset_content);

  // Adjust before_child so that it avoids the <legend>. As in Blink, the child
  // comes last if the next node has no box, even if a later one has.
  if (before_child && before_child->IsRenderedLegend()) {
    const Node* const next =
        layout_tree_builder_traversal::NextLayoutSibling(
            *before_child->GetNode());
    // Blink takes the box as it is. But one in the top layer isn't in the
    // content, and a text may be in an anonymous inline box.
    before_child = layout_tree_builder_traversal::InsertionPointFor(
        next ? next->GetLayoutObject() : nullptr);
    if (before_child && !before_child->IsDescendantOf(fieldset_content)) {
      before_child = nullptr;
    }
  }

  fieldset_content->AddChild(new_child, before_child);
}

void LayoutFieldset::InsertedIntoTree() {
  LayoutBlockFlow::InsertedIntoTree();

  if (FindAnonymousFieldsetContentBox()) {
    return;
  }

  // We wrap everything inside an anonymous child, which will take care of the
  // fieldset contents. This parent will only be responsible for the fieldset
  // border and the rendered legend, if there is one. Everything else will be
  // done by the anonymous child. This includes display type, multicol,
  // scrollbars, and even padding.
  EDisplay display = EDisplay::kFlowRoot;
  switch (Style().Display()) {
    case EDisplay::kFlex:
    case EDisplay::kInlineFlex:
      display = EDisplay::kFlex;
      break;
    case EDisplay::kGrid:
    case EDisplay::kInlineGrid:
      display = EDisplay::kGrid;
      break;
    default:
      break;
  }

  LayoutBlock* const fieldset_content =
      CreateAnonymousWithParentAndDisplay(this, display);
  LayoutBox::AddChild(fieldset_content);
  // The box got its style before it had a parent, but which positioned boxes it
  // contains depends on that, too.
  fieldset_content->ReapplyStyle();
}

void LayoutFieldset::StyleDidChange(const ComputedStyle* old_style,
                                    const ComputedStyle& new_style) {
  LayoutBlockFlow::StyleDidChange(old_style, new_style);

  // The box of the content contains the positioned boxes that this one does.
  // Its own style, which may be the same as before, doesn't show that.
  if (LayoutBlock* const fieldset_content = FindAnonymousFieldsetContentBox()) {
    fieldset_content->ReapplyStyle();
  }
}

scoped_refptr<const ComputedStyle> LayoutFieldset::CreateAnonymousChildStyle(
    EDisplay display) const {
  ComputedStyleBuilder child_style_builder(
      *LayoutBlockFlow::CreateAnonymousChildStyle(display));

  // Inherit all properties listed here:
  // https://html.spec.whatwg.org/C/#anonymous-fieldset-content-box
  const ComputedStyle& style = Style();

  child_style_builder.SetAlignContent(style.AlignContent());
  child_style_builder.SetAlignItems(style.AlignItems());

  child_style_builder.SetBorderBottomLeftRadius(style.BorderBottomLeftRadius());
  child_style_builder.SetBorderBottomRightRadius(
      style.BorderBottomRightRadius());
  child_style_builder.SetBorderTopLeftRadius(style.BorderTopLeftRadius());
  child_style_builder.SetBorderTopRightRadius(style.BorderTopRightRadius());

  child_style_builder.SetPaddingTop(style.PaddingTop());
  child_style_builder.SetPaddingRight(style.PaddingRight());
  child_style_builder.SetPaddingBottom(style.PaddingBottom());
  child_style_builder.SetPaddingLeft(style.PaddingLeft());

  child_style_builder.SetBoxDecorationBreak(style.BoxDecorationBreak());

  if (style.SpecifiesColumns() && AllowsColumns()) {
    if (!style.HasAutoColumnCount()) {
      child_style_builder.SetColumnCount(style.ColumnCount());
    }
    if (!style.HasAutoColumnWidth()) {
      child_style_builder.SetColumnWidth(style.ColumnWidth());
    }
    if (!style.HasAutoColumnHeight()) {
      child_style_builder.SetColumnHeight(style.ColumnHeight());
    }
    child_style_builder.SetColumnWrap(style.ColumnWrap());
  }
  child_style_builder.SetColumnGap(style.ColumnGap());
  child_style_builder.SetColumnFill(style.GetColumnFill());
  child_style_builder.SetColumnRuleColor(style.ColumnRuleColor());
  child_style_builder.SetRowRuleColor(style.RowRuleColor());
  child_style_builder.SetColumnRuleStyle(style.ColumnRuleStyle());
  child_style_builder.SetRowRuleStyle(style.RowRuleStyle());
  child_style_builder.SetColumnRuleWidth(style.ColumnRuleWidth());
  child_style_builder.SetRowRuleWidth(style.RowRuleWidth());

  child_style_builder.SetColumnRuleBreak(style.ColumnRuleBreak());
  child_style_builder.SetRowRuleBreak(style.RowRuleBreak());
  child_style_builder.SetRuleOverlap(style.RuleOverlap());
  child_style_builder.SetColumnRuleVisibilityItems(
      style.ColumnRuleVisibilityItems());
  child_style_builder.SetRowRuleVisibilityItems(style.RowRuleVisibilityItems());
  child_style_builder.SetColumnRuleInsetCapStart(
      style.ColumnRuleInsetCapStart());
  child_style_builder.SetColumnRuleInsetCapEnd(style.ColumnRuleInsetCapEnd());
  child_style_builder.SetColumnRuleInsetJunctionStart(
      style.ColumnRuleInsetJunctionStart());
  child_style_builder.SetColumnRuleInsetJunctionEnd(
      style.ColumnRuleInsetJunctionEnd());
  child_style_builder.SetRowRuleInsetCapStart(style.RowRuleInsetCapStart());
  child_style_builder.SetRowRuleInsetCapEnd(style.RowRuleInsetCapEnd());
  child_style_builder.SetRowRuleInsetJunctionStart(
      style.RowRuleInsetJunctionStart());
  child_style_builder.SetRowRuleInsetJunctionEnd(
      style.RowRuleInsetJunctionEnd());

  child_style_builder.SetFlexDirection(style.FlexDirection());
  child_style_builder.SetFlexWrap(style.FlexWrap());

  child_style_builder.SetGridAutoColumns(style.GridAutoColumns());
  child_style_builder.SetGridAutoFlow(style.GetGridAutoFlow());
  child_style_builder.SetGridAutoRows(style.GridAutoRows());
  child_style_builder.SetGridColumnEnd(style.GridColumnEnd());
  child_style_builder.SetGridColumnStart(style.GridColumnStart());
  child_style_builder.SetGridRowEnd(style.GridRowEnd());
  child_style_builder.SetGridRowStart(style.GridRowStart());

  // grid-template-columns, grid-template-rows, grid-template-areas
  child_style_builder.SetGridTemplateColumns(
      style.SpecifiedGridTemplateColumns());
  child_style_builder.SetGridTemplateRows(style.SpecifiedGridTemplateRows());
  child_style_builder.SetGridTemplateAreas(style.GridTemplateAreas());

  child_style_builder.SetRowGap(style.RowGap());

  child_style_builder.SetJustifyContent(style.JustifyContent());
  child_style_builder.SetJustifyItems(style.JustifyItems());
  child_style_builder.SetOverflowX(style.OverflowX());
  child_style_builder.SetOverflowY(style.OverflowY());
  child_style_builder.SetScrollbarGutter(style.ScrollbarGutter());
  child_style_builder.SetUnicodeBidi(style.GetUnicodeBidi());
  return child_style_builder.BuildStyle();
}

// static
LayoutBox* LayoutFieldset::FindInFlowLegend(const LayoutBlock& fieldset) {
  DCHECK(fieldset.IsFieldset());
  for (LayoutObject* legend = fieldset.FirstChild(); legend;
       legend = legend->NextSibling()) {
    if (legend->IsRenderedLegendCandidate()) {
      return To<LayoutBox>(legend);
    }
  }
  return nullptr;
}

}  // namespace mitto
