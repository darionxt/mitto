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

}  // namespace mitto::xpath
