// Copyright 2016 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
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

#include "mitto/dom/event_handling_util.h"

#include <stddef.h>

#include <algorithm>
#include <vector>

#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto::event_handling_util {
namespace {

const HTMLFrameOwnerElement* AsFrameOwner(const Node& node) {
  if (!node.IsElementNode()) {
    return nullptr;
  }
  const auto& element = static_cast<const Element&>(node);
  return element.HasHTMLTagName(u"iframe") ||
                 element.HasHTMLTagName(u"frame") ||
                 element.HasHTMLTagName(u"object") ||
                 element.HasHTMLTagName(u"embed")
             ? static_cast<const HTMLFrameOwnerElement*>(&element)
             : nullptr;
}

// LocalFrameView::DidFirstLayout(). Chrome lays a document out in its first
// frame, or at the end of its load event if that is earlier, as
// DispatchLoadEventAndFinalize() does. The Page does it for whoever first asks,
// so one that Chrome has laid out by now counts.
bool DidFirstLayout(const Document& document) {
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  if (frame && document.LoadEventFinished() &&
      (!frame->Parent() || !document.IsInitialEmptyDocument())) {
    return true;
  }
  const AnimationFrameController* const frames =
      window ? window->GetAnimationFrames() : nullptr;
  return document.DidFirstLayout() || (frames && frames->HasHadTimeForFrame());
}

// LocalFrame::IsLocalRoot(): whether no frame around `frame` is in its process.
bool IsLocalRoot(const Frame& frame) {
  const Frame* const parent = frame.Parent();
  if (!parent) {
    return true;
  }
  const Window* const window = frame.DomWindow();
  const Window* const parent_window = parent->DomWindow();
  return window && parent_window &&
         !IsInSameProcess(window->Process(), parent_window->Process());
}

// The point of the viewport of `frame` that is at `point_in_parent` of the
// viewport around it.
gfx::PointF ConvertFromParent(const Frame& frame,
                              const gfx::PointF& point_in_parent) {
  const HTMLFrameOwnerElement* const owner = frame.Owner();
  const auto* const box =
      owner ? DynamicTo<LayoutBox>(owner->GetLayoutObject()) : nullptr;
  if (!box) {
    return point_in_parent;
  }
  // LayoutEmbeddedContent::EmbeddedContentFromBorderBox(): without the borders
  // and the padding.
  return AbsoluteToLocalPoint(*box, point_in_parent) -
         gfx::Vector2dF(PhysicalContentBoxRect(*box).offset);
}

// The other way.
gfx::PointF ConvertToParent(const Frame& frame,
                            const gfx::PointF& point_in_frame) {
  const HTMLFrameOwnerElement* const owner = frame.Owner();
  const auto* const box =
      owner ? DynamicTo<LayoutBox>(owner->GetLayoutObject()) : nullptr;
  return box ? LocalToAbsolutePoint(
                   *box,
                   point_in_frame +
                       gfx::Vector2dF(PhysicalContentBoxRect(*box).offset))
             : point_in_frame;
}

}  // namespace

WebInputEventResult MergeEventResult(WebInputEventResult result_a,
                                     WebInputEventResult result_b) {
  // The ordering of the enumeration is specific. There are times that
  // multiple events fire and we need to combine them into a single
  // result code. The enumeration is based on the level of consumption that
  // is most significant. The enumeration is ordered with smaller specified
  // numbers first. Examples of merged results are:
  // (HandledApplication, HandledSystem) -> HandledSystem
  // (NotHandled, HandledApplication) -> HandledApplication
  static_assert(static_cast<int>(WebInputEventResult::kNotHandled) == 0,
                "WebInputEventResult not ordered");
  static_assert(static_cast<int>(WebInputEventResult::kHandledSuppressed) <
                    static_cast<int>(WebInputEventResult::kHandledApplication),
                "WebInputEventResult not ordered");
  static_assert(static_cast<int>(WebInputEventResult::kHandledApplication) <
                    static_cast<int>(WebInputEventResult::kHandledSystem),
                "WebInputEventResult not ordered");
  return std::max(result_a, result_b);
}

WebInputEventResult ToWebInputEventResult(DispatchEventResult result) {
  switch (result) {
    case DispatchEventResult::kNotCanceled:
      return WebInputEventResult::kNotHandled;
    case DispatchEventResult::kCanceledByEventHandler:
      return WebInputEventResult::kHandledApplication;
    case DispatchEventResult::kCanceledByDefaultEventHandler:
      return WebInputEventResult::kHandledSystem;
  }
}

Node& OriginatingNodeOf(Node& node) {
  Node* origin = &node;
  while (origin->GetPseudoId() != kPseudoIdNone) {
    origin = origin->BoxState().parent.Get();
    if (!origin) {
      return node;
    }
  }
  return *origin;
}

Element* EnclosingLinkOf(Node& node) {
  for (Node* current = &node; current;
       current = FlatTreeTraversal::Parent(*current)) {
    if (!current->IsElementNode()) {
      continue;
    }
    Element* const element = static_cast<Element*>(current);
    if (pseudo_class_state::IsLink(*element) &&
        !element->HasHTMLTagName(u"img")) {
      return element;
    }
  }
  return nullptr;
}

Document* DocumentOf(const Frame& frame) {
  const Window* const window = frame.DomWindow();
  return window && window->HasDocument() ? window->Document() : nullptr;
}

bool IsInDocument(Node* node) {
  return node && OriginatingNodeOf(*node).IsConnected();
}

Frame& LocalRootOf(Frame& frame) {
  Frame* root = &frame;
  while (!IsLocalRoot(*root)) {
    root = root->Parent();
  }
  return *root;
}

bool HasPointerRawUpdateListeners(const Frame& frame, bool in_any_process) {
  const Document* const document = DocumentOf(frame);
  if (document && (document->HasPointerRawUpdateNodes() ||
                   frame.DomWindow()->HasEventListeners(u"pointerrawupdate"))) {
    return true;
  }
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    const Frame* const child = frame.ChildAt(i);
    if (child && (in_any_process || !IsLocalRoot(*child)) &&
        HasPointerRawUpdateListeners(*child, in_any_process)) {
      return true;
    }
  }
  return false;
}

gfx::PointF ConvertFromRootFrame(const Frame& frame,
                                 const gfx::PointF& point_in_root_frame) {
  return IsLocalRoot(frame)
             ? point_in_root_frame
             : ConvertFromParent(
                   frame,
                   ConvertFromRootFrame(*frame.Parent(), point_in_root_frame));
}

gfx::PointF ConvertFromWindow(const Frame& frame,
                              const gfx::PointF& point_in_window) {
  const Frame* const parent = frame.Parent();
  return parent ? ConvertFromParent(frame,
                                    ConvertFromWindow(*parent, point_in_window))
                : point_in_window;
}

gfx::Point ConvertFromRootFrame(const Frame& frame,
                                const gfx::Point& point_in_root_frame) {
  return gfx::ToRoundedPoint(
      ConvertFromRootFrame(frame, gfx::PointF(point_in_root_frame)));
}

gfx::PointF ConvertToRootFrame(const Frame& frame,
                               const gfx::PointF& point_in_frame) {
  return IsLocalRoot(frame)
             ? point_in_frame
             : ConvertToRootFrame(*frame.Parent(),
                                  ConvertToParent(frame, point_in_frame));
}

gfx::PointF ConvertToWindow(const Frame& frame,
                            const gfx::PointF& point_in_frame) {
  const Frame* const parent = frame.Parent();
  return parent
             ? ConvertToWindow(*parent, ConvertToParent(frame, point_in_frame))
             : point_in_frame;
}

HitTestResult PerformMouseEventHitTest(
    Document& document,
    const gfx::PointF& point_in_root_frame,
    HitTestRequest::HitTestRequestType request_type) {
  // LayoutView::HitTest() causes a layout, and we don't want to hit that until
  // the first layout because until then, there is nothing shown on the screen -
  // the user can't have intentionally clicked on something belonging to this
  // page. Furthermore, mousemove events before the first layout should not lead
  // to a premature layout() happening, which could show a flash of white.
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  const HitTestRequest request(request_type);
  if (!frame || !DidFirstLayout(document)) {
    return HitTestResult(request, HitTestLocation(PhysicalOffset()));
  }
  document.UpdateStyleAndLayout();
  const HitTestLocation location(PhysicalOffset::FromPointFRound(
      ConvertFromRootFrame(*frame, point_in_root_frame)));
  HitTestResult result(request, location);
  if (const LayoutView* const view = document.GetLayoutView()) {
    ReportIfStandInLayout(*view, "PointerEvent");
    HitTestView(*view, location, result);
  }
  return result;
}

Frame* SubframeForTargetNode(const Node* node) {
  const HTMLFrameOwnerElement* const owner =
      node ? AsFrameOwner(*node) : nullptr;
  if (!owner || !DynamicTo<LayoutBox>(owner->GetLayoutObject())) {
    return nullptr;
  }
  Frame* const frame = owner->ContentFrame();
  return frame && DocumentOf(*frame) ? frame : nullptr;
}

Frame* GetTargetSubframe(const HitTestResult& result) {
  Frame* const frame = SubframeForTargetNode(result.InnerNode());
  // Check to see if we are really over the frame itself (and not just in the
  // border/padding area).
  return frame && PhysicalContentBoxRect(
                      *DynamicTo<LayoutBox>(
                          result.InnerNode()->GetLayoutObject()))
                      .Contains(result.LocalPoint())
             ? frame
             : nullptr;
}

void RunInContextOf(const Frame& frame,
                    base::FunctionRef<void(Document&)> run) {
  Document* const document = DocumentOf(frame);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!document ||
      !ExecutionContext::V8ContextOf(isolate, document->DefaultView())
           .ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  run(*document);
}

bool HasRemoteFrames(const Frame& frame) {
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    Frame* const child = frame.ChildAt(i);
    if (child && (IsLocalRoot(*child) || HasRemoteFrames(*child))) {
      return true;
    }
  }
  return false;
}

gfx::PointF PositionIn(Frame& local_root, const gfx::PointF& place) {
  // The innermost comes last, once those around it have their places.
  std::vector<const Frame*> parents;
  for (const Frame* parent = local_root.Parent(); parent;
       parent = parent->Parent()) {
    parents.push_back(parent);
  }
  while (!parents.empty()) {
    RunInContextOf(*parents.back(),
                   [](Document& document) { document.UpdateStyleAndLayout(); });
    parents.pop_back();
  }
  return ConvertFromWindow(local_root, place);
}

Frame& FindFrameAt(Frame& top, const gfx::PointF& place) {
  Frame* frame = &top;
  while (frame->ChildCount() > 0) {
    const gfx::PointF place_in_root_frame =
        PositionIn(LocalRootOf(*frame), place);
    Frame* subframe = nullptr;
    RunInContextOf(*frame, [&](Document& document) {
      subframe = GetTargetSubframe(PerformMouseEventHitTest(
          document, place_in_root_frame,
          HitTestRequest::kReadOnly | HitTestRequest::kMove));
    });
    if (!subframe) {
      break;
    }
    frame = subframe;
  }
  return *frame;
}

Frame& FindLocalRootAt(Frame& top, const gfx::PointF& place) {
  return HasRemoteFrames(top) ? LocalRootOf(FindFrameAt(top, place)) : top;
}

}  // namespace mitto::event_handling_util
