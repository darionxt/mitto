// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What becomes of what a drag takes along, once it is dropped.
//
// Upstream: third_party/blink/public/common/page/drag_operation.h
// Upstream: ui/base/dragdrop/mojom/drag_drop_types.mojom

#ifndef MITTO_DOM_DRAG_OPERATION_H_
#define MITTO_DOM_DRAG_OPERATION_H_

#include <limits.h>
#include <stdint.h>

namespace mitto {

// The one that a target has chosen.
enum class DragOperation : uint32_t {
  kNone = 0,
  kCopy = 1,
  kLink = 2,
  kMove = 16,
};

// Those that the source allows. "all" of a page is kDragOperationEvery, which
// Windows hands on as the three.
using DragOperationsMask = uint32_t;

inline constexpr DragOperationsMask kDragOperationNone = 0;
inline constexpr DragOperationsMask kDragOperationCopy = 1;
inline constexpr DragOperationsMask kDragOperationLink = 2;
inline constexpr DragOperationsMask kDragOperationMove = 16;
inline constexpr DragOperationsMask kDragOperationEvery = UINT_MAX;

}  // namespace mitto

#endif  // MITTO_DOM_DRAG_OPERATION_H_
