// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/capitalize_test.cc

#include "mitto/text/capitalize.h"

#include <string_view>

#include "mitto/test/unit_test.h"

namespace mitto::text {

namespace {

TEST(CapitalizeTest, Data) {
  static constexpr struct {
    std::u16string_view input;
    std::u16string_view expected;
    UChar32 previous_character = ' ';
  } kCases[] = {
      {u"", u""},
      {u"hello, world", u"Hello, World"},
      // U+1D400 is MATHEMATICAL BOLD CAPITAL A.
      {u"bc def", u"bc Def", 0x1D400},
      // Not one of Blink's cases: a no-break space counts as a space.
      {u"a\u00A0b", u"A\u00A0B"},
  };
  for (const auto& data : kCases) {
    EXPECT_EQ(data.expected, Capitalize(data.input, data.previous_character));
  }
}

}  // namespace

}  // namespace mitto::text
