// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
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

#include "mitto/dom/xpath_functions.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/xpath_node_set.h"
#include "mitto/dom/xpath_util.h"
#include "mitto/dom/xpath_value.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"

namespace mitto::xpath {

namespace {

// The whitespace that id() splits its list on.
bool IsWhitespace(char16_t c) {
  return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

// How many arguments a function takes, from `min` to `max`, kInf for no end.
class Interval {
 public:
  static constexpr int kInf = -1;

  constexpr Interval() : min_(kInf), max_(kInf) {}
  // Implicit, as Blink's, so that the table names a count alone.
  constexpr Interval(int value) : min_(value), max_(value) {}
  constexpr Interval(int min, int max) : min_(min), max_(max) {}

  bool Contains(int value) const {
    if (min_ == kInf && max_ == kInf) {
      return true;
    }
    if (min_ == kInf) {
      return value <= max_;
    }
    if (max_ == kInf) {
      return value >= min_;
    }
    return value >= min_ && value <= max_;
  }

 private:
  int min_;
  int max_;
};

class FunLast final : public Function {
 public:
  FunLast() { SetIsContextSizeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    return static_cast<double>(context.size);
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunPosition final : public Function {
 public:
  FunPosition() { SetIsContextPositionSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    return static_cast<double>(context.position);
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunCount final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    const Value a = Arg(0)->Evaluate(context);
    return static_cast<double>(a.ToNodeSet(&context).size());
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunId final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override { return Value::kNodeSetValue; }
};

Value FunId::Evaluate(EvaluationContext& context) const {
  const Value a = Arg(0)->Evaluate(context);
  // A list of IDs, which whitespace separates.
  std::u16string id_list;
  if (a.IsNodeSet()) {
    const NodeSet& nodes = a.ToNodeSet(&context);
    for (size_t i = 0; i < nodes.size(); ++i) {
      id_list += StringValue(nodes[i]);
      id_list += u' ';
    }
  } else {
    id_list = a.ToString();
  }

  // The IDs in order, each once.
  std::vector<std::u16string> ids;
  absl::flat_hash_set<std::u16string> wanted;
  size_t start_pos = 0;
  const size_t length = id_list.size();
  while (true) {
    while (start_pos < length && IsWhitespace(id_list[start_pos])) {
      ++start_pos;
    }
    if (start_pos == length) {
      break;
    }
    size_t end_pos = start_pos;
    while (end_pos < length && !IsWhitespace(id_list[end_pos])) {
      ++end_pos;
    }
    std::u16string id = id_list.substr(start_pos, end_pos - start_pos);
    if (wanted.insert(id).second) {
      ids.push_back(std::move(id));
    }
    start_pos = end_pos;
  }
  NodeSet* const result = NodeSet::Create();
  result->MarkSorted(false);
  // With no ID, no scope to find, nor a tree root to keep.
  if (ids.empty()) {
    return Value(result, Value::AdoptTag());
  }

  // Blink looks them up in the context node's tree scope, an attribute's
  // element's, or the one that an attribute with no element kept (attr.h):
  // its shadow root in a shadow tree, and otherwise its document, whose
  // elements outside the document's tree it does not find. Of several
  // elements with one ID, the first in tree order, as getElementById() gives
  // it, from one walk.
  IdIndex own_index;
  IdIndex& index = context.id_index ? *context.id_index : own_index;
  Node* scope;
  if (context.node->GetNodeType() == Node::kAttributeNode) {
    auto* const attr = static_cast<Attr*>(context.node);
    Element* const owner = attr->OwnerElement();
    scope = owner ? &index.TreeRootOf(*owner) : attr->DetachedScope();
  } else {
    scope = &index.TreeRootOf(*context.node);
  }
  if (!scope || !scope->IsShadowRoot()) {
    scope = &context.node->GetDocument();
  }
  absl::flat_hash_set<Node*> result_set;
  for (const std::u16string& id : ids) {
    Element* const element = index.Find(*scope, id);
    if (element && result_set.insert(element).second) {
      result->Append(element);
    }
  }
  return Value(result, Value::AdoptTag());
}

// The local part of a node's expanded name, which is its DOM local name, a
// processing instruction's target, and nothing for a node of no name.
std::u16string ExpandedNameLocalPart(Node* node) {
  switch (node->GetNodeType()) {
    case Node::kElementNode:
      return static_cast<Element*>(node)->LocalName();
    case Node::kAttributeNode:
      return static_cast<Attr*>(node)->LocalName();
    case Node::kProcessingInstructionNode:
      return static_cast<ProcessingInstruction*>(node)->Target();
    default:
      return std::u16string();
  }
}

std::u16string ExpandedNamespaceURI(Node* node) {
  switch (node->GetNodeType()) {
    case Node::kElementNode:
      return static_cast<Element*>(node)->NamespaceURI().value_or(u"");
    case Node::kAttributeNode:
      return static_cast<Attr*>(node)->NamespaceURI().value_or(u"");
    default:
      return std::u16string();
  }
}

std::u16string ExpandedName(Node* node) {
  std::optional<std::u16string> prefix;
  switch (node->GetNodeType()) {
    case Node::kElementNode:
      prefix = static_cast<Element*>(node)->Prefix();
      break;
    case Node::kAttributeNode:
      prefix = static_cast<Attr*>(node)->Prefix();
      break;
    default:
      break;
  }
  if (!prefix || prefix->empty()) {
    return ExpandedNameLocalPart(node);
  }
  return *prefix + u":" + ExpandedNameLocalPart(node);
}

class FunLocalName final : public Function {
 public:
  // With no argument, it reads the context node.
  FunLocalName() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (ArgCount() > 0) {
      const Value a = Arg(0)->Evaluate(context);
      if (!a.IsNodeSet()) {
        return std::u16string();
      }
      Node* const node = a.ToNodeSet(&context).FirstNode();
      return node ? ExpandedNameLocalPart(node) : std::u16string();
    }
    return ExpandedNameLocalPart(context.node);
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunNamespaceURI final : public Function {
 public:
  FunNamespaceURI() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (ArgCount() > 0) {
      const Value a = Arg(0)->Evaluate(context);
      if (!a.IsNodeSet()) {
        return std::u16string();
      }
      Node* const node = a.ToNodeSet(&context).FirstNode();
      return node ? ExpandedNamespaceURI(node) : std::u16string();
    }
    return ExpandedNamespaceURI(context.node);
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunName final : public Function {
 public:
  FunName() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (ArgCount() > 0) {
      const Value a = Arg(0)->Evaluate(context);
      if (!a.IsNodeSet()) {
        return std::u16string();
      }
      Node* const node = a.ToNodeSet(&context).FirstNode();
      return node ? ExpandedName(node) : std::u16string();
    }
    return ExpandedName(context.node);
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunString final : public Function {
 public:
  FunString() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (!ArgCount()) {
      return Value(context.node).ToString();
    }
    return Arg(0)->Evaluate(context).ToString();
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunConcat final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    std::u16string result;
    for (size_t i = 0; i < ArgCount(); ++i) {
      EvaluationContext cloned_context(context);
      result += Arg(i)->Evaluate(cloned_context).ToString();
    }
    return result;
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunStartsWith final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context(context);
    const std::u16string s1 = Arg(0)->Evaluate(context).ToString();
    const std::u16string s2 = Arg(1)->Evaluate(cloned_context).ToString();
    if (s2.empty()) {
      return true;
    }
    return s1.starts_with(s2);
  }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunContains final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context(context);
    const std::u16string s1 = Arg(0)->Evaluate(context).ToString();
    const std::u16string s2 = Arg(1)->Evaluate(cloned_context).ToString();
    if (s2.empty()) {
      return true;
    }
    return s1.find(s2) != std::u16string::npos;
  }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunSubstringBefore final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context(context);
    const std::u16string s1 = Arg(0)->Evaluate(context).ToString();
    const std::u16string s2 = Arg(1)->Evaluate(cloned_context).ToString();
    if (s2.empty()) {
      return std::u16string();
    }
    const size_t i = s1.find(s2);
    if (i == std::u16string::npos) {
      return std::u16string();
    }
    return s1.substr(0, i);
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunSubstringAfter final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context(context);
    const std::u16string s1 = Arg(0)->Evaluate(context).ToString();
    const std::u16string s2 = Arg(1)->Evaluate(cloned_context).ToString();
    const size_t i = s1.find(s2);
    if (i == std::u16string::npos) {
      return std::u16string();
    }
    return s1.substr(i + s2.size());
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

// XPath's round(): half up, and a negative number from -0.5 to 0 gives -0.
double Round(double value) {
  if (std::isfinite(value)) {
    if (std::signbit(value) && value >= -0.5) {
      value *= 0;
    } else {
      value = std::floor(value + 0.5);
    }
  }
  return value;
}

// The positions from 1 to `max_length` that substring() keeps, from `start`
// to `start` + `length`, as the start and the end past them.
std::pair<size_t, size_t> ComputeSubstringStartEnd(double start,
                                                   double length,
                                                   double max_length) {
  const double end = start + length;
  if (std::isnan(start) || std::isnan(end)) {
    return {1, 1};
  }
  // Neither is NaN, but either may be infinite.
  const double clamped_start = std::clamp<double>(start, 1, max_length + 1);
  const double clamped_end = std::clamp(end, clamped_start, max_length + 1);
  return {static_cast<size_t>(clamped_start), static_cast<size_t>(clamped_end)};
}

class FunSubstring final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context1(context);
    EvaluationContext cloned_context2(context);
    const std::u16string source = Arg(0)->Evaluate(context).ToString();
    const double position = Round(Arg(1)->Evaluate(cloned_context1).ToNumber());
    const double length =
        ArgCount() == 3 ? Round(Arg(2)->Evaluate(cloned_context2).ToNumber())
                        : std::numeric_limits<double>::infinity();
    const auto [first, end] = ComputeSubstringStartEnd(
        position, length, static_cast<double>(source.size()));
    if (end <= first) {
      return std::u16string();
    }
    return source.substr(first - 1, end - first);
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunStringLength final : public Function {
 public:
  FunStringLength() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (!ArgCount()) {
      return static_cast<double>(Value(context.node).ToString().size());
    }
    return static_cast<double>(Arg(0)->Evaluate(context).ToString().size());
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunNormalizeSpace final : public Function {
 public:
  FunNormalizeSpace() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    const std::u16string text =
        (ArgCount() == 0 ? Value(context.node) : Arg(0)->Evaluate(context))
            .ToString();
    // WTF's SimplifyWhiteSpace(IsXMLSpace).
    std::u16string result;
    bool pending_space = false;
    for (const char16_t c : text) {
      if (IsXMLSpace(c)) {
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
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunTranslate final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    EvaluationContext cloned_context1(context);
    EvaluationContext cloned_context2(context);
    const std::u16string s1 = Arg(0)->Evaluate(context).ToString();
    const std::u16string s2 = Arg(1)->Evaluate(cloned_context1).ToString();
    const std::u16string s3 = Arg(2)->Evaluate(cloned_context2).ToString();
    std::u16string result;
    for (const char16_t c : s1) {
      const size_t i = s2.find(c);
      if (i == std::u16string::npos) {
        result.push_back(c);
      } else if (i < s3.size()) {
        result.push_back(s3[i]);
      }
    }
    return result;
  }
  Value::Type ResultType() const override { return Value::kStringValue; }
};

class FunBoolean final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    return Arg(0)->Evaluate(context).ToBoolean();
  }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunNot final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    return !Arg(0)->Evaluate(context).ToBoolean();
  }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunTrue final : public Function {
 public:
  Value Evaluate(EvaluationContext&) const override { return true; }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunFalse final : public Function {
 public:
  Value Evaluate(EvaluationContext&) const override { return false; }
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

class FunLang final : public Function {
 public:
  // It always reads the context node.
  FunLang() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override { return Value::kBooleanValue; }
};

Value FunLang::Evaluate(EvaluationContext& context) const {
  const std::u16string lang = Arg(0)->Evaluate(context).ToString();
  // The nearest xml:lang, of the XML namespace, which an HTML document's
  // parser makes only on SVG and MathML elements.
  const QualifiedName xml_lang{.local_name = u"lang",
                               .namespace_uri = html_names::kXmlNamespace};
  const std::u16string* language = nullptr;
  for (Node* node = context.node; node; node = node->ParentNode()) {
    if (node->IsElementNode()) {
      language = static_cast<Element*>(node)->FindAttribute(xml_lang);
    }
    if (language) {
      break;
    }
  }
  if (!language) {
    return false;
  }
  return base::StartsWith(*language, lang,
                          base::CompareCase::INSENSITIVE_ASCII) &&
         (lang.size() == language->size() || (*language)[lang.size()] == '-');
}

class FunNumber final : public Function {
 public:
  FunNumber() { SetIsContextNodeSensitive(true); }
  Value Evaluate(EvaluationContext& context) const override {
    if (!ArgCount()) {
      return Value(context.node).ToNumber();
    }
    return Arg(0)->Evaluate(context).ToNumber();
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunSum final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    const Value a = Arg(0)->Evaluate(context);
    if (!a.IsNodeSet()) {
      return 0.0;
    }
    // In the set's order, which Blink does not sort first.
    double sum = 0.0;
    const NodeSet& nodes = a.ToNodeSet(&context);
    for (size_t i = 0; i < nodes.size(); ++i) {
      sum += Value(StringValue(nodes[i])).ToNumber();
    }
    return sum;
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunFloor final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    return std::floor(Arg(0)->Evaluate(context).ToNumber());
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunCeiling final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    return std::ceil(Arg(0)->Evaluate(context).ToNumber());
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

class FunRound final : public Function {
 public:
  Value Evaluate(EvaluationContext& context) const override {
    return Round(Arg(0)->Evaluate(context).ToNumber());
  }
  Value::Type ResultType() const override { return Value::kNumberValue; }
};

template <typename T>
Function* Make() {
  return bindings::MakeGarbageCollected<T>();
}

struct FunctionRec {
  std::u16string_view name;
  Function* (*factory)();
  Interval arguments;
};

constexpr FunctionRec kFunctions[] = {
    {u"boolean", &Make<FunBoolean>, 1},
    {u"ceiling", &Make<FunCeiling>, 1},
    {u"concat", &Make<FunConcat>, Interval(2, Interval::kInf)},
    {u"contains", &Make<FunContains>, 2},
    {u"count", &Make<FunCount>, 1},
    {u"false", &Make<FunFalse>, 0},
    {u"floor", &Make<FunFloor>, 1},
    {u"id", &Make<FunId>, 1},
    {u"lang", &Make<FunLang>, 1},
    {u"last", &Make<FunLast>, 0},
    {u"local-name", &Make<FunLocalName>, Interval(0, 1)},
    {u"name", &Make<FunName>, Interval(0, 1)},
    {u"namespace-uri", &Make<FunNamespaceURI>, Interval(0, 1)},
    {u"normalize-space", &Make<FunNormalizeSpace>, Interval(0, 1)},
    {u"not", &Make<FunNot>, 1},
    {u"number", &Make<FunNumber>, Interval(0, 1)},
    {u"position", &Make<FunPosition>, 0},
    {u"round", &Make<FunRound>, 1},
    {u"starts-with", &Make<FunStartsWith>, 2},
    {u"string", &Make<FunString>, Interval(0, 1)},
    {u"string-length", &Make<FunStringLength>, Interval(0, 1)},
    {u"substring", &Make<FunSubstring>, Interval(2, 3)},
    {u"substring-after", &Make<FunSubstringAfter>, 2},
    {u"substring-before", &Make<FunSubstringBefore>, 2},
    {u"sum", &Make<FunSum>, 1},
    {u"translate", &Make<FunTranslate>, 3},
    {u"true", &Make<FunTrue>, 0},
};

}  // namespace

IdIndex::IdIndex() = default;

IdIndex::~IdIndex() = default;

IdIndex::ScopeIds::ScopeIds() = default;

IdIndex::ScopeIds::ScopeIds(ScopeIds&&) = default;

IdIndex::ScopeIds& IdIndex::ScopeIds::operator=(ScopeIds&&) = default;

IdIndex::ScopeIds::~ScopeIds() = default;

Element* IdIndex::Find(Node& scope, const std::u16string& id) {
  auto [entry, inserted] = scopes_.try_emplace(&scope);
  ScopeIds& ids = entry->second;
  if (inserted) {
    ids.next = scope.FirstChild();
  }
  if (const auto found = ids.elements.find(id); found != ids.elements.end()) {
    return found->second;
  }
  while (Node* const node = ids.next) {
    ids.next = node->NextInTree(&scope);
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    const std::u16string* const value = element->FindAttribute(u"id");
    if (!value || value->empty()) {
      continue;
    }
    // Only the first element of an ID goes in, and `id` was not in yet.
    if (ids.elements.try_emplace(*value, element).second && *value == id) {
      return element;
    }
  }
  return nullptr;
}

Node& IdIndex::TreeRootOf(Node& node) {
  Node* root = nullptr;
  // The first ancestor-or-self whose root was known, null for none.
  const Node* known = nullptr;
  for (Node* current = &node; current; current = current->ParentNode()) {
    if (const auto found = roots_.find(current); found != roots_.end()) {
      root = found->second;
      known = current;
      break;
    }
    root = current;
  }
  for (Node* current = &node; current != known;
       current = current->ParentNode()) {
    roots_.emplace(current, root);
  }
  return *root;
}

Function::Function() = default;

Function::~Function() = default;

void Function::SetArguments(const HeapVector<Expression>* arguments) {
  if (!arguments) {
    return;
  }
  // A function that reads the context node with no argument does not with
  // one. Blink sets the name after the arguments, so this holds for lang()
  // too, whose name it means to leave out.
  if (name_ != u"lang" && !arguments->empty()) {
    SetIsContextNodeSensitive(false);
  }
  for (size_t i = 0; i < arguments->size(); ++i) {
    AddSubExpression((*arguments)[i]);
  }
}

Function* CreateFunction(const std::u16string& name,
                         const HeapVector<Expression>* arguments) {
  const int count = arguments ? static_cast<int>(arguments->size()) : 0;
  for (const FunctionRec& function : kFunctions) {
    if (function.name != name) {
      continue;
    }
    if (!function.arguments.Contains(count)) {
      return nullptr;
    }
    Function* const made = function.factory();
    made->SetArguments(arguments);
    made->SetName(name);
    return made;
  }
  return nullptr;
}

}  // namespace mitto::xpath
