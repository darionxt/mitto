// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The names of editing's types, for headers that only pass them on.
//
// Upstream: third_party/blink/renderer/core/editing/forward.h

#ifndef MITTO_DOM_EDITING_FORWARD_H_
#define MITTO_DOM_EDITING_FORWARD_H_

namespace mitto {

class NodeTraversal;

// What editing's algorithms, which are templates, walk over: the DOM's tree.
using EditingStrategy = NodeTraversal;

template <typename Strategy>
class PositionTemplate;
using Position = PositionTemplate<EditingStrategy>;

template <typename Strategy>
class PositionWithAffinityTemplate;
using PositionWithAffinity = PositionWithAffinityTemplate<EditingStrategy>;

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_FORWARD_H_
