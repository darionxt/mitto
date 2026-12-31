// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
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
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Google Inc. All rights reserved.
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

#include "mitto/dom/shadow_root.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_shadow_root.h"
#include "mitto/dom/adopted_style_sheet_list.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/html_stream.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/scoped_style_resolver.h"
#include "mitto/dom/selection.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_sheet_list.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/liveness-broker.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

ShadowRoot::ShadowRoot(Element& host,
                       ShadowRootMode mode,
                       SlotAssignmentMode slotting)
    : DocumentFragment(host.GetDocument()), mode_(mode), slotting_(slotting) {
  SetHost(&host);
}

ShadowRoot::~ShadowRoot() = default;

const bindings::WrapperTypeInfo* ShadowRoot::GetWrapperTypeInfo() const {
  return &bindings::V8ShadowRoot::kWrapperTypeInfo;
}

void ShadowRoot::Trace(cppgc::Visitor* visitor) const {
  DocumentFragment::Trace(visitor);
  visitor->Trace(registry_);
  visitor->Trace(slot_name_map_);
  visitor->Trace(first_slot_cache_);
  visitor->Trace(selection_);
  visitor->Trace(style_sheets_);
  visitor->Trace(scoped_style_resolver_);
  visitor->Trace(adopted_style_sheets_);
  visitor->Trace(reference_target_id_observer_);
  visitor->Trace(id_target_observer_registry_);
  visitor->RegisterWeakCallbackMethod<ShadowRoot,
                                      &ShadowRoot::ProcessDetachedAttrs>(this);
}

namespace {

// Blink's ReferenceTargetIdObserver: a change of the element of the reference
// target's ID in the shadow tree changes what the root's host stands for.
class ReferenceTargetIdObserver final : public IdTargetObserver {
 public:
  ReferenceTargetIdObserver(const std::u16string& id, ShadowRoot& root)
      : IdTargetObserver(root, id), root_(&root) {}

  void Trace(cppgc::Visitor* visitor) const override {
    IdTargetObserver::Trace(visitor);
    visitor->Trace(root_);
  }

  void IdTargetChanged() override { root_->ReferenceTargetChanged(); }

 private:
  cppgc::Member<ShadowRoot> root_;
};

}  // namespace

void ShadowRoot::SetReferenceTarget(
    const std::optional<std::u16string>& target) {
  if (reference_target_ == target) {
    return;
  }
  const Element* const previous_element = ReferenceTargetElement();
  if (reference_target_id_observer_) {
    reference_target_id_observer_->Unregister();
  }
  reference_target_ = target;
  reference_target_id_observer_ =
      target ? bindings::MakeGarbageCollected<ReferenceTargetIdObserver>(
                   *target, *this)
             : nullptr;
  if (previous_element != ReferenceTargetElement()) {
    ReferenceTargetChanged();
  }
}

Element* ShadowRoot::ReferenceTargetElement() const {
  return reference_target_ ? GetElementById(*reference_target_) : nullptr;
}

void ShadowRoot::ReferenceTargetChanged() {
  // The observers of the host's ID in the host's tree.
  Element& host = *Host();
  if (const std::u16string* const id = host.FindAttribute(u"id");
      id && !id->empty()) {
    Node& host_scope = host.ContainingShadowRoot()
                           ? static_cast<Node&>(*host.ContainingShadowRoot())
                           : static_cast<Node&>(host.GetDocument());
    if (IdTargetObserverRegistry* const registry =
            IdTargetObserverRegistry::Of(host_scope, /*create=*/false)) {
      const std::u16string copy = *id;
      registry->NotifyObservers(copy);
    }
  }
}

IdTargetObserverRegistry& ShadowRoot::EnsureIdTargetObserverRegistry() {
  if (!id_target_observer_registry_) {
    id_target_observer_registry_ =
        bindings::MakeGarbageCollected<IdTargetObserverRegistry>();
  }
  return *id_target_observer_registry_;
}

void ShadowRoot::AddDetachedAttr(Attr& attr) {
  detached_attrs_.insert(&attr);
}

void ShadowRoot::RemoveDetachedAttr(Attr& attr) {
  detached_attrs_.erase(&attr);
}

void ShadowRoot::ProcessDetachedAttrs(const cppgc::LivenessBroker& broker) {
  absl::erase_if(detached_attrs_, [&broker](Attr* attr) {
    return !broker.IsHeapObjectAlive(attr);
  });
}

Node::InsertionNotificationRequest ShadowRoot::InsertedInto(
    Node& insertion_point) {
  // StyleEngine::ShadowRootInsertedToDocument(): an element that has a sheet
  // tells of its own.
  if (IsConnected() && adopted_style_sheets_ &&
      !adopted_style_sheets_->Sheets().empty()) {
    GetDocument().MarkStyleSheetsDirty(*this);
  }
  return DocumentFragment::InsertedInto(insertion_point);
}

void ShadowRoot::RemovedFrom(Node& insertion_point) {
  // StyleEngine::ShadowRootRemovedFromDocument(): the rules go, since a sheet
  // tells only connected trees of its changes, and are collected again once an
  // element of the tree needs a style. A tree that was not connected has none.
  scoped_style_resolver_ = nullptr;
  has_dirty_style_sheets_ = false;
  DocumentFragment::RemovedFrom(insertion_point);
}

void ShadowRoot::DidMoveToNewDocument(Document& old_document) {
  DocumentFragment::DidMoveToNewDocument(old_document);
  // Blink's TreeScopeAdopter moves this root's document, which is the
  // document of each attribute whose tree scope it is, and nothing else of
  // theirs. The host's own move then moves the ranges now in another
  // document, once for them all, as Blink's
  // Document::DidMoveTreeToNewDocument() does, and leaves the iterators rooted
  // at the attributes, as Blink's does.
  for (Attr* const attr : detached_attrs_) {
    attr->FollowScopeToDocument(GetDocument());
  }
  // TreeScopeAdopter::MoveShadowTreeToNewDocument(): another document's trees
  // cannot adopt the sheets, but a template's contents come and go with them.
  if (adopted_style_sheets_ &&
      old_document.TemplateDocumentHost() != &GetDocument() &&
      GetDocument().TemplateDocumentHost() != &old_document) {
    adopted_style_sheets_->Clear();
  }
}

FirstSlotCache& ShadowRoot::EnsureFirstSlotCache() {
  if (!first_slot_cache_) {
    first_slot_cache_ = bindings::MakeGarbageCollected<FirstSlotCache>();
  }
  return *first_slot_cache_;
}

void ShadowRoot::ClearFirstSlotCache() {
  if (first_slot_cache_) {
    first_slot_cache_->Clear();
  }
}

SlotNameMap& ShadowRoot::EnsureSlotNameMap() {
  if (!slot_name_map_) {
    slot_name_map_ = bindings::MakeGarbageCollected<SlotNameMap>();
  }
  return *slot_name_map_;
}

std::u16string ShadowRoot::Mode() const {
  DCHECK(!IsUserAgent());
  return IsOpen() ? u"open" : u"closed";
}

std::u16string ShadowRoot::SlotAssignment() const {
  return slotting_ == SlotAssignmentMode::kManual ? u"manual" : u"named";
}

std::u16string ShadowRoot::InnerHTML() const {
  return SerializeChildren(*this);
}

void ShadowRoot::SetInnerHTML(const bindings::TrustedString& trusted_html,
                              bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForLegacyFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "innerHTML", !GetDocument().IsHTMLDocument(),
      compliant_html, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  // Blink's SetInnerHTMLInternal(): the markup parses as a fragment of the
  // host, with no declarative shadow roots, whose elements take this root's
  // registry, and takes the children's place in one record.
  const NodeVector nodes =
      Host()->ParseFragment(html, *Host(), CustomElementRegistry(),
                            resolved_options, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  for (const cppgc::Persistent<Node>& node : nodes) {
    ParserAppendChild(node.Get());
  }
}

void ShadowRoot::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                               bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void ShadowRoot::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                               const bindings::SetHTMLUnsafeOptions& options,
                               bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void ShadowRoot::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                               TrustedHTMLParserOptions* options,
                               bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(*options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void ShadowRoot::SetHTML(const std::u16string& html,
                         const bindings::SetHTMLOptions& options,
                         bindings::ExceptionState& exception_state) {
  SetHTMLInternal(html, /*safe=*/true, HtmlSettingOptions(options),
                  exception_state);
}

void ShadowRoot::AppendHTML(const std::u16string& html,
                            const bindings::SetHTMLOptions& options,
                            bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kAppend, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void ShadowRoot::AppendHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "appendHTMLUnsafe", /*is_xml_document=*/false,
      compliant_html, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kAppend, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void ShadowRoot::PrependHTML(const std::u16string& html,
                             const bindings::SetHTMLOptions& options,
                             bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kPrepend, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void ShadowRoot::PrependHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "ShadowRoot", "prependHTMLUnsafe", /*is_xml_document=*/false,
      compliant_html, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kPrepend, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

WritableStream* ShadowRoot::StreamHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceChildren,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* ShadowRoot::StreamHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceChildren,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* ShadowRoot::StreamAppendHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAppend,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* ShadowRoot::StreamAppendHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAppend,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* ShadowRoot::StreamPrependHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kPrepend,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* ShadowRoot::StreamPrependHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kPrepend,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

void ShadowRoot::SetHTMLInternal(const std::u16string& html,
                                 bool safe,
                                 const HtmlSettingOptions& options,
                                 bindings::ExceptionState& exception_state) {
  // FragmentParserConfig::ForContainer(): the markup's elements take this
  // root's registry.
  const std::optional<NodeVector> nodes =
      ParseFragmentForHTMLMethod(*Host(), CustomElementRegistry(), html,
                                 safe ? SanitizerConfiguration::Mode::kSafe
                                      : SanitizerConfiguration::Mode::kUnsafe,
                                 options, exception_state);
  if (!nodes) {
    return;
  }
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  for (const cppgc::Persistent<Node>& node : *nodes) {
    ParserAppendChild(node.Get());
  }
}

std::u16string ShadowRoot::GetHTML(
    const bindings::GetHTMLOptions& options,
    bindings::ExceptionState& exception_state) const {
  return SerializeChildren(*this, ShadowRootInclusionFor(options));
}

Element* ShadowRoot::ActiveElement() const {
  return GetDocument().AdjustedFocusedElementIn(*this);
}

HeapValueVector<cppgc::Member<Animation>> ShadowRoot::GetAnimations() {
  return GetDocument().GetDocumentAnimations().GetAnimations(*this);
}

StyleSheetList* ShadowRoot::StyleSheets() {
  if (!style_sheets_) {
    style_sheets_ = bindings::MakeGarbageCollected<StyleSheetList>(*this);
  }
  return style_sheets_.Get();
}

ScopedStyleResolver& ShadowRoot::EnsureScopedStyleResolver() {
  if (!scoped_style_resolver_) {
    scoped_style_resolver_ =
        bindings::MakeGarbageCollected<ScopedStyleResolver>(*this,
                                                            *StyleSheets());
  }
  return *scoped_style_resolver_;
}

bindings::ObservableArray* ShadowRoot::AdoptedStyleSheets() {
  if (!adopted_style_sheets_) {
    adopted_style_sheets_ =
        bindings::MakeGarbageCollected<AdoptedStyleSheetList>(*this);
  }
  return adopted_style_sheets_.Get();
}

void ShadowRoot::SetAdoptedStyleSheets(
    const std::vector<CSSStyleSheet*>& sheets,
    bindings::ExceptionState& exception_state) {
  AdoptedStyleSheets();
  adopted_style_sheets_->Assign(sheets, exception_state);
}

Selection* ShadowRoot::GetSelection() {
  const Window* const window = GetDocument().DefaultView();
  if (!window || !window->GetFrame()) {
    return nullptr;
  }
  if (!selection_) {
    GetDocument().EnsureFrameSelection();
    selection_ = Selection::Create(*this);
  }
  return selection_.Get();
}

mitto::CustomElementRegistry* ShadowRoot::CustomElementRegistry() const {
  switch (assignment_) {
    case RegistryAssignment::kExplicit:
      return registry_.Get();
    case RegistryAssignment::kInherit:
      return GetDocument().WindowCustomElementRegistry();
    case RegistryAssignment::kWait:
      return nullptr;
  }
  NOTREACHED();
}

void ShadowRoot::SetCustomElementRegistry(
    RegistryAssignment assignment,
    mitto::CustomElementRegistry* registry) {
  CHECK_EQ(assignment == RegistryAssignment::kExplicit, registry != nullptr);
  // Blink's TreeScope::SetCustomElementRegistry(): a scoped registry, once
  // given, stays, only a window's may be replaced, and an inherited one
  // changes nothing. The registry given joins the root's document's.
  if (assignment_ == RegistryAssignment::kExplicit &&
      !registry_->IsGlobalRegistry()) {
    return;
  }
  if (assignment == RegistryAssignment::kInherit) {
    return;
  }
  assignment_ = assignment;
  registry_ = registry;
  if (registry) {
    registry->AssociatedWith(GetDocument());
  }
}

bool ShadowRoot::IsShadowRoot() const {
  return true;
}

Node* ShadowRoot::CloneWithoutChildren(Document& document) const {
  // cloneNode() refuses a shadow root, and a host's copy attaches its own.
  NOTREACHED();
}

}  // namespace mitto
