// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// The tree scopes of nodes, as Blink's TreeScope has them. A scope here is its
// root: a document or a shadow root.
//
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc

#ifndef MITTO_DOM_TREE_SCOPE_H_
#define MITTO_DOM_TREE_SCOPE_H_

#include <string>

namespace mitto {

class Element;
class Node;

// Node::GetTreeScope(): the shadow root whose tree holds `node`, or its
// document, which a node of no shadow tree has even out of the document.
Node& TreeScopeOf(const Node& node);

// Node::OriginatingTreeScope(): the same of the element that a copy in the
// shadow tree of a <use> is of, for such a copy.
Node& OriginatingTreeScopeOf(const Node& node);

// TreeScope::getElementById() for an element in the tree of `scope`. The
// document counts the IDs of its tree, as Blink's map of them would answer, so
// an ID that no element has, such as that of a form that the parser has yet to
// reach, costs no walk of the tree; and those that a change of the ID tells
// walk it once for all of them.
Element* ElementByIdIn(Node& scope, const std::u16string& id);

// TreeScope::CommonAncestorTreeScope(): the innermost scope that holds both
// scopes, or null.
Node* CommonAncestorTreeScope(const Node& scope_a, const Node& scope_b);

// TreeScope::AncestorInThisScope(): `node`, or the host in `scope` of the
// shadow tree that holds it, or null.
Node* AncestorInTreeScope(const Node& scope, Node* node);

}  // namespace mitto

#endif  // MITTO_DOM_TREE_SCOPE_H_
