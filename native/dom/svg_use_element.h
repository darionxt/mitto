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

// The DOM's SVGUseElement: SVG's use, which shows a copy of the element that
// its href names, its instance tree, in a shadow tree of the user agent's. The
// next update of the styles makes the tree, and makes it again after a change
// of the href, of what has the ID that it names, or of the children of an
// element in the tree; the attributes and the listeners that such an element
// gets go to its copies at once.
//
// A use whose href names another document has it fetched as Blink's does: when
// its href or xlink:href is set, in a document or out of one, when it is
// copied, and when it moves to another document, while its document is a
// window's active one, for a URL that names no element of that document, with
// or without a fragment. The request is an image's in mode same-origin, whose
// entry of the Performance Timeline says "other", and which the page keeps
// loading whatever comes of the element, with the document's load event waiting
// for it. Once the document has come, or failed, the element fires load or
// error from a task of the DOM manipulation task source if it is in a document
// by then, which the document's load event waits for too, and for the frame
// that shows the copy, which takes the rules of that document's own sheets and
// loads the images that they and its elements name (svg_resource_document.h).
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/svg/svg_use_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_use_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_resource_document_content.cc

#ifndef MITTO_DOM_SVG_USE_ELEMENT_H_
#define MITTO_DOM_SVG_USE_ELEMENT_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "mitto/dom/resource.h"
#include "mitto/dom/svg_elements.h"
#include "ui/gfx/geometry/rect_f.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class IdTargetObserver;

class SVGUseElement final : public SVGGraphicsElement, public ResourceClient {
 public:
  static SVGUseElement* Create(Document& document);

  explicit SVGUseElement(Document& document);
  ~SVGUseElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Document::UpdateUseShadowTreesIfNeeded().
  static void UpdateShadowTrees(Document& document);

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();

  // ResourceClient's: Blink's ResourceNotifyFinished(), which queues the
  // element's event.
  void NotifyFinished(Resource& resource) override;

  // SVGElement's: whether the other document has come, or failed, as an svg
  // that holds the element asks before its own load event.
  bool HaveLoadedRequiredResources() override;

  // Has the shadow tree made again.
  void InvalidateShadowTree();
  // The copy of the element that the href names, or null while there is none.
  SVGElement* InstanceRoot() const;
  // The element in the shadow tree that a <clipPath> with this <use> clips by,
  // or null for one that it does not name directly.
  SVGGraphicsElement* VisibleTargetGraphicsElementForClipping() const;

  // SVGGraphicsElement's and SVGElement's.
  gfx::RectF GetBBox() override;
  bool SelfHasRelativeLengths() override;
  void ReferenceTargetChanged() override;
  // Node's.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

 protected:
  // SVGElement's: a change of href or xlink:href fetches again, and one of the
  // size goes to the copy.
  void SvgAttributeChanged(const QualifiedName& name) override;
  // Whether the URL names another document than the element's own.
  bool IsStructurallyExternal() const override;
  // Element::CloneAttributesFrom() sets each attribute of a copy, so a copy
  // fetches as it would for its href being set.
  void DidCloneAttributes() override;
  // Node's: the new document fetches, if it may.
  void DidMoveToNewDocument(Document& old_document) override;

 private:
  class LoadEventDelay;

  bool ShadowTreeRebuildPending() const;
  void ScheduleShadowTreeRecreation();
  void CancelShadowTreeRecreation();
  void ClearResourceReference();
  // The element that the href names, or null for none.
  Element* ResolveTargetElement();
  void BuildPendingResource();
  SVGElement& CreateInstanceTree(SVGElement& target_root);
  void AttachShadowTree(SVGElement& target);
  void DetachShadowTree();
  bool HasCycleUseReferencing(const SVGElement& target) const;

  // Blink's UpdateTargetReference(), for what HrefString() gives, and
  // UpdateDocumentContent().
  void UpdateTargetReference(const std::optional<std::u16string>& href);
  void UpdateDocumentContent(Resource* document_content);
  // SVGResourceDocumentContent::NotifyObserver() from a task, for content
  // that had ended when the element began to observe it.
  void QueueNotification(Resource& document_content);
  // Blink's PostCancellableTask() of QueueOrDispatchPendingEvent(), and the
  // event of the task that `event` numbers, unless the URL changed since.
  void QueuePendingEvent(bool is_error);
  void DispatchPendingEvent(uint64_t event, bool is_error);

  // The URL that the href gives, and whether it starts with '#'.
  GURL element_url_;
  bool element_url_is_local_ = true;
  // Its place in Document::UsesWaitingForShadowTrees() while it waits there,
  // and whether its shadow tree is to be made again, as it is then.
  std::optional<size_t> shadow_tree_update_place_;
  bool needs_shadow_tree_recreation_ = false;
  cppgc::Member<IdTargetObserver> target_id_observer_;
  // The fetch of the other document, Blink's SVGResourceDocumentContent, and
  // whether the element waits to hear of its end.
  cppgc::Member<Resource> document_content_;
  bool notification_pending_ = false;
  // Holds the document's load event back while a task tells the element of
  // content that had ended, as Blink's resource_load_event_delayer_ does per
  // content, so content that the element lets go lets it go too.
  std::unique_ptr<LoadEventDelay> notification_delay_;
  // The number of the event that a task will fire, 0 for none.
  uint64_t pending_event_ = 0;
  uint64_t last_event_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_USE_ELEMENT_H_
