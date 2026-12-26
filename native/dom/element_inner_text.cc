// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/element_inner_text.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/table/layout_table_row.h"
#include "mitto/layout/table/layout_table_section.h"
#include "mitto/style/computed_style.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// ElementTraversal::Next() and NextSkippingChildren(): `node` or the first
// element after it in tree order that is in `stay_within`, or null.
const Element* ElementFrom(const Node* node, const Node& stay_within) {
  while (node && !node->IsElementNode()) {
    node = node->NextInTree(&stay_within);
  }
  return static_cast<const Element*>(node);
}

const Element* NextElement(const Element& element, const Node& stay_within) {
  return ElementFrom(element.NextInTree(&stay_within), stay_within);
}

const Element* NextElementSkippingChildren(const Element& element,
                                           const Node& stay_within) {
  return ElementFrom(element.NextInTreeSkippingChildren(&stay_within),
                     stay_within);
}

// GetComputedStyleForElementOrLayoutObject(): null for an element in
// `display: none` and for any other node without a box.
const ComputedStyle* StyleOf(const Node& node) {
  if (node.IsElementNode()) {
    return static_cast<const Element&>(node).BoxStyle();
  }
  const LayoutObject* const box = node.GetLayoutObject();
  return box ? &box->Style() : nullptr;
}

// The implementation of Element#innerText algorithm[1].
// [1]
// https://html.spec.whatwg.org/C/#the-innertext-idl-attribute
class ElementInnerTextCollector final {
  STACK_ALLOCATED();

 public:
  ElementInnerTextCollector() = default;
  ElementInnerTextCollector(const ElementInnerTextCollector&) = delete;
  ElementInnerTextCollector& operator=(const ElementInnerTextCollector&) =
      delete;

  std::u16string RunOn(Element& element);

 private:
  // Result characters of innerText collection steps.
  class Result final {
   public:
    Result() = default;
    Result(const Result&) = delete;
    Result& operator=(const Result&) = delete;

    void EmitNewline();
    void EmitRequiredLineBreak(size_t count);
    void EmitTab();
    void EmitText(std::u16string_view text);
    std::u16string Finish() { return std::move(text_); }

   private:
    void FlushRequiredLineBreak();

    std::u16string text_;
    size_t required_line_break_count_ = 0;
  };

  // Returns true if used value of "display" is block-level.
  static bool IsDisplayBlockLevel(const LayoutObject& box);
  static bool ShouldEmitNewlineForTableRow(const LayoutTableRow& row);

  void ProcessChildren(const Node& container);
  void ProcessChildrenWithRequiredLineBreaks(const Node& node,
                                             size_t required_line_break_count);
  void ProcessNode(const Node& node);
  void ProcessOptionElement(const HTMLOptionElement& option);
  void ProcessOptGroupElement(const Element& optgroup);
  void ProcessSelectElement(const Element& select);
  void ProcessLayoutText(const LayoutText& layout_text);
  void ProcessTextNode(const LayoutText& layout_text);

  // Result character buffer.
  Result result_;
};

std::u16string ElementInnerTextCollector::RunOn(Element& element) {
  // 1. If this element is locked or a part of a locked subtree, then it is
  // hidden from view (and also possibly not laid out) and innerText should be
  // empty.
  if (IsContentHidden(element)) {
    return std::u16string();
  }

  // 2. If this element is not being rendered, or if the user agent is a non-CSS
  // user agent, then return the same value as the textContent IDL attribute on
  // this element.
  // Note: To pass WPT test, case we don't use |textContent| for
  // "display:content". See [1] for discussion about "display:contents" and
  // "being rendered".
  // [1] https://github.com/whatwg/html/issues/1837
  if (!element.GetLayoutObject() &&
      !layout_tree_builder_traversal::HasDisplayContentsStyle(element)) {
    return element.TextContentForBinding().value_or(std::u16string());
  }

  // 3. Let results be a new empty list.
  // 4. For each child node node of this element:
  //   1. Let current be the list resulting in running the inner text collection
  //      steps with node. Each item in results will either be a JavaScript
  //      string or a positive integer (a required line break count).
  //   2. For each item item in current, append item to results.
  // Note: Handles <select> and <option> here since they are implemented as
  // UA shadow DOM, e.g. Text nodes in <option> don't have layout object.
  // See also: https://github.com/whatwg/html/issues/3797
  if (element.HasHTMLTagName(u"select")) {
    ProcessSelectElement(element);
  } else if (element.HasHTMLTagName(u"option")) {
    ProcessOptionElement(static_cast<const HTMLOptionElement&>(element));
  } else {
    ProcessChildren(element);
  }
  return result_.Finish();
}

// static
bool ElementInnerTextCollector::IsDisplayBlockLevel(const LayoutObject& box) {
  // Note: |LayoutTableSection::IsInline()| returns false, but it is not
  // block-level.
  return !box.IsInline() && !box.IsTableSection();
}

// static
bool ElementInnerTextCollector::ShouldEmitNewlineForTableRow(
    const LayoutTableRow& row) {
  if (!row.Table()) {
    return false;
  }
  if (row.NextRow()) {
    return true;
  }
  // For TABLE contains TBODY, TFOOTER, THEAD.
  const LayoutTableSection* const row_section = row.Section();
  if (!row_section) {
    return false;
  }
  for (const LayoutObject* runner = row_section->NextSibling(); runner;
       runner = runner->NextSibling()) {
    const auto* const section = DynamicTo<LayoutTableSection>(runner);
    if (section && section->NumRows() > 0) {
      return true;
    }
  }
  // No table row after |node|.
  return false;
}

void ElementInnerTextCollector::ProcessChildren(const Node& container) {
  for (const Node* node = container.FirstChild(); node;
       node = node->NextSibling()) {
    ProcessNode(*node);
  }
}

void ElementInnerTextCollector::ProcessChildrenWithRequiredLineBreaks(
    const Node& node,
    size_t required_line_break_count) {
  DCHECK_GE(required_line_break_count, 1u);
  DCHECK_LE(required_line_break_count, 2u);
  result_.EmitRequiredLineBreak(required_line_break_count);
  ProcessChildren(node);
  result_.EmitRequiredLineBreak(required_line_break_count);
}

void ElementInnerTextCollector::ProcessLayoutText(
    const LayoutText& layout_text) {
  if (layout_text.HasEmptyText()) {
    return;
  }
  if (layout_text.Style().Visibility() != EVisibility::kVisible) {
    return;
  }
  // LayoutText::PlainText() gives the rendered text after the application of
  // white-space processing and text-transform rules. Blink takes the first line
  // from the line itself where `::first-line` has another `text-transform`,
  // which changes nothing here yet.
  result_.EmitText(layout_text.PlainText());
}

void ElementInnerTextCollector::ProcessTextNode(const LayoutText& layout_text) {
  if (const LayoutText* const first_letter_part =
          layout_text.GetFirstLetterPart()) {
    if (layout_text.HasEmptyText() ||
        layout_text.FragmentItemsContainer() !=
            first_letter_part->FragmentItemsContainer()) {
      // "::first-letter" with "float" reach here.
      ProcessLayoutText(*first_letter_part);
    }
  }
  ProcessLayoutText(layout_text);
}

// The "inner text collection steps".
void ElementInnerTextCollector::ProcessNode(const Node& node) {
  // 1. Let items be the result of running the inner text collection steps with
  // each child node of node in tree order, and then concatenating the results
  // to a single list.

  // Nothing in an element without a style, which is in `display: none` or not
  // in the flat tree, has a box or gives text. Blink goes through it all the
  // same, a call deeper for each element, so a hidden tree that a script nests
  // deep enough would use the stack up.
  const ComputedStyle* const style = StyleOf(node);
  if (!style) {
    return;
  }

  // 2. If the node is display locked, then we should not process it or its
  // children, since they are not visible or accessible via innerText. What a
  // locked element holds has no box here, and so gives nothing.
  if (node.IsElementNode() && HidesContent(*style)) {
    return;
  }

  // 3. If node's computed value of 'visibility' is not 'visible', then return
  // items.
  if (style->Visibility() != EVisibility::kVisible) {
    ProcessChildren(node);
    return;
  }

  // 4. If node is not being rendered, then return items. For the purpose of
  // this step, the following elements must act as described if the computed
  // value of the 'display' property is not 'none':
  // Note: items can be non-empty due to 'display:contents'.
  const LayoutObject* const box = node.GetLayoutObject();
  if (!box) {
    // "display:contents" also reaches here since it doesn't have a CSS box.
    ProcessChildren(node);
    return;
  }

  // 5. If node is a Text node, then for each CSS text box produced by node.
  if (node.IsTextNode()) {
    ProcessTextNode(*To<LayoutText>(box));
    return;
  }

  // A document's own node has a box too, but is no child of any.
  CHECK(node.IsElementNode());
  const Element& element = static_cast<const Element&>(node);
  // * select elements have an associated non-replaced inline CSS box whose
  //   child boxes include only those of optgroup and option element child
  //   nodes;
  // * optgroup elements have an associated non-replaced block-level CSS box
  //   whose child boxes include only those of option element child nodes; and
  // * option element have an associated non-replaced block-level CSS box whose
  //   child boxes are as normal for non-replaced block-level CSS boxes.
  if (element.HasHTMLTagName(u"select")) {
    ProcessSelectElement(element);
    return;
  }
  if (element.HasHTMLTagName(u"option")) {
    // Since child nodes of OPTION are not rendered, we use dedicated function.
    // e.g. <div>ab<option>12</div>cd</div>innerText == "ab\n12\ncd"
    // Note: "label" attribute doesn't affect value of innerText.
    ProcessOptionElement(static_cast<const HTMLOptionElement&>(element));
    return;
  }

  // 6. If node is a br element, then append a string containing a single U+000A
  // LINE FEED (LF) character to items.
  if (element.HasHTMLTagName(u"br")) {
    ProcessChildren(element);
    result_.EmitNewline();
    return;
  }

  // 7. If node's computed value of 'display' is 'table-cell', and node's CSS
  // box is not the last 'table-cell' box of its enclosing 'table-row' box, then
  // append a string containing a single U+0009 CHARACTER TABULATION (tab)
  // character to items.
  if (style->Display() == EDisplay::kTableCell) {
    ProcessChildren(element);
    if (box->IsTableCell() && box->NextSibling()) {
      result_.EmitTab();
    }
    return;
  }

  // 8. If node's computed value of 'display' is 'table-row', and node's CSS box
  // is not the last 'table-row' box of the nearest ancestor 'table' box, then
  // append a string containing a single U+000A LINE FEED (LF) character to
  // items.
  if (style->Display() == EDisplay::kTableRow) {
    ProcessChildren(element);
    const auto* const row = DynamicTo<LayoutTableRow>(box);
    if (row && ShouldEmitNewlineForTableRow(*row)) {
      result_.EmitNewline();
    }
    return;
  }

  // 9. If node is a p element, then append 2 (a required line break count) at
  // the beginning and end of items.
  if (element.HasHTMLTagName(u"p")) {
    // Note: <p style="display:contents>foo</p> doesn't generate layout object
    // for P.
    ProcessChildrenWithRequiredLineBreaks(element, 2u);
    return;
  }

  // 10. If node's used value of 'display' is block-level or 'table-caption',
  // then append 1 (a required line break count) at the beginning and end of
  // items.
  if (IsDisplayBlockLevel(*box)) {
    ProcessChildrenWithRequiredLineBreaks(element, 1u);
    return;
  }

  ProcessChildren(element);
}

void ElementInnerTextCollector::ProcessOptionElement(
    const HTMLOptionElement& option) {
  result_.EmitRequiredLineBreak(1);
  result_.EmitText(option.Text());
  result_.EmitRequiredLineBreak(1);
}

void ElementInnerTextCollector::ProcessOptGroupElement(
    const Element& optgroup) {
  // Note: We should emit newline for OPTGROUP even if it has no OPTION.
  // e.g. <div>a<select><optgroup></select>b</div>.innerText == "a\nb"
  result_.EmitRequiredLineBreak(1);
  const Element* descendant = optgroup.FirstElementChild();
  while (descendant) {
    if (descendant->HasHTMLTagName(u"option")) {
      ProcessOptionElement(static_cast<const HTMLOptionElement&>(*descendant));
      descendant = NextElementSkippingChildren(*descendant, optgroup);
    } else if (descendant->HasHTMLTagName(u"optgroup")) {
      // Blink skips a nested <optgroup> (crbug.com/389573453).
      descendant = NextElementSkippingChildren(*descendant, optgroup);
    } else {
      descendant = NextElement(*descendant, optgroup);
    }
  }
  result_.EmitRequiredLineBreak(1);
}

void ElementInnerTextCollector::ProcessSelectElement(const Element& select) {
  // Blink leaves `display: none` on what is in it out of account
  // (crbug.com/40271842).
  const Element* descendant = select.FirstElementChild();
  while (descendant) {
    if (descendant->HasHTMLTagName(u"option")) {
      ProcessOptionElement(static_cast<const HTMLOptionElement&>(*descendant));
      descendant = NextElementSkippingChildren(*descendant, select);
    } else if (descendant->HasHTMLTagName(u"optgroup")) {
      ProcessOptGroupElement(*descendant);
      descendant = NextElementSkippingChildren(*descendant, select);
    } else {
      descendant = NextElement(*descendant, select);
    }
  }
}

void ElementInnerTextCollector::Result::EmitNewline() {
  FlushRequiredLineBreak();
  text_ += u'\n';
}

void ElementInnerTextCollector::Result::EmitRequiredLineBreak(size_t count) {
  DCHECK_LE(count, 2u);
  // 4. Remove any runs of consecutive required line break count items at the
  // start or end of results.
  if (text_.empty()) {
    DCHECK_EQ(required_line_break_count_, 0u);
    return;
  }
  // 5. Replace each remaining run of consecutive required line break count
  // items with a string consisting of as many U+000A LINE FEED (LF) characters
  // as the maximum of the values in the required line break count items.
  required_line_break_count_ = std::max(required_line_break_count_, count);
}

void ElementInnerTextCollector::Result::EmitTab() {
  FlushRequiredLineBreak();
  text_ += u'\t';
}

void ElementInnerTextCollector::Result::EmitText(std::u16string_view text) {
  if (text.empty()) {
    return;
  }
  FlushRequiredLineBreak();
  text_ += text;
}

void ElementInnerTextCollector::Result::FlushRequiredLineBreak() {
  text_.append(required_line_break_count_, u'\n');
  required_line_break_count_ = 0;
}

bool HasLineBreak(std::u16string_view text) {
  return text.find_first_of(u"\r\n") != std::u16string_view::npos;
}

// HTMLElement::TextToFragment(): Text nodes of the lines of `text`, and a <br>
// for each line break.
DocumentFragment* TextToFragment(Document& document,
                                 std::u16string_view text,
                                 bindings::ExceptionState& exception_state) {
  DocumentFragment* const fragment = DocumentFragment::Create(document);
  for (size_t start = 0; start < text.size();) {
    size_t end = std::min(text.find_first_of(u"\r\n", start), text.size());
    if (end > start) {
      const std::u16string line(text.substr(start, end - start));
      fragment->AppendChild(Text::Create(document, line), exception_state);
    }
    if (end == text.size()) {
      break;
    }
    fragment->AppendChild(HTMLBRElement::Create(document), exception_state);
    // Make sure \r\n doesn't result in two line breaks.
    if (text[end] == u'\r' && end + 1 < text.size() && text[end + 1] == u'\n') {
      ++end;
    }
    start = end + 1;  // Character after line break.
  }
  return fragment;
}

// ReplaceChildrenWithText() and ReplaceChildrenWithFragment(): `node` goes in
// for all the children of `container`, with one record for observers.
void ReplaceChildrenWith(Node& container,
                         Node* node,
                         bindings::ExceptionState& exception_state) {
  const ChildListMutationScope mutation(container);
  Node* const child = container.FirstChild();
  if (child && !child->NextSibling()) {
    container.ReplaceChild(node, child, exception_state);
    return;
  }
  container.RemoveChildren();
  container.AppendChild(node, exception_state);
}

// MergeWithNextTextNode(): `text` takes in the Text node after it, if one is.
void MergeWithNextTextNode(CharacterData& text,
                           bindings::ExceptionState& exception_state) {
  Node* const next = text.NextSibling();
  if (!next || !next->IsTextNode()) {
    return;
  }
  text.AppendData(static_cast<const CharacterData*>(next)->Data());
  next->Remove(exception_state);
}

}  // namespace

std::u16string InnerTextOf(Element& element) {
  return ElementInnerTextCollector().RunOn(element);
}

void SetInnerTextOf(Element& element, const std::u16string& text) {
  if (text.empty()) {
    element.RemoveChildren();
    return;
  }
  // An element takes any Text node and <br>, so that nothing here throws.
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  Document& document = element.GetDocument();
  Node* const node =
      HasLineBreak(text)
          ? static_cast<Node*>(TextToFragment(document, text, exception_state))
          : Text::Create(document, text);
  ReplaceChildrenWith(element, node, exception_state);
  DCHECK(!exception_state.HadException());
}

void SetOuterTextOf(Element& element,
                    const std::u16string& text,
                    bindings::ExceptionState& exception_state) {
  Node* const parent = element.ParentNode();
  if (!parent) {
    exception_state.ThrowDOMException("NoModificationAllowedError",
                                      "The element has no parent.");
    return;
  }

  Node* const previous = element.PreviousSibling();
  Node* const next = element.NextSibling();
  Document& document = element.GetDocument();
  // Convert text to fragment with <br> tags instead of linebreaks if needed.
  Node* const node =
      HasLineBreak(text)
          ? static_cast<Node*>(TextToFragment(document, text, exception_state))
          : Text::Create(document, text);
  parent->ReplaceChild(node, &element, exception_state);

  Node* const last = next ? next->PreviousSibling() : nullptr;
  if (!exception_state.HadException() && last && last->IsTextNode()) {
    MergeWithNextTextNode(static_cast<CharacterData&>(*last), exception_state);
  }
  if (!exception_state.HadException() && previous && previous->IsTextNode()) {
    MergeWithNextTextNode(static_cast<CharacterData&>(*previous),
                          exception_state);
  }
}

}  // namespace mitto
