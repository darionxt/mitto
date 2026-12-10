// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2011 Torch Mobile (Beijing) Co. Ltd. All rights reserved.
// Copyright (C) 2012 University of Szeged
// Copyright (C) 2012 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
// Copyright (C) 2011 Cosmin Truta <ctruta@gmail.com>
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

#include "base/functional/bind.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_use_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_uri_reference.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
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
  SVGGraphicsElement::Trace(visitor);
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
  if (IsSVGURIReferenceAttribute(name)) {
    UpdateTargetReference(SVGHrefString(*this));
  }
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
  Document& document = GetDocument();
  element_url_ = href ? document.CompleteUrl(*href) : GURL();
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
  // With SvgUseNestedResourceDocumentsDelayLoad, Blink holds the document's
  // load event back until it builds the instance tree, at the next update of
  // the rendering, after the event's task; a Page builds none, so the task
  // holds it, whether or not the event fires.
  const bool delays_load = IsStableFeatureEnabled(
      bindings::RuntimeFeature::kSvgUseNestedResourceDocumentsDelayLoad);
  if (delays_load) {
    document.IncrementLoadEventDelayCount();
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<SVGUseElement>& element,
                         const cppgc::WeakPersistent<Document>& document,
                         uint64_t event, bool is_error, bool delays_load) {
                        element->DispatchPendingEvent(event, is_error);
                        if (delays_load && document) {
                          document->DecrementLoadEventDelayCount();
                        }
                      },
                      cppgc::Persistent<SVGUseElement>(this),
                      cppgc::WeakPersistent<Document>(&document), event,
                      is_error, delays_load));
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
