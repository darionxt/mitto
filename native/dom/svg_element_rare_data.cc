// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/svg/svg_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_element_rare_data.cc

#include "mitto/dom/svg_element_rare_data.h"

#include <stddef.h>

#include <string>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_use_element.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

namespace {

bool IsIn(const WeakHeapVector<SVGElement>& elements,
          const SVGElement& element) {
  for (size_t i = 0; i < elements.size(); ++i) {
    if (elements[i] == &element) {
      return true;
    }
  }
  return false;
}

void Insert(WeakHeapVector<SVGElement>& elements, SVGElement& element) {
  if (!IsIn(elements, element)) {
    elements.PushBackInPlaceOfGone(&element);
  }
}

// Takes `element` out, and the last one into its place.
void Erase(WeakHeapVector<SVGElement>& elements, const SVGElement& element) {
  for (size_t i = 0; i < elements.size(); ++i) {
    if (elements[i] == &element) {
      elements.set(i, elements.back());
      elements.pop_back();
      return;
    }
  }
}

}  // namespace

SVGElementRareData::SVGElementRareData() = default;
SVGElementRareData::~SVGElementRareData() = default;

void SVGElementRareData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(outgoing_references);
  visitor->Trace(incoming_references);
  visitor->Trace(element_instances);
  visitor->Trace(corresponding_element);
}

// SVGElement's part of it.

SVGElementRareData& SVGElement::EnsureSVGRareData() {
  if (!svg_rare_data_) {
    svg_rare_data_ = bindings::MakeGarbageCollected<SVGElementRareData>();
  }
  return *svg_rare_data_;
}

SVGElement* SVGElement::CorrespondingElement() const {
  return svg_rare_data_ ? svg_rare_data_->corresponding_element.Get() : nullptr;
}

void SVGElement::SetCorrespondingElement(SVGElement* corresponding_element) {
  EnsureSVGRareData().corresponding_element = corresponding_element;
}

void SVGElement::SetIsResourceTarget() {
  EnsureSVGRareData().is_resource_target = true;
}

bool SVGElement::IsResourceTarget() const {
  const SVGElement* const corresponding = CorrespondingElement();
  const SVGElement& element = corresponding ? *corresponding : *this;
  return element.svg_rare_data_ && element.svg_rare_data_->is_resource_target;
}

SVGUseElement* SVGElement::GeneratingUseElement() const {
  if (const ShadowRoot* const root = ContainingShadowRoot()) {
    if (Element* const host = root->Host(); IsSVGElementNamed(host, u"use")) {
      return static_cast<SVGUseElement*>(host);
    }
  }
  return nullptr;
}

bool SVGElement::InUseShadowTree() const {
  return GeneratingUseElement();
}

HeapValueVector<cppgc::Member<SVGElement>> SVGElement::InstancesForElement()
    const {
  HeapValueVector<cppgc::Member<SVGElement>> instances;
  if (svg_rare_data_) {
    const WeakHeapVector<SVGElement>& elements =
        svg_rare_data_->element_instances;
    instances.reserve(elements.size());
    for (size_t i = 0; i < elements.size(); ++i) {
      if (SVGElement* const instance = elements[i]) {
        instances.push_back(instance);
      }
    }
  }
  return instances;
}

void SVGElement::AddInstance(SVGElement& instance) {
  DCHECK(instance.InUseShadowTree());
  WeakHeapVector<SVGElement>& instances = EnsureSVGRareData().element_instances;
  DCHECK(!IsIn(instances, instance));
  instances.PushBackInPlaceOfGone(&instance);
}

void SVGElement::InvalidateInstances() {
  if (!svg_rare_data_ || svg_rare_data_->element_instances.empty()) {
    return;
  }

  // Mark all use elements referencing 'element' for rebuilding
  for (const cppgc::Member<SVGElement>& instance : InstancesForElement()) {
    instance->SetCorrespondingElement(nullptr);
    if (SVGUseElement* const element = instance->GeneratingUseElement()) {
      element->InvalidateShadowTree();
    }
  }

  svg_rare_data_->element_instances.clear();
}

void SVGElement::SynchronizeAttributeInShadowInstances(
    const QualifiedName& name,
    const std::u16string* value) {
  if (!svg_rare_data_ || svg_rare_data_->element_instances.empty()) {
    return;
  }
  for (const cppgc::Member<SVGElement>& instance : InstancesForElement()) {
    if (value) {
      instance->SetAttributeWithoutValidation(name, *value);
    } else {
      instance->RemoveAttribute(name);
    }
  }
}

void SVGElement::InlineStyleChanged(bool is_attribute_behind) {
  Element::InlineStyleChanged(is_attribute_behind);
  // Otherwise the attribute itself has changed.
  if (is_attribute_behind && svg_rare_data_ &&
      !svg_rare_data_->element_instances.empty()) {
    SynchronizeAttribute(u"style");
    SynchronizeAttributeInShadowInstances(QualifiedName{.local_name = u"style"},
                                          FindAttribute(u"style"));
  }
}

void SVGElement::DidAddListener(const EventListenerEntry& entry) {
  if (!svg_rare_data_ || ContainingShadowRoot()) {
    return;
  }
  for (const cppgc::Member<SVGElement>& instance : InstancesForElement()) {
    instance->AddCopyOfListener(entry);
  }
}

void SVGElement::DidRemoveListener(const EventListenerEntry& entry) {
  if (!svg_rare_data_ || ContainingShadowRoot()) {
    return;
  }
  for (const cppgc::Member<SVGElement>& instance : InstancesForElement()) {
    instance->RemoveCopyOfListener(entry);
  }
}

void SVGElement::AddReferenceTo(SVGElement& target_element) {
  Insert(EnsureSVGRareData().outgoing_references, target_element);
  Insert(target_element.EnsureSVGRareData().incoming_references, *this);
}

void SVGElement::RemoveAllIncomingReferences() {
  if (!svg_rare_data_) {
    return;
  }
  WeakHeapVector<SVGElement>& references = svg_rare_data_->incoming_references;
  for (size_t i = 0; i < references.size(); ++i) {
    if (SVGElement* const source_element = references[i]) {
      Erase(source_element->EnsureSVGRareData().outgoing_references, *this);
    }
  }
  references.clear();
}

void SVGElement::RemoveAllOutgoingReferences() {
  if (!svg_rare_data_) {
    return;
  }
  WeakHeapVector<SVGElement>& references = svg_rare_data_->outgoing_references;
  for (size_t i = 0; i < references.size(); ++i) {
    if (SVGElement* const target_element = references[i]) {
      Erase(target_element->EnsureSVGRareData().incoming_references, *this);
    }
  }
  references.clear();
}

void SVGElement::MarkIncomingReferencesForLayout() {
  if (!svg_rare_data_) {
    return;
  }
  const WeakHeapVector<SVGElement>& references =
      svg_rare_data_->incoming_references;
  for (size_t i = 0; i < references.size(); ++i) {
    const SVGElement* const element = references[i];
    if (LayoutObject* const layout_object =
            element ? element->GetLayoutObject() : nullptr) {
      layout_object->SetNeedsLayout();
    }
  }
}

void SVGElement::RemovedFrom(Node& insertion_point) {
  Element::RemovedFrom(insertion_point);

  if (insertion_point.IsConnected()) {
    if (SVGElement* const corresponding_element = CorrespondingElement()) {
      // Called after the removal from the shadow tree.
      DCHECK(!IsConnected());
      if (corresponding_element->svg_rare_data_) {
        Erase(corresponding_element->svg_rare_data_->element_instances, *this);
      }
      svg_rare_data_->corresponding_element = nullptr;
    }
    RemoveAllIncomingReferences();
  }

  InvalidateInstances();
}

void SVGElement::ChildrenChanged(ChildrenChangeType type,
                                 Node& child,
                                 bool by_parser) {
  Element::ChildrenChanged(type, child, by_parser);

  // Invalidate all instances associated with us.
  InvalidateInstances();
}

}  // namespace mitto
