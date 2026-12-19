// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Sets the fields of a style from the values that its cascade chose.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhand.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc

#ifndef MITTO_STYLE_STYLE_BUILDER_H_
#define MITTO_STYLE_STYLE_BUILDER_H_

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

// Applies `value` to a longhand that is no surrogate, or to a custom property.
// Of the CSS-wide keywords, only inherit, initial and unset are left by now,
// and of the values with references only custom properties' that had them
// replaced.
void ApplyProperty(const CssPropertyRef& property,
                   const CssValue& value,
                   StyleResolverState& state);

// Applies the parent's computed value of a longhand that is no surrogate again,
// at the element's own zoom, where its effective zoom is not its parent's, and
// says whether it did. `inherit` does so for each property that the zoom
// affects, as an inherited length is the same length at another zoom.
bool ApplyParentValueIfZoomChanged(CssPropertyId property_id,
                                   StyleResolverState& state);

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_BUILDER_H_
