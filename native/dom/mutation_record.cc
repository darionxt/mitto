// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/mutation_record.h"

#include "base/notreached.h"
#include "mitto/bindings/v8_mutation_record.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/qualified_name.h"

namespace mitto {

// static
MutationRecord* MutationRecord::CreateChildList(Node* target,
                                                NodeList* added_nodes,
                                                NodeList* removed_nodes,
                                                Node* previous_sibling,
                                                Node* next_sibling) {
  return bindings::MakeGarbageCollected<MutationRecord>(
      Kind::kChildList, target, added_nodes, removed_nodes, previous_sibling,
      next_sibling, std::nullopt, std::nullopt, std::nullopt, nullptr);
}

// static
MutationRecord* MutationRecord::CreateAttributes(
    Node* target,
    const QualifiedName& name,
    const std::optional<std::u16string>& old_value) {
  return bindings::MakeGarbageCollected<MutationRecord>(
      Kind::kAttributes, target, nullptr, nullptr, nullptr, nullptr,
      name.local_name, name.namespace_uri, old_value, nullptr);
}

// static
MutationRecord* MutationRecord::CreateCharacterData(
    Node* target,
    const std::u16string& old_value) {
  return bindings::MakeGarbageCollected<MutationRecord>(
      Kind::kCharacterData, target, nullptr, nullptr, nullptr, nullptr,
      std::nullopt, std::nullopt, old_value, nullptr);
}

// static
MutationRecord* MutationRecord::CreateWithNullOldValue(MutationRecord* record) {
  return bindings::MakeGarbageCollected<MutationRecord>(
      record->kind_, nullptr, nullptr, nullptr, nullptr, nullptr, std::nullopt,
      std::nullopt, std::nullopt, record);
}

MutationRecord::MutationRecord(
    Kind kind,
    Node* target,
    NodeList* added_nodes,
    NodeList* removed_nodes,
    Node* previous_sibling,
    Node* next_sibling,
    const std::optional<std::u16string>& attribute_name,
    const std::optional<std::u16string>& attribute_namespace,
    const std::optional<std::u16string>& old_value,
    MutationRecord* record_with_old_value)
    : kind_(kind),
      target_(target),
      added_nodes_(added_nodes),
      removed_nodes_(removed_nodes),
      previous_sibling_(previous_sibling),
      next_sibling_(next_sibling),
      attribute_name_(attribute_name),
      attribute_namespace_(attribute_namespace),
      old_value_(old_value),
      record_with_old_value_(record_with_old_value) {}

MutationRecord::~MutationRecord() = default;

const bindings::WrapperTypeInfo* MutationRecord::GetWrapperTypeInfo() const {
  return &bindings::V8MutationRecord::kWrapperTypeInfo;
}

void MutationRecord::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(added_nodes_);
  visitor->Trace(removed_nodes_);
  visitor->Trace(previous_sibling_);
  visitor->Trace(next_sibling_);
  visitor->Trace(record_with_old_value_);
}

std::u16string MutationRecord::Type() const {
  switch (kind_) {
    case Kind::kChildList:
      return u"childList";
    case Kind::kAttributes:
      return u"attributes";
    case Kind::kCharacterData:
      return u"characterData";
  }
  NOTREACHED();
}

Node* MutationRecord::Target() const {
  if (record_with_old_value_) {
    return record_with_old_value_->Target();
  }
  return target_.Get();
}

NodeList* MutationRecord::AddedNodes() {
  if (record_with_old_value_) {
    return record_with_old_value_->AddedNodes();
  }
  if (!added_nodes_) {
    added_nodes_ = NodeList::CreateStatic({});
  }
  return added_nodes_.Get();
}

NodeList* MutationRecord::RemovedNodes() {
  if (record_with_old_value_) {
    return record_with_old_value_->RemovedNodes();
  }
  if (!removed_nodes_) {
    removed_nodes_ = NodeList::CreateStatic({});
  }
  return removed_nodes_.Get();
}

Node* MutationRecord::PreviousSibling() const {
  if (record_with_old_value_) {
    return record_with_old_value_->PreviousSibling();
  }
  return previous_sibling_.Get();
}

Node* MutationRecord::NextSibling() const {
  if (record_with_old_value_) {
    return record_with_old_value_->NextSibling();
  }
  return next_sibling_.Get();
}

std::optional<std::u16string> MutationRecord::AttributeName() const {
  if (record_with_old_value_) {
    return record_with_old_value_->AttributeName();
  }
  return attribute_name_;
}

std::optional<std::u16string> MutationRecord::AttributeNamespace() const {
  if (record_with_old_value_) {
    return record_with_old_value_->AttributeNamespace();
  }
  return attribute_namespace_;
}

std::optional<std::u16string> MutationRecord::OldValue() const {
  if (record_with_old_value_) {
    return std::nullopt;
  }
  return old_value_;
}

}  // namespace mitto
