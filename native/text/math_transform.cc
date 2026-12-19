// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/text/math_transform.h"

#include "base/strings/string_util.h"

namespace mitto::text {

UChar32 ItalicMathVariant(UChar32 code_point) {
  // The first characters of the runs in the Unicode mathematical block.
  constexpr UChar32 kItalicUpperA = 0x1D434;
  constexpr UChar32 kItalicSmallA = 0x1D44E;
  constexpr UChar32 kItalicUpperAlpha = 0x1D6E2;
  constexpr UChar32 kItalicSmallAlpha = 0x1D6FC;

  if (base::IsAsciiUpper(code_point)) {
    return kItalicUpperA + (code_point - 'A');
  }
  if (base::IsAsciiLower(code_point)) {
    // The block has a hole where the letter was encoded before it, as the
    // Planck constant.
    return code_point == 'h' ? 0x210E : kItalicSmallA + (code_point - 'a');
  }
  // Nothing is at 0x03A2.
  if (code_point >= 0x0391 && code_point <= 0x03A9 && code_point != 0x03A2) {
    return kItalicUpperAlpha + (code_point - 0x0391);
  }
  if (code_point >= 0x03B1 && code_point <= 0x03C9) {
    return kItalicSmallAlpha + (code_point - 0x03B1);
  }
  switch (code_point) {
    case 0x0131:  // Dotless i.
      return 0x1D6A4;
    case 0x0237:  // Dotless j.
      return 0x1D6A5;
    case 0x03F4:  // Capital theta symbol.
      return 0x1D6F3;
    case 0x2207:  // Nabla.
      return 0x1D6FB;
    case 0x2202:  // Partial differential.
      return 0x1D715;
    case 0x03F5:  // Lunate epsilon symbol.
      return 0x1D716;
    case 0x03D1:  // Theta symbol.
      return 0x1D717;
    case 0x03F0:  // Kappa symbol.
      return 0x1D718;
    case 0x03D5:  // Phi symbol.
      return 0x1D719;
    case 0x03F1:  // Rho symbol.
      return 0x1D71A;
    case 0x03D6:  // Pi symbol.
      return 0x1D71B;
    default:
      return code_point;
  }
}

}  // namespace mitto::text
