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
//
// The root of a shadow tree, which an element hosts: a DocumentFragment whose
// host is the element, with no parent, as the DOM Standard and Blink's
// ShadowRoot have it. Its nodes are in a tree of their own, which the host's
// tree does not hold: a node of it is connected when its host is, but a
// document's walks, IDs and named items never reach it.
//
// Upstream: third_party/blink/renderer/core/dom/shadow_root.h
// Upstream: third_party/blink/renderer/core/dom/shadow_root.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope_adopter.cc

#ifndef MITTO_DOM_SHADOW_ROOT_H_
#define MITTO_DOM_SHADOW_ROOT_H_

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/heap_value_vector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class LivenessBroker;
}  // namespace cppgc

namespace mitto {

namespace bindings {
class ExceptionState;
class ObservableArray;
}  // namespace bindings

class AdoptedStyleSheetList;
class Animation;
class Attr;
class CSSStyleSheet;
class CustomElementRegistry;
class Element;
class FirstSlotCache;
class IdTargetObserver;
class IdTargetObserverRegistry;
class ScopedStyleResolver;
class Selection;
class SlotNameMap;
class StyleSheetList;
struct HtmlSettingOptions;
class TrustedHTMLParserOptions;
class WritableStream;

// kUserAgent is the mode of the tree that Chrome puts into a control of its
// own, such as a text field, which no script ever sees.
enum class ShadowRootMode { kOpen, kClosed, kUserAgent };
enum class SlotAssignmentMode { kNamed, kManual };
// How a shadow root came by its custom element registry, as Blink's
// CustomElementRegistryAssignment: one it was given, the window's of whatever
// document it is in, or none while it waits for a scoped one.
enum class RegistryAssignment { kExplicit, kInherit, kWait };

class ShadowRoot final : public DocumentFragment {
 public:
  ShadowRoot(Element& host, ShadowRootMode mode, SlotAssignmentMode slotting);
  ~ShadowRoot() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. No script gets hold of the user agent's root,
  // which has no mode to tell.
  std::u16string Mode() const;
  // DocumentFragment's Host() is the host.
  bool DelegatesFocus() const { return delegates_focus_; }
  // Whether an element of the tree has had the focusgroup attribute parsed,
  // as Blink's HasFocusgroupAttributeOnDescendant() keeps it, for the host's
  // UpdateFocusgroupInShadowRootIfNeeded().
  bool HasFocusgroupAttributeOnDescendant() const {
    return has_focusgroup_attribute_on_descendant_;
  }
  void SetHasFocusgroupAttributeOnDescendant(bool value) {
    has_focusgroup_attribute_on_descendant_ = value;
  }
  std::u16string SlotAssignment() const;
  bool Serializable() const { return serializable_; }
  bool Clonable() const { return clonable_; }
  const std::optional<std::u16string>& ReferenceTarget() const {
    return reference_target_;
  }
  // Blink's setReferenceTarget(): the root observes the ID of its new
  // reference target, and what observes its host's ID hears of a change of
  // the element that the reference target names.
  void SetReferenceTarget(const std::optional<std::u16string>& target);
  // The element of the shadow tree that the reference target names, or null.
  Element* ReferenceTargetElement() const;
  // Blink's ReferenceTargetChanged(): the observers of the host's ID, in the
  // host's tree, hear of it, as they may have named the reference target.
  void ReferenceTargetChanged();
  // The registry of the observers of IDs in its tree (id_target_observer.h).
  IdTargetObserverRegistry& EnsureIdTargetObserverRegistry();
  IdTargetObserverRegistry* GetIdTargetObserverRegistry() const {
    return id_target_observer_registry_.Get();
  }
  std::u16string InnerHTML() const;
  void SetInnerHTML(const bindings::TrustedString& html,
                    bindings::ExceptionState& exception_state);
  // setHTMLUnsafe() and setHTML(): the markup replaces the children, as a
  // fragment of the host in HTML that attaches declarative shadow roots,
  // sanitized as Element's are, with no shortcut for empty markup, as Blink's
  // ShadowRoot::SetInnerHTMLInternal() has none.
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     bindings::ExceptionState& exception_state);
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     const bindings::SetHTMLUnsafeOptions& options,
                     bindings::ExceptionState& exception_state);
  void SetHTMLUnsafe(const bindings::TrustedString& html,
                     TrustedHTMLParserOptions* options,
                     bindings::ExceptionState& exception_state);
  void SetHTML(const std::u16string& html,
               const bindings::SetHTMLOptions& options,
               bindings::ExceptionState& exception_state);
  // The positional HTML-setting methods, in it, as fragments of its host
  // (fragment_parser.h).
  void AppendHTML(const std::u16string& html,
                  const bindings::SetHTMLOptions& options,
                  bindings::ExceptionState& exception_state);
  void AppendHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  void PrependHTML(const std::u16string& html,
                   const bindings::SetHTMLOptions& options,
                   bindings::ExceptionState& exception_state);
  void PrependHTMLUnsafe(
      const bindings::TrustedString& html,
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  // The stream methods, in it (html_stream.h).
  WritableStream* StreamHTML(const bindings::SetHTMLOptions& options,
                             bindings::ExceptionState& exception_state);
  WritableStream* StreamHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamAppendHTML(const bindings::SetHTMLOptions& options,
                                   bindings::ExceptionState& exception_state);
  WritableStream* StreamAppendHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  WritableStream* StreamPrependHTML(const bindings::SetHTMLOptions& options,
                                    bindings::ExceptionState& exception_state);
  WritableStream* StreamPrependHTMLUnsafe(
      const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
      bindings::ExceptionState& exception_state);
  // The markup of its children, with the shadow roots inside them that the
  // options name, as Blink's ContainerNode::getHTML() writes it.
  std::u16string GetHTML(const bindings::GetHTMLOptions& options,
                         bindings::ExceptionState& exception_state) const;
  // DocumentOrShadowRoot's activeElement: the focused element, retargeted
  // into this tree, or null if it is not inside.
  Element* ActiveElement() const;
  // DocumentOrShadowRoot's: no element of the Page is in full screen or has
  // the pointer locked, as in a page that no person uses.
  Element* FullscreenElement() const { return nullptr; }
  // DocumentOrShadowRoot's elementFromPoint() and elementsFromPoint(), as
  // Document's, with the elements as this tree sees them.
  Element* ElementFromPoint(double x, double y);
  HeapValueVector<cppgc::Member<Element>> ElementsFromPoint(double x, double y);
  // DocumentOrShadowRoot's getSelection(): a Selection that reads the
  // document's selection in this shadow tree, while the document's window's
  // frame shows it, and null otherwise, as Blink's TreeScope::GetSelection().
  Selection* GetSelection();
  // DocumentOrShadowRoot's getAnimations().
  HeapValueVector<cppgc::Member<Animation>> GetAnimations();
  // DocumentOrShadowRoot's styleSheets.
  StyleSheetList* StyleSheets();
  // The rules of the sheets of its tree, as TreeScope has them, until the tree
  // leaves the document.
  ScopedStyleResolver& EnsureScopedStyleResolver();
  // The same, or null until something has asked for it.
  ScopedStyleResolver* ExistingScopedStyleResolver() const {
    return scoped_style_resolver_.Get();
  }
  // Whether its document's MarkStyleSheetsDirty() has it, until it leaves.
  bool HasDirtyStyleSheets() const { return has_dirty_style_sheets_; }
  void SetHasDirtyStyleSheets(bool dirty) { has_dirty_style_sheets_ = dirty; }
  // The same, or null until something has asked for it.
  StyleSheetList* ExistingStyleSheets() const { return style_sheets_.Get(); }
  // DocumentOrShadowRoot's adoptedStyleSheets.
  bindings::ObservableArray* AdoptedStyleSheets();
  void SetAdoptedStyleSheets(const std::vector<CSSStyleSheet*>& sheets,
                             bindings::ExceptionState& exception_state);
  // The same, or null until something has asked for it.
  const AdoptedStyleSheetList* ExistingAdoptedStyleSheets() const {
    return adopted_style_sheets_.Get();
  }
  // The registry of its custom elements: the one it was given, its document's
  // window's, or null while it waits for a scoped one, as Blink's
  // TreeScope::customElementRegistry().
  mitto::CustomElementRegistry* CustomElementRegistry() const;
  // `registry` is the one given, for kExplicit only.
  void SetCustomElementRegistry(RegistryAssignment assignment,
                                mitto::CustomElementRegistry* registry);
  bool IsWaitingForScopedRegistry() const {
    return assignment_ == RegistryAssignment::kWait;
  }
  // Blink's ResolveNullableRegistry(): kExplicit for a registry, and
  // `fallback` for none.
  static RegistryAssignment Resolve(mitto::CustomElementRegistry* registry,
                                    RegistryAssignment fallback) {
    return registry ? RegistryAssignment::kExplicit : fallback;
  }
  // The DOM Standard's "keep custom element registry null", which a
  // declarative root that waits for a scoped registry has: adoption into
  // another document leaves its registry null, as Blink's
  // ShouldKeepCustomElementRegistryNull().
  bool ShouldKeepCustomElementRegistryNull() const {
    return keep_custom_element_registry_null_;
  }
  void SetKeepCustomElementRegistryNull(bool keep) {
    keep_custom_element_registry_null_ = keep;
  }

  // What the DOM uses.
  ShadowRootMode GetMode() const { return mode_; }
  bool IsOpen() const { return mode_ == ShadowRootMode::kOpen; }
  bool IsUserAgent() const { return mode_ == ShadowRootMode::kUserAgent; }
  SlotAssignmentMode GetSlotAssignmentMode() const { return slotting_; }
  void SetDelegatesFocus(bool delegates_focus) {
    delegates_focus_ = delegates_focus;
  }
  void SetSerializable(bool serializable) { serializable_ = serializable; }
  void SetClonable(bool clonable) { clonable_ = clonable; }
  // Whether the parser attached it, which lets one attachShadow() of the
  // same mode take it over, emptied, as Blink's IsDeclarativeShadowRoot().
  bool IsDeclarativeShadowRoot() const { return is_declarative_; }
  // Whether ElementInternals.shadowRoot gives it: a root that attachShadow()
  // attached to an element that was undefined or failed then is not, as
  // Blink's IsAvailableToElementInternals() says.
  bool IsAvailableToElementInternals() const {
    return available_to_element_internals_;
  }
  void SetAvailableToElementInternals(bool available) {
    available_to_element_internals_ = available;
  }
  void SetIsDeclarativeShadowRoot(bool is_declarative) {
    is_declarative_ = is_declarative;
  }

  // The map of slots by name of a root of manual slot assignment, once a
  // slot is renamed (slot_assignment.h).
  SlotNameMap* GetSlotNameMap() const { return slot_name_map_.Get(); }
  SlotNameMap& EnsureSlotNameMap();
  // The first slot of each name that its tree's lookups found, which the
  // slots' insertion, removing and renaming clear (slot_assignment.h).
  FirstSlotCache& EnsureFirstSlotCache();
  void ClearFirstSlotCache();

  // Keeps `attr`, which has no element and this root's tree scope (attr.h),
  // so that it moves with this root to another document, as a node of Blink
  // takes its document from its tree scope, until RemoveDetachedAttr() or
  // its death, since the root holds it weakly.
  void AddDetachedAttr(Attr& attr);
  // `attr` has left this root's tree scope.
  void RemoveDetachedAttr(Attr& attr);

  // Node's.
  bool IsShadowRoot() const override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;
  // Node's: the attributes kept go to the document too.
  void DidMoveToNewDocument(Document& old_document) override;

 private:
  // Blink's ShadowRoot::SetInnerHTMLInternal() of setHTML() (`safe`) and
  // setHTMLUnsafe().
  void SetHTMLInternal(const std::u16string& html,
                       bool safe,
                       const HtmlSettingOptions& options,
                       bindings::ExceptionState& exception_state);
  // The collector's weak callback: drops the kept attributes that it found
  // dead.
  void ProcessDetachedAttrs(const cppgc::LivenessBroker& broker);

  const ShadowRootMode mode_;
  const SlotAssignmentMode slotting_;
  bool delegates_focus_ = false;
  bool has_focusgroup_attribute_on_descendant_ = false;
  bool serializable_ = false;
  bool clonable_ = false;
  bool available_to_element_internals_ = false;
  bool is_declarative_ = false;
  bool keep_custom_element_registry_null_ = false;
  bool has_dirty_style_sheets_ = false;
  std::optional<std::u16string> reference_target_;
  cppgc::Member<IdTargetObserver> reference_target_id_observer_;
  cppgc::Member<IdTargetObserverRegistry> id_target_observer_registry_;
  RegistryAssignment assignment_ = RegistryAssignment::kInherit;
  cppgc::Member<mitto::CustomElementRegistry> registry_;
  cppgc::Member<SlotNameMap> slot_name_map_;
  cppgc::Member<FirstSlotCache> first_slot_cache_;
  cppgc::Member<Selection> selection_;
  cppgc::Member<StyleSheetList> style_sheets_;
  cppgc::Member<ScopedStyleResolver> scoped_style_resolver_;
  cppgc::Member<AdoptedStyleSheetList> adopted_style_sheets_;
  // Those of AddDetachedAttr(), untraced, so held weakly.
  absl::flat_hash_set<Attr*> detached_attrs_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SHADOW_ROOT_H_
