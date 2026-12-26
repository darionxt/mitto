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

#include "mitto/dom/attached_traversals.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_iterator.h"
#include "mitto/dom/range.h"
#include "mitto/dom/text.h"

namespace mitto {

struct AttachedTraversals::Entry final : public cppgc::GarbageCollected<Entry> {
  Entry(Range* range, NodeIterator* iterator, Entry* next)
      : range(range), iterator(iterator), next(next) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(range);
    visitor->Trace(iterator);
    visitor->Trace(next);
  }

  // One of them.
  cppgc::WeakMember<Range> range;
  cppgc::WeakMember<NodeIterator> iterator;
  cppgc::Member<Entry> next;
};

AttachedTraversals::AttachedTraversals() = default;
AttachedTraversals::~AttachedTraversals() = default;

void AttachedTraversals::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(first_);
}

template <typename Visit>
void AttachedTraversals::ForEach(Visit visit) {
  cppgc::Member<Entry>* link = &first_;
  while (Entry* const entry = link->Get()) {
    if (!entry->range && !entry->iterator) {
      *link = entry->next;
      continue;
    }
    // On the stack, where the collector finds them, while the page's code
    // that a change may run cannot drop them.
    Range* const range = entry->range.Get();
    NodeIterator* const iterator = entry->iterator.Get();
    visit(range, iterator);
    link = &entry->next;
  }
}

void AttachedTraversals::AttachRange(Range* range) {
  first_ = bindings::MakeGarbageCollected<Entry>(range, nullptr, first_.Get());
}

void AttachedTraversals::DetachRange(Range* range) {
  cppgc::Member<Entry>* link = &first_;
  while (Entry* const entry = link->Get()) {
    if (entry->range == range) {
      *link = entry->next;
      return;
    }
    link = &entry->next;
  }
}

void AttachedTraversals::AttachNodeIterator(NodeIterator* iterator) {
  first_ =
      bindings::MakeGarbageCollected<Entry>(nullptr, iterator, first_.Get());
}

void AttachedTraversals::NodeWillBeRemoved(Node& node) {
  ForEach([&node](Range* range, NodeIterator* iterator) {
    if (range) {
      range->NodeWillBeRemoved(node);
    }
    if (iterator) {
      iterator->NodeWillBeRemoved(node);
    }
  });
}

void AttachedTraversals::DidInsertNode(Node& node) {
  ForEach([&node](Range* range, NodeIterator*) {
    if (range) {
      range->DidInsertNode(node);
    }
  });
}

void AttachedTraversals::DidReplaceText(CharacterData& node,
                                        uint32_t offset,
                                        uint32_t count,
                                        uint32_t added) {
  ForEach([&](Range* range, NodeIterator*) {
    if (range) {
      range->DidReplaceText(node, offset, count, added);
    }
  });
}

void AttachedTraversals::DidSplitText(Text& node,
                                      Text& new_node,
                                      uint32_t offset) {
  ForEach([&](Range* range, NodeIterator*) {
    if (range) {
      range->DidSplitText(node, new_node, offset);
    }
  });
}

void AttachedTraversals::DidMergeText(Text& node, Text& next, uint32_t offset) {
  ForEach([&](Range* range, NodeIterator*) {
    if (range) {
      range->DidMergeText(node, next, offset);
    }
  });
}

void AttachedTraversals::DidMoveTreeToNewDocument(Node& root,
                                                  Document& document) {
  // Held here, since the entries hold them weakly, moving one changes the
  // lists, and a new entry may run the collector.
  HeapValueVector<cppgc::Member<Range>> ranges;
  HeapValueVector<cppgc::Member<NodeIterator>> iterators;
  ForEach([&](Range* range, NodeIterator* iterator) {
    if (range) {
      ranges.push_back(range);
    }
    // Those of the shadow trees that move with it too, as Blink moves the
    // iterators of each node that TreeScopeAdopter moves.
    if (iterator &&
        root.IsShadowIncludingInclusiveAncestorOf(*iterator->Root())) {
      iterators.push_back(iterator);
    }
  });
  for (NodeIterator* iterator : iterators) {
    cppgc::Member<Entry>* link = &first_;
    while (Entry* const entry = link->Get()) {
      if (entry->iterator == iterator) {
        *link = entry->next;
        break;
      }
      link = &entry->next;
    }
    document.Traversals().AttachNodeIterator(iterator);
  }
  for (Range* range : ranges) {
    range->UpdateOwnerDocumentIfNeeded();
  }
}

}  // namespace mitto
