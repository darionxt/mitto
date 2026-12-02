// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Inc. All rights reserved.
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
// The live list of the labels of an element, which its labels attribute
// gives, as Blink's LabelsNodeList finds them: the label elements of the
// element's tree whose labeled control is the element, in tree order. Where
// the element is the reference target of the shadow roots around it, the
// trees of their hosts count too, and the shadow tree of a host whose
// reference target it is, right after the host.
//
// Upstream: third_party/blink/renderer/core/html/forms/labels_node_list.cc

#ifndef MITTO_DOM_LABELS_NODE_LIST_H_
#define MITTO_DOM_LABELS_NODE_LIST_H_

#include <set>
#include <string>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node_list.h"

namespace mitto {

class HTMLElement;

class LabelsNodeList final : public NodeList {
 public:
  static LabelsNodeList* Create(HTMLElement& owner);

  explicit LabelsNodeList(HTMLElement& owner);
  ~LabelsNodeList() override;

 protected:
  // NodeList:
  void CollectLiveNodes(HeapVector<Node>& nodes) const override;

 private:
  // The labels under `root`, not in shadow trees but those of hosts whose
  // reference target is the owner, of no for attribute or one of `ids`.
  void CollectUnder(const Node& root,
                    const std::set<std::u16string>& ids,
                    HeapVector<Node>& nodes) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_LABELS_NODE_LIST_H_
