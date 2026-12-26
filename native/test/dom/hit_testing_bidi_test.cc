// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a point beside the edge of a run of text puts the caret, in lines with
// runs of both directions. No letter's width matters.
//
// Upstream: third_party/blink/renderer/core/editing/hit_testing_bidi_test.cc

#include <stddef.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/check_op.h"
#include "base/strings/strcat.h"
#include "mitto/dom/element.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/position_for_point.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct BidiCase {
  // Of the block that has the line.
  std::u16string_view direction;
  // How many runs are on the left of the edge.
  size_t runs;
  // What is in the block, where "[ABC]" is a `<bdo dir=rtl>` and "(abc)" a
  // `<bdo dir=ltr>`. A point just left of the edge puts the caret at the "^",
  // and one just right of it at the "|", or both do at a "|" alone.
  std::u16string_view content;
};

std::u16string MarkupOf(std::u16string_view content) {
  std::u16string markup;
  for (const char16_t c : content) {
    switch (c) {
      case u'[':
        markup += u"<bdo dir=rtl>";
        break;
      case u'(':
        markup += u"<bdo dir=ltr>";
        break;
      case u']':
      case u')':
        markup += u"</bdo>";
        break;
      default:
        markup += c;
    }
  }
  return markup;
}

void ExpectCarets(const BidiCase& test) {
  const EditingDocument document(
      base::StrCat({u"<style>img {width: 10px; height: 10px}</style>"
                    u"<div id=t dir=",
                    test.direction, u">", MarkupOf(test.content), u"</div>"}));
  const auto& block =
      To<LayoutBlockFlow>(*document.ById(u"t").GetLayoutObject());

  // The left edge of each run, and the right edge of the last.
  std::vector<LayoutUnit> edges;
  LayoutUnit right;
  LayoutUnit middle;
  for (InlineCursor cursor(block); cursor; cursor.MoveToNext()) {
    if (cursor.Current().IsText() || cursor.Current().IsAtomicInline()) {
      const PhysicalRect rect = cursor.Current().RectInContainerFragment();
      edges.push_back(rect.X());
      right = std::max(right, rect.Right());
      middle = rect.Y() + rect.Height() / 2;
    }
  }
  std::sort(edges.begin(), edges.end());
  edges.push_back(right);
  CHECK_LT(test.runs, edges.size());

  const auto caret_at = [&](LayoutUnit x) {
    return PositionForPoint(block, PhysicalOffset(x, middle)).GetPosition();
  };
  const LayoutUnit edge = edges[test.runs];
  EXPECT_EQ(document.Markup(SelectionInDomTree{caret_at(edge - LayoutUnit(1)),
                                               caret_at(edge + LayoutUnit(1))}),
            document.Markup(document.Selection()));
}

// The test cases are only for behavior recording purposes, and do not
// necessarily reflect the correct/desired behavior.
constexpr BidiCase kBidiCases[] = {
    {u"ltr", 0, u"[|ABC]def"},
    {u"ltr", 2, u"def[ABC|]"},
    {u"ltr", 0, u"[|ABC]"},
    {u"ltr", 1, u"[ABC|]"},
    {u"ltr", 1, u"def^[|ABC]ghi"},
    {u"ltr", 2, u"ghi[ABC^]|def"},
    {u"ltr", 1, u"def^[|ABC]"},
    {u"ltr", 1, u"[ABC^]|def"},
    {u"ltr", 1, u"[GHI(|abc)DEF]"},
    {u"ltr", 2, u"[DEF(abc|)GHI]"},
    {u"ltr", 1, u"[(|abc)DEF]"},
    {u"ltr", 1, u"[DEF(abc|)]"},
    {u"rtl", 0, u"[DEF(abc|)]"},
    {u"rtl", 2, u"[(|abc)DEF]"},
    {u"rtl", 0, u"[(abc|)]"},
    {u"rtl", 1, u"[(|abc)]"},
    {u"rtl", 1, u"[(def[ABC|]ghi)]"},
    {u"rtl", 2, u"[(ghi[|ABC]def)]"},
    {u"rtl", 1, u"[(def[ABC|])]"},
    {u"rtl", 1, u"[([|ABC]def)]"},
    {u"rtl", 1, u"[GHI(abc|)^DEF]"},
    {u"rtl", 2, u"[DEF|(^abc)GHI]"},
    {u"rtl", 1, u"[(abc|)^DEF]"},
    {u"rtl", 1, u"[DEF|(^abc)]"},
    {u"ltr", 0, u"[DEF(|abc)]ghi"},
    {u"ltr", 3, u"ghi[(abc|)DEF]"},
    {u"ltr", 0, u"[DEF(|abc)]"},
    {u"ltr", 2, u"[(abc|)DEF]"},
    {u"ltr", 1, u"ghi^[DEF(|abc)]jkl"},
    {u"ltr", 3, u"jkl[(abc^)DEF]|ghi"},
    {u"ltr", 1, u"ghi^[DEF(|abc)]"},
    {u"ltr", 2, u"[(abc^)DEF]|ghi"},
    {u"ltr", 1, u"[JKL([|ABC]^def)GHI]"},
    {u"ltr", 3, u"[GHI(def|[ABC^])JKL]"},
    {u"ltr", 1, u"[([|ABC]^def)GHI]"},
    {u"ltr", 2, u"[GHI(def|[ABC^])]"},
    {u"rtl", 0, u"[GHI([ABC|]def)]"},
    {u"rtl", 3, u"[(def[|ABC])GHI]"},
    {u"rtl", 0, u"[([ABC|]def)]"},
    {u"rtl", 2, u"[(def[|ABC])]"},
    {u"rtl", 1, u"[(ghi[DEF^(abc|)]jkl)]"},
    {u"rtl", 3, u"[(jkl[(^abc)|DEF]ghi)]"},
    {u"rtl", 1, u"[(ghi[DEF^(abc|)])]"},
    {u"rtl", 2, u"[([(^abc)|DEF]ghi)]"},
    {u"rtl", 1, u"[JKL([ABC|]def)^GHI]"},
    {u"rtl", 3, u"[GHI|(def[^ABC])JKL]"},
    {u"rtl", 1, u"[([ABC|]def)^GHI]"},
    {u"rtl", 2, u"[GHI|(def[^ABC])]"},
    {u"ltr", 0, u"[GHI([|ABC]def)]jkl"},
    {u"ltr", 4, u"jkl[(def[ABC|])GHI]"},
    {u"ltr", 0, u"[GHI([|ABC]def)]"},
    {u"ltr", 3, u"[(def[ABC|])GHI]"},
    {u"ltr", 1, u"jkl^[GHI([|ABC]def)]mno"},
    {u"ltr", 4, u"mno[(def[ABC^])GHI]|jkl"},
    {u"ltr", 1, u"jkl^[GHI([|ABC]def)]"},
    {u"ltr", 3, u"[(def[ABC^])GHI]|jkl"},
    {u"ltr", 1, u"[MNO([DEF(|abc)]^ghi)JKL]"},
    {u"ltr", 4, u"[JKL(ghi|[(abc^)DEF])MNO]"},
    {u"ltr", 1, u"[([DEF(|abc)]^ghi)JKL]"},
    {u"ltr", 3, u"[JKL(ghi|[(abc^)DEF])]"},
    {u"rtl", 0, u"[JKL([DEF(abc|)]ghi)]"},
    {u"rtl", 4, u"[(ghi[(|abc)DEF])JKL]"},
    {u"rtl", 0, u"[([DEF(abc|)]ghi)]"},
    {u"rtl", 3, u"[(ghi[(|abc)DEF])]"},
    {u"rtl", 1, u"[(jkl[GHI^([ABC|]def)]mno)]"},
    {u"rtl", 4, u"[(mno[(def[^ABC])|GHI]jkl)]"},
    {u"rtl", 1, u"[(jkl[GHI^([ABC|]def)])]"},
    {u"rtl", 3, u"[([(def[^ABC])|GHI]jkl)]"},
    {u"rtl", 1, u"[MNO([DEF(abc|)]ghi)^JKL]"},
    {u"rtl", 4, u"[JKL|(ghi[(^abc)DEF])MNO]"},
    {u"rtl", 1, u"[([DEF(abc|)]ghi)^JKL]"},
    {u"rtl", 3, u"[JKL|(ghi[(^abc)DEF])]"},
    {u"ltr", 0, u"[JKL([DEF(|abc)]ghi)]mno"},
    {u"ltr", 5, u"mno[(ghi[(abc|)DEF])JKL]"},
    {u"ltr", 0, u"[JKL([DEF(|abc)]ghi)]"},
    {u"ltr", 4, u"[(ghi[(abc|)DEF])JKL]"},
    {u"ltr", 1, u"mno^[JKL([DEF(|abc)]ghi)]pqr"},
    {u"ltr", 5, u"pqr[(ghi[(abc^)DEF])JKL]|mno"},
    {u"ltr", 1, u"mno^[JKL([DEF(|abc)]ghi)]"},
    {u"ltr", 4, u"[(ghi[(abc^)DEF])JKL]|mno"},
    {u"ltr", 1, u"[PQR([GHI([|ABC]def)]^jkl)MNO]"},
    {u"ltr", 5, u"[MNO(jkl|[(def[ABC^])GHI])PQR]"},
    {u"ltr", 1, u"[([GHI([|ABC]def)]^jkl)MNO]"},
    {u"ltr", 4, u"[MNO(jkl|[(def[ABC^])GHI])]"},
    {u"rtl", 0, u"[MNO([GHI([ABC|]def)]jkl)]"},
    {u"rtl", 5, u"[(jkl[(def[|ABC])GHI])MNO]"},
    {u"rtl", 0, u"[([GHI([ABC|]def)]jkl)]"},
    {u"rtl", 4, u"[(jkl[(def[|ABC])GHI])]"},
    {u"rtl", 1, u"[(mno[JKL^([DEF(abc|)]ghi)]pqr)]"},
    {u"rtl", 5, u"[(pqr[(ghi[(^abc)DEF])|JKL]mno)]"},
    {u"rtl", 1, u"[(mno[JKL^([DEF(abc|)]ghi)])]"},
    {u"rtl", 4, u"[([(ghi[(^abc)DEF])|JKL]mno)]"},
    {u"rtl", 1, u"[PQR([GHI([ABC|]def)]jkl)^MNO]"},
    {u"rtl", 5, u"[MNO|(jkl[(def[^ABC])GHI])PQR]"},
    {u"rtl", 1, u"[([GHI([ABC|]def)]jkl)^MNO]"},
    {u"rtl", 4, u"[MNO|(jkl[(def[^ABC])GHI])]"},
};

TEST(HitTestingBidiTest, EdgesOfRuns) {
  for (const BidiCase& test : kBidiCases) {
    ExpectCarets(test);
  }
}

// The caret goes over an atomic inline of the same run.
TEST(HitTestingBidiTest, AtomicInlines) {
  ExpectCarets({u"ltr", 0, u"[|<img>ABC]"});
  ExpectCarets({u"ltr", 2, u"[ABC<img>|]"});
}

}  // namespace

}  // namespace mitto
