// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
//               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
//               2001-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Smith (catfish.man@gmail.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The pseudo-element that a selector's pseudo-element stands for in computed
// style.
//
// Upstream: third_party/blink/renderer/core/css/css_selector.cc
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_names.json5

#ifndef MITTO_STYLE_CSS_PSEUDO_ID_H_
#define MITTO_STYLE_CSS_PSEUDO_ID_H_

#include <string_view>

#include "mitto/css/css_selector.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

// CSSSelector::GetPseudoId(): kPseudoIdNone for a pseudo-class, and for a
// pseudo-element that stands for an element of a tree.
PseudoId PseudoIdOfSelector(CssPseudoType type);

// The ShadowPseudoId() of the element in a user agent's shadow tree that
// `selector` names, such as "-webkit-input-placeholder" for ::placeholder, or
// "" if it is no such pseudo-element. It is the selector's own or a constant.
std::u16string_view ShadowPseudoIdOfSelector(const CssSimpleSelector& selector);

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_PSEUDO_ID_H_
