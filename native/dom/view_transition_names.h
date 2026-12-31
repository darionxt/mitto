// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The elements that take part in a view transition, by their
// `view-transition-name`, as Blink's ViewTransitionStyleTracker finds them.
//
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_style_tracker.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_style_tracker.h

#ifndef MITTO_DOM_VIEW_TRANSITION_NAMES_H_
#define MITTO_DOM_VIEW_TRANSITION_NAMES_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;

struct ViewTransitionParticipant {
  CPPGC_DISALLOW_NEW();

 public:
  ViewTransitionParticipant();
  ViewTransitionParticipant(const ViewTransitionParticipant&);
  ViewTransitionParticipant& operator=(const ViewTransitionParticipant&);
  ~ViewTransitionParticipant();

  void Trace(cppgc::Visitor* visitor) const;

  cppgc::Member<Element> element;
  // Empty for `match-element`, whose name is the element's own.
  std::u16string name;
  // Its `view-transition-class`.
  std::vector<std::u16string> classes;
};

using ViewTransitionParticipants = HeapValueVector<ViewTransitionParticipant>;

// AddTransitionElementsFromCSS(): those of `document`, or of `scope` and what
// is in it if that is not null, in the order in which they are painted. The
// boxes must be up to date.
ViewTransitionParticipants FindViewTransitionParticipants(Document& document,
                                                          Element* scope);

// FlattenAndVerifyElements(): whether a transition can take `participants`. If
// not, the console says why.
bool CanTakePart(Document& document,
                 const ViewTransitionParticipants& participants);

}  // namespace mitto

#endif  // MITTO_DOM_VIEW_TRANSITION_NAMES_H_
