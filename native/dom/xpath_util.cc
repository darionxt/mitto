// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
// OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
// IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
// NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/xpath_util.h"

#include "mitto/dom/node.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::xpath {

bool IsRootDomNode(const Node* node) {
  return node && !node->ParentNode();
}

std::u16string StringValue(const Node* node) {
  switch (node->GetNodeType()) {
    case Node::kAttributeNode:
    case Node::kProcessingInstructionNode:
    case Node::kCommentNode:
    case Node::kTextNode:
    case Node::kCdataSectionNode:
      return node->NodeValue().value_or(std::u16string());
    default:
      if (IsRootDomNode(node) || node->IsElementNode()) {
        return node->DescendantTextContent();
      }
  }
  return std::u16string();
}

bool IsValidContextNode(const Node* node) {
  if (!node) {
    return false;
  }
  switch (node->GetNodeType()) {
    case Node::kAttributeNode:
    case Node::kTextNode:
    case Node::kCdataSectionNode:
    case Node::kCommentNode:
    case Node::kDocumentNode:
    case Node::kElementNode:
    case Node::kProcessingInstructionNode:
      return true;
    default:
      return false;
  }
}

bool IsXMLSpace(char16_t c) {
  return c <= 0x20 && (c == 0x20 || c == 0x09 || c == 0x0D || c == 0x0A);
}

bool IsSpaceOrNewline(char16_t c) {
  if (c <= 0x7F) {
    return c == ' ' || (c >= 0x9 && c <= 0xD);
  }
  return u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

std::u16string SimplifyWhiteSpace(std::u16string_view text) {
  std::u16string result;
  result.reserve(text.size());
  bool pending_space = false;
  for (const char16_t c : text) {
    if (IsSpaceOrNewline(c)) {
      pending_space = !result.empty();
      continue;
    }
    if (pending_space) {
      result.push_back(' ');
      pending_space = false;
    }
    result.push_back(c);
  }
  return result;
}

}  // namespace mitto::xpath
