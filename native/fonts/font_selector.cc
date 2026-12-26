// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_map.cc

#include "mitto/fonts/font_selector.h"

#include "base/check.h"
#include "mitto/fonts/font_fallback_list.h"

namespace mitto::fonts {

FontSelector::FontSelector() = default;

FontSelector::~FontSelector() {
  // Each of them holds this.
  CHECK(lists_.empty());
}

bool FontSelector::HasFaces() const {
  return true;
}

void FontSelector::FontFaceInvalidated(FontInvalidationReason reason) {
  CHECK(!is_asked_);
  for (base::LinkNode<FontFallbackList>* node = lists_.head();
       node != lists_.end(); node = node->next()) {
    FontFallbackList& list = *node->value();
    switch (reason) {
      case FontInvalidationReason::kGeneralInvalidation:
        list.MarkInvalid();
        break;
      case FontInvalidationReason::kFontFaceLoaded:
        if (list.HasLoadingFallback()) {
          list.MarkInvalid();
        }
        break;
      case FontInvalidationReason::kFontFaceDeleted:
        if (list.HasCustomFont()) {
          list.MarkInvalid();
        }
        break;
    }
  }
}

}  // namespace mitto::fonts
