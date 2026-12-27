// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2011 Torch Mobile (Beijing) Co. Ltd. All rights reserved.
// Copyright (C) 2012 University of Szeged
// Copyright (C) 2012 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
// Copyright (C) 2011 Cosmin Truta <ctruta@gmail.com>
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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

#include "mitto/dom/svg_use_element.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/fixed_flat_set.h"
#include "base/functional/bind.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_use_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_uri_reference.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_transformable_container.h"
#include "ui/gfx/geometry/rect_f.h"
#include "url/url_util.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// Document::IsActive(): the window that the document is the active document
// of, or null for one without, such as one of createHTMLDocument().
Window* ActiveWindowOf(const Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || &window->GetDocument() != &document) {
    return nullptr;
  }
  return window;
}

// Whether `feature` is on for the Page, or on, its setting for stable, with
// no isolate that has the bindings' data.
bool IsStableFeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(feature);
}

// Spec: "Any 'svg', 'symbol', 'g', graphics element or other 'use' is
// potentially a template object that can be re-used (i.e., "instanced") in the
// SVG document via a 'use' element." "Graphics Element" is defined as 'circle',
// 'ellipse', 'image', 'line', 'path', 'polygon', 'polyline', 'rect', 'text'.
// Excluded are anything that is used by reference or that only make sense to
// appear once in a document.
bool IsDisallowedElement(const Element& element) {
  static constexpr auto kAllowed = base::MakeFixedFlatSet<std::u16string_view>(
      {u"a",        u"circle",   u"desc",     u"ellipse", u"g",
       u"image",    u"line",     u"metadata", u"path",    u"polygon",
       u"polyline", u"rect",     u"svg",      u"switch",  u"symbol",
       u"text",     u"textPath", u"title",    u"tspan",   u"use"});
  return !IsSVGElement(&element) || !kAllowed.contains(element.LocalName());
}

// ElementTraversal::Next(), or its NextSkippingChildren().
Element* NextElement(const Element& element,
                     const Element& stay_within,
                     bool skip_children = false) {
  Node* node = skip_children ? element.NextInTreeSkippingChildren(&stay_within)
                             : element.NextInTree(&stay_within);
  while (node && !node->IsElementNode()) {
    node = node->NextInTree(&stay_within);
  }
  return static_cast<Element*>(node);
}

// "The width and height properties on the 'use' element override the values for
// the corresponding properties on a referenced 'svg' or 'symbol' element when
// determining the used value for that property on the instance root element.
// However, if the computed value for the property on the 'use' element is auto,
// then the property is computed as normal for the element instance. ... Because
// auto is the initial value, if dimensions are not explicitly set on the 'use'
// element, the values set on the 'svg' or 'symbol' will be used as defaults."
// (https://svgwg.org/svg2-draft/struct.html#UseElement)
void TransferUseWidthAndHeightIfNeeded(SVGUseElement& use,
                                       SVGElement& shadow_element,
                                       const SVGElement& original_element) {
  if (!IsSVGElementNamed(&original_element, u"symbol") &&
      !IsSVGElementNamed(&original_element, u"svg")) {
    return;
  }
  const auto transfer = [&](const std::u16string& name,
                            SVGAnimatedLength& length) {
    if (use.FindAttribute(name)) {
      shadow_element.SetAttributeWithoutValidation(
          name, length.BaseValue().CssText());
    } else if (const std::u16string* const value =
                   original_element.FindAttribute(name)) {
      shadow_element.SetAttributeWithoutValidation(name, *value);
    } else {
      shadow_element.RemoveAttribute(name);
    }
  };
  transfer(u"width", *use.Width());
  transfer(u"height", *use.Height());
}

void PostProcessInstanceTree(SVGElement& target_root,
                             SVGElement& instance_root) {
  DCHECK(!instance_root.IsConnected());
  // We checked this before creating the cloned subtree.
  DCHECK(!IsDisallowedElement(instance_root));
  // Associate the roots.
  instance_root.SetCorrespondingElement(&target_root);

  // The subtrees defined by |target_root| and |instance_root| should be
  // isomorphic at this point, so we can walk both trees simultaneously to be
  // able to create the corresponding element mapping.
  //
  // We don't walk the target tree element-by-element, and clone each element,
  // but instead use cloneNode(deep=true). This is an optimization for the
  // common case where <use> doesn't contain disallowed elements
  // (ie. <foreignObject>).  Though if there are disallowed elements in the
  // subtree, we have to remove them. For instance: <use> on <g> containing
  // <foreignObject> (indirect case).
  // We do that at the same time as the association back to the corresponding
  // element is performed to avoid having instance elements in a half-way
  // inconsistent state.
  Element* target_element = NextElement(target_root, target_root);
  Element* instance_element = NextElement(instance_root, instance_root);
  while (target_element) {
    DCHECK(instance_element);
    if (IsDisallowedElement(*target_element)) {
      Element* const instance_next =
          NextElement(*instance_element, instance_root, /*skip_children=*/true);
      // The subtree is not in the document so this won't generate events that
      // could mutate the tree.
      instance_element->ParentNode()->ParserRemoveChild(*instance_element);

      // Since the target subtree isn't mutated, it can just be traversed in
      // the normal way (without saving next traversal target).
      target_element =
          NextElement(*target_element, target_root, /*skip_children=*/true);
      instance_element = instance_next;
    } else {
      // Set up the corresponding element association.
      static_cast<SVGElement*>(instance_element)
          ->SetCorrespondingElement(static_cast<SVGElement*>(target_element));
      target_element = NextElement(*target_element, target_root);
      instance_element = NextElement(*instance_element, instance_root);
    }
  }
  DCHECK(!instance_element);
}

// Whether both are one element of an SVG file, which each fetch parses anew.
bool IsSameElementOfFile(const SVGElement& a, const SVGElement& b) {
  const Document& document_of_a = a.GetDocument();
  const Document& document_of_b = b.GetDocument();
  if (!document_of_a.IsSvgResource() ||
      document_of_a.url() != document_of_b.url()) {
    return false;
  }
  const std::u16string* const id_of_a = a.FindAttribute(u"id");
  const std::u16string* const id_of_b = b.FindAttribute(u"id");
  return (id_of_a && id_of_b && *id_of_a == *id_of_b) ||
         (document_of_a.DocumentElement() == &a &&
          document_of_b.DocumentElement() == &b);
}

bool IsDirectReference(const SVGElement& element) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"circle", u"ellipse", u"path", u"polygon", u"polyline", u"rect",
       u"text"});
  return kNames.contains(element.LocalName());
}

}  // namespace

// Blink's IncrementLoadEventDelayCount.
class SVGUseElement::LoadEventDelay {
 public:
  explicit LoadEventDelay(Document& document) : document_(&document) {
    document.IncrementLoadEventDelayCount();
  }

  LoadEventDelay(const LoadEventDelay&) = delete;
  LoadEventDelay& operator=(const LoadEventDelay&) = delete;

  ~LoadEventDelay() {
    if (Document* const document = document_.Get()) {
      document->DecrementLoadEventDelayCount();
    }
  }

 private:
  cppgc::WeakPersistent<Document> document_;
};

// static
void SVGUseElement::UpdateShadowTrees(Document& document) {
  HeapVector<SVGUseElement>& waiting = document.UsesWaitingForShadowTrees();
  if (waiting.empty()) {
    document.DidUpdateUseShadowTrees();
    return;
  }
  const ScriptForbiddenScope forbid_script;

  // Breadth-first search since nested use elements add to the queue.
  while (!waiting.empty()) {
    std::vector<cppgc::Persistent<SVGUseElement>> elements;
    elements.reserve(waiting.size());
    for (size_t i = 0; i < waiting.size(); ++i) {
      waiting[i]->shadow_tree_update_place_.reset();
      elements.emplace_back(waiting[i]);
    }
    waiting.clear();
    for (const cppgc::Persistent<SVGUseElement>& element : elements) {
      element->BuildPendingResource();
    }
  }
  document.DidUpdateUseShadowTrees();
}

// static
SVGUseElement* SVGUseElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SVGUseElement>(document);
}

SVGUseElement::SVGUseElement(Document& document)
    : SVGGraphicsElement(document, u"use") {}

SVGUseElement::~SVGUseElement() = default;

const bindings::WrapperTypeInfo* SVGUseElement::GetWrapperTypeInfo() const {
  return &bindings::V8SVGUseElement::kWrapperTypeInfo;
}

void SVGUseElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_content_);
  visitor->Trace(target_id_observer_);
  SVGGraphicsElement::Trace(visitor);
}

Node::InsertionNotificationRequest SVGUseElement::InsertedInto(
    Node& insertion_point) {
  SVGGraphicsElement::InsertedInto(insertion_point);
  if (insertion_point.IsConnected()) {
    InvalidateShadowTree();
  }
  return InsertionNotificationRequest::kInsertionDone;
}

void SVGUseElement::RemovedFrom(Node& insertion_point) {
  SVGGraphicsElement::RemovedFrom(insertion_point);
  if (insertion_point.IsConnected()) {
    ClearResourceReference();
    CancelShadowTreeRecreation();
  }
}

SVGAnimatedLength* SVGUseElement::X() {
  return AnimatedLength(u"x", SVGLengthMode::kWidth,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGUseElement::Y() {
  return AnimatedLength(u"y", SVGLengthMode::kHeight,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGUseElement::Width() {
  return AnimatedLength(u"width", SVGLengthMode::kWidth,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGUseElement::Height() {
  return AnimatedLength(u"height", SVGLengthMode::kHeight,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

bool SVGUseElement::IsStructurallyExternal() const {
  return !element_url_is_local_ &&
         element_url_.GetWithoutRef() !=
             GURL(GetDocument().url()).GetWithoutRef();
}

bool SVGUseElement::HaveLoadedRequiredResources() {
  return !document_content_ || !document_content_->IsLoading();
}

void SVGUseElement::SvgAttributeChanged(const QualifiedName& name) {
  if (!name.namespace_uri &&
      (name.local_name == u"x" || name.local_name == u"y" ||
       name.local_name == u"width" || name.local_name == u"height")) {
    if (SVGElement* const instance_root = InstanceRoot()) {
      DCHECK(instance_root->CorrespondingElement());
      TransferUseWidthAndHeightIfNeeded(*this, *instance_root,
                                        *instance_root->CorrespondingElement());
    }
    if (LayoutObject* const layout_object = GetLayoutObject()) {
      layout_object->SetNeedsLayout();
    }
    return;
  }

  if (IsSVGURIReferenceAttribute(name)) {
    UpdateTargetReference(SVGHrefString(*this));
    InvalidateShadowTree();
    return;
  }

  SVGGraphicsElement::SvgAttributeChanged(name);
}

void SVGUseElement::ScheduleShadowTreeRecreation() {
  needs_shadow_tree_recreation_ = true;
  Document& document = GetDocument();
  HeapVector<SVGUseElement>& waiting = document.UsesWaitingForShadowTrees();
  DCHECK(!shadow_tree_update_place_);
  shadow_tree_update_place_ = waiting.size();
  waiting.push_back(this);
  if (StyleEngine* const engine = document.GetStyleEngine()) {
    engine->DidChangeTree();
  }
}

void SVGUseElement::CancelShadowTreeRecreation() {
  needs_shadow_tree_recreation_ = false;
  if (!shadow_tree_update_place_) {
    return;
  }
  // The last one takes its place.
  HeapVector<SVGUseElement>& waiting =
      GetDocument().UsesWaitingForShadowTrees();
  SVGUseElement* const last = waiting.back();
  waiting.set(*shadow_tree_update_place_, last);
  last->shadow_tree_update_place_ = shadow_tree_update_place_;
  shadow_tree_update_place_.reset();
  waiting.pop_back();
}

void SVGUseElement::ClearResourceReference() {
  if (target_id_observer_) {
    target_id_observer_->Unregister();
    target_id_observer_ = nullptr;
  }
  RemoveAllOutgoingReferences();
}

Element* SVGUseElement::ResolveTargetElement() {
  if (IsStructurallyExternal()) {
    // SVGResourceDocumentContent::GetResourceTarget().
    Document* const document =
        document_content_ ? document_content_->GetSvgDocument(GetDocument())
                          : nullptr;
    if (!document) {
      return nullptr;
    }
    const std::u16string id(
        url::UrlEscapeDecoder(element_url_.ref(),
                              url::DecodeUrlMode::kUtf8OrIsomorphic)
            .view());
    Element* target = document->GetElementById(id);
    if (id.empty() && IsStableFeatureEnabled(
                          bindings::RuntimeFeature::
                              kAllowSvgUseToReferenceExternalDocumentRoot)) {
      target = document->DocumentElement();
      if (target && target->LocalName() != u"svg") {
        return nullptr;
      }
    }
    if (IsSVGElement(target)) {
      static_cast<SVGElement*>(target)->SetIsResourceTarget();
    }
    return target;
  }
  const std::u16string id =
      SVGFragmentIdentifier(SVGHrefString(*this), GetDocument());
  if (id.empty()) {
    return nullptr;
  }
  Node& scope = OriginatingTreeScopeOf(*this);
  // Only create observers for non-instance use elements.
  // Instances will be updated by their corresponding elements.
  if (!InUseShadowTree()) {
    DCHECK(!target_id_observer_);
    target_id_observer_ = ObserveSVGReferenceTarget(*this, scope, id);
  }
  return ElementByIdIn(scope, id);
}

SVGElement* SVGUseElement::InstanceRoot() const {
  const ShadowRoot* const shadow_root = UserAgentShadowRoot();
  return shadow_root && !ShadowTreeRebuildPending()
             ? static_cast<SVGElement*>(shadow_root->FirstChild())
             : nullptr;
}

void SVGUseElement::BuildPendingResource() {
  if (!IsConnected()) {
    DCHECK(!needs_shadow_tree_recreation_);
    return;  // Already replaced by rebuilding ancestor.
  }
  CancelShadowTreeRecreation();

  // Check if this element is scheduled (by an ancestor) to be replaced.
  for (const SVGUseElement* ancestor = GeneratingUseElement(); ancestor;
       ancestor = ancestor->GeneratingUseElement()) {
    if (ancestor->needs_shadow_tree_recreation_) {
      return;
    }
  }

  DetachShadowTree();
  ClearResourceReference();

  if (Element* const target = ResolveTargetElement(); IsSVGElement(target)) {
    DCHECK(target->IsConnected());
    AttachShadowTree(static_cast<SVGElement&>(*target));
  }
  DCHECK(!needs_shadow_tree_recreation_);
}

SVGElement& SVGUseElement::CreateInstanceTree(SVGElement& target_root) {
  auto& instance_root = static_cast<SVGElement&>(
      *target_root.Clone(target_root.GetDocument(), /*deep=*/true));
  TransferUseWidthAndHeightIfNeeded(*this, instance_root, target_root);
  PostProcessInstanceTree(target_root, instance_root);
  return instance_root;
}

void SVGUseElement::AttachShadowTree(SVGElement& target) {
  DCHECK(!InstanceRoot());
  DCHECK(!needs_shadow_tree_recreation_);

  // Do not allow self-referencing.
  if (IsDisallowedElement(target) || HasCycleUseReferencing(target)) {
    return;
  }

  // Set up root SVG element in shadow tree.
  // Clone the target subtree into the shadow tree, not handling <use> and
  // <symbol> yet.
  ShadowRoot& shadow_root = EnsureUserAgentShadowRoot();
  shadow_root.ParserAppendChild(&CreateInstanceTree(target));

  // Assure shadow tree building was successful.
  DCHECK(InstanceRoot());
  DCHECK_EQ(InstanceRoot()->GeneratingUseElement(), this);
  DCHECK_EQ(InstanceRoot()->CorrespondingElement(), &target);

  for (Node* node = shadow_root.FirstChild(); node;
       node = node->NextInTree(&shadow_root)) {
    if (!IsSVGElement(node)) {
      continue;
    }
    auto& instance = static_cast<SVGElement&>(*node);
    SVGElement& corresponding_element = *instance.CorrespondingElement();
    // Transfer non-markup event listeners.
    corresponding_element.CopyListenersNotFromMarkupTo(instance);
    // Setup the mapping from the corresponding (original) element back to the
    // instance.
    corresponding_element.AddInstance(instance);
  }
}

void SVGUseElement::DetachShadowTree() {
  if (ShadowRoot* const shadow_root = UserAgentShadowRoot()) {
    shadow_root->RemoveChildren();
  }
}

SVGGraphicsElement* SVGUseElement::VisibleTargetGraphicsElementForClipping()
    const {
  // Spec: "If a <use> element is a child of a clipPath element, it must
  // directly reference <path>, <text> or basic shapes elements. Indirect
  // references are an error and the clipPath element must be ignored."
  // https://drafts.fxtf.org/css-masking/#the-clip-path
  SVGElement* const instance_root = InstanceRoot();
  return instance_root && IsDirectReference(*instance_root)
             ? static_cast<SVGGraphicsElement*>(instance_root)
             : nullptr;
}

bool SVGUseElement::HasCycleUseReferencing(const SVGElement& target) const {
  // Shortcut for self-references
  if (&target == this) {
    return true;
  }
  if (target.GetDocument().IsSvgResource()) {
    // Its copies are of this document, so their elements are what counts here.
    for (const Element* element = ParentOrShadowHostElement();
         IsSVGElement(element);
         element = element->ParentOrShadowHostElement()) {
      const SVGElement* const corresponding =
          static_cast<const SVGElement*>(element)->CorrespondingElement();
      if (corresponding && IsSameElementOfFile(*corresponding, target)) {
        return true;
      }
    }
    return false;
  }
  const std::u16string* const target_id = target.FindAttribute(u"id");
  if (!target_id || target_id->empty()) {
    return false;
  }
  for (const Element* element = ParentOrShadowHostElement();
       IsSVGElement(element); element = element->ParentOrShadowHostElement()) {
    const std::u16string* const id = element->FindAttribute(u"id");
    if (id && *id == *target_id &&
        &element->GetDocument() == &target.GetDocument()) {
      return true;
    }
  }
  return false;
}

bool SVGUseElement::ShadowTreeRebuildPending() const {
  // The shadow tree is torn down lazily, so check if there's a pending rebuild
  // or if we're disconnected from the document.
  return needs_shadow_tree_recreation_ || !IsConnected() ||
         !ActiveWindowOf(GetDocument());
}

void SVGUseElement::InvalidateShadowTree() {
  if (!ShadowTreeRebuildPending()) {
    ScheduleShadowTreeRecreation();
  }
}

void SVGUseElement::ReferenceTargetChanged() {
  // InvalidateTargetReference().
  InvalidateShadowTree();
  for (const cppgc::Member<SVGElement>& instance : InstancesForElement()) {
    static_cast<SVGUseElement*>(instance.Get())->InvalidateShadowTree();
  }
}

bool SVGUseElement::SelfHasRelativeLengths() {
  return X()->BaseValue().IsRelative() || Y()->BaseValue().IsRelative() ||
         Width()->BaseValue().IsRelative() ||
         Height()->BaseValue().IsRelative();
}

gfx::RectF SVGUseElement::GetBBox() {
  const auto& container =
      To<LayoutSVGTransformableContainer>(*GetLayoutObject());
  // Don't apply the additional translation if the oBB is invalid.
  if (!container.IsObjectBoundingBoxValid()) {
    return gfx::RectF();
  }

  // The problem stems from including the additional translation directly on the
  // LayoutObject corresponding to the SVGUseElement.
  gfx::RectF bounding_box = container.ObjectBoundingBox();
  bounding_box.Offset(container.AdditionalTranslation());
  return bounding_box;
}

void SVGUseElement::DidCloneAttributes() {
  SVGGraphicsElement::DidCloneAttributes();
  // Element::CloneAttributesFrom() tells the copy of each attribute in turn,
  // and SVGAnimatedHref takes xlink:href until href's turn has come, so a
  // copy whose xlink:href comes first fetches it, even if href names an
  // element of the document.
  std::optional<std::u16string> href;
  std::optional<std::u16string> xlink_href;
  for (const Attribute& attribute : attributes()) {
    if (!IsSVGURIReferenceAttribute(attribute.name)) {
      continue;
    }
    (attribute.name.namespace_uri ? xlink_href : href) = attribute.value;
    UpdateTargetReference(href ? href : xlink_href);
  }
}

void SVGUseElement::DidMoveToNewDocument(Document& old_document) {
  SVGGraphicsElement::DidMoveToNewDocument(old_document);
  UpdateTargetReference(SVGHrefString(*this));
}

void SVGUseElement::UpdateTargetReference(
    const std::optional<std::u16string>& href) {
  // No href is Blink's null string, which completes to no URL.
  // A copy has the URL of its element, which may be of another file.
  Document& document = GetDocument();
  element_url_ =
      href ? OriginatingTreeScopeOf(*this).GetDocument().CompleteUrl(*href)
           : GURL();
  element_url_is_local_ = href && !href->empty() && href->front() == u'#';
  if (!IsStructurallyExternal() || !ActiveWindowOf(document) ||
      !element_url_.is_valid()) {
    UpdateDocumentContent(nullptr);
    pending_event_ = 0;
    return;
  }
  // A URL without a fragment names the root of the other document, which is
  // fetched too with AllowSvgUseToReferenceExternalDocumentRoot, and leaves
  // the element as it was without.
  if (!element_url_.has_ref() &&
      !IsStableFeatureEnabled(
          bindings::RuntimeFeature::
              kAllowSvgUseToReferenceExternalDocumentRoot)) {
    return;
  }
  // Blink's content never keeps the URL that it compares with this one, so
  // each change fetches again, which the document's resource of the URL
  // answers if the fetcher lets it.
  pending_event_ = 0;
  FetchParameters params;
  params.url = element_url_;
  params.type = ResourceType::kSVGDocument;
  params.mode = FetchMode::kSameOrigin;
  params.initiator_name = LocalName();
  UpdateDocumentContent(document.Fetcher().RequestResource(params));
}

void SVGUseElement::UpdateDocumentContent(Resource* document_content) {
  if (document_content_ == document_content) {
    return;
  }
  // The fetch that the element lets go goes on, which nothing cancels.
  notification_pending_ = false;
  notification_delay_.reset();
  if (Resource* const previous = document_content_.Get()) {
    document_content_ = nullptr;
    previous->RemoveClient(this);
  }
  document_content_ = document_content;
  if (!document_content) {
    return;
  }
  // Blink's element holds the document's load event back while it waits,
  // which the Page's fetcher does for a fetch that has not ended. Content that
  // has ended, such as a blocked request's, tells an observer from a task of
  // its own, as SVGResourceDocumentContent::AddObserver() posts it, so the
  // element hears of it once its script has run.
  const bool ended = document_content->IsLoaded();
  notification_pending_ = !ended;
  document_content->AddClient(this);
  if (ended) {
    notification_pending_ = true;
    QueueNotification(*document_content);
  }
}

void SVGUseElement::QueueNotification(Resource& document_content) {
  Document& document = GetDocument();
  Window* const window = ActiveWindowOf(document);
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  // The agent group's default task runner, which Blink's content posts to,
  // runs no frame's tasks; the frame's own default queue stands for it.
  notification_delay_ = std::make_unique<LoadEventDelay>(document);
  tasks->PostTask(TaskType::kInternalDefault,
                  base::BindOnce(
                      [](const cppgc::Persistent<SVGUseElement>& element,
                         const cppgc::Persistent<Resource>& content) {
                        element->NotifyFinished(*content);
                      },
                      cppgc::Persistent<SVGUseElement>(this),
                      cppgc::Persistent<Resource>(&document_content)));
}

void SVGUseElement::NotifyFinished(Resource& resource) {
  // Once for the fetch that the element waits for.
  if (&resource != document_content_.Get() || !notification_pending_) {
    return;
  }
  notification_pending_ = false;
  if (IsConnected()) {
    QueuePendingEvent(resource.ErrorOccurred());
    InvalidateShadowTree();
    if (ActiveWindowOf(GetDocument()) &&
        IsStableFeatureEnabled(bindings::RuntimeFeature::
                                   kSvgUseNestedResourceDocumentsDelayLoad)) {
      GetDocument().DelayLoadUntilUseShadowTrees();
    }
  }
  // After the event's task holds the load event back.
  notification_delay_.reset();
}

void SVGUseElement::QueuePendingEvent(bool is_error) {
  Document& document = GetDocument();
  Window* const window = ActiveWindowOf(document);
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  const uint64_t event = ++last_event_;
  pending_event_ = event;
  tasks->PostTask(
      TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::Persistent<SVGUseElement>& element, uint64_t event,
             bool is_error) { element->DispatchPendingEvent(event, is_error); },
          cppgc::Persistent<SVGUseElement>(this), event, is_error));
}

void SVGUseElement::DispatchPendingEvent(uint64_t event, bool is_error) {
  if (event != pending_event_) {
    return;
  }
  pending_event_ = 0;
  bindings::EventInit init;
  Event* const dispatched = Event::Create(is_error ? u"error" : u"load", init);
  dispatched->SetTrusted(true);
  DispatchEvent(dispatched);
}

}  // namespace mitto
