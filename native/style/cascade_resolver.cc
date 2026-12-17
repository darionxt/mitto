// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.cc

#include "mitto/style/cascade_resolver.h"

#include <algorithm>

#include "base/check.h"

namespace mitto {

CascadeResolver::CascadeResolver() = default;

CascadeResolver::~CascadeResolver() = default;

bool CascadeResolver::DetectCycle(const CssPropertyRef& property) {
  const size_t index = Find(property);
  if (index == kNone) {
    return false;
  }
  cycle_start_ = std::min(cycle_start_, index);
  cycle_end_ = stack_.size();
  DCHECK(InCycle());
  return true;
}

size_t CascadeResolver::Find(const CssPropertyRef& property) const {
  const auto found = std::ranges::find(stack_, property);
  return found == stack_.end() ? kNone
                               : static_cast<size_t>(found - stack_.begin());
}

CascadeResolver::AutoLock::AutoLock(const CssPropertyRef& property,
                                    CascadeResolver& resolver)
    : resolver_(resolver) {
  DCHECK(!resolver.IsLocked(property));
  resolver_.stack_.push_back(property);
}

CascadeResolver::AutoLock::~AutoLock() {
  resolver_.stack_.pop_back();
  if (resolver_.cycle_end_ != kNone) {
    resolver_.cycle_end_ =
        std::min(resolver_.cycle_end_, resolver_.stack_.size());
  }
  if (resolver_.cycle_end_ <= resolver_.cycle_start_) {
    resolver_.cycle_start_ = kNone;
    resolver_.cycle_end_ = kNone;
  }
}

CascadeResolver::ShorthandCache::ShorthandCache() = default;

CascadeResolver::ShorthandCache::~ShorthandCache() = default;

}  // namespace mitto
