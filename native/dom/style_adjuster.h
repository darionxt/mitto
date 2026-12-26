// Copyright (C) 2013 Google, Inc.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// What changes in an element's style once every property has its value: display
// by what is around the element and where it is positioned, and what Chrome
// holds some elements to whatever the rules say.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_adjuster.h

#ifndef MITTO_DOM_STYLE_ADJUSTER_H_
#define MITTO_DOM_STYLE_ADJUSTER_H_

namespace mitto {

class ComputedStyleBuilder;
class Element;
class StyleResolverState;
struct UserAgentPart;

// StyleAdjuster::AdjustComputedStyle(). `element` is the one whose style it is,
// or whose pseudo-element's, or else the one that stands for `part`, which is
// null for any other. The parents' styles of the state must be current.
void AdjustComputedStyle(const Element& element,
                         const UserAgentPart* part,
                         StyleResolverState& state);

// StyleAdjuster::AdjustStyleForEditing(): keeps white space where only plain
// text can be edited, as collapsing it is harmful there.
void AdjustStyleForEditing(ComputedStyleBuilder& builder);

// StyleAdjuster::AdjustStyleForTextCombine(): the style of the inline block
// that the texts of `text-combine-upright: all` go in, an em high and as wide
// as a line of the font is high.
void AdjustStyleForTextCombine(ComputedStyleBuilder& builder);
// StyleAdjuster::AdjustStyleForCombinedText(): the style of those texts, laid
// out across the line in the box.
void AdjustStyleForCombinedText(ComputedStyleBuilder& builder);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_ADJUSTER_H_
