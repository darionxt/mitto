// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// WebGPU's GPU, navigator.gpu, as far as a page reads it without an adapter,
// which is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/webgpu/gpu.cc

#ifndef MITTO_DOM_GPU_H_
#define MITTO_DOM_GPU_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class GPU final : public bindings::ScriptWrappable {
 public:
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  GPU();
  ~GPU() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The one that Chrome prefers on Windows, whatever the GPU.
  std::u16string GetPreferredCanvasFormat() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_GPU_H_
