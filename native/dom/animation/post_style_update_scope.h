// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Holds back what an update of a document's styles changes about its CSS
// animations until all styles are up to date, as the changes take effect at
// once.
//
// Upstream: third_party/blink/renderer/core/css/post_style_update_scope.h
// Upstream: third_party/blink/renderer/core/css/post_style_update_scope.cc

#ifndef MITTO_DOM_ANIMATION_POST_STYLE_UPDATE_SCOPE_H_
#define MITTO_DOM_ANIMATION_POST_STYLE_UPDATE_SCOPE_H_

#include "v8/include/cppgc/macros.h"

namespace mitto {

class StyleEngine;

// Only a style that is made while one of these is there can start or change an
// animation. Of several for one engine, the outermost counts.
class PostStyleUpdateScope {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit PostStyleUpdateScope(StyleEngine& engine);
  PostStyleUpdateScope(const PostStyleUpdateScope&) = delete;
  PostStyleUpdateScope& operator=(const PostStyleUpdateScope&) = delete;
  ~PostStyleUpdateScope();

  // Has the animations do what changed. To call once, at the end.
  void Apply();

 private:
  StyleEngine& engine_;
  const bool is_outermost_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_POST_STYLE_UPDATE_SCOPE_H_
