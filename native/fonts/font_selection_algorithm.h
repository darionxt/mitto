// Copyright (C) 2017 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Which of a family's faces fits a style best.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_selection_algorithm.h

#ifndef MITTO_FONTS_FONT_SELECTION_ALGORITHM_H_
#define MITTO_FONTS_FONT_SELECTION_ALGORITHM_H_

#include "mitto/fonts/font_selection_types.h"

namespace mitto::fonts {

class FontSelectionAlgorithm {
 public:
  // The bounds are what all the faces of the family have together.
  FontSelectionAlgorithm(const FontSelectionRequest& request,
                         const FontSelectionCapabilities& capabilities_bounds)
      : request_(request), capabilities_bounds_(capabilities_bounds) {}

  bool IsBetterMatchForRequest(
      const FontSelectionCapabilities& first_capabilities,
      const FontSelectionCapabilities& second_capabilities) const;

  // How far a face is from the request.
  FontSelectionValue StretchDistance(
      const FontSelectionCapabilities& capabilities) const;
  FontSelectionValue StyleDistance(
      const FontSelectionCapabilities& capabilities) const;
  FontSelectionValue WeightDistance(
      const FontSelectionCapabilities& capabilities) const;

 private:
  const FontSelectionRequest request_;
  const FontSelectionCapabilities capabilities_bounds_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_SELECTION_ALGORITHM_H_
