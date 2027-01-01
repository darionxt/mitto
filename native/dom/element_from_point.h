// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All Rights Reserved.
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
// The hit test of a point of a document's viewport, which the members that
// find what is at a point make (element_from_point.cc), and
// HighlightRegistry's highlightsFromPoint() too.
//
// Upstream: third_party/blink/renderer/core/dom/tree_scope.h

#ifndef MITTO_DOM_ELEMENT_FROM_POINT_H_
#define MITTO_DOM_ELEMENT_FROM_POINT_H_

#include <optional>
#include <string_view>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Document;
class Element;
class Node;

// HitTestInDocument(): brings the document's style and layout up to date and
// hit tests its view at (`x`, `y`), in CSS pixels of the viewport, or gives
// nothing for a point outside of it, but for its scrollbars, or a document
// of no frame. `member` is what asks, which a layout that is not Chrome's yet
// is reported for.
std::optional<HitTestResult> HitTestInDocument(
    Document& document,
    double x,
    double y,
    std::string_view member,
    HitTestRequest::HitTestRequestType request_type =
        HitTestRequest::kReadOnly | HitTestRequest::kActive);

// TreeScope::ElementsFromHitTestResult(): the elements of a list-based
// `result`, as the tree whose root is `scope_root` sees them, and the document
// element in the end.
HeapValueVector<cppgc::Member<Element>> ElementsFromHitTestResult(
    const Node& scope_root,
    const HitTestResult& result);

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_FROM_POINT_H_
