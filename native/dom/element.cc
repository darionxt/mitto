// Copyright 2019 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/node_rare_data.cc
// Upstream: third_party/blink/renderer/core/view_transition/scoped_view_transition.cc

#include "mitto/dom/element.h"

#include <algorithm>
#include <map>
#include <memory>
#include <utility>
#include <variant>

#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_element.h"
#include "mitto/bindings/v8_html_fenced_frame_element.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/container_query_evaluator.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/css_pseudo_element.h"
#include "mitto/dom/cssom/computed_style_property_map.h"
#include "mitto/dom/cssom/style_property_map.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_reactions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/dom_string_map.h"
#include "mitto/dom/dom_token_list.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element_intersection_observer_data.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_details_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_stream.h"
#include "mitto/dom/html_template_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/mutation_record.h"
#include "mitto/dom/named_node_map.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/dom/presentational_hints.h"
#include "mitto/dom/property_set_css_style_declaration.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resize_observation.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/scroll_state_query_snapshot.h"
#include "mitto/dom/selector_query.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/anchor_position_scroll_data.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "url/gurl.h"
#include "v8/include/v8-context.h"

namespace mitto {

namespace {

void ThrowInvalidAttributeName(const std::u16string& name,
                               bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException(
      "InvalidCharacterError",
      base::StrCat(
          {"'", base::UTF16ToUTF8(name), "' is not a valid attribute name."}));
}

// Blink's html_names::kIdAttr and kNameAttr: the attributes of no namespace.
bool IsIdAttribute(const QualifiedName& name) {
  return !name.namespace_uri && name.local_name == u"id";
}

bool IsNameAttribute(const QualifiedName& name) {
  return !name.namespace_uri && name.local_name == u"name";
}

// Blink's Element::AttributeChanged() for the slot attribute, which every
// element's runs.
void SlotAttributeChanged(Element& element,
                          const QualifiedName& name,
                          const std::u16string* old_value,
                          const std::u16string* new_value) {
  if (!name.namespace_uri && name.local_name == u"slot") {
    slot_assignment::SlotAttributeChanged(element, old_value, new_value);
  }
}

// TreeScope::AddElementById() and RemoveElementById(): the observers of
// the IDs in the tree whose root is `scope` hear of each change, as Blink's
// registry of that tree tells them (id_target_observer.h). It reads copies,
// as an observer may change what the pointers point to.
void NotifyIdTargetObservers(Node& scope,
                             const std::u16string* old_value,
                             const std::u16string* new_value) {
  IdTargetObserverRegistry* const registry =
      IdTargetObserverRegistry::Of(scope, /*create=*/false);
  if (!registry) {
    return;
  }
  const std::u16string old_id = old_value ? *old_value : std::u16string();
  const std::u16string new_id = new_value ? *new_value : std::u16string();
  if (old_id == new_id) {
    return;
  }
  if (!old_id.empty()) {
    registry->NotifyObservers(old_id);
  }
  if (!new_id.empty()) {
    registry->NotifyObservers(new_id);
  }
}

// The same for an element of a shadow tree, whose IDs the document's tree
// does not count.
void NotifyIdTargetObserversInShadowTree(const Element& element,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  if (ShadowRoot* const shadow_root = element.ContainingShadowRoot()) {
    NotifyIdTargetObservers(*shadow_root, old_value, new_value);
  }
}

// Blink's IsElementReflectionAttribute(), of the attributes of no namespace.
bool IsElementReflectionAttribute(const QualifiedName& name) {
  if (name.namespace_uri) {
    return false;
  }
  static constexpr std::u16string_view kNames[] = {
      u"aria-activedescendant", u"aria-controls",     u"aria-describedby",
      u"aria-details",          u"aria-errormessage", u"aria-flowto",
      u"aria-labeledby",        u"aria-labelledby",   u"aria-owns",
      u"popovertarget",         u"commandfor",        u"interestfor",
      u"selectedcontentelement"};
  return std::ranges::find(kNames, name.local_name) != std::end(kNames);
}

QualifiedName AttributeOfNoNamespace(std::u16string_view name) {
  return QualifiedName{.local_name = std::u16string(name)};
}

// Blink's getElementByIdIncludingDisconnected(): the first element of `id` in
// the tree of `element`, a document's, a shadow tree's or neither, connected
// or not.
Element* ElementByIdIncludingDisconnected(const Element& element,
                                          std::u16string_view id) {
  if (id.empty()) {
    return nullptr;
  }
  if (element.IsInDocumentTree()) {
    return element.GetDocument().GetElementById(std::u16string(id));
  }
  Node& root = element.TreeRoot();
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode()) {
      const std::u16string* value =
          static_cast<Element*>(node)->FindAttribute(u"id");
      if (value && *value == id) {
        return static_cast<Element*>(node);
      }
    }
  }
  return nullptr;
}

// Blink's ElementIsDescendantOfShadowIncludingAncestor(): whether
// `candidate` is in the tree of `element` or of one of the hosts that hold
// it, so that an element of a shadow tree may name one of its host's tree but
// not the other way around.
bool InTreeOf(const Element& element, const Element& candidate) {
  const Node* const candidate_root = &candidate.TreeRoot();
  const Node* element_root = &element.TreeRoot();
  while (candidate_root != element_root) {
    if (!element_root->IsShadowRoot()) {
      return false;
    }
    element_root =
        &static_cast<const ShadowRoot*>(element_root)->Host()->TreeRoot();
  }
  return true;
}

// Whether an attribute's value changed, null being none, as Blink compares
// atoms, of which null and empty differ.
bool ValueChanged(const std::u16string* old_value,
                  const std::u16string* new_value) {
  if (!old_value || !new_value) {
    return old_value != new_value;
  }
  return *old_value != *new_value;
}

}  // namespace

// static
Element* Element::Create(Document& document,
                         const std::optional<std::u16string>& namespace_uri,
                         const std::optional<std::u16string>& prefix,
                         const std::u16string& local_name) {
  return bindings::MakeGarbageCollected<Element>(document, namespace_uri,
                                                 prefix, local_name);
}

Element::Element(Document& document,
                 const std::optional<std::u16string>& namespace_uri,
                 const std::optional<std::u16string>& prefix,
                 const std::u16string& local_name)
    : Node(&document),
      tag_name_{.prefix = prefix,
                .local_name = local_name,
                .namespace_uri = namespace_uri} {}

Element::~Element() = default;

const bindings::WrapperTypeInfo* Element::GetWrapperTypeInfo() const {
  return &bindings::V8Element::kWrapperTypeInfo;
}

void Element::Trace(cppgc::Visitor* visitor) const {
  Node::Trace(visitor);
  visitor->Trace(attr_nodes_);
  visitor->Trace(explicitly_set_attr_elements_);
  visitor->Trace(cached_attr_associated_elements_);
  visitor->Trace(token_lists_);
  visitor->Trace(attribute_map_);
  visitor->Trace(class_list_);
  visitor->Trace(pseudo_elements_);
  visitor->Trace(element_animations_);
  visitor->Trace(resize_observer_data_);
  visitor->Trace(intersection_observer_data_);
  visitor->Trace(out_of_flow_data_);
  visitor->Trace(anchor_position_scroll_data_);
  visitor->Trace(scroll_state_query_snapshot_);
  visitor->Trace(display_lock_context_);
  visitor->Trace(part_);
  visitor->Trace(dataset_);
  visitor->Trace(focusgroup_last_focused_);
  visitor->Trace(style_);
  visitor->Trace(attribute_style_map_);
  visitor->Trace(computed_style_maps_);
  visitor->Trace(css_pseudo_elements_);
  visitor->Trace(shadow_root_);
  visitor->Trace(custom_element_definition_);
  visitor->Trace(reaction_queue_);
  visitor->Trace(upgrade_candidate_of_);
  visitor->Trace(custom_element_registry_);
}

mitto::CustomElementRegistry* Element::UpgradeCandidateOf() const {
  return upgrade_candidate_of_.Get();
}

void Element::SetUpgradeCandidateOf(mitto::CustomElementRegistry* registry) {
  upgrade_candidate_of_ = registry;
}

mitto::CustomElementRegistry* Element::CustomElementRegistry() const {
  if (keeps_custom_element_registry_ &&
      GetDocument().ScopedCustomElementRegistryUsed()) {
    return custom_element_registry_.Get();
  }
  return custom_element::RegistryOfTree(*this);
}

void Element::SetCustomElementRegistry(RegistryAssignment assignment,
                                       mitto::CustomElementRegistry* registry,
                                       bool always_retain) {
  if (assignment == RegistryAssignment::kInherit) {
    return;
  }
  if (assignment == RegistryAssignment::kWait) {
    registry = nullptr;
  }
  if (!always_retain && registry == custom_element::RegistryOfTree(*this)) {
    ForgetCustomElementRegistry();
    return;
  }
  custom_element_registry_ = registry;
  keeps_custom_element_registry_ = true;
  GetDocument().SetScopedCustomElementRegistryUsed();
}

void Element::ForgetCustomElementRegistry() {
  custom_element_registry_ = nullptr;
  keeps_custom_element_registry_ = false;
}

void Element::SetIsValue(const std::u16string& is_value) {
  is_value_ = is_value;
  if (custom_element_state_ == CustomElementState::kUncustomized &&
      IsHTMLElement()) {
    SetCustomElementState(CustomElementState::kUndefined);
  }
}

void Element::PseudoStateChanged(CssPseudoType type) {
  style_invalidation::DidChangePseudoClass(*this, type);
}

void Element::SetCustomElementState(CustomElementState state) {
  custom_element_state_ = state;
  PseudoStateChanged(CssPseudoType::kDefined);
}

CustomElementDefinition* Element::GetCustomElementDefinition() const {
  return custom_element_definition_.Get();
}

void Element::SetCustomElementDefinition(CustomElementDefinition* definition) {
  custom_element_definition_ = definition;
  SetCustomElementState(CustomElementState::kCustom);
}

CustomElementReactionQueue* Element::GetReactionQueue() const {
  return reaction_queue_.Get();
}

CustomElementReactionQueue& Element::EnsureReactionQueue() {
  if (!reaction_queue_) {
    reaction_queue_ =
        bindings::MakeGarbageCollected<CustomElementReactionQueue>();
  }
  return *reaction_queue_;
}

void Element::ClearReactionQueue() {
  reaction_queue_ = nullptr;
}

bool Element::IsHTMLElement() const {
  return tag_name_.namespace_uri == html_names::kXhtmlNamespace;
}

bool Element::IsReplacedElementRespectingCSSOverflow() const {
  // See https://github.com/w3c/csswg-drafts/issues/7144 for details on enabling
  // ink overflow for replaced elements. Blink's view transition pseudo-elements
  // respect it too, which have no boxes here.
  if (tag_name_.namespace_uri == html_names::kSvgNamespace) {
    return IsOutermostSVGSVGElement(static_cast<const SVGElement&>(*this)) &&
           GetDocument().DocumentElement() != this;
  }
  // The last five are Blink's HTMLFrameOwnerElement. A fencedframe is one only
  // in a browser with fenced frames.
  return HasHTMLTagName(u"video") || HasHTMLTagName(u"canvas") ||
         HasHTMLTagName(u"img") || HasHTMLTagName(u"iframe") ||
         HasHTMLTagName(u"frame") || HasHTMLTagName(u"object") ||
         HasHTMLTagName(u"embed") ||
         (HasHTMLTagName(u"fencedframe") &&
          GetWrapperTypeInfo() ==
              &bindings::V8HTMLFencedFrameElement::kWrapperTypeInfo);
}

void Element::SetPrefixForCreateElementNS(
    const std::optional<std::u16string>& prefix) {
  tag_name_.prefix = prefix;
}

std::u16string Element::TagName() const {
  std::u16string qualified_name = tag_name_.ToString();
  if (IsHTMLElement() && GetDocument().IsHTMLDocument()) {
    return base::ToUpperASCII(qualified_name);
  }
  return qualified_name;
}

std::u16string Element::AttributeNameForLookup(
    const std::u16string& name) const {
  if (IsHTMLElement() && GetDocument().IsHTMLDocument()) {
    return base::ToLowerASCII(name);
  }
  return name;
}

std::optional<size_t> Element::FindAttributeIndexHinted(
    std::u16string_view name,
    std::u16string_view lowered) const {
  for (size_t i = 0; i < attributes_.size(); ++i) {
    const QualifiedName& attribute_name = attributes_[i].name;
    if (!attribute_name.prefix && attribute_name.local_name == lowered) {
      return i;
    }
  }
  for (size_t i = 0; i < attributes_.size(); ++i) {
    const QualifiedName& attribute_name = attributes_[i].name;
    if (attribute_name.prefix && attribute_name.ToString() == name) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<size_t> Element::FindAttributeIndex(
    const QualifiedName& name) const {
  for (size_t i = 0; i < attributes_.size(); ++i) {
    if (attributes_[i].name.Matches(name)) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<size_t> Element::ValidateAttributeIndex(
    std::optional<size_t> index,
    const QualifiedName& name) const {
  if (index && *index < attributes_.size() &&
      attributes_[*index].name.Matches(name)) {
    return index;
  }
  return FindAttributeIndex(name);
}

void Element::AppendAttributeInternal(const QualifiedName& name,
                                      const std::u16string& value,
                                      bool record) {
  if (record) {
    FindAnimationIn(name, /*old_value=*/nullptr, value);
  }
  // Blink's WillModifyAttribute(): a record for observers, and a custom
  // element's attributeChangedCallback, before the change.
  if (record) {
    EnqueueAttributeMutation(*this, name, std::nullopt);
    if (custom_element_state_ == CustomElementState::kCustom) {
      custom_element::EnqueueAttributeChangedCallback(*this, name, std::nullopt,
                                                      value);
    }
  }
  // It counts a new name before the change, and DidAddAttribute() a new ID
  // after it, for an element of a document tree, not of a shadow tree.
  const bool in_document_tree = IsInDocumentTree();
  if (in_document_tree && IsNameAttribute(name)) {
    UpdateName(nullptr, &value);
  }
  IncrementDomTreeVersion();
  has_shareable_data_ = false;
  attributes_.push_back({name, value});
  style_invalidation::DidChangeAttribute(*this, name, nullptr, &value);
  // The hook reads a copy of the attribute as it is stored, as Blink's
  // AttributeModificationParams hold the caller's values, since what a hook
  // runs, such as a popover's beforetoggle listeners, may change the
  // attributes and move them.
  const Attribute added = attributes_.back();
  UpdateNonce(added.name, &added.value);
  ForgetExplicitlySetElements(added.name);
  SlotAttributeChanged(*this, added.name, nullptr, &added.value);
  AttributeChanged(added.name, nullptr, &added.value);
  if (IsIdAttribute(added.name)) {
    IdChangedForRenderBlocking(&added.value);
  }
  StyleAttributeChanged(added.name, nullptr, &added.value);
  if (record) {
    GetDocument().IncDOMTreeVersion();
  }
  if (IsInDocumentTree() && IsIdAttribute(added.name)) {
    UpdateId(nullptr, &added.value);
  } else if (IsIdAttribute(added.name) && IsInShadowTree()) {
    NotifyIdTargetObserversInShadowTree(*this, nullptr, &added.value);
  }
}

void Element::SetAttributeValueInternal(size_t index,
                                        const std::u16string& value,
                                        bool record) {
  if (record) {
    FindAnimationIn(attributes_[index].name, &attributes_[index].value, value);
  }
  // Blink's WillModifyAttribute(): a record for observers, and a custom
  // element's attributeChangedCallback, before the change, also when the
  // value stays the same.
  if (record) {
    EnqueueAttributeMutation(*this, attributes_[index].name,
                             attributes_[index].value);
    if (custom_element_state_ == CustomElementState::kCustom) {
      custom_element::EnqueueAttributeChangedCallback(
          *this, attributes_[index].name, attributes_[index].value, value);
    }
  }
  // A name counts before the change, and DidModifyAttribute() an ID after it,
  // before the hook.
  const bool in_document_tree = IsInDocumentTree();
  if (in_document_tree && IsNameAttribute(attributes_[index].name)) {
    const std::u16string old_name = attributes_[index].value;
    UpdateName(&old_name, &value);
  }
  IncrementDomTreeVersion();
  const std::u16string old_value =
      std::exchange(attributes_[index].value, value);
  has_shareable_data_ &= old_value == value;
  if (in_document_tree && IsIdAttribute(attributes_[index].name)) {
    UpdateId(&old_value, &attributes_[index].value);
  } else if (IsIdAttribute(attributes_[index].name) && IsInShadowTree()) {
    const std::u16string new_value = attributes_[index].value;
    NotifyIdTargetObserversInShadowTree(*this, &old_value, &new_value);
  }
  // The hook reads a copy, as when one is added.
  const Attribute changed = attributes_[index];
  style_invalidation::DidChangeAttribute(*this, changed.name, &old_value,
                                         &changed.value);
  UpdateNonce(changed.name, &changed.value);
  ForgetExplicitlySetElements(changed.name);
  SlotAttributeChanged(*this, changed.name, &old_value, &changed.value);
  AttributeChanged(changed.name, &old_value, &changed.value);
  if (IsIdAttribute(changed.name)) {
    IdChangedForRenderBlocking(&changed.value);
  }
  StyleAttributeChanged(changed.name, &old_value, &changed.value);
  if (record) {
    GetDocument().IncDOMTreeVersion();
  }
}

void Element::RemoveAttributeInternal(size_t index, bool record) {
  if (record) {
    EnqueueAttributeMutation(*this, attributes_[index].name,
                             attributes_[index].value);
    if (custom_element_state_ == CustomElementState::kCustom) {
      custom_element::EnqueueAttributeChangedCallback(
          *this, attributes_[index].name, attributes_[index].value,
          std::nullopt);
    }
  }
  // A name goes before the change, and DidRemoveAttribute() takes an ID away
  // after it, before the hook.
  const bool in_document_tree = IsInDocumentTree();
  if (in_document_tree && IsNameAttribute(attributes_[index].name)) {
    const std::u16string old_name = attributes_[index].value;
    UpdateName(&old_name, nullptr);
  }
  IncrementDomTreeVersion();
  // Blink's RemoveAttributeInternal(): the attribute's node keeps the value.
  if (Attr* const attr = AttrIfExists(attributes_[index].name)) {
    attr->DetachFromElementWithValue(attributes_[index].value);
    attr_nodes_.EraseIf([attr](Attr* node) { return node == attr; });
  }
  has_shareable_data_ = false;
  const Attribute removed = std::move(attributes_[index]);
  attributes_.erase(attributes_.begin() + index);
  style_invalidation::DidChangeAttribute(*this, removed.name, &removed.value,
                                         nullptr);
  if (in_document_tree && IsIdAttribute(removed.name)) {
    UpdateId(&removed.value, nullptr);
  } else if (IsIdAttribute(removed.name) && IsInShadowTree()) {
    NotifyIdTargetObserversInShadowTree(*this, &removed.value, nullptr);
  }
  UpdateNonce(removed.name, nullptr);
  ForgetExplicitlySetElements(removed.name);
  SlotAttributeChanged(*this, removed.name, &removed.value, nullptr);
  AttributeChanged(removed.name, &removed.value, nullptr);
  if (IsIdAttribute(removed.name)) {
    IdChangedForRenderBlocking(nullptr);
  }
  StyleAttributeChanged(removed.name, &removed.value, nullptr);
  if (record) {
    GetDocument().IncDOMTreeVersion();
  }
}

ExplicitlySetAttrElement::ExplicitlySetAttrElement(std::u16string_view name,
                                                   Element* element)
    : name(name), element(element) {}

ExplicitlySetAttrElement::~ExplicitlySetAttrElement() = default;

void ExplicitlySetAttrElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element);
}

CachedAttrAssociatedElements::CachedAttrAssociatedElements(
    std::u16string_view name)
    : name(name) {}

CachedAttrAssociatedElements::~CachedAttrAssociatedElements() = default;

void CachedAttrAssociatedElements::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(elements);
  visitor->Trace(array);
}

void Element::ForgetExplicitlySetElements(const QualifiedName& name) {
  // SynchronizeContentAttributeAndElementReference().
  if (IsElementReflectionAttribute(name)) {
    ForgetElementsSetFor(name.local_name);
  }
}

void Element::ForgetElementsSetFor(std::u16string_view name) {
  explicitly_set_attr_elements_.EraseIf(
      [name](ExplicitlySetAttrElement* entry) { return entry->name == name; });
}

Element* Element::GetElementAttribute(std::u16string_view name) const {
  for (size_t i = 0; i < explicitly_set_attr_elements_.size(); ++i) {
    const ExplicitlySetAttrElement* entry = explicitly_set_attr_elements_[i];
    if (entry->name == name) {
      // Only while it is in a valid scope.
      return InTreeOf(*this, *entry->element) ? entry->element.Get() : nullptr;
    }
  }
  const std::u16string* id = FindAttribute(name);
  return id ? ElementByIdIncludingDisconnected(*this, *id) : nullptr;
}

void Element::SetElementAttribute(std::u16string_view name, Element* element) {
  if (!element) {
    // The element and the content attribute go.
    RemoveAttribute(AttributeOfNoNamespace(name));
    return;
  }
  SetAttributeWithoutValidation(name, std::u16string());
  ForgetElementsSetFor(name);
  explicitly_set_attr_elements_.push_back(
      bindings::MakeGarbageCollected<ExplicitlySetAttrElement>(name, element));
}

std::optional<HeapValueVector<cppgc::Member<Element>>>
Element::GetAttrAssociatedElements(std::u16string_view name) const {
  bool explicitly_set = false;
  HeapValueVector<cppgc::Member<Element>> elements;
  for (size_t i = 0; i < explicitly_set_attr_elements_.size(); ++i) {
    const ExplicitlySetAttrElement* entry = explicitly_set_attr_elements_[i];
    if (entry->name == name) {
      explicitly_set = true;
      if (InTreeOf(*this, *entry->element)) {
        elements.push_back(entry->element);
      }
    }
  }
  if (explicitly_set) {
    return elements;
  }
  // aria-labeledby counts for aria-labelledby when only it is there.
  std::u16string_view attribute = name;
  if (name == u"aria-labelledby" && !FindAttribute(u"aria-labelledby") &&
      FindAttribute(u"aria-labeledby")) {
    attribute = u"aria-labeledby";
  }
  const std::u16string* value = FindAttribute(attribute);
  if (!value) {
    return std::nullopt;
  }
  // The IDs, split on ASCII whitespace.
  size_t start = 0;
  while (start < value->size()) {
    while (start < value->size() && IsHTMLSpace((*value)[start])) {
      ++start;
    }
    size_t end = start;
    while (end < value->size() && !IsHTMLSpace((*value)[end])) {
      ++end;
    }
    if (end > start) {
      if (Element* candidate = ElementByIdIncludingDisconnected(
              *this, std::u16string_view(*value).substr(start, end - start))) {
        elements.push_back(candidate);
      }
    }
    start = end;
  }
  return elements;
}

v8::Local<v8::Value> Element::GetElementArrayAttribute(
    std::u16string_view name) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const std::optional<HeapValueVector<cppgc::Member<Element>>> elements =
      GetAttrAssociatedElements(name);
  if (!elements) {
    cached_attr_associated_elements_.EraseIf(
        [name](CachedAttrAssociatedElements* cached) {
          return cached->name == name;
        });
    return v8::Null(isolate);
  }
  CachedAttrAssociatedElements* cached = nullptr;
  for (size_t i = 0; i < cached_attr_associated_elements_.size(); ++i) {
    if (cached_attr_associated_elements_[i]->name == name) {
      cached = cached_attr_associated_elements_[i];
      break;
    }
  }
  // The same array while the elements are the same.
  bool same = cached && cached->elements.size() == elements->size();
  for (size_t i = 0; same && i < elements->size(); ++i) {
    same = cached->elements[i] == (*elements)[i];
  }
  if (same) {
    return cached->array.Get(isolate);
  }
  if (!cached) {
    cached = bindings::MakeGarbageCollected<CachedAttrAssociatedElements>(name);
    cached_attr_associated_elements_.push_back(cached);
  }
  cached->elements.clear();
  // Of the receiver's realm, as Blink's bindings convert the frozen array
  // with its ScriptState, even through another window's getter.
  const v8::Context::Scope realm_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  std::vector<v8::Local<v8::Value>> wrappers;
  for (Element* element : *elements) {
    cached->elements.push_back(element);
    wrappers.push_back(element->ToV8(isolate));
  }
  const v8::Local<v8::Array> array = FrozenArray(isolate, wrappers);
  cached->array.Reset(isolate, array);
  return array;
}

void Element::SetElementArrayAttribute(
    std::u16string_view name,
    const std::optional<std::vector<Element*>>& elements) {
  if (!elements) {
    ForgetElementsSetFor(name);
    RemoveAttribute(AttributeOfNoNamespace(name));
    return;
  }
  // aria-actions, which IsElementReflectionAttribute() does not list, keeps
  // the elements set before through the change of its attribute, so they go
  // here. An empty list counts as none set, as in Blink.
  SetAttributeWithoutValidation(name, std::u16string());
  ForgetElementsSetFor(name);
  for (Element* element : *elements) {
    // Each once, in order, as Blink's linked hash set keeps them.
    bool seen = false;
    for (size_t i = 0; i < explicitly_set_attr_elements_.size(); ++i) {
      const ExplicitlySetAttrElement* entry = explicitly_set_attr_elements_[i];
      seen = seen || (entry->name == name && entry->element == element);
    }
    if (!seen) {
      explicitly_set_attr_elements_.push_back(
          bindings::MakeGarbageCollected<ExplicitlySetAttrElement>(name,
                                                                   element));
    }
  }
}

namespace {

// Whether the Page has ShadowRootReferenceTarget, or on an isolate without
// the bindings' data, such as the tree builder's tests make, stable's setting.
bool HasShadowRootReferenceTarget() {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(
                          bindings::RuntimeFeature::kShadowRootReferenceTarget);
}

}  // namespace

Element* Element::GetShadowReferenceTarget() const {
  if (!shadow_root_ || !HasShadowRootReferenceTarget()) {
    return nullptr;
  }
  Element* const target = shadow_root_->ReferenceTargetElement();
  if (!target) {
    return nullptr;
  }
  // The innermost target, when the target's own shadow root has one.
  if (Element* const inner_target = target->GetShadowReferenceTarget()) {
    return inner_target;
  }
  return target;
}

Element* Element::GetShadowReferenceTargetOrSelf() {
  if (!shadow_root_ || !HasShadowRootReferenceTarget() ||
      !shadow_root_->ReferenceTarget()) {
    return this;
  }
  // A reference target that names no element stands for nothing.
  Element* const target = shadow_root_->ReferenceTargetElement();
  return target ? target->GetShadowReferenceTargetOrSelf() : nullptr;
}

Element::NamedItemType Element::GetNamedItemType() const {
  return NamedItemType::kNone;
}

Node::InsertionNotificationRequest Element::InsertedInto(
    Node& insertion_point) {
  Node::InsertedInto(insertion_point);
  // An undefined element that is connected now tries its upgrade, whose
  // reaction runs once the insertion's call returns. No script runs until
  // then, so its place before the IDs changes nothing. It is connected if the
  // insertion point is, and in the insertion point's tree unless it is in a
  // shadow tree that moves with its host, so that neither needs a walk up
  // from it, as Blink's flags and tree scopes need none.
  // An element with autofocus becomes a candidate, before its
  // connectedCallback, as in Blink's Element::InsertedInto().
  if (insertion_point.IsConnected()) {
    EnqueueAutofocus();
    // What observes it, or has it as its root, has let it go after it left a
    // document.
    if (intersection_observer_data_) {
      if (Window* const window = GetDocument().DefaultView()) {
        intersection_observer_data_->TrackWithController(
            window->EnsureIntersectionObserverController());
      }
    }
    if (display_lock_context_) {
      display_lock_context_->ElementConnected();
    }
  }
  // A custom element queues connectedCallback, or connectedMoveCallback in a
  // moveBefore(), as Blink's Element::InsertedInto() does. The state goes
  // first, so that an element that queues nothing takes no walk.
  if ((custom_element_state_ == CustomElementState::kCustom ||
       custom_element_state_ == CustomElementState::kUndefined) &&
      insertion_point.IsConnected()) {
    if (custom_element_state_ == CustomElementState::kCustom) {
      if (GetDocument().StatePreservingAtomicMoveInProgress()) {
        custom_element::EnqueueConnectedMoveCallback(*this);
      } else {
        custom_element::EnqueueConnectedCallback(*this);
      }
    } else if (custom_element_state_ == CustomElementState::kUndefined) {
      custom_element::TryToUpgrade(
          *this, keeps_custom_element_registry_ &&
                         GetDocument().ScopedCustomElementRegistryUsed()
                     ? custom_element_registry_.Get()
                 : IsNotifyingShadowTree()
                     ? custom_element::RegistryOfTree(*this)
                     : custom_element::RegistryOfTree(insertion_point));
    }
  }
  // A registry that it kept while out of a tree, which RemovedFrom() or a
  // move into this tree gave it, it needs not keep if it is this tree's, as
  // Blink's Element::InsertedInto() forgets it.
  if (keeps_custom_element_registry_ && custom_element_registry_ &&
      GetDocument().ScopedCustomElementRegistryUsed() &&
      (insertion_point.IsConnected() || insertion_point.IsInShadowTree()) &&
      custom_element_registry_ ==
          custom_element::RegistryOfTree(insertion_point)) {
    ForgetCustomElementRegistry();
  }
  // Blink's Element::InsertedInto(): an element that goes into a document's
  // tree adds its ID and then its name, copied, as what the document does
  // with them may change the attributes. One of a shadow tree adds neither
  // to the document, but its tree's observers of its ID hear of it.
  if (IsNotifyingShadowTree()) {
    return InsertionNotificationRequest::kInsertionDone;
  }
  // The focusgroup attribute's value, as Blink parses it once the element is
  // in a tree, and again for the shadow tree of a host, whose elements went
  // in before it.
  if (const std::u16string* const focusgroup = FindAttribute(u"focusgroup")) {
    const std::u16string value = *focusgroup;
    UpdateFocusgroup(&value);
  }
  if (GetShadowRoot()) {
    UpdateFocusgroupInShadowRootIfNeeded();
  }
  if (!insertion_point.IsInDocumentTree()) {
    if (insertion_point.IsInShadowTree()) {
      NotifyIdTargetObserversInShadowTree(*this, nullptr, FindAttribute(u"id"));
    }
    return InsertionNotificationRequest::kInsertionDone;
  }
  if (const std::u16string* found = FindAttribute(u"id")) {
    const std::u16string id = *found;
    UpdateId(nullptr, &id);
  }
  if (const std::u16string* found = FindAttribute(u"name")) {
    const std::u16string name = *found;
    UpdateName(nullptr, &name);
  }
  // A link of rel=expect that waits for its ID waits no more, if the parser
  // has put in all of its children, as for any element that the HTML parser
  // inserts, which begins its children only once it is in.
  if (GetDocument().HasPendingExpectLinkElements()) {
    if (const std::u16string* found = FindAttribute(u"id")) {
      const std::u16string id = *found;
      ProcessElementRenderBlocking(&id);
    }
  }
  return InsertionNotificationRequest::kInsertionDone;
}

void Element::RemovedFrom(Node& insertion_point) {
  Node::RemovedFrom(insertion_point);
  // UserActionElementSet::DidDetach(): no focus is inside an element that has
  // left its document's tree, even one that a listener took out while the
  // focus moved to it. A moveBefore() keeps it.
  if (insertion_point.IsConnected() &&
      !GetDocument().StatePreservingAtomicMoveInProgress()) {
    has_focus_within_ = false;
  }
  // Its next box starts unscrolled, but after a moveBefore(), in which Blink
  // still has the box by now, and here UnlinkChild() has saved its offset.
  if (!GetDocument().StatePreservingAtomicMoveInProgress()) {
    saved_layer_scroll_offset_ = gfx::Vector2dF();
    // DetachLayoutTree(), also of one without a box.
    style_marks_.has_left_tree = true;
    ForgetScrollState();
    // The animations of one that had a box are over by now.
    if (GetElementAnimations() && insertion_point.IsConnected()) {
      if (StyleEngine* const style_engine = GetDocument().GetStyleEngine()) {
        style_engine->CancelCssAnimationsOf(*this,
                                            /*pseudo_elements_only=*/false);
      }
    }
    if (GetDocument().IsLeavingTopLayer(*this)) {
      GetDocument().RemoveFromTopLayer(*this);
    }
  }
  if (display_lock_context_ && insertion_point.IsConnected()) {
    display_lock_context_->ElementDisconnected();
  }
  if (has_undo_stack_) [[unlikely]] {
    GetDocument().EnsureEditor().ElementRemoved(*this);
  }
  // NodeRareData::ClearFocusgroupData().
  focusgroup_data_ = FocusgroupData();
  focusgroup_last_focused_ = nullptr;
  // A custom element that leaves a document queues disconnectedCallback, but
  // in a moveBefore(), which queues its callback on insertion.
  if (custom_element_state_ == CustomElementState::kCustom &&
      !GetDocument().StatePreservingAtomicMoveInProgress() &&
      insertion_point.IsConnected()) {
    custom_element::EnqueueDisconnectedCallback(*this);
  }
  // It keeps the registry that it had in the tree it leaves, which it takes
  // with it wherever it goes, as Blink's Element::RemovedFrom() keeps it.
  // Its tree is now its shadow tree, if a host took it out with it, or else
  // one of its document, whose registry it had, which needs no walk up.
  if (!keeps_custom_element_registry_ &&
      GetDocument().ScopedCustomElementRegistryUsed() &&
      (insertion_point.IsConnected() || insertion_point.IsInShadowTree())) {
    custom_element_registry_ = IsNotifyingShadowTree()
                                   ? custom_element::RegistryOfTree(*this)
                                   : GetDocument().CustomElementRegistry();
    keeps_custom_element_registry_ = true;
  }
  // Element::RemovedFrom(): one that leaves a document's tree takes them
  // away from the document it is still in. One of a shadow tree that its
  // host took out with it was in no document tree. The observers of the ID
  // in a shadow tree that it leaves hear of it.
  if (IsNotifyingShadowTree()) {
    return;
  }
  if (!insertion_point.IsInDocumentTree()) {
    if (ShadowRoot* const shadow_root =
            insertion_point.ContainingShadowRoot()) {
      NotifyIdTargetObservers(*shadow_root, FindAttribute(u"id"), nullptr);
    }
    return;
  }
  if (const std::u16string* found = FindAttribute(u"id")) {
    const std::u16string id = *found;
    UpdateId(&id, nullptr);
  }
  if (const std::u16string* found = FindAttribute(u"name")) {
    const std::u16string name = *found;
    UpdateName(&name, nullptr);
  }
}

void Element::UpdateName(const std::u16string* old_value,
                         const std::u16string* new_value) {
  if (!ValueChanged(old_value, new_value)) {
    return;
  }
  const NamedItemType type = GetNamedItemType();
  if (type != NamedItemType::kNone) {
    UpdateNamedItemRegistration(type, old_value, new_value);
  }
}

void Element::FinishParsingChildren() {
  finished_parsing_children_ = true;
  // :last-child and its kin wait for this, as in Blink's
  // CheckForSiblingStyleChanges() for kFinishedParsingChildren.
  style_invalidation::DidFinishParsingChildren(*this);
  DidFinishParsingChildren();
  AfterFinishParsingChildren();
}

void Element::DidFinishParsingChildren() {
  if (!GetDocument().HasPendingExpectLinkElements()) {
    return;
  }
  if (const std::u16string* found = FindAttribute(u"id")) {
    const std::u16string id = *found;
    GetDocument()
        .GetRenderBlockingResourceManager()
        ->RemovePendingParsingElement(id, *this);
  }
}

void Element::ProcessElementRenderBlocking(const std::u16string* id_or_name) {
  if (!GetDocument().HasPendingExpectLinkElements() || !IsConnected() ||
      !IsFinishedParsingChildren() || !id_or_name || id_or_name->empty()) {
    return;
  }
  GetDocument().GetRenderBlockingResourceManager()->RemovePendingParsingElement(
      *id_or_name, *this);
}

void Element::IdChangedForRenderBlocking(const std::u16string* new_value) {
  // Nothing to do, and no ID to scan, while no link of rel=expect waits.
  if (!GetDocument().HasPendingExpectLinkElements()) {
    return;
  }
  if (new_value && GetDocument().InQuirksMode() &&
      std::ranges::any_of(*new_value, base::IsAsciiUpper<char16_t>)) {
    const std::u16string lowercase_id = base::ToLowerASCII(*new_value);
    ProcessElementRenderBlocking(&lowercase_id);
  } else {
    ProcessElementRenderBlocking(new_value);
  }
  if (GetDocument().HasPendingExpectLinkElements() &&
      IsFinishedParsingChildren()) {
    const std::u16string* const found = FindAttribute(u"id");
    GetDocument()
        .GetRenderBlockingResourceManager()
        ->RemovePendingParsingElement(found ? *found : std::u16string(), *this);
  }
}

void Element::UpdateId(const std::u16string* old_value,
                       const std::u16string* new_value) {
  if (!ValueChanged(old_value, new_value)) {
    return;
  }
  // TreeScope's map of IDs, which the document is for the elements of its
  // tree.
  Document& document = GetDocument();
  if (old_value && !old_value->empty()) {
    document.RemoveElementById(*old_value);
  }
  if (new_value && !new_value->empty()) {
    document.AddElementById(*new_value);
  }
  NotifyIdTargetObservers(document, old_value, new_value);
  const NamedItemType type = GetNamedItemType();
  if (type == NamedItemType::kNameOrId ||
      type == NamedItemType::kNameOrIdWithName) {
    UpdateIdNamedItemRegistration(type, old_value, new_value);
  }
}

void Element::UpdateNamedItemRegistration(NamedItemType type,
                                          const std::u16string* old_name,
                                          const std::u16string* new_name) {
  Document& document = GetDocument();
  if (!document.IsHTMLDocument()) {
    return;
  }
  const bool had_name = old_name && !old_name->empty();
  const bool has_name = new_name && !new_name->empty();
  if (had_name) {
    document.RemoveNamedItem(*old_name);
  }
  if (has_name) {
    document.AddNamedItem(*new_name);
  }
  // An img's ID is a named item only while the img has a name.
  if (type == NamedItemType::kNameOrIdWithName && had_name != has_name) {
    const std::u16string* id = FindAttribute(u"id");
    if (id && !id->empty()) {
      const std::u16string copy = *id;
      if (has_name) {
        document.AddNamedItem(copy);
      } else {
        document.RemoveNamedItem(copy);
      }
    }
  }
}

void Element::UpdateIdNamedItemRegistration(NamedItemType type,
                                            const std::u16string* old_id,
                                            const std::u16string* new_id) {
  Document& document = GetDocument();
  if (!document.IsHTMLDocument()) {
    return;
  }
  if (type == NamedItemType::kNameOrIdWithName) {
    const std::u16string* name = FindAttribute(u"name");
    if (!name || name->empty()) {
      return;
    }
  }
  if (old_id && !old_id->empty()) {
    document.RemoveNamedItem(*old_id);
  }
  if (new_id && !new_id->empty()) {
    document.AddNamedItem(*new_id);
  }
}

Attr* Element::AttrIfExists(const QualifiedName& name) const {
  for (size_t i = 0; i < attr_nodes_.size(); ++i) {
    if (attr_nodes_[i]->GetQualifiedName().Matches(name)) {
      return attr_nodes_[i];
    }
  }
  return nullptr;
}

Attr* Element::EnsureAttr(const QualifiedName& name) {
  if (Attr* const attr = AttrIfExists(name)) {
    return attr;
  }
  Attr* const attr = Attr::Create(*this, name);
  attr_nodes_.push_back(attr);
  return attr;
}

Attr* Element::DetachAttributeAt(size_t index) {
  Attr* attr = AttrIfExists(attributes_[index].name);
  if (!attr) {
    attr = Attr::Create(GetDocument(), attributes_[index].name,
                        attributes_[index].value);
  }
  RemoveAttributeInternal(index);
  return attr;
}

Attr* Element::DetachAttribute(const QualifiedName& name) {
  SynchronizeStyleAttribute();
  const std::optional<size_t> index = FindAttributeIndex(name);
  return index ? DetachAttributeAt(*index) : nullptr;
}

Attr* Element::DetachAttributeByQualifiedName(const std::u16string& name) {
  SynchronizeStyleAttribute();
  const std::optional<size_t> index =
      FindAttributeIndexHinted(name, AttributeNameForLookup(name));
  return index ? DetachAttributeAt(*index) : nullptr;
}

NamedNodeMap* Element::AttributesForBindings() {
  if (!attribute_map_) {
    attribute_map_ = NamedNodeMap::Create(*this);
  }
  return attribute_map_.Get();
}

DOMTokenList* Element::EnsureTokenList(
    std::u16string_view attribute_name,
    DOMTokenList::SupportedTokens supported_tokens) {
  for (size_t i = 0; i < token_lists_.size(); ++i) {
    if (token_lists_[i]->AttributeName() == attribute_name) {
      return token_lists_[i];
    }
  }
  DOMTokenList* const list = DOMTokenList::Create(
      *this, std::u16string(attribute_name), supported_tokens);
  token_lists_.push_back(list);
  return list;
}

DOMTokenList* Element::ClassList() {
  if (!class_list_) {
    class_list_ = DOMTokenList::Create(*this, u"class");
  }
  return class_list_.Get();
}

DOMStringMap* Element::Dataset() {
  if (!dataset_) {
    dataset_ = DOMStringMap::Create(*this);
  }
  return dataset_.Get();
}

DOMTokenList* Element::Part() {
  if (!part_) {
    part_ = DOMTokenList::Create(*this, u"part");
  }
  return part_.Get();
}

Attr* Element::GetAttributeNode(const std::u16string& name) {
  const std::u16string lookup = AttributeNameForLookup(name);
  SynchronizeAttribute(lookup);
  const std::optional<size_t> index = FindAttributeIndexHinted(name, lookup);
  return index ? EnsureAttr(attributes_[*index].name) : nullptr;
}

Attr* Element::GetAttributeNodeNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) {
  const QualifiedName name{
      .local_name = local_name,
      .namespace_uri = namespace_uri && !namespace_uri->empty() ? namespace_uri
                                                                : std::nullopt};
  SynchronizeAttribute(name);
  const std::optional<size_t> index = FindAttributeIndex(name);
  return index ? EnsureAttr(attributes_[*index].name) : nullptr;
}

Attr* Element::SetAttributeNode(Attr* attr,
                                bindings::ExceptionState& exception_state) {
  // Blink's Element::setAttributeNode(), which holds the node's value to
  // Trusted Types first.
  const QualifiedName name = attr->GetQualifiedName();
  const bindings::TrustedString attr_value{attr->Value()};
  std::u16string compliant;
  const std::u16string& value = TrustedTypesCheckForAttribute(
      *this, name, attr_value, compliant, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  Attr* old_attr = AttrIfExists(name);
  if (old_attr == attr) {
    return attr;
  }
  if (attr->OwnerElement()) {
    exception_state.ThrowDOMException(
        "InUseAttributeError",
        "The node provided is an attribute node that is already an attribute "
        "of another Element; attribute nodes must be explicitly cloned.");
    return nullptr;
  }
  SynchronizeStyleAttribute();
  const std::optional<size_t> index = FindAttributeIndex(name);
  if (index) {
    if (old_attr) {
      old_attr->DetachFromElementWithValue(attributes_[*index].value);
      attr_nodes_.EraseIf([old_attr](Attr* node) { return node == old_attr; });
    } else {
      old_attr = Attr::Create(GetDocument(), name, attributes_[*index].value);
    }
    SetAttributeValueInternal(*index, value);
  } else {
    AppendAttributeInternal(name, value);
  }
  attr->AttachToElement(*this);
  attr->SetTreeDocument(GetDocument());
  attr_nodes_.push_back(attr);
  return old_attr;
}

Attr* Element::SetAttributeNodeNS(Attr* attr,
                                  bindings::ExceptionState& exception_state) {
  return SetAttributeNode(attr, exception_state);
}

void Element::SetPointerCapture(int32_t pointer_id,
                                bindings::ExceptionState& exception_state) {
  if (!GetDocument().GetFrame()) {
    return;
  }
  EventHandler& event_handler = GetDocument().EnsureEventHandler();
  if (!event_handler.IsPointerEventActive(pointer_id)) {
    exception_state.ThrowDOMException(
        "NotFoundError", "No active pointer with the given id is found.");
  } else if (!IsConnected()) {
    exception_state.ThrowDOMException("InvalidStateError", "InvalidStateError");
  } else {
    event_handler.SetPointerCapture(pointer_id, *this);
  }
}

void Element::ReleasePointerCapture(int32_t pointer_id,
                                    bindings::ExceptionState& exception_state) {
  if (!GetDocument().GetFrame()) {
    return;
  }
  EventHandler& event_handler = GetDocument().EnsureEventHandler();
  if (!event_handler.IsPointerEventActive(pointer_id)) {
    exception_state.ThrowDOMException(
        "NotFoundError", "No active pointer with the given id is found.");
    return;
  }
  event_handler.ReleasePointerCapture(pointer_id, *this);
}

bool Element::HasPointerCapture(int32_t pointer_id) const {
  const EventHandler* const event_handler =
      GetDocument().GetFrame() ? GetDocument().ExistingEventHandler() : nullptr;
  return event_handler && event_handler->HasPointerCapture(pointer_id, *this);
}

Attr* Element::RemoveAttributeNode(Attr* attr,
                                   bindings::ExceptionState& exception_state) {
  if (attr->OwnerElement() != this) {
    exception_state.ThrowDOMException(
        "NotFoundError", "The node provided is owned by another element.");
    return nullptr;
  }
  SynchronizeAttribute(attr->GetQualifiedName());
  const std::optional<size_t> index =
      FindAttributeIndex(attr->GetQualifiedName());
  if (!index) {
    exception_state.ThrowDOMException(
        "NotFoundError", "The attribute was not found on this element.");
    return nullptr;
  }
  RemoveAttributeInternal(*index);
  return attr;
}

const std::u16string* Element::FindAttribute(std::u16string_view name) const {
  SynchronizeAttribute(name);
  for (const Attribute& attribute : attributes_) {
    if (!attribute.name.namespace_uri && attribute.name.local_name == name) {
      return &attribute.value;
    }
  }
  return nullptr;
}

const std::u16string* Element::FindAttribute(const QualifiedName& name) const {
  SynchronizeAttribute(name);
  const std::optional<size_t> index = FindAttributeIndex(name);
  return index ? &attributes_[*index].value : nullptr;
}

std::optional<std::u16string> Element::GetAttribute(
    const std::u16string& name) const {
  const std::u16string lookup = AttributeNameForLookup(name);
  SynchronizeAttribute(lookup);
  if (const std::optional<size_t> index =
          FindAttributeIndexHinted(name, lookup)) {
    return attributes_[*index].value;
  }
  return std::nullopt;
}

std::optional<std::u16string> Element::GetAttributeNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) const {
  // A QualifiedName of an empty namespace has none, as Blink's.
  const std::u16string* value = FindAttribute(
      QualifiedName{.local_name = local_name,
                    .namespace_uri = namespace_uri && !namespace_uri->empty()
                                         ? namespace_uri
                                         : std::nullopt});
  if (value) {
    return *value;
  }
  return std::nullopt;
}

std::vector<std::u16string> Element::GetAttributeNamesForBindings() const {
  std::vector<std::u16string> names;
  names.reserve(attributes().size());
  for (const Attribute& attribute : attributes()) {
    names.push_back(attribute.name.ToString());
  }
  return names;
}

void Element::SetAttributeWithoutValidation(std::u16string_view name,
                                            const std::u16string& value) {
  SetAttributeWithoutValidation(
      QualifiedName{.local_name = std::u16string(name)}, value);
}

void Element::SetAttributeWithoutValidation(const QualifiedName& name,
                                            const std::u16string& value) {
  SynchronizeAttribute(name);
  if (const std::optional<size_t> index = FindAttributeIndex(name)) {
    SetAttributeValueInternal(*index, value);
    return;
  }
  AppendAttributeInternal(name, value);
}

void Element::SetAttributeWithValidation(
    Attr& attribute,
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  // The DOM standard's "set an existing attribute value": the value that
  // Trusted Types verify, which goes to the node alone if the check, which may
  // run script, detached it, and nowhere if it moved to another element.
  const QualifiedName name = attribute.GetQualifiedName();
  const bindings::TrustedString unverified_value{value};
  std::u16string compliant;
  const std::u16string& verified_value = TrustedTypesCheckForAttribute(
      *this, name, unverified_value, compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  if (!attribute.OwnerElement()) {
    attribute.SetValue(verified_value, exception_state);
    return;
  }
  if (attribute.OwnerElement() != this) {
    return;
  }
  SetAttributeWithoutValidation(name, verified_value);
}

void Element::SetSynchronizedLazyAttribute(const QualifiedName& name,
                                           const std::u16string& value) {
  if (const std::optional<size_t> index = FindAttributeIndex(name)) {
    SetAttributeValueInternal(*index, value, /*record=*/false);
    return;
  }
  AppendAttributeInternal(name, value, /*record=*/false);
}

void Element::RemoveSynchronizedLazyAttribute(const QualifiedName& name) {
  if (const std::optional<size_t> index = FindAttributeIndex(name)) {
    RemoveAttributeInternal(*index, /*record=*/false);
  }
}

void Element::RemoveAttribute(const QualifiedName& name) {
  if (const std::optional<size_t> index = FindAttributeIndex(name)) {
    RemoveAttributeInternal(*index);
  }
}

void Element::SetAttribute(const std::u16string& name,
                           const bindings::TrustedString& trusted_value,
                           bindings::ExceptionState& exception_state) {
  if (!IsValidAttributeLocalName(name)) {
    ThrowInvalidAttributeName(name, exception_state);
    return;
  }
  // Blink's SetAttributeHinted(): the attribute that the qualified name
  // finds, or a new one of no namespace, whose value Trusted Types check.
  const std::u16string lookup = AttributeNameForLookup(name);
  SynchronizeAttribute(lookup);
  std::optional<size_t> index = FindAttributeIndexHinted(name, lookup);
  const QualifiedName q_name =
      index ? attributes_[*index].name : QualifiedName{.local_name = lookup};
  const std::u16string* value = &trusted_value.value;
  std::u16string compliant;
  // Only an attribute that takes a trusted type is checked, which may run the
  // default policy, and with it script that changes the attributes.
  const AttributeTrustedType data = TrustedTypeOfAttribute(*this, q_name);
  if (data.type != bindings::TrustedString::Type::kNone) [[unlikely]] {
    value = &TrustedTypesCheckForAttribute(*this, q_name, data, trusted_value,
                                           compliant, exception_state);
    if (exception_state.HadException()) {
      return;
    }
    index = ValidateAttributeIndex(index, q_name);
  }
  if (index) {
    SetAttributeValueInternal(*index, *value);
    return;
  }
  AppendAttributeInternal(q_name, *value);
}

void Element::SetAttributeNS(const std::optional<std::u16string>& namespace_uri,
                             const std::u16string& qualified_name,
                             const bindings::TrustedString& trusted_value,
                             bindings::ExceptionState& exception_state) {
  // Blink's ParseAttributeName().
  const std::optional<QualifiedName> name = QualifiedName::Parse(
      namespace_uri, qualified_name, QualifiedName::ParsingMode::kAttribute,
      exception_state);
  if (!name) {
    return;
  }
  if (!name->HasValidNamespace()) {
    exception_state.ThrowDOMException(
        "NamespaceError",
        base::StrCat({"'", base::UTF16ToUTF8(namespace_uri.value_or(u"")),
                      "' is an invalid namespace for attributes."}));
    return;
  }
  std::u16string compliant;
  const std::u16string& value = TrustedTypesCheckForAttribute(
      *this, *name, trusted_value, compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetAttributeWithoutValidation(*name, value);
}

void Element::RemoveAttribute(const std::u16string& name) {
  const std::u16string lookup = AttributeNameForLookup(name);
  if (const std::optional<size_t> index =
          FindAttributeIndexHinted(name, lookup)) {
    RemoveAttributeInternal(*index);
  } else if (style_attribute_is_dirty_ && lookup == u"style") {
    RemoveAllInlineStyleProperties();
  }
}

void Element::RemoveAttributeNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) {
  RemoveAttribute(
      QualifiedName{.local_name = local_name,
                    .namespace_uri = namespace_uri && !namespace_uri->empty()
                                         ? namespace_uri
                                         : std::nullopt});
}

bool Element::ToggleAttribute(const std::u16string& name,
                              std::optional<bool> force,
                              bindings::ExceptionState& exception_state) {
  if (!IsValidAttributeLocalName(name)) {
    ThrowInvalidAttributeName(name, exception_state);
    return false;
  }
  // Blink's toggleAttribute() looks up the lower-case name both ways.
  const std::u16string lookup = AttributeNameForLookup(name);
  SynchronizeAttribute(lookup);
  const std::optional<size_t> index = FindAttributeIndexHinted(lookup, lookup);
  if (!index) {
    if (force.value_or(true)) {
      AppendAttributeInternal(QualifiedName{.local_name = lookup},
                              std::u16string());
      return true;
    }
    return false;
  }
  if (!force.value_or(false)) {
    RemoveAttributeInternal(*index);
    return false;
  }
  return true;
}

bool Element::HasAttribute(const std::u16string& name) const {
  const std::u16string lookup = AttributeNameForLookup(name);
  SynchronizeAttribute(lookup);
  return FindAttributeIndexHinted(name, lookup).has_value();
}

bool Element::HasAttributeNS(const std::optional<std::u16string>& namespace_uri,
                             const std::u16string& local_name) const {
  return GetAttributeNS(namespace_uri, local_name).has_value();
}

std::optional<std::u16string> Element::LocateNamespacePrefix(
    const std::u16string& namespace_uri) const {
  for (const Element* element = this; element;
       element = element->ParentElement()) {
    if (element->Prefix() && element->NamespaceURI() == namespace_uri) {
      return element->Prefix();
    }
    for (const Attribute& attribute : element->attributes()) {
      if (attribute.name.prefix == u"xmlns" &&
          attribute.value == namespace_uri) {
        return attribute.name.local_name;
      }
    }
  }
  return std::nullopt;
}

std::optional<std::u16string> Element::LocateNamespace(
    const std::optional<std::u16string>& prefix) const {
  if (prefix == u"xml") {
    return std::u16string(html_names::kXmlNamespace);
  }
  if (prefix == u"xmlns") {
    return std::u16string(html_names::kXmlnsNamespace);
  }
  for (const Element* element = this; element;
       element = element->ParentElement()) {
    if (element->NamespaceURI() && element->Prefix() == prefix) {
      return element->NamespaceURI();
    }
    // As Blink, which looks at an attribute's prefix and local name, not its
    // namespace.
    for (const Attribute& attribute : element->attributes()) {
      if ((attribute.name.prefix == u"xmlns" &&
           attribute.name.local_name == prefix) ||
          (attribute.name.local_name == u"xmlns" && !prefix)) {
        if (attribute.value.empty()) {
          return std::nullopt;
        }
        return attribute.value;
      }
    }
  }
  return std::nullopt;
}

std::u16string Element::ReflectedStringAttribute(
    std::u16string_view name) const {
  const std::u16string* value = FindAttribute(name);
  return value ? *value : std::u16string();
}

void Element::SetReflectedStringAttribute(std::u16string_view name,
                                          const std::u16string& value) {
  SetAttributeWithoutValidation(name, value);
}

bool Element::ReflectedBooleanAttribute(std::u16string_view name) const {
  return FindAttribute(name);
}

// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/interface.py
std::optional<std::u16string> Element::ReflectedKeywordAttribute(
    std::u16string_view name,
    base::span<const std::u16string_view> keywords,
    std::optional<std::u16string_view> missing_default,
    std::optional<std::u16string_view> invalid_default,
    std::optional<std::u16string_view> empty_default,
    bool nullable) const {
  // A missing attribute is Blink's null string, which is empty but equals no
  // keyword, not even "".
  const std::u16string* const value = FindAttribute(name);
  if (!value && missing_default) {
    return std::u16string(*missing_default);
  }
  if (!value && nullable && !missing_default) {
    return std::nullopt;
  }
  if (empty_default && (!value || value->empty())) {
    return std::u16string(*empty_default);
  }
  if (value) {
    const std::u16string lower = base::ToLowerASCII(*value);
    if (std::find(keywords.begin(), keywords.end(), lower) != keywords.end()) {
      return lower;
    }
  }
  if (invalid_default) {
    return std::u16string(*invalid_default);
  }
  if (nullable) {
    return std::nullopt;
  }
  return std::u16string();
}

std::optional<std::u16string> Element::ReflectedNullableStringAttribute(
    std::u16string_view name) const {
  if (const std::u16string* value = FindAttribute(name)) {
    return *value;
  }
  return std::nullopt;
}

std::u16string Element::ReflectedURLAttribute(std::u16string_view name) const {
  const std::u16string* value = FindAttribute(name);
  if (!value) {
    return std::u16string();
  }
  const std::u16string_view stripped = StripHTMLSpaces(*value);
  const GURL url = GetDocument().CompleteUrl(stripped);
  return url.is_valid() ? base::UTF8ToUTF16(url.spec())
                        : std::u16string(stripped);
}

int32_t Element::ReflectedIntegerAttribute(std::u16string_view name) const {
  const std::u16string* value = FindAttribute(name);
  return value ? ParseHTMLInteger(*value).value_or(0) : 0;
}

void Element::SetReflectedIntegerAttribute(std::u16string_view name,
                                           int32_t value) {
  SetAttributeWithoutValidation(name, base::NumberToString16(value));
}

uint32_t Element::ReflectedUnsignedIntegerAttribute(
    std::u16string_view name) const {
  return static_cast<uint32_t>(std::max(0, ReflectedIntegerAttribute(name)));
}

void Element::SetReflectedUnsignedIntegerAttribute(std::u16string_view name,
                                                   uint32_t value) {
  // The HTML Standard's limit for an unsigned long that reflects a content
  // attribute, whose default here is 0.
  SetAttributeWithoutValidation(
      name, base::NumberToString16(value > 0x7fffffffu ? 0u : value));
}

void Element::SetReflectedNullableStringAttribute(
    std::u16string_view name,
    const std::optional<std::u16string>& value) {
  if (value) {
    SetAttributeWithoutValidation(name, *value);
    return;
  }
  RemoveAttribute(QualifiedName{.local_name = std::u16string(name)});
}

void Element::SetReflectedBooleanAttribute(std::u16string_view name,
                                           bool value) {
  if (value) {
    SetAttributeWithoutValidation(name, std::u16string());
    return;
  }
  RemoveAttribute(QualifiedName{.local_name = std::u16string(name)});
}

std::u16string Element::InnerHTML() const {
  return SerializeChildren(*this);
}

std::u16string Element::OuterHTML() const {
  return SerializeNode(*this);
}

std::u16string Element::GetHTML(
    const bindings::GetHTMLOptions& options,
    bindings::ExceptionState& exception_state) const {
  return SerializeChildren(*this, ShadowRootInclusionFor(options));
}

// https://drafts.csswg.org/web-animations-1/#dom-animatable-animate
Animation* Element::Animate(
    v8::Local<v8::Object> keyframes,
    const std::optional<bindings::UnrestrictedDoubleOrKeyframeAnimationOptions>&
        options,
    bindings::ExceptionState& exception_state) {
  if (!GetDocument().ExecutionContextWindow()) {
    return nullptr;
  }
  std::optional<bindings::UnrestrictedDoubleOrKeyframeEffectOptions>
      effect_options;
  const bindings::KeyframeAnimationOptions* animation_options = nullptr;
  if (options) {
    if (const double* const duration = std::get_if<double>(&*options)) {
      effect_options = *duration;
    } else {
      animation_options =
          &std::get<bindings::KeyframeAnimationOptions>(*options);
      effect_options = static_cast<const bindings::KeyframeEffectOptions&>(
          *animation_options);
    }
  }
  KeyframeEffect* const effect =
      KeyframeEffect::Create(this, keyframes, effect_options, exception_state);
  // The keyframes' getters may have taken the window away.
  if (!effect || !GetDocument().ExecutionContextWindow()) {
    return nullptr;
  }
  GetDocument().StyleAnimationUse()->DidUseAnimation();

  if (!animation_options) {
    return GetDocument().Timeline()->Play(effect, exception_state);
  }
  AnimationTimeline* const timeline = animation_options->timeline.value_or(
      static_cast<AnimationTimeline*>(GetDocument().Timeline()));
  // One of no timeline does not play.
  Animation* const animation =
      timeline ? timeline->Play(effect, exception_state)
               : bindings::MakeGarbageCollected<Animation>(
                     GetDocument(), /*timeline=*/nullptr, effect);
  animation->SetId(animation_options->id);
  return animation;
}

// https://drafts.csswg.org/web-animations-1/#dom-animatable-getanimations
HeapValueVector<cppgc::Member<Animation>> Element::GetAnimations(
    const bindings::GetAnimationsOptions& options) {
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  return GetDocument().GetDocumentAnimations().GetAnimations(
      TreeRoot(), [&](const Animation& animation) {
        const KeyframeEffect& effect = *animation.GetKeyframeEffect();
        const Element* const target = effect.EffectTarget();
        if (target == this) {
          return true;
        }
        // Those of the pseudo-elements inside it are of its subtree, but not of
        // one that its element no longer has.
        return options.subtree && target && Contains(effect.Target()) &&
               (target == effect.Target() ||
                target ==
                    effect.Target()->GetPseudoElement(target->GetPseudoId()));
      });
}

ShadowRoot* Element::AttachShadow(const bindings::ShadowRootInit& init,
                                  bindings::ExceptionState& exception_state) {
  // Blink's Element::attachShadow(). The registry is the one given, which a
  // page may give as null to wait for a scoped one, or else the document's;
  // a window's must be this document's, which a frame's window's is not.
  mitto::CustomElementRegistry* const registry =
      init.custom_element_registry ? *init.custom_element_registry
                                   : GetDocument().CustomElementRegistry();
  if (registry && registry->IsGlobalRegistry() &&
      registry != GetDocument().CustomElementRegistry()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The registry provided is a global registry from another document");
    return nullptr;
  }
  // ErrorMessageForAttachShadow(), not for a declarative one.
  if (!CanAttachShadowRoot()) {
    exception_state.ThrowDOMException(
        "NotSupportedError", "This element does not support attachShadow");
    return nullptr;
  }
  if (ShadowDisabledByDefinition()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "attachShadow() is disabled by disabledFeatures static field.");
    return nullptr;
  }
  const ShadowRootMode mode =
      init.mode == u"open" ? ShadowRootMode::kOpen : ShadowRootMode::kClosed;
  if (shadow_root_) {
    if (!shadow_root_->IsDeclarativeShadowRoot()) {
      exception_state.ThrowDOMException(
          "NotSupportedError",
          "Shadow root cannot be created on a host which already hosts a "
          "shadow tree.");
      return nullptr;
    }
    if (shadow_root_->GetMode() != mode) {
      exception_state.ThrowDOMException(
          "NotSupportedError",
          "The requested mode does not match the existing declarative shadow "
          "root's mode");
      return nullptr;
    }
  }
  // A declarative root that this takes over keeps whether it is available to
  // element internals, as Blink sets that only for a new root.
  const bool new_root = !shadow_root_;
  ShadowRoot& shadow_root = AttachShadowRootInternal(
      mode, init.delegates_focus.value_or(false),
      init.slot_assignment == u"manual" ? SlotAssignmentMode::kManual
                                        : SlotAssignmentMode::kNamed,
      ShadowRoot::Resolve(registry, RegistryAssignment::kWait), registry,
      init.serializable.value_or(false), init.clonable.value_or(false),
      init.reference_target.value_or(std::nullopt));
  // A second attachShadow() fails, as for a root that it attached.
  shadow_root.SetIsDeclarativeShadowRoot(false);
  // The steps' 7: a new root that an undefined or failed element takes is
  // not ElementInternals.shadowRoot's.
  if (new_root) {
    shadow_root.SetAvailableToElementInternals(
        custom_element_state_ == CustomElementState::kUncustomized ||
        custom_element_state_ == CustomElementState::kCustom ||
        custom_element_state_ == CustomElementState::kPreCustomized);
  }
  return &shadow_root;
}

bool Element::AttachDeclarativeShadowRoot(
    std::u16string_view mode_string,
    bool delegates_focus,
    SlotAssignmentMode slotting,
    bool serializable,
    bool clonable,
    const std::optional<std::u16string>& reference_target,
    bool waiting_for_scoped_registry) {
  // ErrorMessageForAttachShadow() for a declarative one, whose error goes to
  // the console.
  const char* error = nullptr;
  const bool open = base::EqualsCaseInsensitiveASCII(mode_string, u"open");
  if (!CanAttachShadowRoot()) {
    error = "This element does not support attachShadow";
  } else if (ShadowDisabledByDefinition()) {
    error = "attachShadow() is disabled by disabledFeatures static field.";
  } else if (!open &&
             !base::EqualsCaseInsensitiveASCII(mode_string, u"closed")) {
    error =
        "Invalid declarative shadowrootmode attribute value. Valid values "
        "are \"open\" and \"closed\".";
  } else if (shadow_root_) {
    error = "A second declarative shadow root cannot be created on a host.";
  }
  if (error) {
    if (Window* const window = GetDocument().DefaultView()) {
      window->AddConsoleMessage(ConsoleLevel::kError, error);
    }
    return false;
  }
  // The window's registry, or for a document of no window, that of whatever
  // window's document it will be in, unless the template waits for a scoped
  // one.
  mitto::CustomElementRegistry* const registry =
      waiting_for_scoped_registry ? nullptr
                                  : GetDocument().WindowCustomElementRegistry();
  const RegistryAssignment assignment =
      waiting_for_scoped_registry
          ? RegistryAssignment::kWait
          : ShadowRoot::Resolve(registry, RegistryAssignment::kInherit);
  ShadowRoot& shadow_root = AttachShadowRootInternal(
      open ? ShadowRootMode::kOpen : ShadowRootMode::kClosed, delegates_focus,
      slotting, assignment, registry, serializable, clonable, reference_target);
  shadow_root.SetIsDeclarativeShadowRoot(true);
  shadow_root.SetAvailableToElementInternals(true);
  // A shadowrootcustomelementregistry attribute keeps the root's registry
  // null until initialize() gives it one, adoption too.
  if (waiting_for_scoped_registry) {
    shadow_root.SetKeepCustomElementRegistryNull(true);
    GetDocument().SetScopedCustomElementRegistryUsed();
  }
  return true;
}

ShadowRoot* Element::OpenShadowRoot() const {
  return shadow_root_ && shadow_root_->IsOpen() ? shadow_root_.Get() : nullptr;
}

ShadowRoot* Element::AuthorShadowRoot() const {
  return shadow_root_ && !shadow_root_->IsUserAgent() ? shadow_root_.Get()
                                                      : nullptr;
}

ShadowRoot* Element::UserAgentShadowRoot() const {
  DCHECK(!shadow_root_ || shadow_root_->IsUserAgent());
  return shadow_root_.Get();
}

ShadowRoot& Element::EnsureUserAgentShadowRoot() {
  if (ShadowRoot* const shadow_root = UserAgentShadowRoot()) {
    return *shadow_root;
  }
  // CreateAndAttachShadowRoot(). Its children leave the flat tree, which they
  // were in no more than they are now (IsHiddenByUserAgent()), so no style of
  // another element changes. Where they come into a slot, the caller has all
  // styles made again.
  shadow_root_ = bindings::MakeGarbageCollected<ShadowRoot>(
      *this, ShadowRootMode::kUserAgent, SlotAssignmentMode::kNamed);
  GetDocument().IncFlatTreeVersion();
  return *shadow_root_;
}

HTMLSlotElement* Element::UserAgentSlotFor(const Node& child) const {
  return nullptr;
}

scoped_refptr<const ComputedStyle> Element::CustomStyleForLayoutObject(
    StyleEngine& engine) {
  return nullptr;
}

std::u16string_view Element::ShadowPseudoId() const {
  const std::u16string* const id = FindAttribute(u"pseudo");
  return id && IsInUserAgentShadowRoot() ? std::u16string_view(*id)
                                         : std::u16string_view();
}

void Element::SetShadowPseudoId(const std::u16string& id) {
  SetAttributeWithoutValidation(u"pseudo", id);
}

bool Element::ShadowDisabledByDefinition() const {
  // ErrorMessageForAttachShadow(): an element that may be custom whose
  // registry's definition of its name disables shadow roots.
  if (custom_element_state_ == CustomElementState::kUncustomized ||
      (!is_value_ && !IsValidCustomElementName(LocalName()))) {
    return false;
  }
  mitto::CustomElementRegistry* const registry =
      custom_element::RegistryOf(*this);
  CustomElementDefinition* const definition =
      registry
          ? registry->DefinitionForName(is_value_ ? *is_value_ : LocalName())
          : nullptr;
  return definition && definition->DisableShadow();
}

bool Element::CanAttachShadowRoot() const {
  static constexpr std::u16string_view kValidShadowHostNames[] = {
      u"article", u"aside", u"blockquote", u"body", u"div",     u"footer",
      u"h1",      u"h2",    u"h3",         u"h4",   u"h5",      u"h6",
      u"header",  u"nav",   u"main",       u"p",    u"section", u"span",
  };
  // ShadowRootNamespaceCheck, which refuses an element of another namespace,
  // is off for stable, so an SVG element named div takes one too.
  if (!IsHTMLElement()) {
    v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
    const bindings::RuntimeFeatureSet* const features =
        isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
    if (features && features->IsEnabled(
                        bindings::RuntimeFeature::kShadowRootNamespaceCheck)) {
      return false;
    }
  }
  // A custom element is of the HTML namespace, as Blink's IsCustomElement()
  // says.
  return (IsHTMLElement() && IsValidCustomElementName(LocalName())) ||
         std::ranges::find(kValidShadowHostNames, LocalName()) !=
             std::end(kValidShadowHostNames);
}

ShadowRoot& Element::AttachShadowRootInternal(
    ShadowRootMode mode,
    bool delegates_focus,
    SlotAssignmentMode slotting,
    RegistryAssignment registry_assignment,
    mitto::CustomElementRegistry* registry,
    bool serializable,
    bool clonable,
    const std::optional<std::u16string>& reference_target) {
  // A declarative shadow root that a page's attachShadow() takes over loses
  // its children, and keeps its options.
  if (shadow_root_) {
    shadow_root_->RemoveChildren();
    return *shadow_root_;
  }
  // CreateAndAttachShadowRoot(), and then the options.
  shadow_root_ =
      bindings::MakeGarbageCollected<ShadowRoot>(*this, mode, slotting);
  // Its children leave the flat tree, but for those that a slot takes.
  GetDocument().IncFlatTreeVersion();
  style_invalidation::DidChangeDocument(GetDocument());
  shadow_root_->SetDelegatesFocus(delegates_focus);
  shadow_root_->SetIsDeclarativeShadowRoot(false);
  shadow_root_->SetCustomElementRegistry(registry_assignment, registry);
  shadow_root_->SetSerializable(serializable);
  shadow_root_->SetClonable(clonable);
  shadow_root_->SetReferenceTarget(reference_target);
  return *shadow_root_;
}

void Element::CloneShadowRootInto(Element& copy) const {
  if (!shadow_root_ || !shadow_root_->Clonable()) {
    return;
  }
  // A window's registry becomes the effective global one of the copy's
  // document, and a root that waits for a scoped one still waits.
  mitto::CustomElementRegistry* registry =
      shadow_root_->CustomElementRegistry();
  if (registry && registry->IsGlobalRegistry()) {
    registry = copy.GetDocument().EffectiveGlobalCustomElementRegistry();
  }
  const RegistryAssignment assignment =
      shadow_root_->IsWaitingForScopedRegistry()
          ? RegistryAssignment::kWait
          : ShadowRoot::Resolve(registry, RegistryAssignment::kInherit);
  ShadowRoot& copy_root = copy.AttachShadowRootInternal(
      shadow_root_->GetMode(), shadow_root_->DelegatesFocus(),
      shadow_root_->GetSlotAssignmentMode(), assignment, registry,
      shadow_root_->Serializable(),
      /*clonable=*/true, shadow_root_->ReferenceTarget());
  copy_root.SetIsDeclarativeShadowRoot(shadow_root_->IsDeclarativeShadowRoot());
  copy_root.SetAvailableToElementInternals(
      shadow_root_->IsAvailableToElementInternals());
  copy_root.SetKeepCustomElementRegistryNull(
      shadow_root_->ShouldKeepCustomElementRegistryNull());
  // The shadow tree's copies take no fallback registry.
  for (Node* child = shadow_root_->FirstChild(); child;
       child = child->NextSibling()) {
    child->CloneInto(copy.GetDocument(), true, &copy_root,
                     /*fallback_registry=*/nullptr);
  }
}

NodeVector Element::ParseFragment(const std::u16string& html,
                                  Element& context,
                                  bindings::ExceptionState& exception_state) {
  return ParseFragment(html, context,
                       FragmentParserOptions(context).fragment_registry,
                       exception_state);
}

NodeVector Element::ParseFragment(const std::u16string& html,
                                  Element& context,
                                  mitto::CustomElementRegistry* registry,
                                  bindings::ExceptionState& exception_state) {
  return ParseFragment(html, context, registry, HtmlSettingOptions(),
                       exception_state);
}

NodeVector Element::ParseFragment(const std::u16string& html,
                                  Element& context,
                                  mitto::CustomElementRegistry* registry,
                                  const HtmlSettingOptions& settings,
                                  bindings::ExceptionState& exception_state) {
  // A document that is not HTML parses markup as XML, on libxml2, and takes
  // no declarative shadow roots afterwards, as Blink's
  // ParseHTMLFragmentInternal() sets it for any fragment.
  if (!GetDocument().IsHTMLDocument()) {
    (context.HasHTMLTagName(u"template")
         ? static_cast<HTMLTemplateElement&>(context).Content()->GetDocument()
         : context.GetDocument())
        .SetAllowDeclarativeShadowRoots(false);
    return ParseXmlFragment(context, html, exception_state);
  }
  // A Sanitizer of the options parses inert, of no registry, as the
  // HTML-setting methods' parse does (ParseFragmentForHTMLMethod()).
  std::optional<StreamingSanitizer> sanitizer = CreateStreamingSanitizer(
      SanitizerConfiguration::Mode::kUnsafe, settings, exception_state);
  if (exception_state.HadException()) {
    return NodeVector();
  }
  HtmlParserOptions options = FragmentParserOptions(context);
  options.fragment_registry = sanitizer ? nullptr : registry;
  options.sanitizer = sanitizer ? &*sanitizer : nullptr;
  return ParseHtmlFragment(context, html, options,
                           settings.run_scripts
                               ? FragmentScripts::kRunnable
                               : FragmentScripts::kAlreadyStarted);
}

namespace {

// Blink's HasNonInBodyInsertionMode(): whether the element's children are
// parsed in another insertion mode than "in body", so that empty markup still
// goes through the parser.
bool HasNonInBodyInsertionMode(const Element& element) {
  static constexpr std::u16string_view kNames[] = {
      u"caption",  u"col",    u"colgroup", u"frameset", u"head",
      u"html",     u"select", u"table",    u"tbody",    u"td",
      u"template", u"tfoot",  u"th",       u"thead",    u"tr",
  };
  return element.IsHTMLElement() &&
         std::ranges::find(kNames, element.LocalName()) != std::end(kNames);
}

}  // namespace

void Element::SetInnerHTML(const bindings::TrustedString& trusted_html,
                           bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForLegacyFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "innerHTML", !GetDocument().IsHTMLDocument(), compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  // Blink's SetInnerHTMLInternal(): empty markup clears the children as
  // textContent does, with no fragment parse, which would set the document's
  // declarative flag.
  if (html.empty() && !HasNonInBodyInsertionMode(*this)) {
    const ChildListMutationScope mutation(*this);
    RemoveChildren();
    return;
  }
  const NodeVector nodes =
      ParseFragment(html, *this, FragmentParserOptions(*this).fragment_registry,
                    resolved_options, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  ReplaceChildrenWithNodes(nodes);
}

void Element::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                            bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void Element::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                            const bindings::SetHTMLUnsafeOptions& options,
                            bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void Element::SetHTMLUnsafe(const bindings::TrustedString& trusted_html,
                            TrustedHTMLParserOptions* options,
                            bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(*options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "setHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetHTMLInternal(html, /*safe=*/false, resolved_options, exception_state);
}

void Element::SetHTML(const std::u16string& html,
                      const bindings::SetHTMLOptions& options,
                      bindings::ExceptionState& exception_state) {
  SetHTMLInternal(html, /*safe=*/true, HtmlSettingOptions(options),
                  exception_state);
}

void Element::AppendHTML(const std::u16string& html,
                         const bindings::SetHTMLOptions& options,
                         bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kAppend, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void Element::AppendHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "appendHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kAppend, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void Element::PrependHTML(const std::u16string& html,
                          const bindings::SetHTMLOptions& options,
                          bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kPrepend, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void Element::PrependHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "prependHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kPrepend, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void Element::BeforeHTML(const std::u16string& html,
                         const bindings::SetHTMLOptions& options,
                         bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kBefore, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void Element::BeforeHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "beforeHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kBefore, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void Element::AfterHTML(const std::u16string& html,
                        const bindings::SetHTMLOptions& options,
                        bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kAfter, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void Element::AfterHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "afterHTMLUnsafe", /*is_xml_document=*/false, compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kAfter, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

void Element::ReplaceWithHTML(const std::u16string& html,
                              const bindings::SetHTMLOptions& options,
                              bindings::ExceptionState& exception_state) {
  InsertHTMLAt(*this, HtmlPosition::kReplaceWith, html,
               SanitizerConfiguration::Mode::kSafe, HtmlSettingOptions(options),
               exception_state);
}

void Element::ReplaceWithHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options = HtmlSettingOptions(options);
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Node", "replaceWithHTMLUnsafe", /*is_xml_document=*/false,
      compliant_html, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertHTMLAt(*this, HtmlPosition::kReplaceWith, html,
               SanitizerConfiguration::Mode::kUnsafe, resolved_options,
               exception_state);
}

WritableStream* Element::StreamHTML(const bindings::SetHTMLOptions& options,
                                    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceChildren,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceChildren,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamAppendHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAppend,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamAppendHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAppend,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamPrependHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kPrepend,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamPrependHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kPrepend,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamBeforeHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kBefore,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamBeforeHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kBefore,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamAfterHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAfter,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamAfterHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kAfter,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamReplaceWithHTML(
    const bindings::SetHTMLOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceWith,
                      SanitizerConfiguration::Mode::kSafe,
                      HtmlSettingOptions(options), exception_state);
}

WritableStream* Element::StreamReplaceWithHTMLUnsafe(
    const bindings::SetHTMLUnsafeOptionsOrTrustedHTMLParserOptions& options,
    bindings::ExceptionState& exception_state) {
  return StreamHTMLAt(*this, HtmlStreamPosition::kReplaceWith,
                      SanitizerConfiguration::Mode::kUnsafe,
                      HtmlSettingOptions(options), exception_state);
}

void Element::SetHTMLInternal(const std::u16string& html,
                              bool safe,
                              const HtmlSettingOptions& options,
                              bindings::ExceptionState& exception_state) {
  // The same shortcut for empty markup as innerHTML's, before the options
  // make any Sanitizer.
  if (html.empty() && !HasNonInBodyInsertionMode(*this)) {
    const ChildListMutationScope mutation(*this);
    RemoveChildren();
    return;
  }
  const std::optional<NodeVector> nodes =
      ParseFragmentForHTMLMethod(*this, html,
                                 safe ? SanitizerConfiguration::Mode::kSafe
                                      : SanitizerConfiguration::Mode::kUnsafe,
                                 options, exception_state);
  if (nodes) {
    ReplaceChildrenWithNodes(*nodes);
  }
}

void Element::ReplaceChildrenWithNodes(const NodeVector& nodes) {
  // A template's markup goes into its contents.
  Node& container =
      HasHTMLTagName(u"template")
          ? static_cast<Node&>(
                *static_cast<HTMLTemplateElement*>(this)->Content())
          : static_cast<Node&>(*this);
  // One record for observers, as Blink's ReplaceChildrenWithFragment().
  const ChildListMutationScope mutation(container);
  container.RemoveChildren();
  for (const cppgc::Persistent<Node>& node : nodes) {
    container.ParserAppendChild(node.Get());
  }
}

void Element::SetOuterHTML(const bindings::TrustedString& trusted_html,
                           bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_html;
  const std::u16string& html = TrustedTypesCheckForLegacyFragment(
      trusted_html, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "outerHTML", !GetDocument().IsHTMLDocument(), compliant_html,
      exception_state);
  if (exception_state.HadException()) {
    return;
  }
  Node* const parent = ParentNode();
  if (!parent) {
    return;
  }
  if (parent->IsDocumentNode()) {
    exception_state.ThrowDOMException(
        "NoModificationAllowedError",
        "This element's parent is a Document, which may not be modified.");
    return;
  }
  // A fragment's child parses in a new body element, as Blink's
  // setOuterHTML() and the HTML Standard have it. The elements take the
  // registry of where they go: the parent's, or its tree's.
  const cppgc::Persistent<Element> context(
      parent->IsElementNode()
          ? static_cast<Element*>(parent)
          : GetDocument().CreateElement(html_names::kXhtmlNamespace,
                                        std::nullopt, u"body"));
  mitto::CustomElementRegistry* const registry =
      parent->IsElementNode()
          ? static_cast<Element*>(parent)->CustomElementRegistry()
          : custom_element::RegistryOfTree(*parent);
  const NodeVector nodes = ParseFragment(html, *context, registry,
                                         resolved_options, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  const cppgc::Persistent<Element> self(this);
  const cppgc::Persistent<Node> held_parent(parent);
  // The focus leaves first, as in Blink's ReplaceChild(), whose listeners can
  // move the element.
  GetDocument().RemoveFocusedElementOfSubtree(*this);
  if (ParentNode() != parent) {
    exception_state.ThrowDOMException(
        "NotFoundError",
        "The node to be removed is no longer a child of this node. Perhaps it "
        "was moved in a 'blur' event handler?");
    return;
  }
  Node* const next = NextSibling();
  // One record for observers, as Blink's ReplaceChild() of the fragment.
  const ChildListMutationScope mutation(*parent);
  parent->ParserRemoveChild(*this);
  for (const cppgc::Persistent<Node>& node : nodes) {
    if (next && next->ParentNode() == parent) {
      parent->ParserInsertBefore(node.Get(), *next);
    } else {
      parent->ParserAppendChild(node.Get());
    }
  }
}

Element* Element::Closest(const std::u16string& selectors,
                          bindings::ExceptionState& exception_state) {
  const std::optional<SelectorQuery> query =
      SelectorQuery::Parse(selectors, *this, exception_state);
  return query ? query->Closest(*this) : nullptr;
}

bool Element::Matches(const std::u16string& selectors,
                      bindings::ExceptionState& exception_state) {
  const std::optional<SelectorQuery> query =
      SelectorQuery::Parse(selectors, *this, exception_state);
  return query && query->Matches(*this);
}

Element* Element::InsertAdjacentElement(
    const std::u16string& where,
    Element* element,
    bindings::ExceptionState& exception_state) {
  return static_cast<Element*>(InsertAdjacent(where, element, exception_state));
}

Node* Element::InsertAdjacent(const std::u16string& where,
                              Node* element,
                              bindings::ExceptionState& exception_state) {
  // Blink's Element::InsertAdjacent().
  Node* const parent = ParentNode();
  if (base::EqualsCaseInsensitiveASCII(where, u"beforeBegin")) {
    if (parent) {
      parent->InsertBefore(element, this, exception_state);
      if (!exception_state.HadException()) {
        return element;
      }
    }
    return nullptr;
  }
  if (base::EqualsCaseInsensitiveASCII(where, u"afterBegin")) {
    InsertBefore(element, FirstChild(), exception_state);
    return exception_state.HadException() ? nullptr : element;
  }
  if (base::EqualsCaseInsensitiveASCII(where, u"beforeEnd")) {
    AppendChild(element, exception_state);
    return exception_state.HadException() ? nullptr : element;
  }
  if (base::EqualsCaseInsensitiveASCII(where, u"afterEnd")) {
    if (parent) {
      parent->InsertBefore(element, NextSibling(), exception_state);
      if (!exception_state.HadException()) {
        return element;
      }
    }
    return nullptr;
  }
  exception_state.ThrowDOMException(
      "SyntaxError",
      base::StrCat({"The value provided ('", base::UTF16ToUTF8(where),
                    "') is not one of 'beforeBegin', 'afterBegin', "
                    "'beforeEnd', or 'afterEnd'."}));
  return nullptr;
}

void Element::InsertAdjacentText(const std::u16string& where,
                                 const std::u16string& data,
                                 bindings::ExceptionState& exception_state) {
  InsertAdjacent(where, Text::Create(GetDocument(), data), exception_state);
}

void Element::InsertAdjacentHTML(const std::u16string& position,
                                 const bindings::TrustedString& trusted_text,
                                 bindings::ExceptionState& exception_state) {
  HtmlSettingOptions resolved_options;
  std::u16string compliant_text;
  const std::u16string& text = TrustedTypesCheckForFragment(
      trusted_text, resolved_options, TrustedTypesContextOf(GetDocument()),
      "Element", "insertAdjacentHTML", !GetDocument().IsHTMLDocument(),
      compliant_text, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  // Blink's ContextNodeForInsertion() and InsertAdjacentHTMLInternal(): a
  // parent that is not an element, or the html element of an HTML document,
  // parses in a new body element.
  Node* context_node = nullptr;
  if (base::EqualsCaseInsensitiveASCII(position, u"beforeBegin") ||
      base::EqualsCaseInsensitiveASCII(position, u"afterEnd")) {
    context_node = ParentNode();
    if (!context_node || context_node->IsDocumentNode()) {
      exception_state.ThrowDOMException("NoModificationAllowedError",
                                        "The element has no parent.");
      return;
    }
  } else if (base::EqualsCaseInsensitiveASCII(position, u"afterBegin") ||
             base::EqualsCaseInsensitiveASCII(position, u"beforeEnd")) {
    context_node = this;
  } else {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The value provided ('", base::UTF16ToUTF8(position),
                      "') is not one of 'beforeBegin', 'afterBegin', "
                      "'beforeEnd', or 'afterEnd'."}));
    return;
  }
  const bool needs_body =
      !context_node->IsElementNode() ||
      (GetDocument().IsHTMLDocument() &&
       static_cast<Element*>(context_node)->HasHTMLTagName(u"html"));
  const cppgc::Persistent<Element> context(
      needs_body ? GetDocument().CreateElement(html_names::kXhtmlNamespace,
                                               std::nullopt, u"body")
                 : static_cast<Element*>(context_node));
  // The elements take the registry of where they go, as Blink's
  // insertAdjacentHTML() gives it: the context node's, or its tree's.
  mitto::CustomElementRegistry* const registry =
      context_node->IsElementNode()
          ? static_cast<Element*>(context_node)->CustomElementRegistry()
          : custom_element::RegistryOfTree(*context_node);
  const NodeVector nodes = ParseFragment(text, *context, registry,
                                         resolved_options, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  const cppgc::Persistent<DocumentFragment> fragment(
      DocumentFragment::Create(GetDocument()));
  for (const cppgc::Persistent<Node>& node : nodes) {
    fragment->ParserAppendChild(node.Get());
  }
  InsertAdjacent(position, fragment.Get(), exception_state);
}

int32_t Element::TabIndex() const {
  const std::u16string* value = FindAttribute(u"tabindex");
  const std::optional<int32_t> parsed =
      value ? ParseHTMLInteger(*value) : std::nullopt;
  return parsed.value_or(DefaultTabIndex());
}

void Element::SetTabIndex(int32_t value) {
  SetReflectedIntegerAttribute(u"tabindex", value);
}

int32_t Element::DefaultTabIndex() const {
  return -1;
}

namespace {

// The innermost CloneFallbackRegistryScope, which a clone of a tree sets for
// each element that it copies.
constinit Element::CloneFallbackRegistryScope* g_clone_fallback_registry_scope =
    nullptr;

}  // namespace

Element::CloneFallbackRegistryScope::CloneFallbackRegistryScope(
    mitto::CustomElementRegistry* fallback)
    : fallback_(fallback), outer_(g_clone_fallback_registry_scope) {
  g_clone_fallback_registry_scope = this;
}

Element::CloneFallbackRegistryScope::~CloneFallbackRegistryScope() {
  g_clone_fallback_registry_scope = outer_;
}

// static
mitto::CustomElementRegistry* Element::CloneFallbackRegistryScope::Current() {
  return g_clone_fallback_registry_scope
             ? g_clone_fallback_registry_scope->fallback_.Get()
             : nullptr;
}

Element& Element::CloneWithoutChildren() const {
  const cppgc::Persistent<Element> copy(
      static_cast<Element*>(CloneWithoutChildren(GetDocument())));
  CloningSteps(*copy, /*deep=*/false);
  return *copy;
}

Node* Element::CloneWithoutChildren(Document& document) const {
  // Blink's Element::Clone(): the copy's registry is the element's, or the
  // fallback for none, and a window's becomes the effective global one of
  // the copy's document.
  mitto::CustomElementRegistry* registry = CustomElementRegistry();
  if (!registry) {
    registry = CloneFallbackRegistryScope::Current();
  }
  if (registry && registry->IsGlobalRegistry()) {
    registry = document.EffectiveGlobalCustomElementRegistry();
  }
  // An HTML element's is value goes into its creation, which looks its
  // definition up with it, as Blink's CloneWithoutAttributesAndChildren()
  // gives it.
  Element* const copy =
      document.CreateElement(tag_name_.namespace_uri, tag_name_.prefix,
                             tag_name_.local_name, is_value_, registry);
  copy->attributes_ = attributes();
  copy->has_new_attributes_ = has_new_attributes_;
  if (is_value_ && tag_name_.namespace_uri != html_names::kXhtmlNamespace) {
    copy->SetIsValue(*is_value_);
  }
  // Element::CloneAttributesFrom() copies a nonce that is set.
  if (nonce_) {
    copy->nonce_ = nonce_;
  } else if (const std::u16string* nonce = FindAttribute(u"nonce");
             nonce && !nonce->empty()) {
    copy->nonce_ = *nonce;
  }
  {
    const CloningAttributesScope cloning;
    copy->DidCloneAttributes();
  }
  copy->CloneInlineStyleFrom(*this);
  if (&document != &GetDocument() && GetDocument().NamesStyleImages()) {
    document.StyleImageNames()->DidNameImage();
  }
  if (&document != &GetDocument() && GetDocument().MayAnimateStyles()) {
    document.StyleAnimationUse()->DidUseAnimation();
  }
  if (&document != &GetDocument() && GetDocument().MayScrollSnap()) {
    document.DidNameScrollSnapping();
  }
  if (&document != &GetDocument() && GetDocument().MayLockDisplay()) {
    document.DidNameDisplayLock();
  }
  if (!attributes_.empty()) {
    document.IncDOMTreeVersion();
  }
  return copy;
}

void Element::UpdateNonce(const QualifiedName& name,
                          const std::u16string* value) {
  if (name.namespace_uri || name.local_name != u"nonce") {
    return;
  }
  if (!value) {
    nonce_.reset();
  } else if (!value->empty()) {
    nonce_ = *value;
  }
}

bool Element::IsStyledElement() const {
  return tag_name_.namespace_uri == html_names::kXhtmlNamespace ||
         tag_name_.namespace_uri == html_names::kSvgNamespace ||
         tag_name_.namespace_uri == html_names::kMathMlNamespace;
}

void Element::FindAnimationIn(const QualifiedName& name,
                              const std::u16string* old_value,
                              const std::u16string& value) {
  if (name.namespace_uri || name.local_name != u"style" || !IsConnected() ||
      !IsStyledElement() || GetDocument().MayAnimateStyles() ||
      (old_value && *old_value == value)) {
    return;
  }
  // Most name none, and are parsed only once. An escape can hide a name.
  const std::u16string text = base::ToLowerASCII(value);
  if (!text.contains(u"animation") && !text.contains(u"transition") &&
      !text.contains(u'\\')) {
    return;
  }
  if (!IsStyleAttributeChangeAllowed(value, /*reports_violation=*/false)) {
    return;
  }
  // Parsing is what tells of one.
  ParseInlineStyleDeclaration(
      value,
      *GetDocument().ElementSheetParserContext()->WithMode(InlineStyleMode()));
}

void Element::StyleAttributeChanged(const QualifiedName& name,
                                    const std::u16string* old_value,
                                    const std::u16string* value) {
  // As in Blink, each write of an attribute that may stand for an image makes
  // the hints anew, also of the value that is there.
  if (hints_with_image_ &&
      ((value && MayStandForImage(*this, name, *value)) ||
       (old_value && MayStandForImage(*this, name, *old_value)))) {
    hints_with_image_ = nullptr;
  }
  // Element::AttributeChanged(): a value that stays the same changes nothing
  // else.
  if (old_value && value && *old_value == *value) {
    return;
  }
  if (name.namespace_uri || name.local_name != u"style" || !IsStyledElement()) {
    has_new_attributes_ = true;
    if (value && MayStandForImage(*this, name, *value)) {
      GetDocument().StyleImageNames()->DidNameImage();
    }
    return;
  }
  if (!value) {
    ClearInlineStyle();
  } else if (IsStyleAttributeChangeAllowed(*value,
                                           /*reports_violation=*/true)) {
    SetInlineStyleFromString(*value);
  }
  InlineStyleChanged(/*is_attribute_behind=*/false);
}

void Element::InlineStyleChanged(bool is_attribute_behind) {
  style_attribute_is_dirty_ = is_attribute_behind;
  style_invalidation::DidChangeInlineStyle(*this);
}

bool Element::IsStyleAttributeChangeAllowed(const std::u16string& value,
                                            bool reports_violation) {
  // CSP is bypassed for an element in a user agent shadow tree.
  if (IsInUserAgentShadowRoot()) {
    return true;
  }
  // Without policies, which allow everything, nothing more is asked, so the
  // parser's style attributes cost no more than their parsing.
  Window* const context = GetDocument().ExecutionContextWindow();
  if (!context) {
    return GetDocument().IsSvgResource();
  }
  ContentSecurityPolicy* const csp = context->GetContentSecurityPolicy();
  if (csp->GetParsedPolicies().empty()) {
    return true;
  }
  // The parser's place while it parses and no write() runs, and none
  // otherwise.
  ContentSecurityPolicy::ContextLocation location;
  Document& document = GetDocument();
  if (const std::optional<MarkupPosition> position =
          document.ParserPositionOutsideWrite()) {
    location = {.url = document.url(),
                .line = position->line + 1,
                .column = position->column + 1};
  }
  using ReportingDisposition = ContentSecurityPolicy::ReportingDisposition;
  return csp->AllowInline(ContentSecurityPolicy::InlineType::kStyleAttribute,
                          this, value, std::u16string_view(), location,
                          reports_violation
                              ? ReportingDisposition::kReport
                              : ReportingDisposition::kSuppressReporting);
}

const ComputedStyle* Element::GetComputedStyle() const {
  const ComputedStyle* const style = GetComputedStyleOrEnsured();
  return style && !style->IsEnsuredInDisplayNone() ? style : nullptr;
}

bool Element::HasStyleWithoutScrolling() const {
  const ComputedStyle* const style = GetComputedStyleOrEnsured();
  return style && !style->IsScrollContainer();
}

const ComputedStyle* Element::GetComputedStyleOrEnsured() const {
  const StyleEngine* const engine = GetDocument().GetStyleEngine();
  return engine && IsConnected() ? ComputedStyleOf(engine->Version()) : nullptr;
}

bool Element::HasStyleOfFirstLetter() const {
  const ComputedStyle* const style = GetComputedStyle();
  return style && style->HasPseudoElementStyle(kPseudoIdFirstLetter);
}

const ComputedStyle* Element::EnsureComputedStyle(
    PseudoId pseudo_id,
    std::u16string_view argument) {
  Document& document = GetDocument();
  if (!document.IsCurrentDocumentOfItsWindow()) {
    // Such as that of a frame that was removed, whose styles nothing renews.
    return nullptr;
  }
  document.UpdateStyleAndLayoutTreeForElement(*this, pseudo_id, argument);
  const ComputedStyle* const style = GetComputedStyleOrEnsured();
  if (!style || pseudo_id == kPseudoIdNone) {
    return style;
  }
  // The one that has a box inherits from the box around its text.
  if (pseudo_id == kPseudoIdFirstLetter && HasStyleOfFirstLetter()) {
    if (const PseudoElement* const letter = GetPseudoElement(pseudo_id)) {
      return letter->BoxStyle();
    }
  }
  StyleEngine& engine = *document.GetStyleEngine();
  const bool was_affected_by_layout = engine.StyleAffectedByLayout();
  const ComputedStyle* const pseudo_style =
      engine.EnsurePseudoElementStyle(*this, pseudo_id, argument);
  if (was_affected_by_layout == engine.StyleAffectedByLayout()) {
    return pseudo_style;
  }
  // The first style of the document that goes by the size of a container, which
  // a layout has to tell.
  document.UpdateStyleAndLayoutTreeForElement(*this, pseudo_id, argument);
  return GetComputedStyleOrEnsured()
             ? engine.EnsurePseudoElementStyle(*this, pseudo_id, argument)
             : nullptr;
}

void Element::SetBoxStyle(scoped_refptr<const ComputedStyle> style) {
  box_style_ = std::move(style);
}

PseudoElement* Element::GetPseudoElement(PseudoId pseudo_id) const {
  return pseudo_elements_ ? pseudo_elements_->Get(pseudo_id) : nullptr;
}

Element* Element::GetStyledPseudoElement(PseudoId pseudo_id) const {
  if (pseudo_id == kPseudoIdPlaceholder) {
    const TextControlElement* const text_control =
        AsTextControl(const_cast<Element&>(*this));
    return text_control ? text_control->PlaceholderElement() : nullptr;
  }
  if (pseudo_id == kPseudoIdFileSelectorButton) {
    return HasHTMLTagName(u"input") ? static_cast<const HTMLInputElement*>(this)
                                          ->GetInputType()
                                          .UploadButton()
                                    : nullptr;
  }
  if (pseudo_id == kPseudoIdPickerSelect) {
    return HasHTMLTagName(u"select")
               ? static_cast<const HTMLSelectElement*>(this)
                     ->PopoverPickerElement()
               : nullptr;
  }
  if (pseudo_id == kPseudoIdDetailsContent) {
    return HasHTMLTagName(u"details")
               ? static_cast<const HTMLDetailsElement*>(this)->ContentSlot()
               : nullptr;
  }
  return GetPseudoElement(pseudo_id);
}

void Element::SetPseudoElement(PseudoId pseudo_id,
                               PseudoElement* pseudo_element) {
  if (!pseudo_elements_) {
    if (!pseudo_element) {
      return;
    }
    pseudo_elements_ = bindings::MakeGarbageCollected<PseudoElementData>();
  }
  // PseudoElement::Dispose() of the one that goes. Its boxes went before it,
  // and its parent in their tree with them.
  EventHandler* const event_handler = GetDocument().ExistingEventHandler();
  PseudoElement* const last_element =
      event_handler ? pseudo_elements_->Get(pseudo_id) : nullptr;
  if (last_element && last_element != pseudo_element) {
    event_handler->HandlePseudoElementRemoval(*last_element, *this);
  }
  pseudo_elements_->Set(pseudo_id, pseudo_element);
}

void Element::ClearPseudoElements() {
  if (!pseudo_elements_) {
    return;
  }
  for (const PseudoId pseudo_id : kElementChildPseudoOrder) {
    if (pseudo_id != kPseudoIdNone) {
      SetPseudoElement(pseudo_id, nullptr);
    }
  }
  SetPseudoElement(kPseudoIdFirstLetter, nullptr);
  pseudo_elements_ = nullptr;
}

void Element::SetComputedStyle(scoped_refptr<const ComputedStyle> style,
                               uint64_t version) {
  computed_style_ = std::move(style);
  KeepComputedStyle(version);
}

void Element::KeepComputedStyle(uint64_t version) {
  computed_style_version_ = version;
  style_marks_.is_outdated = false;
  style_marks_.is_only_animated = false;
  style_marks_.has_left_tree = false;
  // They also go by the styles of other elements.
  pseudo_element_styles_.reset();
}

void Element::ClearComputedStyle() {
  SetComputedStyle(nullptr, /*version=*/0);
}

void Element::ClearPseudoElementStyles() {
  pseudo_element_styles_.reset();
}

ContainerSize& Element::EnsureContainerSize() {
  if (!container_size_) {
    container_size_ = std::make_unique<ContainerSize>();
  }
  return *container_size_;
}

void Element::ForgetContainerSize() {
  if (container_size_) {
    container_size_->size = PhysicalSize();
    container_size_->contained_axes = kPhysicalAxesNone;
    container_size_->is_outdated |= container_size_->IsReferenced();
  }
}

void Element::ClearContainerSize() {
  container_size_.reset();
}

OutOfFlowData& Element::EnsureOutOfFlowData() {
  if (!out_of_flow_data_) {
    out_of_flow_data_ = bindings::MakeGarbageCollected<OutOfFlowData>();
  }
  return *out_of_flow_data_;
}

void Element::ClearOutOfFlowData() {
  DisplayLockDocumentState::ForgetLocksOfAnchors(*this);
  out_of_flow_data_ = nullptr;
}

void Element::EnsureAnchorPositionScrollData() {
  if (!anchor_position_scroll_data_) {
    anchor_position_scroll_data_ =
        bindings::MakeGarbageCollected<AnchorPositionScrollData>(*this);
    GetDocument().AddPostLayoutSnapshotClient(*anchor_position_scroll_data_);
  }
}

void Element::RemoveAnchorPositionScrollData() {
  if (anchor_position_scroll_data_) {
    GetDocument().RemovePostLayoutSnapshotClient(*anchor_position_scroll_data_);
    anchor_position_scroll_data_ = nullptr;
  }
}

AnchorPositionScrollData* Element::SwapAnchorPositionScrollData(
    AnchorPositionScrollData* data) {
  AnchorPositionScrollData* const old_data = anchor_position_scroll_data_.Get();
  anchor_position_scroll_data_ = data;
  return old_data;
}

ScrollStateQuerySnapshot& Element::EnsureScrollStateQuerySnapshot() {
  if (!scroll_state_query_snapshot_) {
    scroll_state_query_snapshot_ =
        bindings::MakeGarbageCollected<ScrollStateQuerySnapshot>(*this);
    GetDocument().AddPostLayoutSnapshotClient(*scroll_state_query_snapshot_);
  }
  return *scroll_state_query_snapshot_;
}

void Element::RemoveScrollStateQuerySnapshot() {
  if (scroll_state_query_snapshot_) {
    GetDocument().RemovePostLayoutSnapshotClient(*scroll_state_query_snapshot_);
    scroll_state_query_snapshot_ = nullptr;
  }
}

void Element::ForgetScrollState() {
  RemoveScrollStateQuerySnapshot();
  is_style_container_ = false;
  if (FrameScrolling* const frame_scrolling =
          GetDocument().ExistingFrameScrolling()) {
    frame_scrolling->ForgetQueriedStateOf(*this);
    frame_scrolling->ForgetSnappedTarget(*this);
  }
}

Element* Element::ImplicitAnchorElement() const {
  switch (GetPseudoId()) {
    case kPseudoIdNone:
      break;
    case kPseudoIdCheckMark:
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdExpandIcon:
    case kPseudoIdPickerIcon:
    case kPseudoIdInterestButton:
    case kPseudoIdBackdrop:
    case kPseudoIdScrollMarkerGroupBefore:
    case kPseudoIdScrollMarkerGroupAfter:
    case kPseudoIdScrollMarker:
    case kPseudoIdScrollButtonBlockStart:
    case kPseudoIdScrollButtonInlineStart:
    case kPseudoIdScrollButtonInlineEnd:
    case kPseudoIdScrollButtonBlockEnd:
    case kPseudoIdOverscrollAreaParent:
      return layout_tree_builder_traversal::ParentElement(*this);
    default:
      return nullptr;
  }
  if (!IsHTMLElement()) {
    return nullptr;
  }
  const PopoverData* const popover =
      static_cast<const HTMLElement*>(this)->GetPopoverData();
  return popover ? popover->implicit_anchor() : nullptr;
}

void Element::SetMayBeImplicitAnchor() {
  if (may_be_implicit_anchor_) {
    return;
  }
  may_be_implicit_anchor_ = true;
  if (LayoutObject* const box = GetLayoutObject()) {
    box->SetNeedsLayout();
    box->MarkMayContainAnchor();
  }
}

Element::PseudoElementStyles& Element::EnsurePseudoElementStyles() {
  if (!pseudo_element_styles_) {
    pseudo_element_styles_ = std::make_unique<PseudoElementStyles>();
  }
  return *pseudo_element_styles_;
}

ElementAnimations& Element::EnsureElementAnimations() {
  if (!element_animations_) {
    element_animations_ = bindings::MakeGarbageCollected<ElementAnimations>();
  }
  return *element_animations_;
}

ResizeObserverData& Element::EnsureResizeObserverData() {
  if (!resize_observer_data_) {
    resize_observer_data_ =
        bindings::MakeGarbageCollected<ResizeObserverData>();
  }
  return *resize_observer_data_;
}

ElementIntersectionObserverData& Element::EnsureIntersectionObserverData() {
  if (!intersection_observer_data_) {
    intersection_observer_data_ =
        bindings::MakeGarbageCollected<ElementIntersectionObserverData>();
  }
  return *intersection_observer_data_;
}

ViewTransition* Element::StartViewTransition(
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(this, {}, {});
}

ViewTransition* Element::StartViewTransition(
    v8::Local<v8::Function> update,
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(this, update, {});
}

ViewTransition* Element::StartViewTransition(
    const bindings::ViewTransitionOptions& options,
    bindings::ExceptionState& exception_state) {
  return DocumentViewTransitions::Start(
      this, options.update,
      options.types.value_or(std::vector<std::u16string>()));
}

ViewTransition* Element::ActiveViewTransition() const {
  return DocumentViewTransitions::ActiveOf(*this);
}

DisplayLockContext& Element::EnsureDisplayLockContext() {
  if (!display_lock_context_) {
    display_lock_context_ =
        bindings::MakeGarbageCollected<DisplayLockContext>(*this);
  }
  return *display_lock_context_;
}

std::map<std::u16string, double>& Element::EnsureRandomBaseValues() {
  if (!random_base_values_) {
    random_base_values_ = std::make_unique<std::map<std::u16string, double>>();
  }
  return *random_base_values_;
}

void Element::SetInlineStyleFromString(const std::u16string& value) {
  if (mutable_inline_style_) {
    ParseCssDeclarationList(InlineStyleToChange(), value,
                            *GetDocument().ElementSheetParserContext());
    return;
  }
  inline_style_ = ParseInlineStyleDeclaration(
      value,
      *GetDocument().ElementSheetParserContext()->WithMode(InlineStyleMode()));
}

CssParserMode Element::InlineStyleMode() const {
  return IsHTMLElement() && !GetDocument().InQuirksMode()
             ? CssParserMode::kHtmlStandardMode
             : CssParserMode::kHtmlQuirksMode;
}

void Element::CloneInlineStyleFrom(const Element& other) {
  // Classes and IDs are case-insensitive in quirks mode alone, so an element
  // with some does not share its data with a copy in a document of another
  // mode.
  const std::u16string* const classes = other.FindAttribute(u"class");
  if ((other.FindAttribute(u"id") || (classes && !classes->empty())) &&
      GetDocument().InQuirksMode() != other.GetDocument().InQuirksMode()) {
    // The copy's style parses anew, in the mode of the copy's document, unless
    // script changed the element, whose declarations are then copied with the
    // mode that they have.
    if (other.inline_style_ && !other.has_shareable_data_) {
      const scoped_refptr<MutableCssPropertyValueSet> style =
          other.inline_style_->MutableCopy();
      mutable_inline_style_ = style.get();
      inline_style_ = style;
    }
    if (const std::u16string* const value = FindAttribute(u"style");
        value && IsStyledElement()) {
      SetInlineStyleFromString(*value);
    }
    has_shareable_data_ = false;
    return;
  }
  has_shareable_data_ = other.has_shareable_data_ = true;
  // No policy checks a copy. So one of an element whose style a policy refused
  // has the style, and since Chrome's copies share their data, so does the
  // element from then on.
  if (!other.inline_style_ && IsStyledElement()) {
    if (const std::u16string* const value = FindAttribute(u"style")) {
      SetInlineStyleFromString(*value);
      other.inline_style_ = inline_style_;
    }
    return;
  }
  inline_style_ = other.inline_style_;
  other.mutable_inline_style_ = nullptr;
}

void Element::ClearInlineStyle() {
  mutable_inline_style_ = nullptr;
  inline_style_ = nullptr;
}

const CssPropertyValueSet& Element::InlineStyleForScript() {
  if (!mutable_inline_style_) {
    has_shareable_data_ = false;
    const scoped_refptr<MutableCssPropertyValueSet> style =
        inline_style_ ? inline_style_->MutableCopy()
                      : base::MakeRefCounted<MutableCssPropertyValueSet>(
                            InlineStyleMode());
    mutable_inline_style_ = style.get();
    inline_style_ = style;
  }
  return *inline_style_;
}

MutableCssPropertyValueSet& Element::InlineStyleToChange() {
  if (!InlineStyleForScript().HasOneRef()) {
    const scoped_refptr<MutableCssPropertyValueSet> style =
        inline_style_->MutableCopy();
    mutable_inline_style_ = style.get();
    inline_style_ = style;
  }
  return *mutable_inline_style_;
}

void Element::DidChangeInlineStyle() {
  if (inline_style_->empty()) {
    ClearInlineStyle();
  }
  InlineStyleChanged(/*is_attribute_behind=*/true);
}

// Upstream: third_party/blink/renderer/core/css/style_attribute_mutation_scope.cc
void Element::ChangeInlineStyle(
    base::FunctionRef<MutableCssPropertyValueSet::SetResult()> change) {
  // The old value is read, which writes the style attribute where it was not,
  // only for someone who wants it.
  const QualifiedName name{.local_name = u"style"};
  MutationObserverInterestGroup* const observers =
      MutationObserverInterestGroup::CreateForAttributesMutation(*this, name);
  const CustomElementDefinition* const definition =
      GetCustomElementDefinition();
  const bool has_callback =
      definition && definition->HasAttributeChangedCallback(name);
  const auto attribute_value = [&] {
    const std::u16string* const value = FindAttribute(name);
    return value ? std::optional(*value) : std::nullopt;
  };
  std::optional<std::u16string> old_value;
  if (has_callback || (observers && observers->IsOldValueRequested())) {
    old_value = attribute_value();
  }
  if (change() > MutableCssPropertyValueSet::SetResult::kUnchanged) {
    DidChangeInlineStyle();
    if (observers) {
      observers->EnqueueMutationRecord(
          MutationRecord::CreateAttributes(this, name, old_value));
    }
  }
  if (has_callback) {
    custom_element::EnqueueAttributeChangedCallback(*this, name, old_value,
                                                    attribute_value());
  }
}

void Element::SetInlineStyleProperties(std::u16string_view style) {
  ParseCssDeclarationList(InlineStyleToChange(), style,
                          *GetDocument().ElementSheetParserContext());
  DidChangeInlineStyle();
}

CSSStyleDeclaration* Element::Style() {
  if (!style_) {
    style_ = bindings::MakeGarbageCollected<InlineCSSStyleDeclaration>(*this);
  }
  return style_.Get();
}

StylePropertyMap* Element::AttributeStyleMap() {
  if (!attribute_style_map_) {
    attribute_style_map_ =
        bindings::MakeGarbageCollected<InlineStylePropertyMap>(*this);
  }
  return attribute_style_map_.Get();
}

StylePropertyMapReadOnly* Element::ComputedStyleMap() {
  if (!computed_style_maps_) {
    computed_style_maps_ = bindings::MakeGarbageCollected<ComputedStyleMaps>();
  }
  return computed_style_maps_->MapOf(*this);
}

CSSPseudoElement* Element::Pseudo(const std::u16string& type) {
  const auto [pseudo_id, argument] = CSSPseudoElement::ParseType(type);
  return EnsureCSSPseudoElement(pseudo_id, argument);
}

CSSPseudoElement* Element::EnsureCSSPseudoElement(
    PseudoId pseudo_id,
    std::u16string_view argument) {
  if (!CSSPseudoElement::IsSupported(pseudo_id)) {
    return nullptr;
  }
  // Each of a view transition's is the child of another, up to
  // ::view-transition.
  const auto [parent_id, parent_argument] =
      CSSPseudoElement::ViewTransitionParentOf(pseudo_id, argument);
  if (parent_id != kPseudoIdNone) {
    return EnsureCSSPseudoElement(parent_id, parent_argument)
        ->Pseudo(pseudo_id, argument);
  }
  return CSSPseudoElement::FindOrCreate(css_pseudo_elements_, *this, *this,
                                        pseudo_id, argument);
}

void Element::SynchronizeStyleAttributeInternal() const {
  style_attribute_is_dirty_ = false;
  // SetSynchronizedLazyAttribute(), which tells nobody.
  std::u16string value;
  if (inline_style_) {
    value = inline_style_->AsText(
        bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  }
  const QualifiedName name{.local_name = u"style"};
  if (const std::optional<size_t> index = FindAttributeIndex(name)) {
    attributes_[*index].value = std::move(value);
  } else {
    attributes_.push_back({name, std::move(value)});
  }
}

void Element::RemoveAllInlineStyleProperties() {
  if (!inline_style_) {
    return;
  }
  // The inline style stays, without a declaration. So the attribute, which is
  // written the next time, comes back empty.
  InlineStyleToChange().Clear();
  InlineStyleChanged(/*is_attribute_behind=*/true);
  const QualifiedName name{.local_name = u"style"};
  if (MutationObserverInterestGroup* const observers =
          MutationObserverInterestGroup::CreateForAttributesMutation(*this,
                                                                     name)) {
    observers->EnqueueMutationRecord(
        MutationRecord::CreateAttributes(this, name, std::nullopt));
    // Later records have the right old value with it.
    SynchronizeStyleAttribute();
  }
}

void Element::HideNonce() {
  const std::u16string* const nonce = FindAttribute(u"nonce");
  if (!nonce || nonce->empty()) {
    return;
  }
  Document& document = GetDocument();
  if (document.StatePreservingAtomicMoveInProgress()) {
    return;
  }
  // InActiveDocument(), and a policy of its execution context, which a
  // document without a window does not have its own of.
  if (!IsConnected() || !document.DefaultView()) {
    return;
  }
  if (document.HasHeaderDeliveredContentSecurityPolicy()) {
    SetAttributeWithoutValidation(u"nonce", std::u16string());
  }
}

void Element::DidMoveToNewDocument(Document& old_document) {
  for (Attr* const attr : attr_nodes_.ToVector()) {
    attr->SetTreeDocument(GetDocument());
  }
  if (computed_style_maps_) {
    computed_style_maps_->DidMoveToNewDocument(old_document, GetDocument());
  }
  if (FrameScrolling* const scrolling = old_document.ExistingFrameScrolling()) {
    scrolling->DidMoveToNewDocument(*this);
  }
  // One from hidden content still has it, as a client of `old_document`.
  anchor_position_scroll_data_ = nullptr;
  // TreeScopeAdopter::MoveNodeToNewDocument(): a custom element queues
  // adoptedCallback.
  if (custom_element_state_ == CustomElementState::kCustom) {
    custom_element::EnqueueAdoptedCallback(*this, old_document, GetDocument());
  }
  Document& document = GetDocument();
  if (old_document.NamesStyleImages()) {
    // This may be an element with one of those images.
    document.StyleImageNames()->DidNameImage();
  }
  if (old_document.MayAnimateStyles()) {
    document.StyleAnimationUse()->DidUseAnimation();
  }
  if (old_document.MayScrollSnap()) {
    document.DidNameScrollSnapping();
  }
  if (old_document.MayLockDisplay()) {
    document.DidNameDisplayLock();
  }
  if (display_lock_context_) {
    display_lock_context_->DidMoveToNewDocument(old_document);
  }
  if (inline_style_ && old_document.BaseUrl() != document.BaseUrl()) {
    for (const CssPropertyValue& property : inline_style_->Properties()) {
      ReResolveUrls(property.Value(), document.BaseUrl(), document.Encoding());
    }
  }
}

uint16_t Element::GetNodeType() const {
  return kElementNode;
}

std::u16string Element::NodeName() const {
  return TagName();
}

}  // namespace mitto
