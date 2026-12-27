// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// The animations that a style asks for, read from the lists of its animation
// properties.
//
// Left out: animation-range, animation-trigger and the timelines of
// animation-timeline that are not the document's (docs/runtime.md, "Known
// Gaps").
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_data.cc
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.cc
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc

#ifndef MITTO_DOM_ANIMATION_CSS_ANIMATION_DATA_H_
#define MITTO_DOM_ANIMATION_CSS_ANIMATION_DATA_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/timing_function.h"

namespace mitto {

class CssAnimationData {
 public:
  // The document's timeline for `auto`, and null for `none`. One that goes by
  // scrolling has no behaviour yet, and which one it is does not matter.
  enum class TimelineKind { kDocument, kNone, kScroll };

  // `data` is null for the initial values.
  explicit CssAnimationData(const StyleAnimationData* data);
  CssAnimationData(const CssAnimationData&);
  CssAnimationData& operator=(const CssAnimationData&);
  ~CssAnimationData();

  // How many names there are, `none` included. Those lists that are shorter
  // repeat.
  size_t Count() const;
  // Nullopt for `none`.
  std::optional<std::u16string> Name(size_t index) const;
  // Whether that is a string, which no tree of a style sheet scopes.
  bool HasStringForName(size_t index) const;

  Timing ConvertToTiming(size_t index) const;
  bool IsPaused(size_t index) const;
  TimelineKind Timeline(size_t index) const;
  CompositeOperation Composition(size_t index) const;
  // The easing of the keyframes that have none of their own.
  scoped_refptr<const TimingFunction> Easing(size_t index) const;

 private:
  using Part = StyleAnimationData::Part;

  scoped_refptr<const CssValue> Item(Part part, size_t index) const;

  scoped_refptr<const StyleAnimationData> data_;
};

// The operation that a value of animation-composition names.
CompositeOperation ToCompositeOperation(const CssValue& value);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_ANIMATION_DATA_H_
