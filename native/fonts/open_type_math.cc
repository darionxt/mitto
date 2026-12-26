// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/open_type_math_support.cc

#include "mitto/fonts/open_type_math.h"

#include <hb-ot.h>

#include "mitto/fonts/loaded_face.h"
#include "mitto/fonts/machine_face.h"

namespace mitto::fonts {

std::optional<MathScriptScale> GetMathScriptScale(const FontFace& face) {
  if (const MachineFace* const machine = face.AsMachineFace()) {
    // The one font of Windows with the table.
    if (machine->table().Text(machine->numbers().family) != "Cambria Math") {
      return std::nullopt;
    }
    return MathScriptScale{.script = 0.73f, .script_script = 0.6f};
  }
  hb_font_t* const font = face.AsLoadedFace()->font();
  if (!hb_ot_math_has_data(hb_font_get_face(font))) {
    return std::nullopt;
  }
  const auto get_percentage = [font](hb_ot_math_constant_t constant) {
    return static_cast<float>(hb_ot_math_get_constant(font, constant) / 100.0);
  };
  return MathScriptScale{
      .script = get_percentage(HB_OT_MATH_CONSTANT_SCRIPT_PERCENT_SCALE_DOWN),
      .script_script =
          get_percentage(HB_OT_MATH_CONSTANT_SCRIPT_SCRIPT_PERCENT_SCALE_DOWN)};
}

}  // namespace mitto::fonts
