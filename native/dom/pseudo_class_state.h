// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011 Motorola Mobility, Inc.  All rights reserved.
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
// What an element's state says for the pseudo-classes that read it, such as
// :checked, :disabled, :link or :dir(), as Blink's elements answer them for
// a document that no one has typed in, clicked or focused.
//
// Each answer comes from the element's tag name, attributes and tree, as
// Blink's classes of form controls, links and media work it out until a
// script changes their state, where the Runtime has no such classes yet; an
// input's checkedness, form owner and value, an option's selectedness and
// disabledness, and a select's missing value come from those elements
// themselves. As the forms of the HTML Standard come (roadmap, M8), each
// function here asks the element instead.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_select_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.cc

#ifndef MITTO_DOM_PSEUDO_CLASS_STATE_H_
#define MITTO_DOM_PSEUDO_CLASS_STATE_H_

#include <string>
#include <string_view>

namespace mitto {

class Element;

namespace pseudo_class_state {

// :link and :any-link.
bool IsLink(const Element& element);
// :enabled and :disabled. An element may be neither.
bool MatchesEnabled(const Element& element);
bool MatchesDisabled(const Element& element);
bool IsChecked(const Element& element);
bool IsDefault(const Element& element);
bool IsIndeterminate(const Element& element);
// :required and :optional. An element may be neither.
bool IsRequired(const Element& element);
bool IsOptional(const Element& element);
// :read-write and :read-only. An SVG or MathML element is neither.
bool IsReadWrite(const Element& element);
bool IsReadOnly(const Element& element);
bool IsPlaceholderShown(const Element& element);
// :valid and :invalid, by the element's constraint validation
// (listed_element.h). An element may be neither.
bool IsValid(const Element& element);
bool IsInvalid(const Element& element);
bool IsUserInvalid(const Element& element);
bool IsUserValid(const Element& element);
// :in-range and :out-of-range. An element may be neither.
bool IsInRange(const Element& element);
bool IsOutOfRange(const Element& element);
bool IsDefined(const Element& element);
bool IsOpen(const Element& element);
// A dialog that showModal() opened, as no fullscreen element is.
bool IsModal(const Element& element);
// :popover-open: an HTML element that shows as a popover, as Blink's
// popoverOpen() says.
bool IsPopoverOpen(const Element& element);

// Element::IsDialogInTopLayer() and IsPopoverInTopLayer(), also for one that
// has closed and is there until a transition of `overlay` ends.
bool IsDialogInTopLayer(const Element& element);
bool IsPopoverInTopLayer(const Element& element);
// Element::IsInTopLayer(), of an element with a box: a Page shows none in full
// screen.
bool IsInTopLayer(const Element& element);
// :-internal-text-field, which Blink lets an author's selector name.
bool IsTextField(const Element& element);
// :dir(rtl) for true, :dir(ltr) for false.
bool IsRightToLeft(const Element& element);
// The same, which also makes `goes_by_text` true if the answer goes by the
// text of an element, so that a style which asks must be resolved again when
// text changes.
bool IsRightToLeft(const Element& element, bool& goes_by_text);
// The language that :lang() compares, or "" for none.
std::u16string InheritedLanguage(const Element& element);

}  // namespace pseudo_class_state

}  // namespace mitto

#endif  // MITTO_DOM_PSEUDO_CLASS_STATE_H_
