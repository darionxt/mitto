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
//
// What the managers of input events share: results, the frame that a point is
// in, and the hit test at the mouse.
//
// Upstream: third_party/blink/renderer/core/input/event_handling_util.h
// Upstream: third_party/blink/renderer/core/input/event_handling_util.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/frame/event_handler_registry.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_content.cc

#ifndef MITTO_DOM_EVENT_HANDLING_UTIL_H_
#define MITTO_DOM_EVENT_HANDLING_UTIL_H_

#include "base/functional/function_ref.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class Document;
class Element;
class Frame;
class Node;

namespace event_handling_util {

WebInputEventResult MergeEventResult(WebInputEventResult result_a,
                                     WebInputEventResult result_b);
WebInputEventResult ToWebInputEventResult(DispatchEventResult result);

// PseudoElement::UltimateOriginatingElement(): the element that a
// pseudo-element comes from, or `node` itself, as no pseudo-element has a
// parent in the DOM here. One that has gone, as a listener may make it, comes
// from none, and is given itself.
Node& OriginatingNodeOf(Node& node);

// Node::EnclosingLinkEventParentOrSelf(): the nearest link around `node`, or
// `node` itself, or null. For imagemaps, that is the associated area element
// and not the image, though IsLink() is true for one.
Element* EnclosingLinkOf(Node& node);

// The document that `frame` shows, or null.
Document* DocumentOf(const Frame& frame);

// LocalFrame::LocalFrameRoot(): the topmost of the frames around `frame` that
// are all in its process.
Frame& LocalRootOf(Frame& frame);

// EventHandlerRegistry::HasEventHandlers() of kPointerRawUpdateEvent: whether a
// window or a node listens for pointerrawupdate in `frame` or a frame under it,
// but for those of other processes unless `in_any_process`.
bool HasPointerRawUpdateListeners(const Frame& frame, bool in_any_process);

// Whether the node, or the element that a pseudo-element comes from, is in a
// document.
bool IsInDocument(Node* node);

// LocalFrameView::ConvertFromRootFrame(): the point of the viewport of
// `frame` that is at `point_in_root_frame` of the viewport of LocalRootOf() it,
// both in the pixels of the display.
gfx::PointF ConvertFromRootFrame(const Frame& frame,
                                 const gfx::PointF& point_in_root_frame);
// The same from a point of the window's viewport, as the browser process finds
// it for a frame of another process.
gfx::PointF ConvertFromWindow(const Frame& frame,
                              const gfx::PointF& point_in_window);

// The same of a whole pixel of the frame, which MouseEventManager takes the
// place of an event for.
gfx::Point ConvertFromRootFrame(const Frame& frame,
                                const gfx::Point& point_in_root_frame);

// LocalFrameView::ConvertToRootFrame(): the other way, and that to the window's
// viewport.
gfx::PointF ConvertToRootFrame(const Frame& frame,
                               const gfx::PointF& point_in_frame);
gfx::PointF ConvertToWindow(const Frame& frame,
                            const gfx::PointF& point_in_frame);

// Document::PerformMouseEventHitTest(): what of the frame's document is at
// `point_in_root_frame`, or nothing before the first layout, which the mouse
// does not bring about.
HitTestResult PerformMouseEventHitTest(
    Document& document,
    const gfx::PointF& point_in_root_frame,
    HitTestRequest::HitTestRequestType request_type);

// The frame that `node`, which may be null, shows in its box, or null. It may
// be one that Chrome has in another process, whose LocalFrame Blink has no
// pointer to.
Frame* SubframeForTargetNode(const Node* node);

// GetTargetSubframe(): the frame whose document is at the place of `result`,
// inside the borders of the element that holds it, or null, in another process
// too.
Frame* GetTargetSubframe(const HitTestResult& result);

// Runs `run` with the document of `frame`, in the context of its window, if it
// has both. A hit test needs the context as much as an event does: it may lay
// the document out and start what its boxes load.
void RunInContextOf(const Frame& frame, base::FunctionRef<void(Document&)> run);

// Whether a frame under `frame` is in another process than its parent.
bool HasRemoteFrames(const Frame& frame);

// ConvertFromWindow() for `local_root`, the topmost frame of a process, by
// where the frames are now, as the browser process has it.
gfx::PointF PositionIn(Frame& local_root, const gfx::PointF& place);

// The innermost of `top` and the frames under it, of any process, whose
// document is at `place` of the window's viewport, in the pixels of the
// display.
Frame& FindFrameAt(Frame& top, const gfx::PointF& place);

// RenderWidgetHostInputEventRouter::FindViewAtLocation(): the topmost frame of
// the process whose document is at that place, from `top` down.
Frame& FindLocalRootAt(Frame& top, const gfx::PointF& place);

}  // namespace event_handling_util

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_HANDLING_UTIL_H_
