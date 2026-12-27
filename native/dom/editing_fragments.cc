// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2004, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/editing_fragments.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/string_split.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

constexpr char16_t kInterchangeNewlineClass[] = u"Apple-interchange-newline";

HTMLBRElement* CreateInterchangeNewline(Document& document) {
  HTMLBRElement* const element = HTMLBRElement::Create(document);
  element->SetAttributeWithoutValidation(u"class", kInterchangeNewlineClass);
  return element;
}

// NormalizeLineEndingsToLf().
std::u16string NormalizeLineEndings(const std::u16string& text) {
  std::u16string normalized;
  normalized.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != u'\r') {
      normalized.push_back(text[i]);
    } else if (i + 1 == text.size() || text[i + 1] != u'\n') {
      normalized.push_back(u'\n');
    }
  }
  return normalized;
}

bool PreservesBreaks(const Node* node) {
  const LayoutObject* const layout_object =
      node ? node->GetLayoutObject() : nullptr;
  return layout_object && layout_object->Style().ShouldPreserveBreaks();
}

bool ShouldPreserveNewline(const EphemeralRange& range) {
  const Node* const first_node = range.StartPosition().NodeAsRangeFirstNode();
  return PreservesBreaks(first_node && first_node->GetLayoutObject()
                             ? first_node
                             : range.StartPosition().AnchorNode());
}

// Puts `string`, which has no line feed, into `paragraph`.
void FillContainerFromString(Node& paragraph, std::u16string_view string) {
  Document& document = paragraph.GetDocument();

  if (string.empty()) {
    paragraph.ParserAppendChild(HTMLBRElement::Create(document));
    return;
  }

  DCHECK_EQ(string.find(u'\n'), std::u16string_view::npos);

  const std::vector<std::u16string_view> tab_list = base::SplitStringPiece(
      string, u"\t", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  std::u16string tab_text;
  bool first = true;
  for (size_t i = 0; i < tab_list.size(); ++i) {
    // append the non-tab textual part
    if (!tab_list[i].empty()) {
      if (!tab_text.empty()) {
        paragraph.ParserAppendChild(CreateTabSpanElement(document, tab_text));
        tab_text.clear();
      }
      paragraph.ParserAppendChild(Text::Create(
          document,
          StringWithRebalancedWhitespace(
              tab_list[i], first,
              /*should_emit_nbsp_before_end=*/i + 1 == tab_list.size())));
    }

    // there is a tab after every entry, except the last entry
    // (if the last character is a tab, the list gets an extra empty entry)
    if (i + 1 != tab_list.size()) {
      tab_text.push_back(u'\t');
    } else if (!tab_text.empty()) {
      paragraph.ParserAppendChild(CreateTabSpanElement(document, tab_text));
    }

    first = false;
  }
}

}  // namespace

bool IsInterchangeNewline(const Node& node) {
  return IsHTMLElementNamed(node, u"br") &&
         static_cast<const Element&>(node).GetAttribute(u"class") ==
             kInterchangeNewlineClass;
}

DocumentFragment* CreateFragmentFromText(const EphemeralRange& context,
                                         const std::u16string& text) {
  DCHECK(!context.IsNull());
  Document& document = *context.StartPosition().GetDocument();
  DocumentFragment* const fragment = DocumentFragment::Create(document);

  if (text.empty()) {
    return fragment;
  }

  const std::u16string string = NormalizeLineEndings(text);

  if (!IsRichlyEditablePosition(context.StartPosition()) ||
      ShouldPreserveNewline(context)) {
    fragment->ParserAppendChild(Text::Create(document, string));
    if (string.ends_with(u'\n')) {
      fragment->ParserAppendChild(CreateInterchangeNewline(document));
    }
    return fragment;
  }

  // A string with no newlines gets added inline, rather than being put into a
  // paragraph.
  if (!string.contains(u'\n')) {
    FillContainerFromString(*fragment, string);
    return fragment;
  }

  // Break string into paragraphs. Extra line breaks turn into empty paragraphs.
  const Node* const first_node = context.StartPosition().NodeAsRangeFirstNode();
  const Element* const block =
      first_node
          ? EnclosingBlock(Position::FirstPositionInOrBeforeNode(*first_node))
          : nullptr;
  const bool use_clones_of_enclosing_block =
      block && !IsHTMLElementNamed(*block, u"body") &&
      !IsHTMLElementNamed(*block, u"html") &&
      block != RootEditableElementOf(context.StartPosition());

  const std::vector<std::u16string_view> list = base::SplitStringPiece(
      string, u"\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  for (size_t i = 0; i < list.size(); ++i) {
    if (list[i].empty() && i + 1 == list.size()) {
      // For last line, use the "magic BR" rather than a P.
      fragment->ParserAppendChild(CreateInterchangeNewline(document));
      break;
    }
    Element* const element = use_clones_of_enclosing_block
                                 ? &block->CloneWithoutChildren()
                                 : CreateDefaultParagraphElement(document);
    FillContainerFromString(*element, list[i]);
    fragment->ParserAppendChild(element);
  }
  return fragment;
}

DocumentFragment* CreateFragmentFromMarkup(Document& document,
                                           const std::u16string& markup) {
  // We use a fake body element here to trick the HTML parser to using the
  // InBody insertion mode.
  Element* const fake_body = CreateHTMLElement(document, u"body");
  DocumentFragment* const fragment = DocumentFragment::Create(document);
  for (const cppgc::Persistent<Node>& child :
       ParseHtmlFragment(*fake_body, markup)) {
    fragment->ParserAppendChild(child.Get());
  }
  return fragment;
}

}  // namespace mitto
